// LAN over the Wii's own network in Wii mode, as Double Dash Deluxe does it. A Wii has no Broadband Adapter, so the
// game's socket (SO) and IP address (IP) calls go to IOS's sockets, which use the Wii's internet settings: Wi-Fi or a
// USB adapter. If there is a Broadband Adapter after all (Dolphin can have one in Wii mode), the game's own stack runs
// on it, as in Deluxe. The game's LAN code, UPnP included, runs unchanged on top. Every call waits on its own thread
// for IOS's reply (ios_wait in wii.c), so a socket waiting for a packet doesn't block anything else. The network starts
// and stops as in Deluxe, and the ioctls follow libogc's layout.

#define NET_ACCEPT 0x01                 // ioctls on /dev/net/ip/top
#define NET_BIND 0x02
#define NET_CLOSE 0x03
#define NET_FCNTL 0x05
#define NET_SET_OPTION 0x09
#define NET_LISTEN 0x0A
#define NET_POLL 0x0B
#define NET_RECV_FROM 0x0C              // ioctlv
#define NET_SEND_TO 0x0D                // ioctlv
#define NET_SHUTDOWN 0x0E
#define NET_SOCKET 0x0F
#define NET_GET_INTERFACE 0x1C          // ioctlv
#define NET_SET_INTERFACE 0x1D          // ioctlv
#define NET_INTERFACE 0xFFFE            // the level of an interface option
#define KD_STARTUP 0x06                 // ioctls on /dev/net/kd/request: the Wii's network on and off
#define KD_CLEANUP 0x07
#define SO_CONFIG_ERROR 0x1003
#define SO_CONFIG_MAC_ADDRESS 0x1004
#define SO_CONFIG_IP_ADDR_TABLE 0x4003  // address, netmask, then an alias
#define SO_F_SETFL 4
#define SO_EINVAL -28
#define SO_ENETRESET -39                // while the network starts
#define NET_CALLS 8                     // calls in flight: the game's receive and main threads, UPnP's and ours
#define NET_DATA 0x2000                 // most bytes a call sends or receives; the game's packets are much smaller
#define NET_RETRY 1000                  // milliseconds before the network is started again after it failed
#define NET_ADDRESS 28                  // IOS's size for a socket address; the SDK's is 8 bytes
#define NET_OPTION 20                   // IOS's size for an option value
#define NET_PRIORITY 17                 // of the thread that starts and stops the network, as in Deluxe
#define BBA_TYPE 0x04020200             // what EXIGetType says of a Broadband Adapter
#define UPNP_HTTP_IDLE 1                // UPnPHttpd__state once its server has stopped

// A call's buffers, all 32-byte aligned for IOS
typedef struct
{
    unsigned char data[NET_DATA];
    unsigned int in[16];
    unsigned char out[0x20] __attribute__((aligned(32)));
    IosVector vectors[4] __attribute__((aligned(32)));
    IosRequest request;
} __attribute__((aligned(32))) NetCall;

#define NET_CALL ((NetCall*)0x91020000) // in MEM2 after usb.h's buffers; the game doesn't use it

static bool s_net_ios STATE;            // the game's sockets go to IOS: Wii mode without a Broadband Adapter
static bool s_net_busy[NET_CALLS] STATE;
static OSThreadQueue s_net_free STATE;  // threads waiting for a NetCall
static int s_net_top STATE, s_net_kd STATE;
static bool s_net_open STATE;           // both devices are open
static volatile bool s_net_wanted STATE;
static volatile bool s_net_down STATE;  // the game asked for a cleanup, which runs before any startup
static volatile bool s_net_on STATE;    // IOS's sockets are up and no cleanup is waiting
static bool s_net_thread_started STATE;
static OSThread s_net_thread STATE;
static unsigned long long s_net_stack[0x2000 / 8] STATE;
static OSMessageQueue s_net_asks STATE;
static void* s_net_ask_room[1] STATE;

static NetCall* net_take(void)
{
    const int interrupts = OSDisableInterrupts();
    for (;;)
    {
        for (int i = 0; i < NET_CALLS; ++i)
        {
            if (!s_net_busy[i])
            {
                s_net_busy[i] = 1;
                OSRestoreInterrupts(interrupts);
                return &NET_CALL[i];
            }
        }
        OSSleepThread(&s_net_free);
    }
}

static void net_give(NetCall* const call)
{
    const int interrupts = OSDisableInterrupts();
    s_net_busy[call - NET_CALL] = 0;
    OSWakeupThread(&s_net_free);
    OSRestoreInterrupts(interrupts);
}

// in and out are the call's own buffers. No time limit, as IOS may write to them as long as it has the request.
static int net_ioctl(NetCall* const call, const int fd, const unsigned int command, const void* const in,
                     const unsigned int in_size, void* const out, const unsigned int out_size)
{
    ios_flush(in, in_size);
    ios_flush(out, out_size);
    call->request = (IosRequest){.command = IOS_IOCTL, .fd = fd,
                                 .arguments = {command, ios_physical(in), in_size, ios_physical(out), out_size}};
    const int result = ios_call_for(&call->request, 0);
    ios_flush(out, out_size);
    return result;
}

// The call's vectors: the ones IOS reads, then the ones it writes; they're flushed before and after
static int net_ioctlv(NetCall* const call, const unsigned int command, const unsigned int reads,
                      const unsigned int writes)
{
    for (unsigned int i = 0; i < reads + writes; ++i)
    {
        ios_flush((void*)(call->vectors[i].data | 0x80000000), call->vectors[i].size);
    }
    ios_flush(call->vectors, sizeof(call->vectors));
    call->request = (IosRequest){.command = IOS_IOCTLV, .fd = s_net_top,
                                 .arguments = {command, reads, writes, ios_physical(call->vectors)}};
    const int result = ios_call_for(&call->request, 0);
    for (unsigned int i = reads; i < reads + writes; ++i)
    {
        ios_flush((void*)(call->vectors[i].data | 0x80000000), call->vectors[i].size);
    }
    return result;
}

static void net_vector(NetCall* const call, const int i, const void* const at, const unsigned int size)
{
    call->vectors[i] = (IosVector){size ? ios_physical(at) : 0, size};
}

static int net_open(NetCall* const call, const char* const path, const unsigned int size)
{
    __builtin_memcpy(call->data, path, size);
    ios_flush(call->data, size);
    call->request = (IosRequest){.command = IOS_OPEN, .arguments = {ios_physical(call->data)}};
    return ios_call_for(&call->request, 0);
}

// Turns the Wii's network and IOS's sockets on or off; false if they didn't come on
static bool net_switch(NetCall* const call, const bool on)
{
    static const char TOP[] = "/dev/net/ip/top", KD[] = "/dev/net/kd/request";
    if (!s_net_open)
    {
        s_net_top = net_open(call, TOP, sizeof(TOP));
        s_net_kd = s_net_top < 0 ? -1 : net_open(call, KD, sizeof(KD));
        if (s_net_kd < 0)
        {
            if (s_net_top >= 0)
            {
                call->request = (IosRequest){.command = IOS_CLOSE, .fd = s_net_top};
                ios_call_for(&call->request, 0);
            }
            return 0;
        }
        s_net_open = 1;
    }
    // Done once IOS accepts the request, whatever KD replies, as in Deluxe: the game's own checks of its address and
    // config error handle the rest, including its error screen. A cleanup is retried until IOS accepts it, since
    // UPnP's threads stay blocked in IOS's sockets until then.
    const unsigned int command = on ? KD_STARTUP : KD_CLEANUP;
    int result;
    while ((result = net_ioctl(call, s_net_kd, command, 0, 0, call->out, sizeof(call->out))) < 0)
    {
        if (on && !s_net_wanted)
        {
            return 0;
        }
        ios_pause(100);
    }
    return 1;
}

// Brings the network to the state the game last asked for. A pending cleanup runs first even if the game wants the
// network again by then, as in Deluxe, so no old socket survives it.
static void* net_thread(void* const unused)
{
    (void)unused;
    bool up = 0;
    for (;;)
    {
        void* ask;
        OSReceiveMessage(&s_net_asks, &ask, OS_MESSAGE_BLOCK);
        for (;;)
        {
            const int interrupts = OSDisableInterrupts();
            const bool down = up && s_net_down;
            const bool start = !down && !up && s_net_wanted;
            s_net_down = 0;
            s_net_on = up && !down;
            OSRestoreInterrupts(interrupts);
            if (!down && !start)
            {
                break;
            }
            NetCall* const call = net_take();
            const bool done = net_switch(call, start);
            net_give(call);
            up = done ? start : up;
            if (!done)
            {
                s_net_down = down;
                ios_pause(NET_RETRY);
            }
        }
    }
    return 0;
}

static void net_want(const bool on)
{
    const int interrupts = OSDisableInterrupts();
    if (!s_net_thread_started)
    {
        s_net_thread_started = 1;
        OSInitMessageQueue(&s_net_asks, s_net_ask_room, COUNT(s_net_ask_room));
        OSCreateThread(&s_net_thread, net_thread, 0, s_net_stack + COUNT(s_net_stack), sizeof(s_net_stack),
                       NET_PRIORITY, 0);
        OSResumeThread(&s_net_thread);
    }
    s_net_wanted = on;
    if (!on)
    {
        s_net_down = 1;
        s_net_on = 0;
    }
    OSSendMessage(&s_net_asks, 0, OS_MESSAGE_NOBLOCK);
    OSRestoreInterrupts(interrupts);
}

// The game only sets up LAN with a Broadband Adapter in Serial Port 1. A Wii has none, so in Wii mode IOS stands in
// for it.
CALL_HOOK(0x801DD140, EXIGetType, adapter_type_ex)  // in BBAMgr's constructor
int adapter_type_ex(const int channel, const int device, unsigned int* const type)
{
    const int found = EXIGetType(channel, device, type);
    s_net_ios = wii_mode() && !(found && *type == BBA_TYPE);
    if (s_net_ios)
    {
        *type = BBA_TYPE;
    }
    return found || s_net_ios;
}

// The game's state 2 starts the stack with SOStartup and makes its socket right after. IOS's network takes seconds to
// come on, so it stays in state 2 until then, as in Deluxe.
ENTRY_HOOK(0x801DD1F4, 0x9421FFE0, BBAMgr__processDHCP, dhcp_ex)  // stwu r1,-32(r1)
int dhcp_ex(BBAMgr* const manager)
{
    if (s_net_ios && manager->state == 2 && !s_net_on)
    {
        net_want(1);
        return 1;
    }
    return BBAMgr__processDHCP(manager);
}

ENTRY_HOOK(0x801DD404, 0x9421FFE0, BBAMgr__processAutoIP, auto_ip_ex)  // stwu r1,-32(r1)
int auto_ip_ex(BBAMgr* const manager)
{
    if (s_net_ios && manager->state == 2 && !s_net_on)
    {
        net_want(1);
        return 1;
    }
    return BBAMgr__processAutoIP(manager);
}

// Leaving LAN also waits for UPnP's HTTP server to stop, as in Deluxe, since IOS's cleanup runs on our thread after
// the game's own steps. A forced disconnect doesn't wait, also as in Deluxe.
ENTRY_HOOK(0x801DD668, 0x9421FFE0, BBAMgr__disconnecting, disconnecting_ex)  // stwu r1,-32(r1)
bool disconnecting_ex(BBAMgr* const manager, const bool force)
{
    const bool done = BBAMgr__disconnecting(manager, force);
    return s_net_ios && done && !force ? UPnPHttpd__state == UPNP_HTTP_IDLE : done;
}

ENTRY_HOOK(0x800D7AA4, 0x7C0802A6, SOStartup, so_startup_ex)  // mflr r0
int so_startup_ex(void* const config)
{
    if (!s_net_ios)
    {
        return SOStartup(config);
    }
    net_want(1);
    return s_net_on ? 0 : SO_ENETRESET;
}

ENTRY_HOOK(0x800D7FA0, 0x7C0802A6, SOCleanup, so_cleanup_ex)  // mflr r0
int so_cleanup_ex(void)
{
    if (!s_net_ios)
    {
        return SOCleanup();
    }
    net_want(0);
    return 0;
}

// An ioctl with up to four words in, nothing out
static int net_words(const unsigned int command, const int count, const int a, const int b, const int c)
{
    if (!s_net_on)
    {
        return SO_ENETRESET;
    }
    NetCall* const call = net_take();
    call->in[0] = a;
    call->in[1] = b;
    call->in[2] = c;
    const int result = net_ioctl(call, s_net_top, command, call->in, count * 4, 0, 0);
    net_give(call);
    return result;
}

ENTRY_HOOK(0x800D82E8, 0x7C0802A6, SOSocket, so_socket_ex)  // mflr r0
int so_socket_ex(const int domain, const int type, const int protocol)
{
    return s_net_ios ? net_words(NET_SOCKET, 3, domain, type, protocol) : SOSocket(domain, type, protocol);
}

ENTRY_HOOK(0x800D8E18, 0x7C0802A6, SOClose, so_close_ex)  // mflr r0
int so_close_ex(const int socket)
{
    return s_net_ios ? net_words(NET_CLOSE, 1, socket, 0, 0) : SOClose(socket);
}

ENTRY_HOOK(0x800D9230, 0x7C0802A6, SOListen, so_listen_ex)  // mflr r0
int so_listen_ex(const int socket, const int backlog)
{
    return s_net_ios ? net_words(NET_LISTEN, 2, socket, backlog, 0) : SOListen(socket, backlog);
}

ENTRY_HOOK(0x800D9740, 0x7C0802A6, SOShutdown, so_shutdown_ex)  // mflr r0
int so_shutdown_ex(const int socket, const int how)
{
    return s_net_ios ? net_words(NET_SHUTDOWN, 2, socket, how, 0) : SOShutdown(socket, how);
}

// The SDK passes its argument only to F_SETFL
ENTRY_HOOK(0x800DA438, 0x7C0802A6, SOFcntl, so_fcntl_ex)  // mflr r0
int so_fcntl_ex(const int socket, const int command, const int argument)
{
    if (!s_net_ios)
    {
        return SOFcntl(socket, command, argument);
    }
    return net_words(NET_FCNTL, 3, socket, command, command == SO_F_SETFL ? argument : 0);
}

ENTRY_HOOK(0x800D961C, 0x7C0802A6, SOBind, so_bind_ex)  // mflr r0
int so_bind_ex(const int socket, const SOSockAddr* const address)
{
    if (!s_net_ios)
    {
        return SOBind(socket, address);
    }
    if (!s_net_on)
    {
        return SO_ENETRESET;
    }
    NetCall* const call = net_take();
    __builtin_memset(call->in, 0, sizeof(call->in));
    call->in[0] = socket;
    call->in[1] = 1;
    __builtin_memcpy(&call->in[2], address, sizeof(*address));
    const int result = net_ioctl(call, s_net_top, NET_BIND, call->in, 8 + NET_ADDRESS, 0, 0);
    net_give(call);
    return result;
}

ENTRY_HOOK(0x800D935C, 0x7C0802A6, SOAccept, so_accept_ex)  // mflr r0
int so_accept_ex(const int socket, SOSockAddr* const address)
{
    if (!s_net_ios)
    {
        return SOAccept(socket, address);
    }
    if (!s_net_on)
    {
        return SO_ENETRESET;
    }
    NetCall* const call = net_take();
    call->in[0] = socket;
    __builtin_memset(call->out, 0, sizeof(SOSockAddr));
    if (address)
    {
        __builtin_memcpy(call->out, address, sizeof(*address));
    }
    const int result = net_ioctl(call, s_net_top, NET_ACCEPT, call->in, 4, call->out, sizeof(SOSockAddr));
    if (result >= 0 && address)
    {
        __builtin_memcpy(address, call->out, sizeof(*address));
    }
    net_give(call);
    return result;
}

// A datagram that doesn't fit NET_DATA is cut off; a stream gets the rest on the next call
ENTRY_HOOK(0x800D986C, 0x7C0802A6, SORecvFrom, so_recv_from_ex)  // mflr r0
int so_recv_from_ex(const int socket, void* const buffer, int length, const int flags, SOSockAddr* const address)
{
    if (!s_net_ios)
    {
        return SORecvFrom(socket, buffer, length, flags, address);
    }
    if (!s_net_on)
    {
        return SO_ENETRESET;
    }
    if (length < 0)
    {
        return SO_EINVAL;
    }
    length = length < NET_DATA ? length : NET_DATA;
    NetCall* const call = net_take();
    call->in[0] = socket;
    call->in[1] = flags;
    if (address)
    {
        __builtin_memcpy(call->out, address, sizeof(*address));
    }
    net_vector(call, 0, call->in, 8);
    net_vector(call, 1, call->data, length);
    net_vector(call, 2, call->out, address ? sizeof(*address) : 0);
    const int result = net_ioctlv(call, NET_RECV_FROM, 1, 2);
    if (result >= 0)
    {
        __builtin_memcpy(buffer, call->data, result < length ? result : length);
        if (address)
        {
            __builtin_memcpy(address, call->out, sizeof(*address));
        }
    }
    net_give(call);
    return result;
}

// More than NET_DATA is sent in pieces, which only makes sense for a stream
ENTRY_HOOK(0x800D9ACC, 0x7C0802A6, SOSendTo, so_send_to_ex)  // mflr r0
int so_send_to_ex(const int socket, const void* const buffer, const int length, const int flags,
                  const SOSockAddr* const address)
{
    if (!s_net_ios)
    {
        return SOSendTo(socket, buffer, length, flags, address);
    }
    if (!s_net_on)
    {
        return SO_ENETRESET;
    }
    NetCall* const call = net_take();
    int sent = 0;
    while (sent < length)
    {
        const int piece = length - sent < NET_DATA ? length - sent : NET_DATA;
        __builtin_memcpy(call->data, (const char*)buffer + sent, piece);
        __builtin_memset(call->in, 0, sizeof(call->in));
        call->in[0] = socket;
        call->in[1] = flags;
        call->in[2] = address != 0;
        if (address)
        {
            __builtin_memcpy(&call->in[3], address, sizeof(*address));
        }
        net_vector(call, 0, call->data, piece);
        net_vector(call, 1, call->in, 12 + NET_ADDRESS);
        const int result = net_ioctlv(call, NET_SEND_TO, 2, 0);
        if (result < 0)
        {
            sent = sent ? sent : result;
            break;
        }
        sent += result;
        if (result < piece)
        {
            break;
        }
    }
    net_give(call);
    return sent;
}

ENTRY_HOOK(0x800DA404, 0x7C0802A6, SOSetSockOpt, so_set_option_ex)  // mflr r0
int so_set_option_ex(const int socket, const int level, const int name, const void* const value, const int length)
{
    if (!s_net_ios)
    {
        return SOSetSockOpt(socket, level, name, value, length);
    }
    if (!s_net_on)
    {
        return SO_ENETRESET;
    }
    if (length < 0 || length > NET_OPTION)
    {
        return SO_EINVAL;
    }
    NetCall* const call = net_take();
    __builtin_memset(call->in, 0, sizeof(call->in));
    call->in[0] = socket;
    call->in[1] = level;
    call->in[2] = name;
    call->in[3] = length;
    __builtin_memcpy(&call->in[4], value, length);
    const int result = net_ioctl(call, s_net_top, NET_SET_OPTION, call->in, 16 + NET_OPTION, 0, 0);
    net_give(call);
    return result;
}

// IOS's poll entries are three words, the SDK's a word and two halves. IOS waits in milliseconds. Without 64-bit
// division the wait is capped at 0x7FFFFFFF ticks, about 35 seconds on a Wii.
ENTRY_HOOK(0x800DA5F0, 0x7C0802A6, SOPoll, so_poll_ex)  // mflr r0
int so_poll_ex(SOPollFD* const fds, const unsigned int count, long long timeout)
{
    if (!s_net_ios)
    {
        return SOPoll(fds, count, timeout);
    }
    if (!s_net_on)
    {
        return SO_ENETRESET;
    }
    if (count > NET_DATA / 12)
    {
        return SO_EINVAL;
    }
    if (timeout >= 0)
    {
        const unsigned int millisecond = OS_TICKS / 1000;
        const unsigned int ticks = timeout < 0x7FFFFFFF ? (unsigned int)timeout : 0x7FFFFFFF;
        timeout = (ticks + millisecond - 1) / millisecond;
    }
    NetCall* const call = net_take();
    __builtin_memcpy(call->in, &timeout, sizeof(timeout));
    int* const entries = (int*)call->data;
    for (unsigned int i = 0; i < count; ++i)
    {
        entries[i * 3] = fds[i].fd;
        entries[i * 3 + 1] = fds[i].fd < 0 ? 0 : fds[i].events;
        entries[i * 3 + 2] = fds[i].fd < 0 ? 0 : fds[i].revents;
    }
    const int result = net_ioctl(call, s_net_top, NET_POLL, call->in, sizeof(timeout), entries, count * 12);
    if (result >= 0)
    {
        for (unsigned int i = 0; i < count; ++i)
        {
            fds[i].events = entries[i * 3 + 1];
            fds[i].revents = entries[i * 3 + 2];
        }
    }
    net_give(call);
    return result;
}

// An interface option of up to *length bytes; *length becomes its size
static int net_get_interface(const int name, void* const value, int* const length)
{
    if (!s_net_on)
    {
        return SO_ENETRESET;
    }
    if (*length < 0 || *length > NET_DATA)
    {
        return SO_EINVAL;
    }
    NetCall* const call = net_take();
    call->in[0] = NET_INTERFACE;
    call->in[1] = name;
    *(int*)call->out = *length;
    net_vector(call, 0, call->in, 8);
    net_vector(call, 1, call->data, *length);
    net_vector(call, 2, call->out, 4);
    int result = net_ioctlv(call, NET_GET_INTERFACE, 1, 2);
    if (result >= 0)
    {
        const int size = *(int*)call->out;
        if (size < 0 || size > *length)
        {
            result = SO_EINVAL;
        }
        else
        {
            __builtin_memcpy(value, call->data, size);
        }
        *length = size;
    }
    net_give(call);
    return result;
}

static int net_set_interface(const int name, const void* const value, const int length)
{
    if (!s_net_on)
    {
        return SO_ENETRESET;
    }
    NetCall* const call = net_take();
    call->in[0] = NET_INTERFACE;
    call->in[1] = name;
    __builtin_memcpy(call->data, value, length);
    net_vector(call, 0, call->in, 8);
    net_vector(call, 1, call->data, length);
    const int result = net_ioctlv(call, NET_SET_INTERFACE, 2, 0);
    net_give(call);
    return result;
}

// One of the addresses in IOS's table: 0 the address, 4 the netmask, 12 the alias if there is one, else the address
static void net_address(const int at, unsigned char address[4])
{
    unsigned char table[24] = {0};
    int length = sizeof(table);
    net_get_interface(SO_CONFIG_IP_ADDR_TABLE, table, &length);
    __builtin_memcpy(address, table + (at == 12 && length != sizeof(table) ? 0 : at), 4);
}

ENTRY_HOOK(0x800C9478, 0x7C0802A6, IPGetMacAddr, ip_mac_ex)  // mflr r0
void ip_mac_ex(const void* const interface, unsigned char mac[6])
{
    if (!s_net_ios)
    {
        IPGetMacAddr(interface, mac);
        return;
    }
    int length = 6;
    __builtin_memset(mac, 0, 6);
    net_get_interface(SO_CONFIG_MAC_ADDRESS, mac, &length);
}

ENTRY_HOOK(0x800C94E8, 0x7C0802A6, IPGetNetmask, ip_netmask_ex)  // mflr r0
void ip_netmask_ex(const void* const interface, unsigned char netmask[4])
{
    if (!s_net_ios)
    {
        IPGetNetmask(interface, netmask);
        return;
    }
    net_address(4, netmask);
}

ENTRY_HOOK(0x800C9558, 0x7C0802A6, IPGetAddr, ip_address_ex)  // mflr r0
void ip_address_ex(const void* const interface, unsigned char address[4])
{
    if (!s_net_ios)
    {
        IPGetAddr(interface, address);
        return;
    }
    net_address(0, address);
}

ENTRY_HOOK(0x800C95C8, 0x7C0802A6, IPGetAlias, ip_alias_ex)  // mflr r0
void ip_alias_ex(const void* const interface, unsigned char alias[4])
{
    if (!s_net_ios)
    {
        IPGetAlias(interface, alias);
        return;
    }
    net_address(12, alias);
}

// IOS handles the Wii's link, so report it as always up
ENTRY_HOOK(0x800C9690, 0x7C0802A6, IPGetLinkState, ip_link_ex)  // mflr r0
void ip_link_ex(const void* const interface, int* const state)
{
    if (!s_net_ios)
    {
        IPGetLinkState(interface, state);
        return;
    }
    *state = 1;
}

ENTRY_HOOK(0x800CAED0, 0x28030000, IPGetConfigError, ip_error_ex)  // cmplwi r3,0
int ip_error_ex(const void* const interface)
{
    if (!s_net_ios)
    {
        return IPGetConfigError(interface);
    }
    int error = 0, length = sizeof(error);
    net_get_interface(SO_CONFIG_ERROR, &error, &length);
    return error;
}

ENTRY_HOOK(0x800CAF50, 0x7C0802A6, IPClearConfigError, ip_clear_error_ex)  // mflr r0
int ip_clear_error_ex(void* const interface)
{
    if (!s_net_ios)
    {
        return IPClearConfigError(interface);
    }
    const int error = ip_error_ex(interface), none = 0;
    net_set_interface(SO_CONFIG_ERROR, &none, sizeof(none));
    return error;
}

// The Ultra menu settings in the game's save

#include "save.h"                       // dol_patch.py: SAVE_MAKER

#define ULTRA_MARK 0x554C5452      // ULTR
#define CARD_SAVE 3                // CardAgent::Command that saves the system file

// In save order, so a new setting goes at the end wherever the menu shows it
static char* const SAVED[] = {&setting_widescreen, &setting_kart_stats, &setting_duplicate_characters,
                              &setting_slide_attack, &setting_look_back, &setting_slipstream, &setting_hop,
                              &setting_tricks, &setting_hold_items, &setting_race_results};

// Stored over the random filler at the end of each copy of the game's save data
typedef struct
{
    unsigned int mark;
    char count;
    char settings[COUNT(SAVED)];
} UltraSave;
static bool s_settings_changed STATE;      // since the Ultra menu opened

// Saves like OPTIONS does, or after the next race when the card is busy
static void save_settings()
{
    if (!s_settings_changed)
    {
        return;
    }
    s_settings_changed = 0;
    if (CardAgent__msState == 0)
    {
        CardAgent__ask(CARD_SAVE, 0);
        gSystemFile.save_later = 0;    // that saves everything, as RaceApp does
    }
    else
    {
        gSystemFile.save_later = 1;
    }
}

// Saves get our maker code, as in the disc's boot.bin (banner.py), also when boot.dol starts the retail disc, so the
// retail game's save is left alone
static unsigned char s_save_id[32] __attribute__((aligned(32))) STATE;

CALL_HOOK(0x800B46E8, __CARDSetDiskID, card_disk_id_ex)  // in CARDInit
void card_disk_id_ex(const void* const id)
{
    __builtin_memcpy(s_save_id, id, sizeof(s_save_id));
    __builtin_memcpy(s_save_id + 4, SAVE_MAKER, 2);
    __CARDSetDiskID(s_save_id);
}

// The ghost list only keeps files with this disc's game and maker code. Ours have our maker code, also from boot.dol.
CALL_HOOK(0x8016CF9C, memcmp, ghost_maker_ex)
int ghost_maker_ex(const void* const disc_maker, const void* const maker, const unsigned int size)
{
    (void)disc_maker;
    return memcmp(SAVE_MAKER, maker, size);
}

// In SystemFile::setCheckDataSub, after it fills in the random numbers, so the checksum covers our settings
CALL_HOOK(0x801D62AC, SaveFile__getCRC, save_checksum_ex)
unsigned int save_checksum_ex(void* file, unsigned char* data, unsigned char* end)
{
    UltraSave* const save = (UltraSave*)((FileData*)data)->noise;
    save->mark = ULTRA_MARK;
    save->count = COUNT(SAVED);
    for (int i = 0; i < COUNT(SAVED); ++i)
    {
        save->settings[i] = *SAVED[i];
    }
    records_to_save((FileData*)data);
    return SaveFile__getCRC(file, data, end);
}

// At the end of SystemFile::store, once the loaded copy is in gSystemRecord
CALL_HOOK(0x801D5DB8, SystemRecord__applyAudioSetting, save_read_ex)
void save_read_ex(SystemRecord* record)
{
    const UltraSave* const save = (const UltraSave*)gSystemFile.data[gSystemFile.index].noise;
    const bool ours = save->mark == ULTRA_MARK;
    for (int i = 0; ours && i < save->count && i < COUNT(SAVED); ++i)
    {
        *SAVED[i] = save->settings[i];
    }
    records_from_save(&gSystemFile.data[gSystemFile.index]);
    SystemRecord__applyAudioSetting(record);
}

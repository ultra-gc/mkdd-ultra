// The race pause menu takes buttons at once, QUIT always confirms first, and the controls page shows Ultra's controls.

// Skip the 30 frames the game ignores buttons after the menu slides in, as in Double Dash Deluxe
#define PAUSE_COOLDOWN 2
#define PAUSE_IDLE 3
ENTRY_HOOK(0x80129A28, 0x806DA2DC, Pause2D__getPauseStatus, pause_status_ex)  // lwz r3,-23844(r13)
int pause_status_ex(void)
{
    const int status = Pause2D__getPauseStatus();
    return status == PAUSE_COOLDOWN ? PAUSE_IDLE : status;
}

// QUIT confirms first in every mode, as in Double Dash Deluxe, without the bne on mRaceMode == 2 in PauseManager::exec
WORD_HOOK(0x80126F98, 0x40820028, 0x60000000)  // bne 0x80126FC0 -> nop
WORD_HOOK(0x80126C34, 0x4082002C, 0x60000000)  // bne 0x80126C60 -> nop

// menus.py adds these panes to the controls page (pause2.blo, through screens.c). Panes for anything that's off this
// race are hidden after Pause2D::setPadText, and a single D-pad line moves to the middle of its box.
#define DPAD_LINE_MIDDLE 11.5f          // from one line of the D-pad box to its middle

static const unsigned long long PAUSE_DRIFT[] = {0x544558545F303338};       // TEXT_038
static const unsigned long long PAUSE_HOP[] = {0x55484F50};                 // UHOP
static const unsigned long long PAUSE_DPAD[] = {0x55445057, 0x55445053, 0x5544504C, 0x55445049};  // UDPW UDPS UDPL UDPI
static const unsigned long long PAUSE_SIDE[] = {0x55534154, 0x5553414C, 0x55534152};    // USAT USAL USAR
static const unsigned long long PAUSE_LOOK[] = {0x554C4254, 0x554C4241};    // ULBT ULBA
static const unsigned long long PAUSE_TRICK[] = {0x55545257, 0x55545253, 0x55545249, 0x5554524C, 0x55545252,
                                                 0x5554524F, 0x55545350, 0x5554414C, 0x55544152, 0x55544155,
                                                 0x55544144};  // UTRW UTRS UTRI UTRL UTRR UTRO UTSP UTAL UTAR UTAU UTAD

struct Pause2D
{
    union
    {
        FIELD(0x08, J2DScreen*, screen);            // pause2.blo
    };
};

static void show_panes(J2DScreen* const screen, const unsigned long long* const tags, const int count, const bool shown,
                       const float down)
{
    for (int i = 0; i < count; ++i)
    {
        J2DPane* const pane = pane_search(screen, tags[i]);
        if (!pane)
        {
            continue;
        }
        pane->visible = shown;
        if (down)
        {
            pane_move(pane, 0, down);
        }
    }
}

// In Pause2D::Pause2D
CALL_HOOK(0x8012774C, Pause2D__setPadText, pad_text_ex)  // its only call
void pad_text_ex(Pause2D* const pause)
{
    J2DScreen* const screen = pause->screen;
    const bool side = race_slide_attack, look = race_look_back;

    Pause2D__setPadText(pause);
    show_panes(screen, PAUSE_DRIFT, COUNT(PAUSE_DRIFT), !race_hop, 0.0f);
    show_panes(screen, PAUSE_HOP, COUNT(PAUSE_HOP), race_hop, 0.0f);
    show_panes(screen, PAUSE_DPAD, COUNT(PAUSE_DPAD), side || look, 0.0f);
    show_panes(screen, PAUSE_SIDE, COUNT(PAUSE_SIDE), side, look ? 0.0f : DPAD_LINE_MIDDLE);
    show_panes(screen, PAUSE_LOOK, COUNT(PAUSE_LOOK), look, side ? 0.0f : -DPAD_LINE_MIDDLE);
    show_panes(screen, PAUSE_TRICK, COUNT(PAUSE_TRICK), race_tricks, 0.0f);
}

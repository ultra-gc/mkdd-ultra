# Words

Each thing has one name, the one the player sees, and the code, the tests and the docs use it too. A row of the Ultra
menu called "Slide attack" is `setting_slide_attack` in `slide_attack.c`, not a shorter or older name. Before naming
something, look for its row or label here and in `src/menus/menu.c`.

| Word | Means | In the code | Not |
|---|---|---|---|
| course | a place to race | `course`, `RACE_COURSES` | track, map |
| stage | a place to battle | `stage`, `STAGES` | course, map |
| page | the game's own courses (ORIGINAL) or a pack's or folder's courses (RETRO 1, CUSTOM 2) | `custom_page`: 0, then the CUSTOM pages; a test's slot letter A to E is RETRO 1 to 5 | |
| retro course | a course of the Retro Pack, which we ship | | custom track |
| fan stage | a stage we ship that comes from no console: the FAN tab and pill | `FAN_TAB`, `FAN_PILL`, `FAN_CONSOLE` | custom |
| custom course | a course ZIP a player adds: the CUSTOM tab | `custom_`, `src/custom/`, `ULTRA_CUSTOM_COURSES` | own, user |
| custom stage | the same for a battle: the stage list's CUSTOM tab | a `CustomCourse` with a stage's slot | |
| package | a course ZIP, or the folder it unpacks to, as the code reads it | `package.c`, `custom_package` | on screen: ZIP |
| source | where a custom course's ZIP is: SD CARD or DISC | `source` of a `CustomCourse` (0 is the card's folder, then the paks) | port names |
| rule | a row on the RACE, CPU, ITEMS, KARTS or BATTLE page | `rule_<row>` | cheat |
| setting | a row on the SETTINGS page | `setting_<row>` | option |
| game mode | the first rule: knockout, bob-omb tag and the others | `rule_game_mode`, `race_game_mode`, `MODE_` | mode alone |
| race mode | the game's own: Grand Prix, Versus, a battle | `RaceInfo::mode` | |
| CPU | a kart no player drives | `cpu` | computer, CPU kart |
| bot | our code that drives a CPU in a battle | `bots.c`, `bot_` | |
| author | who made a course | `author` | |

A `race_<row>` is a rule's or setting's value locked in for the race, and a `lan_<row>` is its copy for LAN play.

Names we keep as they are: the game's own from the decompilation (`TIME_ATTACK`, `BOMB_BATTLE`, `ItemShuffleMgr`,
`co_driver`), and those of the course packages (`trackinfo.ini`, `trackname`, `track.arc`, the folder `mods/tracks`).

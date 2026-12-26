# Contributing

Set up and build as in `README.md`. Then read the doc of the part you work on (`docs/ultra.md` lists them), and
`docs/features.md` before writing a new feature.

## Code style

Match the file you edit: its names, its comment density and its layout. `.editorconfig` has the basics.

- Lines are at most 120 columns. C and Python indent with 4 spaces, shell with 2.
- C braces go on their own line, and every `if`, `else`, `for` and `while` body gets braces, even a single line.
- Comments are short `//` lines in C and `#` lines in Python. Write one when the reason isn't obvious from the code
  (a game quirk, an ordering constraint, where a number comes from), and leave it out when the name already says it.
- Name things as the player sees them on screen (`docs/words.md`), and game classes, fields and functions by their
  decompilation names.
- A hook is a line right above the function it redirects to (`geckokit/geckokit/code/geckokit.h`). A `WORD_HOOK` keeps
  its words in hex, with a comment that disassembles the instruction before and after:

  ```c
  WORD_HOOK(0x801F1D30, 0xA8A7001E, 0xA8A7001C)  // lha r5,0x1E(r7) -> lha r5,0x1C(r7)
  ```

- Call the game's function or read its table rather than copying game data into our code.
- Someone else's Gecko or AR code goes into the C as hooks, with the author's name in a comment above them and a line
  in `ultra/CREDITS.md`, which the in-game credits and the site follow.
- Third-party files (courses, skins, fonts) go in `third-party.json` with their source and SHA-256, never in git.
- Changes to the shared tooling go in `geckokit/`; see "Working on Geckokit" in its README.

## Testing

Run what covers your change; each test command builds first.

| Change | Run |
|---|---|
| a cleanup that should change nothing | `./ultra.sh same`; it lists the functions whose code differs |
| anything in a race | `./ultra.sh test`, `mem` and `rules` |
| a new rule or setting | `./ultra.sh rules`, after adding it to `EXPECTED` in `tests/dolphin_test.py` if needed |
| logic that is easy to get wrong | a test in `ultra/unit/` and `./ultra.sh unit` |
| skins or memory | `./ultra.sh skins`, `mem4` and `cup` |
| courses, the Retro Pack, custom courses | `./ultra.sh courses` and the `dolphin_test.py` flags in `docs/custom-courses.md` |
| LAN play | the `./ultra.sh lantest` specs that touch it (`docs/build.md`) |
| boot.dol, SD cards, storage | `./ultra.sh dol` |
| a crash hunt | `./ultra.sh stress` |

Build once before running several Dolphin tests side by side. A failed run keeps its log and user folder in its run
folder under `build/ultra/`; `--record` adds screenshots of every press.

Experiments with ISOs and Dolphin runs go in `build/scratch/` and are deleted afterwards.

## Commits

Short subject lines in the imperative, without a trailing period, saying what changes for the player or developer
(`Play a custom course's only song on both laps`). Add a body only when the change needs explaining.

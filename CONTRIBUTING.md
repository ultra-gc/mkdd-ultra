# Contributing

Playing Ultra and telling us what breaks already helps a lot, and you don't need to write code for that.

## Bugs and ideas

[Open an issue](https://github.com/ultra-gc/mkdd-ultra/issues/new/choose). For a bug, tell us what you did, what
happened, which version you have and what you play on. If the game crashed, add a photo of the crash screen. It tells us
where in the code it went wrong.

## Pull requests

1. For something big, like a new game mode, open an issue first, so you don't build something that won't fit.
2. Fork the repo, clone your fork with `--recursive` and make a branch.
3. Build it as the [README](README.md) explains, make your change and play it.
4. Run the tests for what you changed (see below).
5. Open a pull request against `master`. Say what changes for the player and how you tested it. A screenshot helps for
   anything you can see.

Keep a pull request to one subject. If you can't run the tests or don't have a GameCube, say so and we'll test it.
Never put an ISO or files from the game in a commit, an issue or a pull request.

Your code comes under the same license as the rest, GPLv3.

## Work by others

- A Gecko code by someone else goes into the C as hooks, with the author's name in a comment above it.
- Courses, skins and fonts don't go in git. Add them to `third-party.json` with their download link and SHA-256.
- Credit the maker in `CREDITS.md`, and only use work they allow others to use.

## Code style

Look at the file you're in and write it the same way.

- Lines are at most 120 columns, with 4 spaces in C and Python and 2 in shell.
- In C, braces go on their own line and every `if` and loop has them.
- Write a comment when the code can't explain itself, and keep it short.
- Name things as the player sees them on screen ([docs/words.md](docs/words.md)), and use the decompilation's names for
  the game's own functions.
- Call the game's functions and read its tables. Don't copy game data into our code.
- A `WORD_HOOK` changes one instruction, so show what it was and what it becomes:

  ```c
  WORD_HOOK(0x801F1D30, 0xA8A7001E, 0xA8A7001C)  // lha r5,0x1E(r7) -> lha r5,0x1C(r7)
  ```

## Tests

The tests play the game in Dolphin and check that it doesn't crash.

| You changed | Run |
|---|---|
| a cleanup that shouldn't change the built code | `./ultra.sh same` |
| something in a race | `./ultra.sh test`, `mem` and `rules` |
| a rule or setting | `./ultra.sh rules` |
| a calculation that's easy to get wrong | `./ultra.sh unit`, with a test in `ultra/unit/` |
| skins or memory use | `./ultra.sh skins`, `mem4` and `cup` |
| courses | `./ultra.sh courses` |
| LAN play | `./ultra.sh lantest battle`, or another file from `tests/lan/` |
| the SD card version | `./ultra.sh dol` |

[docs/build.md](docs/build.md) explains every test. Changes to `geckokit/` go to
[its own repo](https://github.com/ultra-gc/geckokit).

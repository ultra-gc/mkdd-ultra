# Writing a feature

A feature is a file in the folder for its area (`ultra/src/menus/`, `race/`, `battle/`, `modes/`, or `ultra/src/` for
the whole game), included by `ultra/src/ultra.c` after the files it uses and before `race.c`. "The code" in
`docs/build.md` has the layout.

```c
// A hook is a line right above the function or asm it redirects to (geckokit.h has them all):
CALL_HOOK(0x80012340, Class__method, my_hook)     // the bl there calls my_hook instead of Class__method (game.ld)
LINK_HOOK(0x80012340, 0x48001234, my_hook)        // a bl to my_hook where the game has that instruction
BRANCH_HOOK(0x80012340, 0x80630008, my_stub)      // a b to my_stub, which does that instruction, then my_stub_return
VTABLE_HOOK(0x802A0000, Class__method, my_hook)   // the vtable slot that holds Class__method gets my_hook
ENTRY_HOOK(0x80012340, 0x9421FFE0, Class__method, my_hook)  // a b at the entry of Class__method, which my_hook may call
WORD_HOOK(0x80012340, 0x40820024, 0x60000000)     // bne 0x24 -> nop (always both disassembled)
// A word the feature writes at run time is a table entry, which holds the retail word:
static const CodeWord MY_CODE[] = {
    CODE_HOOK(0x80012340, 0x40820024),            // MY_CODE[0].word, MY_CODE[0].retail
};

// Called by reset_race in race.c at the start, a retry and the replay
static void reset_name()
{
}
```

- A moment that several parts need (the reset, every frame, the top speed, bumps, the pads, drawing) already has a
  hook in `race.c` or `menus/scenes.c`. Add a call there instead of a second hook at the same address.
- A menu choice is a `rule_<name>` or `setting_<name>`, named after its row on screen (`docs/words.md`). "Adding a rule"
  in `docs/build.md` has the steps.
- A game function or global gets its USA address in `ultra/src/game.ld` under its decompilation name. The decompilation
  (`reference/mkdd-decomp`) has PAL addresses; `research/ghidra-names.txt` maps its names to USA ones.
- Helpers are `static`, and variables that change are `STATE` (in `.data`). There is no libc.
- The game keeps paired singles in f14 to f31, and `geckokit.code` compiles with those registers fixed. A BRANCH or LINK
  hook in the middle of a function has f0 to f13 live, so use only integers there.
- Logic that is easy to get wrong gets a host test in `ultra/unit/` (`./ultra.sh unit`). Check a race in Dolphin with
  `./ultra.sh test`, `mem` and `rules`.

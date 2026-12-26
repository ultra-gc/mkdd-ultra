# Battles and bots

## Versus and Battle for one player

The game only offers Grand Prix and Time Trials to a single kart. Ultra adds VERSUS and BATTLE rows to SELECT MODE for
one kart (`src/menus/select_mode.c`), and `one_kart_race` in `src/battle/cpus.c` sets up the race. In Versus the
game's own CPUs drive. `Goal2D::sequenceVS` counts Versus places without a limit, so fifth place or lower spills into
the next kart's row; `versus_places` in `src/battle/teams.c` counts only four.

## Bots

The CPUs row in the Ultra menu adds bots to a battle, with any number of players, up to eight karts. The game's CPUs
follow a course path, but no battle stage has one and the game crashes looking it up, so a bot is a player kart
without a screen. Its pad is one of `gpaKartPad` past the console's four, which LAN play also uses. `bot_pads` in
`src/battle/bots.c` assigns them, and `pad_expand_ex` fills in each one's stick and buttons.

A kart without a player's pad has no color, and popping its balloon then reads past a table of eight
(`TBalloonString::die`), so `cpu_color` gives it one. The game also only makes a `TBalloonManager` for players' karts,
and a `WORD_HOOK` in `battle.c` makes it count all karts.

A bot heads for the nearest kart still in the battle, or for the nearest item box when it has no item, measured along
the path. In Shine Thief the two bots nearest a loose Shine go for it, and the kart with the Shine is everyone's target.

The map is in `src/battle/ways.c`, with an overview in its header and the numbers in its defines. It is built while the
karts wait at the start and has 80 cells along the longer side, each with two layers for a bridge or floor over other
ground (N64 Block Fort). A step costs more beside a wall and near a drop, so paths keep to the middle. Every frame one
kart searches the whole map (Dial's algorithm), so eight karts cost about as much as four and each route is refreshed
every eighth frame. The searches read each step's layer from a bit in the map, since calling `step_to` was too slow.
Each searching kart keeps its costs to every node (25,600 bytes) in the race heap (`costs_of`), since eight of them in
our section would leave too little room. In Dolphin a bot frame takes 0.5 ms on a flat stage and 4.5 ms on Block Fort.

The driving constants, `ITEM_USES` and `LEVELS` are at the top of `bots.c`. For a mini-turbo the stick has to shake,
since `KartGame::CheckDriftTurbo` only adds a level when the steering passes 0.5 after at least 6 frames below it. A
thrown bob-omb flies over a nearby kart, so bots only drop it (see "The bob-omb" in `docs/game.md`).

## Battle fixes

A battle puts each kart on the start point with its number. On a stage without one for every kart (DS Tart Top claims
eight starts and has four), `start_point_ex` in `battle.c` gives the missing numbers the spare starts or a copy of one
moved ahead, where the game would read address 0.

With one screen, Bob-omb Blast draws the bombs needed to win through animations that stay at 0. A `WORD_HOOK` in
`battle.c` uses the two-screen layout instead, and `bomb_marks_ex` hides the marks of its second screen. Balloon Battle
ends once only bots are left (`only_bots_left` in `cpus.c`), and the bot with the most balloons wins.

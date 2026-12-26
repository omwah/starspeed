# Recorded input, replay and the files a run may read

*Experimental.* Tools for testing a game, whether it is one of the originals, a pack or a game with mods. They change
nothing in a run that does not ask for them.

## Recorded input

A run's input can be written down and played again. The file is text, one step to a line:

```
starspeed-input 1
seed 7
intro 0
3 down key:return
4 up key:return
9 repeat key:down
12 pointer 160 100
14 stick 0 -128
20 mark first_menu
30 end
```

- The first line names the format. `seed` is where the random stream starts and `intro` (0 or 1) is whether the logos
  were shown; both are optional. A line `menus 1` plays the run with the Settings and Pause pages made of controls,
  as the game shows them to a player; without it they are pages of words. A recording made with `--record` has the line
  where it needs it.
- Every other line starts with a **tick**, counted from 0. A step at tick N is seen by the Nth tick. `down`, `up` and
  `repeat` take an input's code (`key:space`, `pad:south`, `mouse:left`: see the [controls](../../controls.md));
  `pointer` takes the pixels of the picture, `stick` how far a stick is pushed, a signed byte each way (-128 to 127).
- `mark NAME` takes a hash of the state at that point (after the ticks before it have run). A name is letters,
  digits, `_`, `.` and `-`, up to 64.
- `N end` says the run lasts N ticks. Without it, it lasts until the last step. A step below the `end` line must not
  have a tick above N (a step at N is given, but not ticked); one that does is refused.
- Blank lines and lines that start with `#` are left out. Steps are in the order of their ticks.

The reader refuses what it does not know, a number out of range, a name that is not in the form and steps out of order,
and says which line. It is bounded: a file of up to 64 MB, 1,000,000 steps and 100,000,000 ticks.

### Driving a game with a recording

The codes a recording names are the ones of [the controls](../../controls.md), listed there in the table
of actions and printed by `starspeed --controls`. Which of them a page takes depends on the page: a
page a pack gives no layout for takes the arrow keys, Return and Escape, and a page with a layout of
its own takes the keys its game gives it.

Put `# expect-screen: NAME` under the first line of a recording, naming the screen it ends on
(`--replay` prints the screen it ended on, so a test can compare the two). The recordings of
[the example pack](../../../packs/examples/small-trade/README.md), of
[the flying one](../../../packs/examples/small-flight/README.md) and of
[the one of rooms](../../../packs/examples/small-rooms/README.md) all have the line. A key is read
as pressed once when it goes down: a recording that turns or fires taps the key (a `down` and an
`up` a tick apart) for each step.

`--keys` cannot cross screens that need ticks: it taps one key a tick, draws once at the end and
waits for nothing, so a page that fills in over a few ticks (a talk, a journey) may be half drawn.
Use `--replay` and give the page the ticks it needs.

### A recording and what it proves

A recording proves an outcome only if it ends on a screen that shows it. `# expect-screen:` names the screen the run
ended on, and nothing more: a recording that ends on a menu proves nothing about the ending reached, a recording that
ends on `cockpit` does not say a fight was won, and one that ends on `ending` says nothing of which ending it was. For
an outcome, end the recording on the screen that shows it (the ending's page after the last choice, the system's page
after a trade) and look at `--shot out.png`, or have the script write the result in the log, which `--replay`
prints (as [the flying example](../../../packs/examples/small-flight/README.md) does for a won fight).

### On the command line

| Option | Meaning |
| --- | --- |
| `--record FILE` | play in the window as usual, and write the input down when the window closes. `--mark-every N` also puts a mark every N ticks (named `tickN`). Not with `--shot` or `--keys` |
| `--replay FILE` | no window: play the recording, each step at its tick, until its end, and print the screen and the state's hash. No settings are written. `--shot FILE.png` writes the last picture, `--hashes FILE` the hash of the state at every mark, one to a line (`NAME TICK HASH`), and `--picture-hashes FILE` the same lines with the hash of the picture at the mark (its size, pixels and colours; a change to how a picture is drawn that should leave it as it was shows in these and in no other hash). Not with `--keys` or `--record` |
| `--seed N` | start the random stream at N. A run without it starts it by the clock (a recording keeps the seed it was made with, and a replay uses it) |
| `--scene3d NAME` | play the [3D scene](scenes-3d.md#trying-a-scene) a script registered as NAME, alone, with no game; `--args JSON`, `--log` (a line for each call of its script), `--ticks N`, `--shot FILE.png` and `--shot-tick N` go with it. Not with `--replay`, `--keys` or `--walk` |
| `--room NAME` | enter the [room](rooms.md#trying-a-room) a script registered as NAME, alone, in a new game; `--entry NAME` (one of its set file's entries), `--args JSON`, `--clicks "x,y;..."` (clicks at places of the room, each as it next takes one), `--answers N,N,...` (no player: its choices answered at once, words skipped, pages over it closed), `--ticks N`, `--shot FILE.png` and `--shot-tick N` go with it. Not with `--replay`, `--keys`, `--record`, `--walk`, `--scene3d`, `--log`, `--ending`, `--import-sav` or `--fight`. Without `--ticks`, a run with no window stops after 360,000 ticks (a technical ceiling) |
| `--walk-ticks N` | with `--walk`: the most ticks a [3D scene](scenes-3d.md#checking-scenes) is played for, and a playing of a [room](rooms.md#checking-rooms) (1 to 2147483647; 360,000 and 36,000 by default, the walk's technical ceilings) |

`tools/picture_hashes.sh` uses `--picture-hashes` to compare how pictures are drawn between two builds: it plays five
workloads of the Long Ebb (the cockpit fight, the cinematic view, the star chart, the engine room and the title page) at a
fixed seed, a mark at every tick, and writes the hash of every picture; `tools/picture_hashes.sh compare DIR` checks the
files against an earlier run's.

A replay is made with the same options as the recording (`--data`, `--mods`, `--fight`, `--import-sav` and the like);
they are not kept in the file, nor is the settings file, which should be named the same in both. The pointer is put where
a screen asks for it before each tick, which a window does once a frame; a recording of a game that is played in the
window can therefore differ at a pointer-placing screen from its replay, if the window runs several ticks a frame.

### The hash of the state

At a mark, a hash of the state is taken: the names of the screens on display, in order, and the campaign's state as a
saved game keeps it (the world, the ship, the prices, the mods' state, and where the random stream stands), as a 64-bit
FNV-1a hash written as sixteen hex digits. What only a screen holds, such as a fight in progress, is not in it (the
screen's name is), and nor is the picture; a test can ask for a hash of the picture as well. Two runs that do the same
at the same ticks give the same hashes; a different input gives a different one wherever it changed what a saved game
keeps.

### In a test

`games::headless_run` (`games/common/replay.h`) drives a `games::session` in process with no window and no launcher: it
feeds input at the current tick, ticks, takes marks, and reads the screen's name, the state's hash and the picture's.
`record_to` writes down what is fed, and `play` plays a recording. With a campaign, give it
`[&] { return campaign.state_hash(); }`. `stop_when` ends a run the moment something goes wrong.

```cpp
games::headless_run run(session, [&] { return campaign.state_hash(); });
input::recorder recorder;
run.record_to(&recorder);
run.feed({input::input_event::kind::button, "key:return", true, 0, 0});
run.run_ticks(2);
run.mark("after_return");
const auto recording = recorder.finish(run.ticks());
// ... a second game, from the same seed:
games::headless_run again(second_session, [&] { return second.state_hash(); });
again.play(recording);
assert(again.marks() == run.marks());
```

## A picture of one page

To look at one page (a system's page, a trading page) without walking every screen or recording the way to it, a
small mod opens it as the star chart first comes up, and a short recording that starts a new game takes its
picture. The mod is kept outside the pack (in a folder given with `--mods`), so the pack itself is not changed:

```
pages/one-page/mod.toml:
    id = "one-page"
    name = "One page"
    version = "1.0.0"
    kind = "lua"
    api = 1
    experimental = true

pages/one-page/main.lua:
    local ss = starspeed
    local asked = false
    ss.on("chart_opened", function(e)
        if asked then return end
        asked = true
        ss.screen.open("system_view", {system = 2}) -- (the third system of the cluster's file)
    end)

new-game.input (Return on the title's first line, New game, then 30 ticks):
    starspeed-input 1
    seed 3
    intro 0
    10 down key:return
    11 up key:return
    40 end
```

    starspeed --data mygame --mods pages --replay new-game.input --shot system-2.png

The replay ends with `screen system_view` and the picture is the page of that system. `screen.open` takes any screen
of the catalogue with what it is opened with ([what a handler may ask
for](README.md#what-a-handler-may-ask-for)): `trade` with `{species = 3}`, `ending` with `{outcome = "<an outcome's
name>"}`, and so on; a request that cannot be made is said in the run's output (`its request for the screen ... is not
done`). Change the number and run it again to take each page in turn. A `--walk` does not follow such requests (it lists them), so this needs `--replay`. A game whose title menu has
another first line, or a game with a script that opens something over the chart first, needs the recording to
match: record it once with `--record`.

## Walking every screen

`starspeed --data <game> --walk` starts the game as a normal launch does (the same files, mods and options), with no
window, no settings written and its saved games only where `--save-dir` says. It then starts a new game in cluster 1 (or
the cluster the first line that starts a game, on the first page of the game's `menus.json`, names) and asks the game
for each screen it can be asked for without a player:

- `chart`;
- `system_view`, for each system of the cluster;
- `trade`, for each species that has a row of prices;
- `talk`, for each species that has a conversation in the cluster;
- `cockpit` (the empty cockpit, in the cluster's first system's open space), `flat_flight` (what the system page's `Fly`
  line opens: the cockpit at the first system in a pack's game, the stand-in flight page in the original games) and
  `engine_room`, each if the game has its subsystem (`fights` for the first two, `ship` for the third);
- `ending`, if the game has the `ending` subsystem;
- each [3D scene](scenes-3d.md#checking-scenes) a script registers, played to its end with no player, every branch
  of its choices;
- each [room](rooms.md#checking-rooms) a script registers, entered as its set file has it and by each of its entries,
  each object in it acted on once from each, every branch of the choices met (`walk: room (NAME): made (N clicks)`).

It prints a line for each, then a count:

    walk: chart: made
    walk: system_view (Alpha): made
    walk: trade (species 2, sedge): made
    walk: ending: not made: the outcome 'foothold' of layouts/ending.json has no 'paragraphs' and no picture, and the game has no other words for its ending: give it 'paragraphs', or its picture ('scene' or 'cut')
    walk: scene3d (drive_out): made (7 playings)
    walk: 8 made, 1 not made

Each screen the walk makes is also drawn, alone, a few ticks in, and **a picture that is all one colour is `not made`**
(`walk: system_view (Lantern): not made: the picture is a single colour over its whole 960 by 540 (palette entry 5):
the screen draws nothing`): a screen that draws nothing a player can read is not a screen that works. `flat_flight` is `left out` when the game's system page has no `Fly` line
(the game has no `fights`, no ship's models, or its layout leaves `fly` out of `menu_without`).

A screen can be `made`; `not made` with the reason, where the game can name one (the ending always can); `withheld
(starspeed-pack check names what it lacks)` when the game's content lacks what the screen is drawn from; or `left out`
when `game.toml` does not list the screen's subsystem, which is not a failure; a species whose row of prices holds none has `no page`, which is not a failure either (it trades nothing). The exit status is 0 if every screen
asked for was made and 1 if any was not; the walk does not mix with `--keys`, `--replay`, `--record`, `--shot`,
`--ending`, `--fight` or `--import-sav` (status 2).

The walk runs on a game it throws away, so a conversation it opens or a page that tells the ship a species' prices
changes nothing that is kept. What it cannot reach: fights (a fleet to meet), the pages of menus and
sequences, and a conversation in the state a game's play brings it to (the walk opens each as a new game does). `--ending` says why too: when the ending cannot be made it prints `this copy of the game
lacks what the ending needs: ` and the reason.

## The files a run may read

The file system can write down every file a run asks for, found or not, and can limit a run to a list of them.

| Option | Meaning |
| --- | --- |
| `--trace-files FILE` | when the run ends, write every request to `FILE`, one to a line: where the file came from (`game`, a mod's name, or `-` if nothing has it, or `refused`), a tab, and the file's path in lower case |
| `--allow-files FILE` | the files the run may read: `FILE` has one entry to a line, a file's path or a folder's with a slash at its end (everything below it); blank lines and lines that start with `#` are left out; paths are not case-sensitive |

A request for a file that is not on the list is refused with an error, written down, and fails the run: the launcher
ends with status 3 as soon as the tick that made the request is done. A request counts whether or not the file exists, so
a file a game tries and does without (an optional picture, say) has to be on the list too; a file that is on the list
and absent is an ordinary absence. Asking whether a file exists does not count: only reading it.

Used together, a run is first traced, then the traced files become its list: from then on a file nobody declared fails
the run at its first request. In code, `vfs::allow_only(entries)` does the same, `vfs::refused()` lists what was
refused and `vfs::allow_all()` removes the limit.

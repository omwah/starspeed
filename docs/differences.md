# Differences from the original games

The rules, pictures and sounds are the original's: what the species do in a fight, what a conversation leads to, what
a trade costs, what the cockpit shows. Nothing in this list changes them. What is added is there to make the games
easier to live with on a modern machine, and each entry says whether it is always on or a choice, and what it is set
to in a new installation.

With the settings left alone the controls behave as the original's do.

## Choices (off unless chosen)

| What | Default | How to choose |
|---|---|---|
| **Quick flight controls.** The same keys and orders as the original's, but what is flown turns up to 3.75 times as fast (the ship about 42 degrees a second instead of 11, the blaster turret 337 instead of 90, a kamikaze or fighter 253 instead of 67). The mouse is as much more sensitive, with its own speed setting (0.25 to 4), and the turning stops when the mouse does. A held key and a stick pushed all the way turn at the most. The blaster turret keeps its aim while the ship is flown: it is found pointing where it was left, in the same direction in space, where the original's starts straight ahead each time. | `original` | Settings, Controls; `[controls] flight = "quick"`; `--flight-controls quick` |
| **Other keys and buttons.** Every action can be bound to other keys, mouse buttons or gamepad buttons. | the original's keys, and gamepad buttons beside them | Settings, Keys; `[bindings]` in the settings file |
| **Window size and full screen.** | three times 320x200, in a window | Settings, Display; `[video]` |
| **Scaling and aspect**: the picture scaled to the window at the nearest pixel, sharp-bilinear or with a linear filter; and the 320x200 picture shown 4:3, its pixels taller than wide as on the displays it was made for (the window then a multiple of 320x240). See [controls](controls.md#scaling-and-aspect). | the nearest pixel; square pixels (16:10) | Settings, Display (Scaling, Aspect); `[video] scaling`, `correct_aspect` |
| **Volume**, and music and effects turned off separately (beside Alt-V, which turns all sound off and on). | all on, volume 0.8 | Settings, Sound; `[audio]` |
| **Playing in silence**: no sound device is opened. A device that cannot be opened is also done without. | off | `--no-sound` |
| **Graphics path**: new models are drawn on the GPU (Vulkan) where there is one, else in software. The start-up log says which (`graphics: vulkan, <device>, <driver>` or `graphics: software (<reason>)`), Settings, Display shows it (and, in a game that draws on the GPU, offers the choice of it from the next start: Renderer Auto, GPU or Software), and **F3** shows the frame times (average and worst over a second, with the frames per second, and the split between simulation, drawing and present) over the window; the key is the program's own and the game never sees it. | GPU where there is one (`auto`); readout off | `[video] renderer = "auto"`, `"gpu"` or `"software"`; `--renderer=auto\|gpu\|software` or `STARSPEED_RENDERER` over it (the command line's first); `--software` or `STARSPEED_SOFTWARE=1` forces software (empty, `0`, `false`, `no`, `off`: not forced); in a pack game on a GPU the GPU makes the whole picture too, and its colours can differ very slightly from software's (partly clear colours by a shade, lamps' glows and stars a little softer); a pack game's pictures are made either wholly by the GPU or wholly by the processor; an original game's pictures are the GPU's only with `--gpu-executor` or `STARSPEED_GPU_EXECUTOR=1` |
| **The original games' models drawn by the GPU**: sharper, as fine as the window shows them, in the original's shape, colours and drawing order, with the beams, the glare and the bay's doors over them as in the original. Not for pack games. See [controls](controls.md#the-original-games-models-drawn-by-the-gpu) and [architecture](architecture.md). | off | Settings, Display, GPU-drawn models (in a window, where there is a GPU); `[video] gpu_models = true`; `STARSPEED_GPU_MODELS=1` (or the pixels a unit, 2 to 16; not with `--record`) |
| **Sound card**: AdLib or Roland MT-32 (below). | AdLib | Settings, Sound; `[audio] device`, `mt32_roms` |
| **Mods**: files layered over the game's, and scripts that change its rules (see [modding](modding/README.md)). | those found in a `mods` directory where the program is started, if there is one | `--mods DIR`; `[mods] enabled` |
| **A saved game in the program's own format** beside the original's (see below). | its own format, unless the name is typed with `.SAV` | the name typed in the save dialog |

## Always on

**Settings.** The first menu of both games has a "Settings" line, and so has the Pause menu. Its pages (Controls,
Keys, Sound, Display, and restoring the defaults) take the place of the original's set-up program and command-line
switches. What is changed there holds at once (the graphics path at the next start) and is kept in a settings file (`settings.toml`), of which only the
changed lines are rewritten.

**The Pause menu.** Escape without Shift in a cockpit that is taking orders (or a gamepad's Start button) stops the
game and offers Resume, Save game, Load game, Settings, Main menu and Quit game; in a practice fight Resume, Leave
practice, Settings and Quit game. Saving and loading are refused in a battle, as the original's own keys refuse
them. In the original, Escape alone does nothing on a journey and leaves a practice fight at once, and there is no
way back to the first menu during a game. Shift with Escape is still the escape pod.

**Leaving the program.** Every way of ending the program from within the game asks first, and only Y (or a gamepad's
south button) ends it: Alt-Q on any screen, backing out of the first menu, and the "Quit game" line that the first
menu and the Pause menu have. The window's close button ends it at once.

**A free pointer in the menus.** The menus and the save and load dialog do not hold the mouse: the system's pointer
chooses the line it is over, and a click takes it. (The original moves its choice by the mouse's movement.) The
cockpit, the star chart and the status page hold the mouse, as steering needs; where Escape has no other use there, it
lets the mouse go, and a click in the window takes it back.

**Toggles are remembered.** Airplane control (Alt-A), the graphics detail (Alt-D) and sound on or off (Alt-V) are
kept from one run to the next. The original forgets them when it ends.

**Named detail levels.** The three levels of graphics detail are called Full, Still Target and Simple Ships, in the
cockpit's message and in Settings, instead of 3, 2 and 1. What each level draws is unchanged.

**Practice combat and the ship viewer for every cluster.** The first menu's "Practice Combat" and "View Ships" ask
for a cluster first (two in Lightspeed, four in Hyperspeed), then offer the species living there, or show their ships
after the player's own. The original's offer the first cluster's species only. A practice fight that is left comes
back to the list of species, not to the first menu. Hyperspeed's own species have no ships in the original's viewer;
here each is shown with its models from the fights, in the fight's colours.

**A held key does not carry over.** A key or button that is held while the screen changes does nothing on the new
screen until it is let go and pressed again. (So the Return that ends a saved game's name does not also fire the
main gun.)

**After the ending.** When the ending has played, the game goes back to its first menu. The original leaves the
program.

**Saved games.** Games are saved with the original's dialog, into a directory of their own instead of the game's.
A name is saved in the program's own format unless it is typed with `.SAV`, which writes the original's format,
and that file the original can load. A `.SAV` file put in the save directory is listed and loads like any other.

**Gamepads.** A gamepad's left stick is the original's joystick; its buttons are bound to actions beside the keys.

**Sound card.** AdLib or Roland MT-32 is chosen in the settings, and can be changed during play, where the original
takes the choice as it starts. When the MT-32 cannot be had (no ROMs, no `RSOUND.LT`, or a build without the
synthesiser), AdLib plays instead; the original plays nothing without its card. The MT-32 itself is emulated, and
the pauses the original makes while sending its sounds to the card are left out.

**The speed slider** reaches its top at a speed of 64, the most that any fitting of the engines gives, so only
the best engines take it all the way up; it stays there for anything faster. The original's column tops out at 54,
and a faster ship's slider drops out of sight.

**One speed.** The game runs at the pace of the original on a machine fast enough for it (70 ticks a second, 15
frames a second in a fight). The original slows down on a slow machine; this does not.

## Left out

- Only the VGA (256-colour) graphics are reproduced, not the CGA, EGA and Tandy modes.
- The AdLib and Roland MT-32 music and effects are played, not the PC speaker or Tandy ones.
- The set-up program and the command-line switches of the original (the settings replace them).

## Faults of the original that are not reproduced

A few things the original does are mistakes with no use in the game, and are left out:

- In Hyperspeed's fourth cluster, one conversation can ask for a choice when there is nothing left to choose, and
  the original then goes round for ever. Here the conversation ends.
- After a visit to the engine room from the trade page, the original can leave items on the table that the ship no
  longer has. Here those offers are taken off.
- Single points in a 3D model are drawn where the model puts them; the original draws them at unrelated places.

## Launcher options

The launcher has options the original has no counterpart for: a practice fight against any species at any level
(`--fight`), the ending by itself (`--ending`), starting from a saved game of the original (`--import-sav`), and
drawing one screen to a picture file without a window (`--keys`, `--shot`). They are listed in the
[launch options](playing.md#launch-options).

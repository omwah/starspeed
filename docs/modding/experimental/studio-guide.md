# starspeed-studio: a first scene and a first encounter

This guide is for somebody who makes packs and has not used the studio. In it you copy an example pack, make a short
scene and a fight that waits at a system, and see both in the game. It takes about a quarter of an hour. The whole
reference is [studio.md](studio.md).

Words used here:

- A **pack** is a folder of files that makes a game. It has a `game.toml`.
- A **scene** is a short film the game draws with its 3D models.
- A **timeline** is the list of what a scene does, and when. Time is counted in **beats**, 120 to the minute unless you
  say otherwise, so 8 beats are 4 seconds. One piece on the timeline is a **clip**.
- An **encounter** is a meeting with enemy ships that waits at a system you name.

## 1. What you need

The folder of programs holds `starspeed` (the game), `starspeed-studio` (the editor) and `starspeed-pack` (the pack
checker), with `lang/`, `studio-data/`, `packs/examples/` and `docs/` beside them. Keep them together: the studio runs the game
beside it to draw its pictures. If you built from the source instead, the programs are in `build/<your build>/app/`
and `build/<your build>/tools/`, and the packs are in the source tree.

The window needs a system on which SDL3 can open a window. Everything the window does can also be done by commands.

The commands below are written for a Linux shell, run in the folder of programs. On Windows, write `starspeed-studio`
for `./starspeed-studio` and use the window, or give the commands in a file as
[the example](studio-example/README.md) does.

## 2. Copy an example and open it

Work on a copy, so that you can always begin again:

```
cp -r packs/examples/small-flight my-pack
./starspeed-studio my-pack
```

A window opens with four places to work, chosen at the top: **Scene**, **Talk**, **Room** and **Encounter**. The bar at
the bottom says what you can do, and shows the last command the window ran.

Nothing the window changes is written until you press **Save** (or Ctrl+S), except that a new scene is saved as it is
made. **Undo** (Ctrl+Z) takes back a change, also after saving.

## 3. A small scene

The courier, the pack's own ship, flies past the camera. Then the camera cuts to a view with the second ship in it.

1. Choose **Scene** at the top. In the Browser, on the left, double-click `ashgate_hail`: the new scene will start with
   its ships and cameras. (A single click only shows a thing in the Inspector.)
2. Under **In this scene**, below the Browser, click **New timeline scene**. Type `fly_by` as the name, leave **Start with
   the bodies and cameras of ashgate_hail** ticked, and click **Make it**. The Playlist at the bottom now has one clip in
   the row **Camera**, named `behind`: the scene begins on that camera.
3. Under **Bodies of this scene** click `courier`. In the Inspector, on the right, set **at** to `-900`, `-5000`, `0`.
   (Drag a number, or double-click it to type.) The three numbers are across, ahead and up.
4. In the Playlist, right-click the row **courier** at its very start, and choose **Add a movement**, then
   **Fly past**. A clip 4 beats long appears.
5. With the clip chosen, set in the Inspector: **Lasts (beats)** `8`, **past** `300`, `-2800`, `100`, and **to**
   `900`, `-900`, `200`. The ship flies from where it starts, past the first place, to the second.
6. Right-click the row **Camera** under the number **3** of the ruler (each number is 4 beats further on), and choose
   **Cut to a camera**, then `both`.
7. Press Space to play it. Drag along the ruler to look at any moment.
8. Press Ctrl+S, then click **Play in the game** at the top right. The game opens and plays the scene.

### The same by commands

Each command writes what it changes at once; there is no Save to give. (Only `session`, which reads many commands,
holds them until `save`.)

```
./starspeed-studio my-pack timeline.new scene=fly_by beats=16 from=ashgate_hail
./starspeed-studio my-pack scene.set_body scene=fly_by id=courier values='{"at": [-900, -5000, 0]}'
./starspeed-studio my-pack clip.add scene=fly_by clip='{"at": 0, "beats": 8, "kind": "move", "body": "courier", "movement": "starspeed.fly_past", "params": {"past": [300, -2800, 100], "to": [900, -900, 200]}}'
./starspeed-studio my-pack clip.add scene=fly_by clip='{"at": 8, "kind": "camera", "camera": "both"}'
./starspeed-studio my-pack render scene=fly_by args='{"system": 0}' tick='[35, 280, 500]' out=fly.png
```

The last command draws three moments to `fly_35.png`, `fly_280.png` and `fly_500.png`. The game counts 70 ticks to
the second. `args` says which system the scene is in: this set of ships and cameras asks for one. Systems are
counted from 0 in the order the chart's file has them, which `encounter.options` shows: here Haven is 0 and Gaunt 1. To see what else you can use, ask `movement.list`, `scene.show scene=fly_by` and `timeline.show scene=fly_by`.

## 4. Make the game play it

A scene plays when the pack's script asks for it. The studio does not write that part. Open `my-pack/scripts/raiders.lua`
(the script this pack's `game.toml` names) in a text editor and add at the end:

```lua
-- Play the studio's scene as a new game begins.
starspeed.on("game_started", function()
  starspeed.play_scene3d("fly_by", { system = 0 }, { place = "after" })
end)
```

Start the game with `./starspeed --data my-pack` and choose New game: the scene plays first. It plays once in each
game. Other moments, such as arriving at a system, are listed in [3D scenes](scenes-3d.md#at-the-games-moments).

To see it with no window, write these lines to a file `new-game.input`, which press Return (New game) and look a few
seconds later:

```
starspeed-input 1
seed 3
intro 0
10 down key:return
11 up key:return
300 down key:f12
301 up key:f12
```

`./starspeed --data my-pack --replay new-game.input --shot game.png` ends with `screen scene3d.fly_by` when the scene
is playing.

## 5. A small encounter

Two raiders will wait at Gaunt and attack as you arrive.

1. Choose **Encounter** at the top. Under **Encounters**, at the right, type `ambush` and click **Make an encounter**. It is
   made at the pack's first system.
2. In the Inspector, set **Where** to `Gaunt`.
3. Click **Place a ship** twice. Each click puts one more raider ahead of your ship. (You can also double-click
   empty space in one of the two boxes.)
4. Drag each ship where you want it, over the 3D grid or in the box below, which shows the same from above; the double
   arrow above the chosen ship raises it. A new ship points back at yours; drag the knob on the ring about it to turn it.
   At the left, **Composed view** shows what the player will see as you drag.
5. In the Inspector, set **They** to **attack at once**.
6. Read **Will it happen?**: it should end "So it could happen on the next arrival, if the chance passes." **As the
   game draws it**, over the composed view, plays the first two seconds and shows that picture.
7. Press Ctrl+S, then click **Try it now**. The game starts in the fight, in a new game that is thrown away.

In the pack's own game you meet it when you set out from Haven for Gaunt: first the raiders that run alongside on the
way, then, at Gaunt, your two. An encounter happens once unless you set **How often**.

### The same by commands

```
./starspeed-studio my-pack encounter.options
./starspeed-studio my-pack encounter.new name=ambush at=Gaunt
./starspeed-studio my-pack encounter.add_ship name=ambush species=raiders kind=raider place='[-600, 4000, 0]' heading=32768
./starspeed-studio my-pack encounter.add_ship name=ambush species=raiders kind=raider place='[700, 4600, 100]' heading=32768
./starspeed-studio my-pack encounter.set name=ambush values='{"begins": "fight"}'
./starspeed-studio my-pack encounter.why name=ambush
./starspeed-studio my-pack render encounter=ambush out=ambush.png
./starspeed --data my-pack --encounter ambush
```

The last command opens the game in the fight. With `--shot try.png --shot-tick 140` added it opens no window and draws
the cockpit into a picture instead.

`encounter.options` lists the systems, species and kinds of ship you can name. A `heading` of `32768` points a ship
back at where you arrive; `0` points it ahead.

### In a pack of your own

Only a species whose script can place its ships can be in an encounter. Its `species_maker` call names each kind of
ship in `kinds` and places them in `placed`; see `my-pack/scripts/raiders.lua` and
[encounters](encounters.md#a-species-that-can-be-placed).

## 6. Check your work

```
./starspeed-pack check my-pack
./starspeed --data my-pack --walk
```

The first reads every file and says what is wrong and where; when nothing is wrong it prints nothing. The second makes
every screen and plays every scene, and prints `walk: 12 made, 0 not made` (your count may differ): the second number
should be 0. Lines after it such as `walk: request: scene3d fly_by (mod small-flight): reported, not followed` are not
errors: they list what the pack's script asked to open, which the walk notes and leaves. The studio also shows the checker's word at the top of the window.

The studio changes only what it can change safely. A script or an encounter written by hand is shown but not changed,
and the studio says so. A scene or an encounter it wrote becomes read-only to it once you change the file by hand.

## 7. With an AI agent

There are two ways.

**The command line.** Any agent that can run programs can use the commands above. `./starspeed-studio my-pack describe`
lists every command with its arguments, and each answer is one line of JSON.

**As a tool (Model Context Protocol).** `starspeed-studio <pack> agent` serves the same commands as tools on its input
and output, for programs that speak that protocol. Give your program the full paths. Most take a setting like this:

```json
{
  "mcpServers": {
    "studio": {
      "command": "/full/path/to/starspeed-studio",
      "args": ["/full/path/to/my-pack", "agent"]
    }
  }
}
```

In Claude Code: `claude mcp add studio -- /full/path/to/starspeed-studio /full/path/to/my-pack agent`.

The tools are the commands with `_` for the dot, so `clip.add` is `clip_add`. Each change is saved at once and is kept
in the history as the agent's, so you can look with `history` and take it back with `undo`. Have the agent give full
paths for the pictures it draws. One server works on one pack. If the window is open on the same pack, press F5 there to
read what the agent changed.

## 8. Making videos

Both kinds of video need the FFmpeg program; [how to get it](scenes-3d.md#making-a-video-of-a-scene).

**A 3D scene**, the `fly_by` of section 3 for one. Choose **Scene**, open it and click **Make a video**, or give the
command:

```
./starspeed-studio my-pack scene.video scene=fly_by out=fly_by.mp4
```

The video is as long as the scene, with its sound.

**2D play** (rooms, talk and menus). The studio cannot make these videos: the game does, from a recording of you
playing. Play the part you want, then close the window:

```
./starspeed --data my-pack --record run.txt
```

Then make the video of what you played. It has no window, and may take longer than the play did on a slow machine:

```
./starspeed --data my-pack --replay run.txt --video run.mp4
```

If the pack or your saved games change in between, the video is refused and you record again. See
[a video of a recording](testing.md#a-video-of-a-recording).

## 9. When something goes wrong

- **A command is refused.** The answer says what was wrong and what is accepted. `describe` lists the arguments.
- **"At beat 0 two cameras would be cut to at once".** A new timeline scene already has a camera at beat 0. Change that
  clip, or cut at a later beat.
- **The scene does not play in the game.** It plays once a game. Start a new game, and see that the lines of section 4
  are in the script `game.toml` names. Errors are printed where you started the game.
- **The encounter does not happen.** Run `encounter.why name=ambush`, or read **Will it happen?**. One that has happened
  `once` does not happen again in that game.
- **No sound in a scene.** small-flight has no sounds or music of its own. A pack's sounds and tunes are listed by
  `sound.list`; they are made outside the studio.

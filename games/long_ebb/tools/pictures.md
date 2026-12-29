# Pictures, scenes and fonts: how they are made

Everything here is made by the scripts beside this file, from nothing but their own code, the stroke lists in
`strokes/` and the palette. It is all dedicated to the public domain (CC0 1.0). Paths below are from the game's
directory. Renders go to `tools/build/`, which is not kept (and which the ledgers do not look at: the provenance
ledger lists only the art and audio files, which `tools/art_and_audio.toml` names by directory and extension).

## Rebuilding

    python3 tools/palette.py                                   # tools/palette.json
    python3 tools/font.py fonts                                # fonts/*.png, fonts/body.json, fonts/talk.json
    blender --background --factory-startup --python "$PWD/tools/rooms.py" -- all "$PWD/tools/build"
    blender --background --factory-startup --python "$PWD/tools/icons.py" -- "$PWD/tools/build"
    python3 tools/pictures.py tools/build .                    # pictures/*.png (the eight), pictures/systems/*, scenes/2d/*
    python3 tools/pictures.py tools/build .                    # pictures/*.png (the nine), scenes/2d/*
    python3 tools/sheets.py tools/build .                      # the seven sheets, pictures/sheets.cuts.json
    blender --background --factory-startup --python "$PWD/tools/rooms.py" -- room_fans "$PWD/tools/build" && python3 tools/pictures.py tools/build . room_fans   # pictures/room_fans.png: the engine room's fans turning
    blender --background --factory-startup --python "$PWD/tools/rooms.py" -- room_fans "$PWD/tools/build" && python3 tools/pictures.py tools/build . room_fans   # pictures/room_fans.png: the engine room's fans turning
    python3 tools/compass.py .                                 # pictures/compass_sheet.png, compass.cuts.json, gauge_sheet.png, gauge.cuts.json
    python3 tools/craft_art.py .                               # pictures/craft_{hornet,maul}{,_frame}.png (no Blender; --check)
    python3 tools/damage_art.py .                              # pictures/hit_effects.png, hit_effects.cuts.json (no Blender; --check)
    python3 tools/keepsake_art.py .                            # the three loans' pictures, laid into pictures/room_parts.png and sheets.cuts.json (no Blender; --check)
    python3 tools/broken_art.py .                              # each part wrecked, for a socket whose part was knocked out, laid into pictures/room_parts.png and sheets.cuts.json (no Blender; --check; --preview out.png)
    blender --background --factory-startup --python "$PWD/tools/icons.py" -- "$PWD/tools/build" --only gun_mind,wing_mind && python3 tools/mind_art.py . tools/build   # the gunner's and the wingman's pictures, laid into pictures/room_parts.png, room_marks.png, trade_sheet.png and sheets.cuts.json (--check); then broken_art.py for their wrecks
    python3 tools/outline_art.py .                             # the coloured outlines of the engine room's sockets, laid into pictures/room_marks.png and sheets.cuts.json (no Blender; --check; --preview out.png; --colours)
    python3 tools/held_art.py .                                # the engine room rack's pictures, from the trade sheet and the loans' drawings (--check)
    python3 tools/tide_art.py .                                # pictures/chart_tide.png (no Blender; --check)
    python3 tools/chart_dial.py .                              # pictures/chart_dial.png, and the dial's face in chart_table.png (no Blender; --check)
    python3 tools/pictures_ledger.py                           # ledger/pictures.toml
    python3 tools/check_ledger_pictures.py pictures            # the hashes; and the system page's seven by size and palette
    python3 tools/check_fit.py fonts                           # the long labels against their places
    python3 tools/preview_pictures.py . <some directory>                # contact sheets and mock-ups, to look at
    blender --background --factory-startup --python "$PWD/tools/rooms.py" -- cockpit "$PWD/tools/build" --flat
    python3 tools/silhouette.py tools/build/cockpit.flat.png <a png>    # the cockpit's shapes held against its places

Blender wants absolute paths for its script and its output. `rooms.py` (with `machines.py`, which builds the engine room, `views.py`
and `systems.py`) takes one name, several with commas, or `all`, and `--quick 2` for a fast look at half size; `icons.py`
takes `--only name,name` (`stars`, `planets`). `pictures.py` takes the same names after its two directories, so one place
of the system page is remade with `system_bodies.py . tools/build slag` (its world and its sun, worked out large; every
place but Harbour needs it first), `rooms.py -- system_slag tools/build` and `pictures.py tools/build . system_slag`.
Blender wants absolute paths for its script and its output. `rooms.py` (with `machines.py`, which builds the engine room, and `chart_table.py`, the star chart's table) takes one name, several with commas, or
Blender wants absolute paths for its script and its output. `rooms.py` (with `machines.py`, which builds the engine
room, and `cockpit_art.py`, which builds the cockpit, the hornet's panel and the frame) takes one name, several with commas, or
Blender wants absolute paths for its script and its output. `rooms.py` (with `machines.py`, which builds the engine room, and `orrow.py`, which builds the Orrow's hall and its
smith) takes one name, several with commas, or
`all`, and `--quick 2` for a fast look at half size; `icons.py` takes `--only name,name` (`stars`, `planets`).
With `--flat`, `rooms.py` renders a room in one grey with its wells' floors black (`<name>.flat.png`): the shapes
alone, with no paint to flatter them. `silhouette.py` reads the cockpit's flat render: it asks that the view is clear
and the room solid round it, that the places lie in the space, outside the view and apart, and that each place the
game draws in is dark right across (a well, with no lip or fastener standing in it), and writes the render at twice
the size with the view and every place outlined and named. The cockpit's room passes it: twenty-one places (the wells,
the dials' three round seats and the seven bars) are dark right across.
The fonts, the palette and the drawn pieces of the sheets come out the same on every run. The rendered pictures
are the same on one machine and one Blender (5.3, Cycles on the processor, fixed seeds, six threads); another
processor or version may differ in a few pixels, so the ledger's hashes of the rendered pictures are of this
build's renders. (One icon rendered twice here differed by one step in two colour values of the render, and its
packed sheet came out byte for byte the same; the cockpit rendered twice differed by one step in 510 of its eight
million colour values, and in four pixels of the indexed picture; the tools after Blender repeat exactly from the same
renders.)

## The palette (`tools/palette.json`)

One palette for every indexed picture: entry 0 is clear, 1 to 224 are the game's colours, 225 to 239 are left
black and unused, 240 to 255 are the toolkit's and never written. Every PNG carries the same 240 entries, 8 bits
to a pixel, so pictures laid over each other agree. The ramps run dark to light:

| Entries | Ramp | Used for |
|---|---|---|
| 1-16 | `grey` | neutral; 1 is the opaque black of every well |
| 17-32 | `steel` | hulls, panels, buttons |
| 33-48 | `paint` | the tug's worn paint |
| 49-63 | `dust` | the Shoal's dust and night |
| 64-95 | `glow` | 32 shades from black through ember to pale gold: the ending's `glow` range, the sails, lamps |
| 96-111 | `vellid` | 112-127 `orrow`, 128-143 `sesh`, 144-159 `warden`: a ramp for each speaker |
| 160-175 | `signal` | the interface's cyan: lit buttons, gauges |
| 176-183 | `shimmer_warm` | a loop of 8, cycled on the terrains (turn it with `way` 1) |
| 184-191 | `shimmer_cool` | a loop of 8, cycled on the terrains (`way` -1) |
| 192-207 | `ice` | ice, glass, cold light |
| 208-215 | `go` | 216-223 `stop`: lamps and warnings; 224 `mark`: the yellow of the chosen thing |

Only the four terrains use 176 to 191, and only where their light should move; no other picture names them, so
they may be turned freely while a terrain is shown. `quantise.py` maps a colour picture onto the palette (nearest
in Oklab with an ordered dither of the lightness) and holds the PNG writer every tool uses. `pngquant` and
`optipng` are not run: they would drop or reorder palette entries.

## Sizes and which screen each is for

| File | Pixels | Screen and space |
|---|---|---|
| `pictures/cockpit.png` | 960 x 540 | cockpit and chart, 960 x 540 units: the tug's cockpit from the seat |
| `pictures/hornet_panel.png` | 960 x 540 | the launched craft's panel |
| `pictures/craft_hornet.png`, `craft_maul.png` | 960 x 540 | the panels the fighter and the kamikaze craft are flown from (below the view; see "The craft's views") |
| `pictures/craft_hornet_frame.png`, `craft_maul_frame.png` | 960 x 540 | what is laid over the craft's view: the fighter's canopy, the kamikaze craft's armoured shell (colour 0 shows the view) |
| `pictures/title.png`, `frame.png` | 960 x 540 | title and menus; the window pages' backdrop (a screen deep in a bulkhead) |
| `pictures/trade_back.png`, `room_back.png` | 1920 x 1080 | trade page, engine room (1920 x 1080 units) |
| `pictures/room_fans.png` | 1024 x 546 | the engine room's three fans turning: 12, 14 and 9 pictures of each one's disc (124, 116 and 66 pixels across), colour 0 clear round it (see "Engine room" under the panels) |
| `pictures/room_fans.png` | 1024 x 546 | the engine room's three fans turning: 12, 14 and 9 pictures of each one's disc (124, 116 and 66 pixels across), colour 0 clear round it (see "Engine room" under the panels) |
| `pictures/chart_table.png` | 1920 x 1080 | the star chart: a navigator's table with dust under its glass, over which the game draws the map, and a legend of the suns (1920 x 1080 units) |
| `pictures/hit_effects.png` | 1024 x 672 | the sprites of a blow: strips of eight frames (64, 96 and 128 pixels square), and under them the pieces of a destroyed ship: strips of sixteen frames of 32 x 32; colour 0 clear (see "The sprites of a blow") |
| `pictures/chart_dial.png` | 1280 x 960 | the star chart's dial: 41 needle frames of 160 x 160, one for each day of the run, eight to a row, colour 0 clear (see "The chart's dial") |
| `pictures/chart_tide.png` | 1432 x 836 | the star chart's view: the Ebb risen over the map; the game shows its lower part, as high as the day's percent (see "The tide over the chart") |
| `scenes/2d/ending_winter.png`, `ending_cast.png`, `ending_fair.png` | 1920 x 1080 | the ending's scene for each outcome, clear where the stars show |
| `pictures/ending.png` | 2220 x 860 | what rises at the end (the layout's "planet"): the ark alone, three times, a cut of 740 x 860 for each outcome |
| `pictures/systems/<place>.png` | 864 x 552 | the system page: the place, beside its name and deposits (seven) |
| `pictures/systems/harbour_<loans>.png` | 864 x 552 | Harbour's, with the ark as each set of loans brought home leaves her (seven; `content/stand_ins.json` says when) |
| `pictures/bridge_room_planet.png` | 1920 x 1080 | the bridge walked about once the tide chart is home: its picture with the world in light over the right-hand desk (`tools/bridge_planet.py`) |
| `pictures/bridge_glass.png`, `bridge_glass_planet.png` | 1272 x 380 | the mask of the glass of the bridge's window, grey, through which the game shows what is outside; and with the world in light before it |
| `pictures/tug_bridge_room.png`, `tug_lock_room.png`, `ark_lock_room.png` | 1920 x 1080 | the three rooms of the walk from the tug's cockpit to the ark's bridge |
| `pictures/tug_glass_ahead.png`, `tug_glass_left.png`, `tug_glass_right.png` | 1080 x 177, 153 x 385 | the masks of the glass of the tug's three windows (`tools/tug_cockpit.py`) |
| `scenes/2d/<terrain>.png` | 1920 x 820 | a conversation's terrain: `lectern`, `anvil`, `shepherd`, `bridge` |
| `scenes/2d/bridge_planet.png` | 1920 x 820 | the terrain `bridge` once the tide chart is home: the world the ark is bound for in light to the right of the Warden (`tools/bridge_planet.py`, from `models/far_world.glb`) |
| `scenes/2d/<people>_ship.png` | 1920 x 820 | a second terrain, the caller's ship as seen on the translator screen: `vellid_ship`, `orrow_ship`, `sesh_ship` (staged; the game does not draw them yet) |
| `sprites/vellid.png` | 2560 x 1920 | the Vellid keeper's nine frames of 640 x 640, four to a row |
| `sprites/orrow.png` | 2560 x 1280 | the Orrow smith's eight frames of 640 x 640, four to a row |
| `sprites/sesh.png` | 2560 x 1920 | the Sesh rider's nine frames of 640 x 640, four to a row |
| `sprites/warden.png` | 4080 x 4080 | the Warden's twenty-five frames of 816 x 816, five to a row |

## The craft's views (`tools/craft_art.py`, `places.CRAFTS`)

The hornet and the maul are drones flown from the tug; nobody boards them. (The pictures still show a view from a seat,
with a canopy, grips and grab bars.) The fighter (the hornet, kind 2 of `rules/fight_shape.json`'s `launch_types`) and the
kamikaze craft (the maul, kind 0) each have a view and a panel of their own, named by `crafts` of `layouts/cockpit.json` (written by `layouts.py` from `places.CRAFTS`;
the engine's side is in `docs/modding/experimental/layouts-cockpit.md`, "What a craft is flown from"). The gnat and the
turret keep the plain `hornet_panel`. Each has two pictures of 960 x 540, both **painted in code** by `craft_art.py` (no
Blender, no chance: two runs give the same bytes on one machine). A picture is built as a relief, shapes raised and sunk
on a field of heights, each with its metal or its paint; the field is lit from the upper left like the tug's cockpit,
paint chips to the metal under it where a surface turns, grime gathers in the hollows, rust runs from the bolts, lamps
add their glow, and the whole is put on the palette as the tug's cockpit is (a dither of 0.03), in the ramps each craft
names (`HORNET_RAMPS`, `MAUL_RAMPS`: steady ones, and `go` only round a green lamp). The two are told apart from the tug
(grey steel and orange paint) and from each other by their stuff: the fighter is **blue paint over bright metal** with a
yellow line and cyan light, the kamikaze craft **bare iron**, welded, bolted and rusting, with red lamps and warning
stripes.

| Craft | Panel (below the view, rows 400 to 539) | Frame (over the view, rows 0 to 399) |
|---|---|---|
| fighter | `craft_hornet.png`: a padded coaming; in the middle a hood over the **radar**, wider than the tug's (216 x 116 at 372, 420; the tug's is 200 x 120) with the name's strip above it and a lit cyan line round its field; at the left a blue plate with the three instruments' well in a bright ring (the charge, the speed and the hull, 60 x 96 pieces evenly across a well of 264 x 96), a scale at its left from the well's floor to its top and a lamp and a tag under each column; at the right a blue plate with a vent, a red guarded switch on a striped plate, six toggles between two rails with a lamp under each, two knobs, five keys (one lit) and a maker's plate; looms in the gaps | `craft_hornet_frame.png`: a **fighter's canopy** with a wide window, its corners rounded, from the bow (row 22 in the middle) to the glare shield (row 368), nearly the whole width (295,389 of the view's 384,000 pixels clear): a thick arched bow, thick side rails and two **thick tube struts** that lean a little, close beside the rails from the lower corners up to the upper ones (`bow`, `sill`, `rail`, `round`, `pad` and `strut` in `places.CRAFTS`; nothing of the frame between x 100 and 860 from row 50 to 344, and no mirror) in worn blue paint, riveted, a bright strip and a dark seal round the glass, a short spine with an amber lamp, a striped release handle on each rail, and along the bottom a deep padded, stitched glare shield with the sight's box (a lit cyan lens, a green lamp and a dark red one); the rest is clear |
| kamikaze craft | `craft_maul.png`: an **armoured console**: a heavy lip, a welded block with six big bolts; in its middle the **radar** (200 x 104 at 380, 414) sunk in a ring with a pale line round its field and a strip of warning stripes under it, and either side of it a deep well in a ring with yellow ticks on its outer side from the well's floor to its top, the hull's integrity at the left (`wells` in `places.CRAFTS`, 84 x 104, the piece 72 wide in the middle) and the speed at the right, a lamp between two yellow marks under each; at the left a plate striped round its edge with a grab bar in a hollow, at the right one with the arming lever (a red handle) in its slot, three marks and its pin on a wire; rivets and rust; nothing else | `craft_maul_frame.png`: an **armoured shell**: iron all over the view but a tall eight-sided window (x 90 to 870, y 72 to 320, its four corners cut off; 190,509 pixels clear, a little under half the view): a plate welded on between two bolted ribs, on it a heavy block cut back to the window so that the light from outside lies on its lower face, eight big bolts, warning stripes above and below, a red lamp at each upper corner, a grab bar under it, rivets, scratches and rust |

**The instruments' pieces stand on their wells' floors.** The game lays a piece with its top `rise` rows above `base`
at a whole reading and at `base` at none, and puts nothing of it below `gauges_max_y`. A piece is therefore as high
as its well: `gauges_max_y` is the well's last row, `base` four rows above the floor (`CRAFT_PIECE_REST`: the cap
that shows at no reading, standing on the floor) and `rise` the rest of the well's rows, so that a whole reading
takes the piece's top to the well's top with its foot still on the floor (`places.craft_problems`, which `layouts.py`
runs, holds the places to this; a piece only as high as its rise left the rows under `base` empty at a whole
reading, so that the bar floated a segment above the floor). The speed's piece is whole at the craft's own best
speed (`speed_full`: 150 for the fighter, 250 for the kamikaze craft). A piece's segments are counted from its
foot, eight rows each.

**What a repaint must keep**: the four files keep their names and size (indexed, the game's palette, steady entries
only; colour 0 clear in the frames), and nothing else has to change. A frame must leave the view clear
where it is looked through (the sight is at 480, 200) and be clear below row 399; a panel must keep what the
game draws in clear of art that matters: the radar's field (the rectangles above), the room of the instruments
(`gauges` in `places.CRAFTS`; the kamikaze craft's is its radar's field, and its two readings' pieces are laid over
the black wells of its picture), and the name's strip (the fighter's), which the game clears each frame; the pieces of the
instruments are cut from inside those cleared places (`cuts`, so that nothing shows them: the fighter's from its
well, each where it stands when whole, the kamikaze craft's from its radar's field) and must be painted there
in the three ramps (`signal` the charge, `go` the speed, `stop` the hull), the size of `piece`, brightest at the top.
The row under a well's floor and the row over its top are the ring round it, not the well's black.
If the places must move, change `places.CRAFTS` and run `layouts.py` and `craft_art.py`.

## The sprites of a blow (`tools/damage_art.py`, `pictures/hit_effects.png`, `pictures/hit_effects.cuts.json`)

What a blow shows where it strikes, as pictures: sprites for the looks of `rules/fight_effects.json` (each look may
name a `picture`) in place of the discs and lines the game draws from the
looks' colours. **The game draws them**: `rules/fight_effects.json` names the sheet (`"sheet": "hit_effects"`), each look's
`picture` is the strip meant for it (as `looks` below says); a strip is drawn over
the look's flash and sparks, frame by frame through the look's life, as wide as the flash is across (the look's `size`)
(`docs/modding/experimental/fight-world.md`). The cockpit's window has no sprites: it flashes and takes no marks. The sheet is drawn in code, straight onto the
palette (no renders; two runs give the same bytes), and `hit_effects.cuts.json` says where everything is: `cuts`
(`[x, y, width, height]` by name), `strips` (each strip's `frames` in order, the `frame`'s size, the `centre` of a
frame, which is the place of the blow, and whether it `loops`), `looks` (which strip is
meant for which look, by side, weapon and what the blow did) and `entries` (the palette entries the sheet names).

| Strip | Frame | What it is | Meant for |
|---|---|---|---|
| `taken.spark` | 64 x 64, 8 | a light blow on the tug's hull: a white-hot core, a dozen sparks that cool from gold through the warning's reds, and the scorch they leave, its pits still hot | `taken` bolt, ray and beam on the hull |
| `taken.breach` | 128 x 128, 8 | a heavy blow: the flash, the plating cracked through (seven cracks and their twigs, hot at first and black after), chips of the tug's paint thrown off and tumbling, the hole, smoke rising | `taken` missile and ram on the hull |
| `taken.vent` | 64 x 64, 8, a loop | a holed part: a split in the plating with a hot rim and gas blown out of it, up and a little to the right | a part that is out (no look asks for it today) |
| `taken.shield` | 96 x 96, 8 | the tug's screen taking a blow: a ring of the interface's cyan running out from the place, the screen's facets lit behind it | `taken` on the shield, every weapon |
| `dealt.spark`, `dealt.breach`, `dealt.shield` | as above | the same done to another ship: the ember's golds for the heat, chips of bare steel, the cold light of ice for a screen | `dealt` on the hull and the shield |
| `dealt.glance` | 64 x 64, 8 | a shot the armour turned: a grey flash, chips off to one side and the bright scuff | `dealt` turned |

The tug's side is told from the other by its colours, as the drawn looks are: what strikes the tug burns down into the
`stop` reds (entries 217 to 223) and throws off the tug's own `paint`; what the tug strikes burns in the `glow` run alone and
throws off `steel`. A screen is `signal` for the tug's and `ice` for another's.

### The pieces of a destroyed ship

A ship that is destroyed (a craft, a missile that bursts) shows a burst, which `destroyed` of
`rules/fight_effects.json` gives for four sizes of body: up to a radius of 150 (a missile), up to 600 (a skiff, a
spark, a craft), up to 1200 (a kite) and anything larger (a hammer). It is what a ship's end looks like where there is
no air: a white flash that is gone in three frames (a fifth of a second), a thin shell of gas that runs out to four or
five times the ship's radius and thins to nothing in well under a second, pieces of the hull that fly out in straight
lines, turning, at the speed they left with, a few glowing pieces that cool from white through gold and orange to a
dull red, and sparks as thin streaks. Nothing billows, rises or hangs: there is no fireball and no smoke. A kite's
burst has two small flashes among its pieces just after the flash; a hammer's has three on its hull in the fifth of a
second before the flash and four among its pieces after. All of it goes on with the velocity the ship had. A skiff's
lasts 26 frames (1.7 s), a kite's 32 (2.1 s), a hammer's 42 (2.8 s), a missile's 10.

The game draws the flash, the shell and the sparks itself, at the size of the screen, in the palette entries the file
names (the flash white and the `glow` golds, the shell the `ice` run from its brightest down, the sparks white down
the `glow` run); so they are as sharp near as far, and a burst a long way off is still a flash of a few pixels, a ring
and a few bright dots. The pieces are strips of this sheet, sixteen frames of 32 x 32 each, drawn as large as the
piece is at its distance (a piece under four pixels across is a dot):

| Strip | What it is |
|---|---|
| `burst.plate.a`, `.b`, `.c` | a piece of plating (six-sided, a shard, a torn L) turning over once about an axis of its own, lit from the upper left: `steel` outside with a bright edge and a dark rib, dark `grey` inside, a bright line when it is edge on. A loop |
| `burst.spar` | a length of frame turning end over end. A loop |
| `burst.ember` | a glowing lump cooling: white hot with a halo, then gold, orange and a dull red. Not a loop: its sixteen frames are its cooling, which the file's `embers.frames` spreads over a time |

Each piece of a burst is one of the four turning strips, picked by the burst's own count, stepped a frame every one
to three fight frames, forward or backward. The numbers (how many pieces, how fast, how large, the colours) are in
`rules/fight_effects.json` and are thousandths of the destroyed ship's radius, so a hammer's burst is a kite's made
larger and richer; `docs/modding/experimental/fight-world.md`, "What a destroyed body shows", says what each is.
`tests/long_ebb_burst_test.cpp` writes the frames of a burst as pictures into the directory `EBB_BURST_FRAMES` names
(a hammer, a skiff and a kite near and far, a kite that is moving, a missile), for looking at a change.

**What a repaint must keep**: the file's name and size, every cut where it is (or `hit_effects.cuts.json` written anew
by the same script), eight frames to a strip of a blow and sixteen to a strip of a burst's pieces, with the place of the blow (the middle of the piece) at the middle of each, entry 0 clear wherever
nothing is drawn and along the outermost row and column of every frame (so that a frame drawn larger shows no edge of
its neighbour), only the palette's steady entries (never 176 to 191: a fight is shown over the cockpit, whose colours
may be turned) and none past 224. The script checks all of this as it draws.

## The tide over the chart (`tools/tide_art.py`)

`pictures/chart_tide.png` is the Ebb as the star chart shows it rising (`map.tide.picture` of `layouts/chart.json`,
written by `layouts.py`): the size of the chart's view (`places.CHART`), **drawn in code** from the palette alone (no
Blender, no chance). The game does not move the picture: it lays its lower part over the view, bottom edge on bottom
edge, as many rows as the day's percent of the view's height, under the names and the marks. So the tide's leading
edge is wherever the cut falls, and the picture has an edge at every row a cut can fall on:

- forty **swells**, one for each day, are stacked from the bottom, and the top row of the swell of day d is the row
  the cut of day d falls on (day x 100 / 40 percent, whole numbers, as the rules count it). A swell begins there with a
  ragged crest: clear from the cut down to the crest (to thirteen rows at the deepest), a thin dark veil gathering in
  the gap, a stipple of spray over the crest and a pale rim along it; below the crest it darkens to its foot. The
  swell above ends in a short ragged underside, so the seam between two swells is a ragged gap and not a ruled line;
- the rows the other percents cut on are nicked with short clear dashes, so no cut shows a whole straight edge.

The look is the story's: the Ebb is cold dust, "a cold, starless front". The body is a dark cold slate blue (the
`steel` ramp, its nine darkest steps) in slow level bands and lit patches, black toward the bottom edge (the darkest
`grey`), with a few short glints of sheen (`ice` 196 to 199) and no stars. The chart shows through the seams only: plainly
under the leading crest, and lower down as thin slivers, so a drowned system is a glimmer between the swells and its
name (which the game writes over the tide) stays legible on the dark. It uses no entry the engine turns and none the
chart writes in (200 the lines, 203, 205 and 224 the names and marks, 220 the red, 28 and 89).

A painted picture of the same name and size may replace it (indexed, the game's palette, colour 0 clear), if it keeps
an edge at the rows the cuts fall on: row 836 - (836 x percent / 100) for each percent.

## The chart's dial (`tools/chart_dial.py`)

The navigator's dial under the fuel on the star chart shows the day of the run: the layout's `map.dial`
(`layouts/chart.json`, written by `layouts.py` from the numbers in `chart_dial.py`) lays the needle frame of the day
over the chart's picture, at `[1556, 744]`, in a box of 160 x 160 about the dial's hub at `[1636, 824]`. Two parts:

- `pictures/chart_dial.png` (1280 x 960, eight frames across and six down): the needle of day 0 to 40 in its frames,
  frame n for day n, each the box's size, the needle alone on clear (colour 0). Day 0 is straight up and day 40 is
  354 degrees round, where the cockpit's Ebb clock puts its last frame, so the first and the last day are told apart.
  The needle is pale gold with a black line, a hub and one flank in the cabin lamp's light, as the cockpit clock's.
- the dial's face, painted into `pictures/chart_table.png` over the Blender render, which has a plain brass-ringed dial
  with its needle fixed at one place: a pale face in a dark rim, a tick for every day with a longer one every fifth and
  the longest every tenth, the numbers 0, 10, 20, 30 and 40, a red zone behind the ticks of the last ten days, and no
  hub (the needle frames have it). `chart_table.picture` calls `chart_dial.paint_face` when it makes the picture, and
  `python3 tools/chart_dial.py .` does the same to the picture that is there (so the table need not be rendered
  again); painting every pixel of the glass makes it the same whenever it is run.

The needle sheet and the face use no entry of the engine's animated runs and none the chart writes in (200, 203, 205,
224, 171, 220, 89, 28): a drawing that came out in one of them is put on the nearest other.

**Hook for the dial's look (Fable's later face and needle):** this is a stand-in. A painted face replaces the
function `face` of `chart_dial.py` (a 160 x 160 array of entries, 0 outside the glass; it is set over the radius
`RIM_R` about the hub) and a painted needle replaces `needle(degrees)`; nothing else need change as long as the
sheet keeps its 41 frames of 160 x 160 eight to a row, frame n the needle on day n, and the face keeps its ticks at
`angle_of(day)` (day x 354 / 40 degrees clockwise from straight up) so that the needle points at what it reads. A
dial of another size or place is `ORIGIN`, `CENTRE` and `FRAME` in the script (`layouts.py` follows).

## The title (`tools/views.py`, `pictures/title.png`)

The title is one scene of `views.py`: the Patient Hand in the lower right of the frame, the *Marrow* off her stern,
and the Shoal's seven suns in the sky over them, under the game's name. `pictures.py title` writes the name over
the render in the game's own letters (they take x 46 to 882, y 50 to 136); the menu's lines are written by the
game over the left of the picture (from x 20, y 170; the widest page reaches x 460).

    python3 tools/system_bodies.py . tools/build --suns        # the seven suns, worked out large
    blender --background --factory-startup --python "$PWD/tools/rooms.py" -- title "$PWD/tools/build"
    python3 tools/pictures.py "$PWD/tools/build" . title

- **The ark** is the ship of `ark_mk2.py` as `systems.ark` builds her, her sails stowed in the ring.
- **The tug** is the game's own model, `models/tug.glb` (`ships.py`), read with `glb_read.py`, each part in the
  colour the model gives it: the hull on its two keels with the launch tunnel between them, the engine house with
  the drive's drum on its back, the wheelhouse over the bow. Painted plate is worn, metal is bare, and her glass,
  her lamps, her drive and her power casing give light (`marrow` and `TUG_LOOKS` in `systems.py`). She is seen from off her starboard bow and a
  little above, and a lamp of the scene's own lights the flank she turns from the sun.
- **The suns** are the seven of the cockpit's window (`suns.py`, worked out large by `system_bodies.py --suns`), each in its
  own ramp with its own corona, and they stand as the chart has the systems (`clusters/1.json`), but at the lower
  heights `SKY` gives (the chart's would put suns over the game's name and behind the ark), seen from
  Harbour's side of it. `SKY` in `views.py` holds the sums: the eye looks across the chart from Harbour along a
  heading of -16 degrees (from the chart's +x toward its +y: between Anvil and Slag, the two farthest, with
  Shepherd and Lowwater to the left hand and Margin and Lectern to the right) from 8 degrees over the chart's
  plane, from far enough off that nothing is larger for being nearer, 2.7 pixels to a unit of the chart. So a sun
  stands to the left or the right of Harbour's by how far its system lies to that hand, and over or under it by
  how far it lies beyond Harbour and how high `SKY` has it. Harbour's sun, which the ark lies at, has a face of 22
  pixels' radius; another's is 8 x its number (`systems.SCALE`) / its distance from Harbour, so the farther are
  the smaller. None is moved by hand from where the sums put it.

| Sun | Ramp | From Harbour (chart's units) | In the picture | Face's radius |
|---|---|---|---|---|
| Harbour | `glow` (gold) | 0 | 685, 235 | 22.0 |
| Margin | `vellid` (white, four rays) | 48.2 | 807, 267 | 10.0 |
| Lectern | `dust` (pale violet) | 90.7 | 922, 201 | 7.9 |
| Anvil | `orrow` (orange) | 103.1 | 748, 184 | 6.2 |
| Slag | `glow`, its dark half (dull red, spotted) | 116.1 | 612, 233 | 9.6 |
| Shepherd | `sesh` (green, two rays) | 78.7 | 492, 196 | 8.6 |
| Lowwater | `ice` (pale blue, ringed) | 66.0 | 524, 259 | 6.1 |

The ark is placed by the one line of `title()`: `stand(706, 440, 38.0)` (the point of the picture her own middle
is seen at, and how far off the eye) and her size, 1.9. So she takes x 426 to 913 of the picture (488 wide) from
y 331 down, her ring's top under Lowwater and Slag and its foot cut by the bottom edge by a little. Every sun,
its corona with it, is an eighth of her width (61 pixels) or more from her and her ring: Lowwater 69, Margin 80,
Slag and Harbour 93, Shepherd 135, Lectern 160, Anvil 192. She is 195 pixels under the game's name and 64 from
the tug, and only her drive's bells reach left of x 460, from y 439 down, under the menu's lines. The suns
are not moved to make room for her: it is she who is placed under them.

## The ending (`tools/ending_art.py`, `tools/ending_places.py`)

The ending is one composition in three parts, and `ending_places.py` holds its places for the layout, the pictures
and the checks: the ark stands in the right-hand third of the frame, and the words keep to the left. A line is set
beside the scene; the page is read on a ground of the darkest grey with a frame in the words' colour, under the
outcome's title in the larger closing font, and the ground ends under the page's last line; the closing title and
line stand under what has risen.

`ending_art.py` builds the Patient Hand once and shows her three ways, each rendered twice: `ending_<outcome>` with
its sky, and `ending_<outcome>_sail` alone and clear around.

| Outcome | Scene | What rises |
|---|---|---|
| `fair` (fair wind) | her four sails spread out of the great ring and full of light before her gold sun, the hull mended and welded, most windows lit, what the three loans put on her (the dome, the forged plates, the wake line ahead of her bow), the drive burning, the *Marrow* off her bow | the same ark; the glow turns gold |
| `cast` (cast off) | the same ark from astern, her bow lifted so that the line ahead of it is seen, going away under a cold sky with the Ebb across it, few windows lit, nobody by | the same; the glow turns grey-blue |
| `winter` (wintering) | the ark lying still as the Ebb comes over the last of the dust and stars, in a cold light from a veiled sun, her sails furled in the ring, the wound open, one window lit, the *Marrow* beside her with her drive out and her lamp on the hull | the same ark; the glow turns near black, and the window stays lit |

`pictures.py ending_scene` lets each scene go dark to the left of the ark (between the columns `DARK` and `LIT`),
keeps it to a few ramps (`ENDING_RAMPS`) and makes it clear where it is black (the wintering's has no grey ramp, so
its dark is the Ebb's own and none of it is clear). `pictures.py ending` cuts the ark
from each `_sail` render where the scene showed her (`SAIL`), so what rises stops exactly where she stood, and
writes it in the glow's range alone, by lightness: the ending turns that range from black to the outcome's colour,
so the ark is not seen as she rises, only the stars she hides, and then she comes up out of the dark in that colour.
Her lights are the exception: `ending_art.py` renders them in a colour nothing else has when she is alone, and
`pictures.py` writes them in an entry outside the range (`ENDING_LIGHTS`), so they are lit from the first.
`scenes/2d/ending.json`, the ending's own scene, is the wintering's; the layout names the other two for their outcomes.

Remade with `rooms.py -- ending_fair,ending_cast,ending_winter,ending_fair_sail,ending_cast_sail,ending_winter_sail
tools/build` and `pictures.py tools/build . ending_scene ending`, then `layouts.py`.

## The system page's places (`tools/systems.py`, `pictures/systems/<place>.png`)

Seven pictures, one for each system of the Shoal, drawn beside the place's name and deposits when the tug arrives:
`harbour`, `margin`, `lectern`, `anvil`, `slag`, `shepherd`, `lowwater`. Each is exactly 864 x 552 pixels, opaque (no
clear entry), with no words in it, and names only the palette's steady colours (never 176 to 191, so nothing in it
moves when a terrain's colours are turned). The scenes are `system_<place>` in `rooms.py`, rendered at 1728 x 1104
and halved; `check_ledger_pictures.py --systems` reads the seven files and fails if one is missing, of another size,
on another palette or names another entry.

Each has one sun, of the colour the chart's star has, in the Shoal's dust; the haze round the sun runs through that
sun's own ramp, and `pictures.py` keeps each picture to a few ramps (`SYSTEM_RAMPS`) so that a place is of one light.
The Ebb is in every sky as a cold, starless front, small where it is far off and tall where the place drowns soon.
Harbour has a world and the ark, which lies at it: its picture has the world large behind her (why there is one,
and what was chosen for it, is in `tools/bodies_pair.md`).

Every picture shows the place from space as the tug comes to it: its world as the cockpit's window and the models
have it now, its sun to the left of the world and far off, and what is built or flies there. Harbour's world is
the ground of its model on a ball cut finer (`tools/harbour_world.py --page tools/build`, before the scene is
rendered), with the ark of `tools/ark_mk2.py` before it. The tug there, and in the ending's scenes, is the
game's own model, `models/tug.glb` (`tug` in `systems.py`, which adds what her two searchlights and three bells throw). The other six worlds
and their suns are the cockpit's own: `tools/system_bodies.py` works each out with the sums of `bodies.py` and
`suns.py` at a larger size (1200 and 384 pixels square, kept as colour with a cover, not put on the palette) and
writes `tools/build/body_<place>.png` and `sun_<place>.png`, and the scene stands the two square to the eye
(`world_of`, `sun_of` in `systems.py`). So a page's world has the ground, the lamps, the ring or the tails that the
window's model has, lit from the left as it is.

How large a world and a sun are drawn follows the game's numbers (`SCALE` in `systems.py`: a world's radius in
Harbour's world's, and its sun's number), and Harbour's page sets the measure. It is not to scale. A world's radius
on the page goes as its number to the power 0.25 (`WORLD_POWER`), so that the giant fills the frame and the comet
is still seen; a sun's face goes as its number, and is small on every page, as Harbour's is.

| Place | World, sun (numbers) | World's radius, sun's face on the page (pixels) |
|---|---|---|
| `harbour` | 1.0, 100 | 217, 9 |
| `margin` | 0.3, 60 | 161, 6 |
| `lectern` | 9.0, 90 | 376, 8 |
| `anvil` | 1.0, 80 | 217, 7 |
| `slag` | 0.7, 140 | 198, 13 |
| `shepherd` | 0.02, 85 | 82 (the lump of the comet), 8 |
| `lowwater` | 0.6, 50 | 191, 5 |

The three peoples are told apart by what they build:

| Place | What is seen |
|---|---|
| `harbour` | the world the ark lies at, large behind her bow and her ring: small, dry and bare, straw-pale plains and darker uplands under a thin gold rim of air, a long dry rift with two arms across its day side, its night to the right, nothing built on it; before it the *Patient Hand* across the frame, crippled, in a dark sky of stars and dust with her gold sun small and far off at the upper left; she is the ship of `tools/ark_mk2.py` (the cockpit's disc of her and the model `ark`): a hull of decks with rows of windows, a few of them lit, the wound forward of her middle open on her dark inside with her deck floors and the frames and stringers bare, the airlock in her right flank with its lamps, the great ring at her stern with five of its twelve rim lamps and her four sails stowed in it (a housing with its lamps where each spoke meets the ring), the four cold bells of her drive; the *Marrow* coming in below, burning, her lamp on the hull |
| `margin` | the small pale moon, pocked with craters and dark seas, the lanterns of the Vellid copy houses strung along its night side (towers joined by lit walks); its small white sun with a four-pointed star of corona to the left; Vellid couriers coming and going before it, and the Ebb tall in the sky behind |
| `lectern` | the library-world, a giant banded in lilac cloud that fills the frame, its night side ruled with the lamps of the stacks; the necklace of archive lanterns round it, passing behind and before, and the great lantern (three bulbs) standing off it at the upper left; its lilac sun with six petals of corona small at the lower left; couriers near the eye |
| `anvil` | the Orrow's grey moon with a great hollow bitten out of its night limb, the forge fire at the hollow's bottom and its glow in the sky beyond, forge lights round the lip, fire in the seams of the crust; its forge-orange sun with ragged tongues of corona to the left; the Orrow's forge station standing off the moon in front (the station of `tools/stations.py`, which the model `anvil_station` is too): an eight-sided hooped shaft with the crucible amidships and its belt of heat, the great ring round it on three spokes with a hearth at each spoke's end, radiator panels and stacks aft, ore tanks and the forged head forward; smoke from its hearths and stacks |
| `slag` | the ore ground itself: a scorched world of iron-red and grey plates worked into pits, slag running in its seams (brightest on its night side), old ice at its upper left pole; its dull red sun, the largest of the seven, spotted, to the left; behind the world's far shadow three comets of the Sesh herd in their rings |
| `shepherd` | no world: a comet, a lump of ice held in a Sesh riding-ring (three hoops, lamps round the outer one), its coma, a wide bending tail of dust and a thin straight one going off to the right, away from the green sun at the left; the herd's other comets in their rings beyond, their tails the same way |
| `lowwater` | a world of cracked ice with a broken ring (a third of it gone, its shadow on the world and the world's on it) and five bergs of free ice, nothing built; its small cold blue-white sun with a thin ring standing off it, to the left, going into the Ebb, which is over half the sky; shards of free ice near the eye |

## The worlds and the suns (`tools/bodies.py`, `tools/suns.py`)

The looks of the seven worlds of the Shoal, of the ark, and of the seven suns: libraries, which ship no picture of
their own. The worlds' and suns' models (`tools/bodies3d.py`, `tools/bodies3d.md`), the system pages and the title
(`tools/system_bodies.py`, above) take their ground, colours and lamps from them. (They once also made the flat
discs the cockpit drew in its window, `pictures/bodies` and `pictures/suns`; the game draws the models only now, and
those pictures are gone.)

A world is the place's **world alone**: the thing the tug has come to, since a system is visited for what is in it.
That is a moon, a world or a comet. Harbour has its world and, lying at it, the ark, worked out by the same rules
(`BODY` in `tools/ark.py`; `tools/bodies_pair.md` has the contract). Every world is **lit from exactly the left**:
its lit limb is the left one and its night side, with its lamps, forge or lanterns, is to the right, and its sun
stands to its left (`sun_side` `[-1, 0]` in `scenery`). `LIGHTS` gives each place's light (x right, y up, z towards a
level ship that faces the world; the models' `light`): how far it is turned to the eye sets how much of the world is in daylight, a choice made for each place, not the true angle to
the sun (see `tools/bodies_pair.md`).

Blender is not used. `bodies.py` works each body out point by point: spheres, rings and a hollow met by the line of
sight, lit from one side, with noise made from a hash of whole numbers (a seed for each place, `SEEDS`), so a run
gives the same numbers again. Harbour's world is worked out in its own axes (`HARBOUR_AXIS`, `harbour_ground`,
`rift_of`); its model and its page have another ground, `tools/harbour_world.py`'s. The ark is the one made of triangles: `tools/ark_mk2.py` gives her shape (the
same builder gives the model `ark`, with fewer sides: `tools/bodies3d.md`, "The ark"), and `bodies.py` finds the
triangle each line of sight meets first and lights it as it lights a world.

| Place | What is seen | Ramps |
|---|---|---|
| `harbour` | the world the ark lies at: small, dry and bare. Straw-pale plains and darker uplands, pale dust laid along its parallels, a few old shallow basins, one long dry rift with two arms across its day side, a thin gold haze of air on its day limb; nothing built and no lamp on its night side | `paint`, `grey`, `glow` |
| `harbour_ark` | the ark *Patient Hand*, crippled, from off her right bow with her stern to the sun and her bow low: the long hull of decks with its four bands and its rows of windows, the wound forward of her middle open on her dark inside with the deck floors, the frames and the stringers bare, the airlock in her flank, the great ring on its spokes at her stern with her four sails stowed in it, and the four cold bells of her drive; a few windows lit, five lamps left on the ring's rim, the lamps of the sails' housings and the airlock's | `steel`, `paint`, `grey`, `glow` |
| `margin` | a small pale moon, pocked with craters and dark seas; on its night side the lanterns of the Vellid copy houses, towers joined by lit walks | `vellid`, `dust`, `glow` |
| `lectern` | the library-world banded in lilac cloud; its night side ruled with the lamps of the stacks; the necklace of archive lanterns round it, passing behind and before, and the great lantern (three bulbs) to the upper left | `vellid`, `dust`, `glow` |
| `anvil` | the Orrow's grey moon with a great hollow bitten out of its night limb, the forge fire at the hollow's bottom and its glow in the sky beyond, forge lights round the lip, fire in the seams of the crust, more of it near the hollow | `grey`, `orrow`, `glow` |
| `slag` | the ore ground itself, alone: a scorched world of iron-red and grey plates worked into pits, slag running in the seams between the plates (brightest on its night side), old ice at its upper left pole | `orrow`, `grey`, `glow`, `ice` |
| `shepherd` | no world: a lump of a comet in a Sesh riding-ring (three hoops, lamps round the outer), its coma, a wide bending tail of dust and a thin straight one, going off to the right, away from the green sun | `ice`, `sesh`, `signal`, `glow`, `paint` |
| `lowwater` | a world of cracked ice with a broken ring (a third of it gone, its shadow on the world and the world's on it) and five bergs of free ice | `ice`, `warden`, `steel` |

A sun (`suns.py`) is worked out the same way, with `bodies.py`'s noise: darker to its limb, grained and spotted (its
face takes the share of its circle under "Its face", 0.30 to 0.60), and the rest of the circle is its corona, solid,
in steps of the sun's own ramp that darken outward, ending in rays. The colours follow the system page's suns
(`tools/systems.py`, the colour the chart's star has) where the pack gives one, and are told apart by their coronas
as well:

| Place | The sun | Ramp | Its face | Its corona |
|---|---|---|---|---|
| `harbour` | gold, two spots | `glow`, upper | 0.44 | twelve long streamers of unequal length |
| `margin` | small, pale, nearly white | `vellid`, upper | 0.30 | a four-pointed star |
| `lectern` | lilac going to rose, one spot | `dust`, upper | 0.42 | six round petals |
| `anvil` | forge orange, three spots | `orrow`, upper | 0.50 | nine ragged tongues |
| `slag` | dull red, large, five heavy spots | `glow`, lower | 0.60 | a low ragged fringe |
| `shepherd` | green, one spot | `sesh`, upper | 0.38 | two long spikes, as a lens of light |
| `lowwater` | cold blue-white, small | `ice`, upper | 0.32 | a short fringe and a thin ring standing off it |

Each speaker is a sprite speaker (pack format 3; [sprites](../../../docs/modding/experimental/sprites.md)): its
sheet is `sprites/<speaker>.png`, the frames `pictures.py` packs; `sprites/<speaker>.json` cuts them into two tags,
`idle` (played while the speaker is silent) and `talk` (played while a node's words come up, for as long as the
speaker's `talk_ticks` give: 70 ticks and 4 a letter, at most 1400); and `scenes/2d/<speaker>.json` (kind `sprite`)
puts the sprite at `at` of the conversation's 1920 x 1080 space and names the terrain. `tools/speaker_sprites.py`
writes both JSON files from the figure's own file: its `LOOP`, the one long turn the speaker played before whatever
was said, split in two, `talk` the loop's frames with the jaw open and `idle` the others, each run of one frame shown
as long as the loop showed it (the loop's entries were TICKS steps of the scene, a step two ticks of the 18.2 Hz
clock: the Warden's 77 of the game's 70 Hz ticks, the Vellid's and the Orrow's 154, the Sesh's 138). The sheets
are in full colour, their edges and what is thin in them partly clear, so a speaker lies on any terrain (`pictures.py
tools/build . orrow_speaker` packs one alone); a frame the loop never showed is in neither tag. The Warden is the exception: its frames are
new ones and `tools/warden_call.py` gives both its turns, in the game's ticks. `scenes/2d/<terrain>.json` gives the picture's size and the two runs of colours to turn. The engine
reads both (a sprite speaker and a terrain scene).

## The Warden (`tools/warden_body/`)

The Warden is the steward of the *Patient Hand*: a machine the first crew built to keep the ark, which has kept it
through every crew since. Her people live below, out of the player's sight; it keeps the bridge, with the ark's other
machines. It wears what the last captain left it. That is the whole
figure, and each part of it is there to say so:

- **The face.** An owl's: a glazed mask, tawny and spotted, with a dished disc of enamel vanes about each eye, a small
  brass beak and no lips. The eyes are large and warm, nearly all iris and pupil, with lids that blink, droop or slant.
  The jaw is a plate of its own that turns on two brass pins, and opens as it speaks.
- **The cap and the cloth.** A captain's cap, the crown standing higher in front, a patent peak, the ark's badge (an
  open hand) in brass; a tall collar lined in rust red; a short watch mantle of dark blue piped in tarnished braid,
  held at the throat by a clasp that is a lamp; under it a slate coat with brass buttons and a sewn patch. The lamp
  swells and fades as the figure breathes, and is the thing a relieved hand is laid on.
- **The arms.** The left still has its sleeve, with three service stripes over the cuff. The right lost its sleeve
  long ago and is bare: plates of the mask's own glaze over iron, mended with brass. Both hands are brass bones on
  steel knuckles, large enough to read.
- **Its light.** The bridge's own lamps are kept for the figure's render, and three are added: a warm work lamp from
  the upper left that models the mask, a cold fill from the right, and a warm edge from behind.

The figure is the one that walks about the bridge ("The bridge as a room", below), at the same size: a person's height,
as tall as the pilots, never larger. `figure.py` builds it once, with the head of `tools/warden.py`, and moves it from
pose to pose. In a talk or a call it stands at its desk in that room, and only the eye has come nearer
(`bridge_terrain` in `views.py`): the picture is 1.48 metres wide at its face, so that it has the head and the
shoulders, the cap a little under the upper edge and the window's rail behind. The desk its hands lie on is below the
picture.

`tools/warden_call.py` lists the frames and the two turns:

| Frames | What they are for |
|---|---|
| `rest`, `half`, `full` | standing, breathing out to in: the shoulders and the mantle rise, the lamp swells |
| `lids`, `blink`, `left`, `right` | the lids half shut and shut, and a glance to each side |
| `turn`, `window` | looking away to the window and the dust |
| `grave` | the head bowed, the lids low and slanted, the lamp dimmed |
| `front_0` to `front_4` | speaking, looking at who is spoken to: five shapes of the mouth (shut, it is `half`) |
| `tell_0` to `tell_4` | speaking, the head turned and tilted a little, the bare arm raised a little |
| `side_0` to `side_4` | speaking, the head turned a little to the other side |

`idle` plays the first ten in a turn of 18 seconds. `talk` speaks three lines, a way of standing to each: the shapes of
the mouth are found letter by letter (`lib/mouth_track.py`), and each stays for 6 ticks or more. The lines are not the
game's words, which the sprite does not know: they are there for a rhythm like speech.

    python3 tools/harbour_world.py --page tools/build && python3 tools/system_bodies.py . tools/build harbour --suns
    blender --background --factory-startup --python "$PWD/tools/warden_body/call_warden.py" -- "$PWD/tools/build" frames
    python3 tools/warden_body/call_warden_sheet.py tools/build .

Frames that are there already are kept: empty the directory of `warden.*.png` after a change to the figure. The sheet's
script takes whatever a frame does not move from the first frame, so that a still body does not crawl with the
render's grain, and lets the lamp and the eyes spill a little light.

The terrain behind it is the bridge that is walked about, by `shell`, `desk` and `outside` of `bridge_room.py`, without
the middle pot of the sill, which would grow out of the Warden's shoulder. Harbour's sun and world are as far apart
and as large, one to the other, as the game has them, drawn as one who stands where the Warden does sees them, and
turned so that the sun is to the left of its head and the world to the right.

## The Orrow's scene (`tools/orrow.py`)

The Orrow's speaker is a person standing in its hall, not an emblem. `orrow.py` builds both: the terrain `anvil` (a
smithy hewn out of a moon: the furnace and its sparks at the left, a crucible on its chain, the heap of guns brought to
be melted, a runnel of slag to the moulds, the cold tunnel to the moon's face at the right, and the anvil in front)
and the smith who stands at the anvil, seen from the hips up, the body turned a little and the head looking back.

- **The body.** Not a human's: the head hangs low and forward under a hump of lapped plates; the brow is rows of
  scutes over hooded eyes with bar pupils; the lower face is two mandible shields of three lames that part as it
  speaks, with a short ringed tusk at the foot of each (one broken and capped) and tallies scored into one shield; the
  forearms are heavier than the upper arms and carry a row of scutes; the hands have three fingers and a thumb. The
  hide is slag-grey scales, sooty in the seams, with the body's heat showing in patches of them.
- **What it wears and holds.** A singed, patched leather apron with straps and a belt; three riveted iron lames on each
  shoulder; two strands of debt tokens across the chest (coins, bars, squares and rings of four metals, a knot at
  each); a beard of tally cords; a bracer; a hammer under one hand on the anvil, and a knotted tally cord wound on
  the other wrist, the hand that talks.
- **Light.** The hall's own: the furnace from behind at the left, the tunnel's cold lamp from the right, a glow from
  over the hump and a low fill from the front so that the face is read. The terrain is rendered with the smith
  standing in it and unseen, so its shadow lies on the anvil and the floor; each frame is rendered with the hall
  unseen and is clear wherever the hall shows or stands in front (the anvil hides the legs).
- **Frames** (`FRAMES` in `orrow.py`, in the sheet's order): 0 `idle`, 1 `breath`, 2 `speak`, 3 `speak_wide` (the
  shields apart, the hand open), 4 `scorn` (the head turned away, the hand waved off), 5 `nod` (the head bowed, the
  fist on the chest: an oath, or grudging respect), 6 `count` (a finger raised over the tally cord: bargaining),
  7 `wronged` (leaning over the anvil with a fist on it, the brow down, the seams hot). `LOOP` goes through 0 to 6 and
  leaves 7 in the sheet unused. `speaker_sprites.py` reads the loop and the pace from `orrow.py`, as it does from
  `vellid.py` and `sesh.py`: 2, 3, 4 and 6 (the jaw open) are the smith's `talk`, 0, 1 and 5 its `idle`.
- No colour of the two cycled runs is in a frame, so the smith does not flicker when the fire's colours turn.

## The Vellid's scene (`tools/vellid.py`)

The Vellid's speaker is a keeper of the archive at its reading desk, not a paper emblem. `vellid.py` builds both: the
terrain `lectern` (the stacks: cases standing across the hall with their ends to the aisle, every shelf filled cell by
cell with scrolls seen end on, books and boxes; a railed gallery along the ends of the cases, ladders, ribs over the
aisle, paper lanterns on cords, a runner down the floor, an instrument of brass rings, a cart of scrolls, and at the
far end the tall slit of a window with the dust's cold light and motes in it; in front, the desk) and the keeper who
stands at the desk, seen from the waist up, the body turned a little and the head looking back.

- **The body.** A moth grown to a person's height and set upright: a furred head between two great faceted eyes, a
  dark crest, combed antennae that prick up, lie back or go one each way, two furred palps that hang over a dark
  mouth and part over a coiled tongue when it speaks, a ruff of pale locks laid row over row round the neck and down
  the chest, and four thin arms with spurred forearms and hands of three long clawed fingers and a thumb. The wings
  hang from the back like a mantle, barred, scalloped and eyed (the colours are painted point by point on the mesh),
  veined, and thin enough for the window's light to come through.
- **What it wears and holds.** A keeper's tabard with short sleeves bound in gold; a brass gorget with a lens set in
  it; sealed slips (written paper under a disc of wax) hung from the gorget; a stole down each side of the chest
  whose rows of studs count one to eight, for the clauses it speaks in; a twice-wound cord for a belt. The lower hands
  work: one lies on the ledger's page, the other holds a stylus. The upper hands talk, and one keeps a reading glass
  on a chain.
- **The desk.** Part of the terrain, so that it hides the keeper below the waist: a sloped top on carved ends, with
  the open ledger, a tide chart half unrolled with dividers on it, ink, styluses, a seal and its wax, marked books,
  an hourglass and a shaded lamp.
- **Light.** The desk lamp from below at the left, the window's cold light from behind (through the wings), a
  lantern's over the other shoulder, and a low fill from the front. As in the Orrow's scene, the terrain is rendered
  with the keeper standing in it unseen, and each frame with the hall unseen and holding out what stands before it.
- **Frames** (`FRAMES` in `vellid.py`, in the sheet's order): 0 `idle`, 1 `breath` (the wings and antennae raised a
  little), 2 `speak` (one finger raised: the first clause), 3 `speak_wide` (two fingers, the palps wide, the tongue
  down), 4 `read` (the head bent to the ledger, the glass at its eye, the stylus moved along the line), 5 `bow` (bent
  forward, both upper hands on the breast, the antennae laid back), 6 `offer` (both upper hands open: its terms),
  7 `affront` (drawn up and back, the wings wide open, the palms out, the antennae flat), 8 `listen` (the head tilted,
  a hand at the chin, one antenna up). `LOOP` goes through all but 7, which stays in the sheet for a state the talk
  may name. 2, 3, 4 and 6 (the jaw open) are the keeper's `talk`, 0, 1, 5 and 8 its `idle`.
- No colour of the two cycled runs is in a frame, so the keeper does not flicker when the lanterns' colours turn.
- `pictures.py` takes some of the colour out of the brightest parts of the keeper's frames and the Sesh rider's
  (`calm` in `SPEAKERS`), so that pale fur or skin under a warm lamp stays on its own ramp and is not written in the
  lamps' yellows.

## The Sesh's scene (`tools/sesh.py`)

The Sesh's speaker is a rider sitting in its tent, not an emblem. `sesh.py` builds both: the terrain `shepherd` (a
herders' tent of bone hoops, lashed purlins and patched cloth panels, some rolled back to the dust; masts with
lanterns, guy ropes and strings of pennants; a rack of crooks, crates of parts taken in toll, cushions, nets of ice,
bead curtains, coiled wake lines; the door's flaps tied open on the comet and its tail; the gaming drum in front with
cup, knucklebones, tokens, a shard of ice and a part) and the rider behind the drum, seen from the waist up.

The tent is open to the dust but not to the void. The Sesh hold their air with a field, not with walls, and wall
themselves off no more than they must: the field lies over the tent's hoops (`tent_field`), a faint cold sheen seen
only where the cloth is rolled back and across the open door, with a line of its light round the last hoop, written
in the cool cycled run so that it runs when the colours are turned. The same field (`field_mat`, `of_field`) is the
dome over the riders' place in the skiff's well (`cabins.py`). A part of the field throws no shadow, is left out of
the shimmer picture where it is only a film, and cuts nothing out of the rider's frames.

- **The body.** A swimmer's: a long banded neck carried in a curve; a flat wedge head whose whole muzzle opens, with
  teeth, upturned mouth corners, gold slit-pupilled eyes under lids and a barbel at each lip; a fan of spines across
  the skull and a frill at each cheek, raised or laid back by mood; a mane of kelp fronds with beads of light from
  skull, nape and shoulders; mottled sea-green skin, pale on the throat and the belly's plates; long arms with a
  forearm fin, three webbed fingers and a thumb.
- **What it wears and holds.** A crossed harness through a brass ring, a strand of winnings (tokens, ice beads, a
  coil, a gear), a sash, a short cape of patched sailcloth, bracelets; a herder's crook with a lantern in one hand;
  the other hand talks and throws the bones.
- **Light.** A warm lantern key from the front right, the comet's cold light from behind at the left, a glow from
  above and low front fills. The terrain is rendered with the rider unseen but casting its shadow; each frame is clear
  wherever the tent shows or the drum stands in front.
- **Frames** (`FRAMES` in `sesh.py`, in the sheet's order): 0 `idle`, 1 `breath`, 2 `speak`, 3 `grin`, 4 `toss` (the
  knucklebones in the air over the open hand), 5 `toll` (leaning in, the cupped hand held out), 6 `laugh` (the head
  thrown back, crest and frills flared), 7 `sly` (leaning low, one eye winked, the hand under the chin), 8 `sulk`
  (the head turned away, the crest flat). `LOOP` goes through 0 to 7 and leaves 8 in the sheet for a state the talk
  may name. 2 to 7 (the jaw open) are the rider's `talk`, 0 and 1 its `idle`.
- Nothing on the rider is of the two cycled runs, so it does not flicker when the lanterns' and the comet's colours
  turn.

## The ships from inside (`tools/cabins.py`, `scenes/2d/<people>_ship.png` and `.json`)

A conversation on the translator is a remote call, not a meeting in person, and the scene is what the translator screen
shows of the caller's end. That has two kinds of backdrop. Planet side, when a system's inhabitants call, it is the
people's hall (`scenes/2d/lectern`, `anvil`, `shepherd`), and trade happens only there. In ship, when the tug is hailed
in open space between systems or by a ship in a meeting, it is the caller's ship, as seen on the translator screen:
the speaker in its own cabin. The three peoples met on a journey each have one: `scenes/2d/vellid_ship`,
`scenes/2d/orrow_ship`, `scenes/2d/sesh_ship`. Nothing in them is the tug's or the player's: no place is shown that the
player has gone to, and what stands in front is the speaker's own (its desk, its anvil, its drum).

**They are staged for the in-ship hail: the game does not draw them yet.** No conversation names them
(`dialog/conversations.json` gives each species one terrain, its hall), and nothing else reads them.

Each is a second terrain for the speaker its people already has, and nothing but a terrain: 1920 x 820, opaque, on
the shared palette, its lights written in the two cycled runs, with a record of kind `terrain` whose `space`, `at`,
`size` and `turns` are the hall's (it has no `system`, being nowhere). The speaker's sheet, its place (`at` of
`scenes/2d/<speaker>.json`) and the layout are untouched, so the conversation's layout serves both. For the speaker to
lie on it as it lies on its hall, `cabins.py` keeps what the frames were rendered against: the same eye, the same
lamps on the speaker from the same sides, and the same thing standing before the speaker, built by the speaker's own
file (`vellid.desk`, `orrow.anvil_block`, `sesh.drum`), since the frames are clear exactly where that thing hides the
body. The speaker stands in the ship unseen while it is rendered, so its shadow is on the deck.

What is in each is what the ship's model shows (`tools/ships.py`, `tools/models.md`), seen from inside, in the
model's colours:

| Scene | The ship | What is seen |
|---|---|---|
| `vellid_ship` | the kite, a folded-paper moth | the cabin in the body: dark ribs with folded paper between them in the body's alternating bands, pale veins along it, a planked deck with a runner; at the end a bulkhead with a round port ribbed like a lantern, the dust and stars through it and its cold light behind the keeper; the archive's red seal (the one on the sail) each side of the port; a courier's load in pigeonholes down both sides (scrolls end on, some sealed, books, slips), chart tubes and books on top; paper lanterns on cords, strings of sealed slips along the veins, an instrument of brass rings, a tub of rolled charts; the reading desk in front |
| `orrow_ship` | the hammer, forged and eight-sided | the citadel on the head: upright sides of riveted plate that lean in to a flat crown, iron frames with gussets, a plated deck; at the end the bulkhead with the citadel's slit under its hood, barred, the dust through it and its cold light; at the left the fire, an iron face with a grated mouth (no eyes are cut in it), and its stack up through the crown, sparks, a tub of slag; at the right dials, a rack of tools, pigs of iron; caged embers on the frames, pipes along the crown with a horn to speak into and a valve wheel, a hatch with its wheel, chains with hooks; the anvil in front |
| `sesh_ship` | the skiff, a canoe under two sails | the open well of the canoe, looking aft: lapped strakes on ribs of comet-bone, the gold strake at the gunwale, bottom boards with a rug; the two masts stepped either side and the foot of each battened sail, raked back and leaning out in a V, with the dust and stars between and above; the lump of comet ice lashed down aft under its strap of kelp; a float on arched struts with a web of sailcloth each side, over the gunwales; a line of pennants from mast to mast with two nets of ice, crates of toll, cushions, a lantern on a crook, coiled wake lines, kelp over the gunwales and from the booms; the gaming drum in front. No cabin and no wall: the riders' air is held by the field, a faint dome over their place from gunwale to gunwale across the keel and no further (the masts, the ice and the stern lie outside it), seen from inside as a thin sheen and its ribs of light, a hoop where it comes down across the keel behind the rider, a hoop by the rider and a ridge along the top, which run in the cool cycled colours |

Remade with `rooms.py -- vellid_ship,orrow_ship,sesh_ship tools/build` and `pictures.py tools/build . vellid_ship
orrow_ship sesh_ship`, then `pictures_ledger.py`. `rooms.py` gives each scene the seed that is the sum of its
name's bytes, and each builder draws its random numbers from a seed of its own. `preview_pictures.py` writes
`contact_ships.png`: each people aboard its ship beside the same people in its hall. The test `long_ebb_talk`
holds each ship's terrain to its hall's size, place and turned colours.

Two renders of one scene are not the same to the pixel (some two thousand of a ship's pixels fall on the other
side of the dither), so a small change to a ship is laid into the picture that is kept and the rest of that
picture is left as it was. The hammer's fire had two slit eyes of fire over its mouth; they were taken out of
`citadel_fire`, and `scenes/2d/orrow_ship.png` is the picture as it was with the new render laid in over the two eyes
and the left eye's glint on the strut beside it (x 271 to 541, y 257 to 352; 3638 pixels differ).

## Where the wells are (`tools/places.py`, copied into `pictures/sheets.cuts.json` as `places`)

The panels are reliefs whose wells are sunk exactly where the layouts put things, and the picture tools then make
each well plain black (entry 1) so that what is drawn there is read against one colour. Layout records should take
these rectangles from `places`. Choices made where the design left room:

- **Seen from the seat** (`tools/cockpit_art.py`). The cockpit, the hornet's panel and the frame are not flat reliefs
  but rooms seen through a camera whose vanishing point is the middle of the view (of the window, for the frame), 600
  pixels from the eye: pillars, coaming, pods and the embrasure's walls recede towards it, and the hornet's grips
  stand nearer the eye than its dash. A place keeps its rectangle all the same: its well is sunk along
  the lines of sight through the rectangle, so its floor is seen exactly there at whatever depth, and its walls show
  only outside it, on the sides away from the vanishing point. The cockpit goes further: every housing's outline,
  chamfer and well is laid out on the screen and given a depth, so that the depths light and shade the room and
  nothing of it moves off its place. The game clears the whole view each frame and draws
  space into it, so nothing of the room may stand in the view and nothing can be painted on its glass: these two are
  rendered with a clear background, `pictures.py` refuses a render in which anything shows inside the view or the
  room is open outside it, and the glass is shown by its dark edge and seal, just outside the view. The rooms are lit
  by a cabin lamp over the seat, the star's light through the glass (which catches the tops of things) and the
  instruments' own glow from below.

- **Cockpit.** The view's window `[64, 12, 832, 330]` is clear (entry 0) and a sharp rectangle: the room has 12
  rows over it and 64 units either side, and everything shaped is in those. The canopy is a dark seal round the glass,
  a painted reveal that slopes from it out towards the seat, and over the reveal a gunmetal frame whose pillars are
  waisted (wide under the brow, narrowest at row 190, wide again at the foot) and turn into the brow through a
  rounded corner that passes outside the view's own corner; the cabin lamp, caged, is in the middle of the brow with
  a row of vents either side, a copper conduit and a cable run up each pillar under three clamps and away over the
  corner, the reveal carries hazard marks at the waist, and each pillar ends in a foot that turns into the dash.
  Under the view is one console: a stitched, padded coaming in segments along its top edge; a stepped housing with
  the strip for the lines `[150, 354, 660, 20]` and under it the hull bar's well `[300, 380, 360, 7]`; the two
  screens `[200, 398, 200, 120]` (the target) and `[560, 398, 200, 120]` (the radar) in cast housings with cut
  corners, a lit line round each well and a shield over it; between them a cluster that narrows to its foot, with
  five lamps (the first four are the window lamps: `pictures.py` paints their glass dark over the render, round,
  where `places.INDICATOR_LAMPS` and `LAMP_PIECES` say, and the layout lights one; `pictures.py --lamps .` paints
  them on the picture as it stands), the twenty keys the ship's lights are painted on, six switches and the craft's well; left of the
  target's screen a painted panel with round seats for the star compass (64 across) and the two gauges (36), and
  the plate's well between them; right of the radar a painted panel with a well for the four bars and one for the
  three craft, four lamps and, at the panel's foot, a third well as wide as the bars' two for the
  number of the hull `[778, 504, 76, 17]` (the word HULL over it, half way up from it to the craft's well, is
  painted on the picture by `pictures.py`, sharp, where `places.HULL_LABEL` says; the game writes the number in the
  well's middle); and at
  the ends two reinforced housings, strapped at head and
  foot: the left with the speed's well at x 28 and the tank's at x 60 (28 wide, with room for its line at x 86),
  the right with the lance's meter `[888, 380, 24, 120]` and the power bar `[918, 380, 18, 120]`. There is no stick
  and no throttle lever: the tug is flown from the keys, and the speed is read from its column and its gauge. The
  paint and the gunmetal are worn to bare metal where a surface turns (a housing's edges, a well's mouth) and in a
  few chips. `pictures.py` makes every well and seat plain black, draws the meter in red segments (no black among
  them: the game lights black there), and draws the two moving pieces inside the view, where the game cuts them
  from and clears before anything is shown: the speed's lit column from `[72, 210]` (24 x 120) and the tank's bar
  from `[100, 210]` (12 wide). So the picture shows no still copy of either.
- **Hornet panel.** View 330 rows, with a ribbed coaming falling away under it; radar `[430, 424]`, hooded in the
  dash's hump; the gauges' room `[720, 420, 100, 80]`; the three pieces (charge, speed, hull: 30 x 72) lie under
  the radar's field at x 432, 464 and 496, y 426; `piece_base` 496; the system's name at `[130, 452, 200, 16]`;
  a grip in each lower corner.
- **Trade.** Lists `[40, 96, 260, 306]` and `[660, 96, 260, 306]`, nine rows of 34; the pans `[330, 110, 140,
  270]` and `[490, 110, 140, 270]`; the value bar `[330, 400, 300, 16]`; five buttons from x 150, 130 apart, at
  y 456; arrows 28 x 20 over and under each list at x 156 and x 776, y 70 and y 408; caption `[280, 506, 400,
  20]`; the title's bed `[280, 14, 400, 56]`.
- **Engine room.** One machine seen from above (`tools/machines.py`), not five cabinets. The drive is a cast ring
  about `[182, 226]`: eight coil cradles at radius 112, the first 22.5 degrees clockwise from straight up, each fed
  by a lit conduit from the reactor hub; the eight lights of 16 x 16 ring the hub at radius 64, so the one that is
  lit chases round it. The cell bank stands beside it: four sockets in a column at x 380 from y 130, 48 apart. The
  lance is a bench along the top: six carriages on two rails at y 36 from x 470, 62 apart, breech aft and muzzle
  forward. The screens are six housings at the corners of a six-sided frame about `[590, 262]`, radius 80, and
  the eyes four mounts on a gimbal about `[795, 262]`, radius 50. A socket is 40 x 40; the wells of the drive, the
  screens and the eyes are discs of radius 21 about the socket's middle (`socket_round`), the others square. Ten
  spare cells of 40 x 32 at x 890 from y 60, 36 apart. The room is rendered 5 per cent larger than its sheet of
  places (`ROOM_ZOOM` and `ROOM_ORIGIN` in `places.py`; `room_px` gives where a place is in the 1920 x 1080 picture),
  so the machines take the room that a small bed leaves; the parts' 80 x 80 pictures are set in the middle of their
  (84 pixel) wells. The tip's bed is `[44, 443, 840, 60]`: the part's name and two lines of its words (`tip` in
  `places.py`, in pixels), no larger than that; `tools/layouts.py` writes the `tip` record and each column's words
  from `words/screens.json` (`names.about`). `zones` are the boxes in which the pointer names a bay.
  Under the cell bank is the gauge of the hull (`ROOM_HULL` in `places.py`: its bed, `[367, 368, 66, 50]` in the
  sheet's units, 139 x 105 pixels at 711, 773 of the picture, its middle under the cell
  bank's). `machines.py` builds a cast case round the bed, bolted to the deck; the line from the bank's foot comes down
  into the case's head, and is the only line that comes to the case. `pictures.py` makes the bed black, and the game
  draws the gauge in it
  (`hull` of `layouts/engine_room.json`, written by `tools/layouts.py` from `room_hull()`): a row of ten lamps, 117
  pixels across and 34 high, and under it the number with a `%` in the room's large letters; a frame two pixels
  wide just inside the bed. The lamps are green (`go` 5), the unlit ones dark steel; at 30 and under the lit lamps,
  the number and the frame are red (`stop` 4), and at 0 no lamp is lit; pointed at, the frame is the pointer's
  yellow, and while a click would mend the hull it is the green of a thing chosen. Everything of the gauge follows
  from the bed, so moving `ROOM_HULL` (and rendering the room again) moves it whole; the pipe is told where it
  is by `plumbing()`. A repaint must leave the bed dark and clear, and as large.
  The three vent fans turn (`ROOM_FANS` in `places.py`: two of bore 30 and 28 in the after corners, at `[60, 58]`
  and `[60, 392]`, and one of 16 by the eyes at `[846, 152]`). `room_back.png` has them standing; `room_fans.png`
  has each one's disc again with its five blades a step further round, enough pictures to take a blade to where the
  next was, after which the fan looks as it did: 12, 14 and 9 of them (`ROOM_FAN_TURNS`, with the ticks each is
  shown, the picture it starts at and which way it goes; the second fan goes the other way). At 70 ticks a second a
  blade passes in 0.34, 0.4 and 0.26 seconds, a whole turn in 1.7, 2.0 and 1.3: an easy pace, and no two in step.
  `rooms.py -- room_fans` builds the room once more with the room's own seed and renders only the fans' parts of it
  with the blades turned, so the guard, the hub and the shroud stand still and the light is the room's;
  `pictures.py` cuts each picture to the disc inside the shroud (a pixel short of the bore), so nothing else of the
  room is ever drawn over, and finds its colours as the room's are found. `tools/layouts.py` writes them as `fans`
  of `layouts/engine_room.json`. A repaint of a fan must keep it inside that disc and clear of every socket.
  The three vent fans turn (`ROOM_FANS` in `places.py`: two of bore 30 and 28 in the after corners, at `[60, 58]`
  and `[60, 392]`, and one of 16 by the eyes at `[846, 152]`). `room_back.png` has them standing; `room_fans.png`
  has each one's disc again with its five blades a step further round, enough pictures to take a blade to where the
  next was, after which the fan looks as it did: 12, 14 and 9 of them (`ROOM_FAN_TURNS`, with the ticks each is
  shown, the picture it starts at and which way it goes; the second fan goes the other way). At 70 ticks a second a
  blade passes in 0.34, 0.4 and 0.26 seconds, a whole turn in 1.7, 2.0 and 1.3: an easy pace, and no two in step.
  `rooms.py -- room_fans` builds the room once more with the room's own seed and renders only the fans' parts of it
  with the blades turned, so the guard, the hub and the shroud stand still and the light is the room's;
  `pictures.py` cuts each picture to the disc inside the shroud (a pixel short of the bore), so nothing else of the
  room is ever drawn over, and finds its colours as the room's are found. `tools/layouts.py` writes them as `fans`
  of `layouts/engine_room.json`. A repaint of a fan must keep it inside that disc and clear of every socket.
- **Window pages.** The window `[180, 80, 600, 380]` is plain black inside its frame.
- **Star chart** (`CHART`, in 1920 x 1080 units; `tools/chart_table.py`). The table is rendered by `rooms.py`
  (`chart_table`), and `pictures.py` then draws the dust under its glass and the legend's card. After a change to the
  legend's words, a sun's colour or the dust, `python3 tools/chart_table.py .` draws those again on the picture that is
  there (`--check` tells whether it is as written), with no render. The glass is the chart's view `[64, 104, 1432, 836]`.
  The game draws the systems over it in three dimensions and turns them, so nothing of the map is painted: only dim dust
  (`DUST_LIGHT`), and none in the lower left corner; the stars behind the map are the game's own. How the systems look and turn is `content/star_map.json`. The game writes over the
  table too: each system's name `name_rise` above its sun, a mark of `box_half` round the chosen one, the heading in
  `title`, the chosen system's name in `bar`, the fuel in the two wells of `fuel`, the keys in `help`; those wells are
  plain black. The legend `[1544, 120, 328, 420]` is part of the picture: each people, and `Uninhabited`, with the balls of the
  suns it holds (`clusters/1.json`) in the colours of `content/star_map.json`, in the body font and the game's own words
  (`species_names`, and `unheld` of `system_page`, in `content/screen_words.json`). A game's layout test checks that every
  system stays inside the glass as the map turns and that nothing is written outside the wells.
- **Window pages.** The window `[180, 80, 600, 380]` is plain black: the floor of an embrasure whose four walls
  recede to it from a painted rim on the bulkhead.
- **Conversation.** A speaker's frame is 320 x 320 units at `[320, 10]` of the scene.

## The sheets (`pictures/sheets.cuts.json`)

`sheets.<name>.cuts` gives every piece by name as `[x, y, width, height]`; `order` (or `items`) the order to number
them in. Sheets of the 1920 x 1080 screens are in pixels of that screen; the cockpit's sheet and the stars and
planets are in 960 x 540 units.

- `trade_sheet` (1024 x 640): the 21 items at 96 x 96, in the order of the design's table (`items`, with
  `item_names`); `button`, `marked_button`, `blinked_button` (192 x 72); four arrows (56 x 40); `marker`; `bar`.
  The design's layout speaks of 23 icons; the game has 21 items, so there are 21.
  An item added without a picture of its own has the plain module's, `unpictured` (below), unless
  `tools/trade_pictures.json` names another item whose picture it borrows, by the two items' ids;
  `tools/layouts.py` reads it, and the studio writes it.
- `room_parts` (800 x 640): the nine parts at 80 x 80, the five that move (spin coil, thrust bell, lance emitter,
  lance lens, cell stack) as `.still`, `.f0`, `.f1`, `.f2` (`lists`), the four that do not as one picture
  (`fixed`); ten spares at 80 x 64 (`spares`: the nine parts, then plating); `light_off`, `light_on`. A part on
  the board is drawn on the seat of its kind of socket (a cradle, a rack's saddle, a six-sided pad, a tray, a
  gimbal's ring), so a fitted socket shows its mounting and an empty one only its well; a spare has no seat.
- The engine room's pictures of a part broken (a socket whose part a hit knocked out shows that part wrecked on its
  seat, in place of the outline `ghost.<part>`): nine cuts of `room_parts`, 80 x 80 each, `broken.<part>`, in a row
  of their own under the row of what is held, after every other cut; `broken` names each part's. `tools/broken_art.py`
  makes them from the part's own picture on the sheet (its still one): pieces broken off along ragged lines, turned
  and shifted, a chunk knocked out and left lying, cracks with a little heat in them, soot, and everything that was
  lit dead, the seat darkened with it; its `WRECKS` says where each part breaks. A repaint must keep each wreck
  told from its part whole at the size of a socket, and told as which part it is. `tools/layouts.py` gives each
  socket's place of `layouts/engine_room.json` its `broken`, one for each part the socket takes. Plating has no
  socket, and a loose spare is only a count, so neither has one.
- The two minds that go in the eyes' sockets with the Ebb clock and the range eye, the gunner (`gun_mind`) and the
  wingman (`wing_mind`), are rendered by `tools/icons.py` as the other parts are: the gunner is a gunsight, a dark
  drum with a steel rim round a green glass and the crosshairs lit on it (four hairs that run out past the rim, a
  ring and the dot); the wingman is the hornet's own shape seen from over it, nose up, lit yellow on a dark slate
  in a painted case, the shape taken from `models/hornet.glb` and laid flat. `tools/mind_art.py` makes the room's
  pictures of them by the same steps as the other parts' and lays them where the sheets had room, moving no other
  cut: on `room_parts`, in the third row after the range eye, `gun_mind` and `wing_mind` (80 x 80, on the gimbal's
  seat; `fixed`: a mind does not move), `spare.gun_mind` and `spare.wing_mind` (80 x 64, for the rack), and their
  wrecks `broken.gun_mind` and `broken.wing_mind` (`tools/broken_art.py`, whose `WRECKS` has the two); on
  `room_marks`, `ghost.gun_mind` (the dim shape of an empty socket, with the edge of the hairs) and
  `ghost.wing_mind` (the outline of the hornet alone, taken from `models/hornet.glb` and posed as it is on the wingman's
  own picture: laid flat, nose up and seen by `icons.py`'s camera, so it is tilted the same way, 1.45 times as large as
  there, about 48 pixels across; drawn as the other parts' ghosts are, with no case round it) in a column right of
  the older cuts; on `trade_sheet`, after the other items, `gun_mind` and `wing_mind` (96 x 96, its `trade()`). `mind_art.py --check` makes the wingman's ghost
  again and compares it with the sheet.
  `tools/layouts.py` finds all of these by name, as it finds every part's.
- What has no picture of its own (a part or goods added to the game and not drawn yet) is shown by a plain
  picture in one of four outlines, `unpictured.round`, `.square` (the usual one), `.octagon` and `.hexagon`: a sealed
  steel module between two dark end plates, with a blank label, rendered by `tools/icons.py` as the other parts
  are. The item's `outline` in `rules/items.json` says which it has. `tools/unpictured_art.py` lays them where nothing
  else moves: on `room_parts`, in two rows under every other cut, `unpictured.<outline>` (80 x 80, with no seat and
  clear round it, no farther than 38 from the middle, so that a socket of any kind is seen round it; nothing on it moves),
  `spare.unpictured.<outline>` (80 x 64, for the rack) and the wrecks `broken.unpictured.<outline>`
  (`tools/broken_art.py`), and on `trade_sheet`, `unpictured.<outline>` (96 x 96, not one of `items`). `tools/layouts.py` names them as the `unpictured` of
  `layouts/engine_room.json` and of `layouts/trade.json`. A repaint must keep it told from every real part, and
  saying nothing of what the thing does.
- `room_marks` (624 x 368): `ghost.<part>` for each of the nine (the outline of an empty socket), `knocked_out`,
  `lit` and `hit` (80 x 80); under them the sockets' coloured outlines.
- The engine room's sockets are outlined in the colour of the one kind of part each is for: eleven cuts of
  `room_marks`, 104 x 104 each, `outline.<part>` (`outlines` names each kind's), in two rows of their own under
  every other cut. `tools/outline_art.py` paints them: a band round the well, outside the part's 80 x 80 picture
  (a ring 44 to 51 pixels from the middle of a round well, a square frame 42.5 to 49.5 from the middle of a square
  one), five pixels of the colour between two dark lines, lit from the top left; clear everywhere else. Only the
  outline is coloured: no part, seat, cell of the rack or piece of the room. Its `COLOURS` gives each kind an entry
  of the palette:

  | Part | Colour | Ramp, step | Entry | RGB |
  |---|---|---|---|---|
  | spin coil | cyan | `signal` 13 | 173 | 139, 222, 223 |
  | thrust bell | pink | `dust` 13 | 62 | 211, 158, 202 |
  | lance emitter | blue | `warden` 11 | 155 | 101, 138, 197 |
  | lance lens | white | `grey` 15 | 16 | 250, 250, 246 |
  | fore screen | sea green | `sesh` 12 | 140 | 114, 189, 153 |
  | aft screen | violet | `dust` 10 | 59 | 149, 105, 167 |
  | cell stack | pale green | `go` 6 | 214 | 147, 231, 139 |
  | Ebb clock (`star_compass`) | cream | `glow` 29 | 93 | 255, 239, 180 |
  | range eye | salmon | `stop` 7 | 223 | 255, 170, 150 |
  | gunner (`gun_mind`) | sky blue | `warden` 14 | 158 | 153, 190, 237 |
  | wingman (`wing_mind`) | teal | `signal` 9 | 169 | 38, 157, 170 |

  They are chosen to be told apart where two kinds stand side by side (coil and bell, fore and aft, the four of
  the eyes, emitters beside lenses), to stand out from the room's steel, brass and lit lines, and to keep clear of
  the room's own marks: the pointer's yellow (`mark`), the green of a part chosen in the rack (`go` 4) and the red
  of harm (`stop` 4). The tool measures it (`--colours`; Oklab with hue weighed as `quantise.py` weighs it) and will
  not lay outlines of which two are nearer than 0.11, or one nearer a mark than 0.15; the nearest two now are the
  lens's white and the clock's cream (0.12), which are a square frame on the lance and a ring on the eyes.
  `ROOM_KINDS` in `places.py` says which kind each socket is for (coil and bell by turns round the drive, fore and
  aft by turns round the screens, three emitters aft of three lenses, four cells, and on the eyes the range eye at
  the top, the gunner right, the Ebb clock at the bottom, the wingman left); `tools/layouts.py` gives each socket's
  place of `layouts/engine_room.json` its `outline`, and where `rules/ship.json` gives a socket one part only it
  holds the table to the rules.
- The engine room's pictures of what is held that has no socket and no spare part's picture (they stand in the rack
  down the right, after the spares): eleven cuts of `room_parts`, 64 x 64 each, `held.<item>`, in a row of their own
  under the lamps' row, after every other cut. `tools/held_art.py` makes them from pictures there already are: a traded thing has the trade sheet's
  picture of it brought down to fit, and the three loans have the drawings of `tools/keepsake_art.py` at twice their
  size. That tool also draws the loans' 28 x 28 cuts (`keepsake.<item>`), which the room does not show any more.
  Each `HELD` entry of `tools/layouts.py` is a slot of `keepsakes` in `layouts/engine_room.json` with `count`, and
  `rack` there places them with the spares; `spare_count` writes how many of a spare part its cell holds.
- `talk_buttons` (640 x 320): `button`, `button_lit` (600 x 48), `small_button`, `small_button_lit` (288 x 48),
  `scroll_up`, `scroll_down` and their `_lit` (56 x 64); `colours` names the entries a lit place may flash.
- `cockpit_sheet` (128 x 64): `bracket` (32 x 32), `lance_ready`, `lance_charging` (36 x 60: a lens behind its
  bars, shaded to its rim), four lamps, `cross`. The gauges' pieces in the two panels are shaded as lit tubes.
- `stars_sheet` (1120 x 160): the seven suns in the cluster's order, 160 x 160 each. `planets_sheet` (960 x 320):
  twelve planets, 160 x 160 each.

`palette` in the same file suggests entries for text, the mark and its alternate, shadows and the glow range.

## The dials (`tools/compass.py`, `pictures/compass_sheet.png`, `pictures/compass.cuts.json`)

The big dial of the tug's cockpit, the Ebb clock, whose needle goes once round in the forty days (the sheet was
first made for a star compass, and keeps its name). It is drawn, not rendered:
`compass.py` paints each frame from shapes at six samples to a pixel, lit from the cabin lamp (up and to the left),
averages them and puts them on the palette, with a black line round whatever lies over the glass. Nothing in it is
left to chance and Blender is not needed, so two runs give the same bytes. The sheet (1024 x 320, in units of the
960 x 540 cockpit) is a grid of 64 x 64 frames that are laid over each other at one place: 64 needles a 64th of a
turn apart (pale gold, every one), the clock's face (a tick for each day, the numbers 0 to 40 by tens, a red zone
over the last ten days), the lamp at the top lit, a plate of 88 x 22 with a black well for words, lit and dark,
the dial's empty seat, shown when no clock is fitted, and what is kept of the compass (its dark face, its stowed
needle, its elevation bead at nine places). The same script draws the two gauges' sheet
(`pictures/gauge_sheet.png`, 288 x 144, with `pictures/gauge.cuts.json`): 24 needles of 36 x 36 that sweep three
quarters of a turn, and a face for the thrusters (a rest tick, a band from green to amber, four arrowheads) and
one for the working parts, in the same style. The clock's and the thrusters' faces are not stirred, and their
numbers and marks are set pixel by pixel, so they are clean at the cockpit's size and at twice it.
[compass.md](compass.md) gives the cuts, which frame is shown when, the order they are
laid in and the entries they name. The cockpit draws all three dials (the Ebb clock, the thrusters' dial and the working parts; compass.md says what each reads): the layout's `dials` are written from the
two records of cuts by `tools/layouts.py`.

    python3 tools/compass.py . --check                         # are the four files what the script writes
    python3 tools/compass.py . --sheet <a png>                 # every frame and state, and the dial on the cockpit
    python3 tools/check_ledger_pictures.py --compass           # the sheet against its cuts

## The fonts

`tools/strokes/base.json` is the skeleton of the 95 printable letters, drawn for this game: each glyph an advance
and strokes on a grid (baseline 0, small letters 4, capitals 6, tails -2). `tools/strokes/faces.json` says how each
font draws it: size, pen, lean, rounding. `font.py` rasterises each pixel from a grid of 4 by 4 samples into
atlases of 16 cells across, with proportional `widths`. An atlas pixel is how much of it is ink, 0 to 16 (the
atlases are palette pictures that name entries 0 to 16 of the grey ramp, so they can be looked at), and the font
records say `"soft": 1`: the game lays the shaded pixels over what is under them, so a letter has a solid inside
and soft edges at any window size. The pixels of 8 and more are the letter as it was drawn before the edges were
shaded, whole or nothing, and every width and measure is the same, so no label changes its fit (`check_fit.py` and
`check_words.py` measure the bits; `font.Font` reads them that way, and the picture of the chart, which has its
legend written into it, is made from them). `[display] soft_text = false` in `game.toml` draws the bits again,
and `smooth = true` there makes the window filter the picture where it scales it (the default window is half the
picture, and without a filter each pixel of the window would be one pixel of four, so thin strokes break). The
letters come from the strokes of this game, not from any typeface, so there is no font licence to record: the
atlases are CC0 as the rest of the directory is.

| Font | Atlas | For | Detail | Line |
|---|---|---|---|---|
| `body` 0 | `body_small.png` | screens laid out in 960 x 540 (cockpit, chart, system page, menus) | 2 | 33 pixels, 16.5 units |
| `body` 1 | `body_large.png` | screens laid out in 1920 x 1080 (trade, engine room, labels) | 1 | 35 pixels |
| `talk` 0 | `talk_vellid.png` | Vellid (species 2): a slanted flat pen | 1 | 42 |
| `talk` 1 | `talk_orrow.png` | Orrow (3): a square pen, no curves | 1 | 43 |
| `talk` 2 | `talk_sesh.png` | Sesh (4): a rippled line, leaning back | 1 | 45 |
| `talk` 3 | `talk_warden.png` | Warden (5): a plain round pen | 1 | 42 |
| `closing` 0 | `closing_text.png` | the ending's words: the Vellid's pen, who keep the record | 1 | 42 |
| `closing` 1 | `closing_title.png` | the ending's titles: the same pen, half as large again | 1 | 61 |

The talk faces are in the order of the species' numbers (face = species - 2). A font of detail 2 shown on a screen
with one pixel to a unit is drawn coarser, which is why `body` has a second entry of detail 1 for the 1920 x 1080
screens: a record there should name `body` index 1. `check_fit.py` measures the design's choices, item names,
zone names, buttons, messages and file prompts against their places.

## The rooms of the boarding walk

`tools/boarding_rooms.py` models the three rooms walked through to board the ark, with the bridge's camera, light and
measures (`bridge_room.py`), and `tools/boarding_sheets.py` makes the game's files of its renders:

    blender --background --factory-startup --python "$PWD/tools/boarding_rooms.py" -- "$PWD/tools/build/boarding" all
    python3 tools/boarding_sheets.py tools/build/boarding .
    python3 tools/boarding_sheets.py tools/build/boarding --only tug_lock .     # one room's, from its renders alone (tug_lock_up, tug_lock_hoist, tug_lock.0 to .12)
    python3 tools/boarding_sheets.py --places .     # the set files and scripts/boarding_places.lua alone; --check: they are as written

The backdrops and the sprites are in full colour, and the sprites' edges and shadows are soft.

- **A backdrop for each room** (`pictures/tug_bridge_room.png`, `tug_lock_room.png`, `ark_lock_room.png`, 1920 x 1080), its
  doors shut and without the hoist. The tug's rooms are small, so they are drawn cut open with black about them, and the
  pilot is as large as on the ark.
- **The hoist** (`sprites/boarding_hoist_tug_bridge`, `boarding_hoist_tug_lock`) is a sprite the script moves with the pilot,
  and `boarding_hoist_<room>_floor` its shadow on the deck, which fades as the hoist leaves (`going`, `away`) and comes as
  it arrives (`coming`, `here`).
- **Each door has two sprites** of thirteen pictures: `sprites/boarding_<door>` is what changes as it opens, under
  whoever walks there, and `boarding_<door>_over` the wall and the leaf, over whoever is beyond it. So the pilot shows
  through the opening alone.
- **The suit locker** of the tug's airlock room (`tools/suit_locker.py`, its place `LOCKER` in `boarding_rooms.py`) is two
  sprites and not in the room's picture: `sprites/suit_locker`, which hides who stands farther off, and
  `sprites/suit_locker_floor`, its shadow, under whoever walks there.

      blender --background --factory-startup --python "$PWD/tools/suit_locker.py" -- "$PWD/tools/build/locker" all
      python3 tools/suit_locker.py tools/build/locker .
- **The rooms the player goes about in**, `rooms/tug_cockpit.json` (the bridge) and `rooms/tug_below.json` (the airlock room),
  are written with the walk's, over the same pictures. The bridge has a sprite more (`tools/tug_cockpit.py`):
  `sprites/tug_chair`, the seat, which hides who stands beyond it.
- **The tug's windows** show what is outside: `windows` of `rooms/tug_bridge.json` and `rooms/tug_cockpit.json`, worked out
  from the room's measures by `windows()` of `boarding_rooms.py`. The same script makes the masks of their glass,
  `pictures/tug_glass_ahead.png`, `tug_glass_left.png` and `tug_glass_right.png`, and paints the glass of
  `pictures/tug_bridge_room.png` black. The views `out_*` only light the room. After `boarding_sheets.py` has written the
  room's picture, `tug_cockpit.py` is run again.

      blender --background --factory-startup --python "$PWD/tools/tug_cockpit.py" -- "$PWD/tools/build/tug_cockpit" all
      python3 tools/tug_cockpit.py tools/build/tug_cockpit .
- **The hoist's plate in the cockpit** (`places.HOIST`, `hoist_call` in `cockpit_art.py`) is part of the cockpit's picture.
  `tools/cockpit_hoist.py` renders the pillar with and without it and paints the plate alone on the picture as it stands:

      blender --background --factory-startup --python "$PWD/tools/cockpit_hoist.py" -- "$PWD/tools/build/hoist" all
      python3 tools/cockpit_hoist.py tools/build/hoist .
- `tools/boarding_clip.py` puts the same walk together as a video without the game, and `tools/boarding_plan.py` draws where
  the rooms are in the tug.

## The bridge as a room

`tools/bridge_room.py` builds the bridge as a room of `rooms/`: `pictures/bridge_room.png` (1920 x 1080) and,
with no Blender, its set file (`rooms/bridge.json`). `tools/bridge_pilots.py` renders the three pilots (`suit_a.py`, `suit_b.py`, `suit_c.py`) in the same camera
and light, and `tools/bridge_pilot_sheets.py` packs them (`sprites/bridge_pilot_1` to `_3`).

    python3 tools/harbour_world.py --page tools/build && python3 tools/system_bodies.py . tools/build harbour --suns
    blender --background --factory-startup --python "$PWD/tools/rooms.py" -- bridge_room,bridge_glass "$PWD/tools/build" --gpu
    python3 tools/pictures.py tools/build . bridge_room        # and the mask of its window's glass
    # then the picture with the world in light, which is laid into this one (tools/bridge_planet.py)
    python3 tools/bridge_room.py .          # the set file; --check: it is as written
    blender --background --factory-startup --python "$PWD/tools/bridge_pilots.py" -- A "$PWD/tools/build/pilots" frames   # and B, C
    python3 tools/bridge_pilot_sheets.py tools/build/pilots .

- **One table of measures.** Where the desk, the table, the case, the seats and the hatch stand is written once, in the
  room's own units, and the camera's sums are done in Python (`seen`). The walkable area, what may be pointed at, where
  the pilot stands to act and what hides the pilot all come from it, so a thing moved in the picture moves in the set
  file too. `scripts/bridge.lua` copies the pilot's place at the desk and the places of the Warden's rounds, which
  `--check` compares.
- **The window shows Harbour as the game has it.** `outside()`, which the bridge behind a talk (`views.py`) uses too
  (`pictures.py tools/build . bridge_hall` packs that one), takes the system's own numbers from `content/cockpit.json`
  (`harbour_from_the_ark`): the sun 25 degrees to the left of the world, how large each is, the side the world is lit
  from, how its axis leans, and how the ark lies, whose decks are level across the glass. The world is the ball of
  Harbour's page in its model's colours, the sun that of the title. They are drawn as one who stands at the near end of
  the floor sees them (`STOOD`), not as the picture's far-off eye would, for which the world is wider than a pane and
  its middle outside the window. She lies with her bow to both (`ARK_LIES` in `bodies.py`), so a window that looks
  ahead over her bow has them where they are painted: `turned_to_the_window`, which gives how the window would have to be
  turned for the sun to be at its place on the glass (`SUN_SEEN`), gives 0 degrees both ways.
- **In the game the window is not painted.** `windows` of the set file (`ark_window`) has it show what is outside the ark's
  bow as the room is entered, through the mask `pictures/bridge_glass.png`. What the picture has there, on a black sky, is
  seen only where the game cannot look out: a program that shows the picture alone. The sky's colour still lights the room.
- **People and things to one measure.** The pilot and the Warden are both 2.45 units tall, and the furniture is made for
  them: the desk is that of `warden.py` brought down to a person's height.
- **The Warden walks.** It is an actor as the pilot is, so its costume needs the same tags (`stand_`, `walk_` and `talk_`
  of s, n and e, the last mirrored) and no desk in its frames: the desk is in the room's picture, with an outline that hides who
  stands behind it. `tools/warden_body/` makes its costume, `sprites/bridge_warden`: the whole figure, the calls' too,
  with the head of `tools/warden.py` and an owl's face, tawny and spotted (`owl.py`; `FACE`, `SHAPE` and
  `COLOUR` in `figure.py` choose among those it can make), and besides the tags every costume has, `look_`, `open_` and
  `nod_`. Its walk is timed for a speed of 167 (`WARDEN_SPEED`).

      blender --background --factory-startup --python "$PWD/tools/warden_body/bridge_warden.py" -- "$PWD/tools/build/warden_body" frames
      python3 tools/warden_body/bridge_warden_sheet.py tools/build/warden_body .
- **Three pilots.** The room's pilot actor is marked `"pilot": true`, so it wears the costume of the suit chosen at a new
  game (`pilot.json`), one of `sprites/bridge_pilot_1` to `_3`, in the chosen colours. Their walks are timed for a speed
  of 290, and they turn through three views between (`turn_<from>_<to>`). The picture beside a
  sheet (`_dyes.png`) tells which pixels are of the three colours a scheme changes, each on entries of its own
  (`tools/pilot_schemes.json`), and the sheet is not meant to be drawn without a scheme.
- **The figures are in full colour, over their own soft shadows.** `tools/floor_shadow.py` renders, for each frame, what
  the figure takes of the room's light from the floor (`<frame>.shadow.png`), and `tools/full_colour.py` lays the figure
  over it once, in the sheet. The shadow is gone at an ellipse about the feet, so a sheet stays small.
- **What hides who walks** is outlined part by part (a table's top, column and foot): one outline round a thing with a
  waist takes in bare floor, which then covers them. A thing hides who stands farther off than its middle.
- **The colours.** The backdrop keeps to the palette without its grey ramp, which breaks the dark blues into blotches.
- **Two automatons work in it.** `tools/automaton_frames.py` renders them in the same camera and light and
  `tools/automaton_sheets.py` packs them: a fitter at the closed panel, and a porter who carries a part between two low
  cases (`BINS`). The porter wears a second costume while its hands are full, and the part set down is an actor of its
  own, since only actors are drawn at the room's scale. Their walk is timed for a speed of 104 (`AUTOMATON_SPEED`).

      blender --background --factory-startup --python "$PWD/tools/automaton_frames.py" -- fitter "$PWD/tools/build/automatons"   # and porter
      python3 tools/automaton_sheets.py tools/build/automatons . fitter porter
- `--gpu` renders with the graphics card; its grain differs from the processor's.

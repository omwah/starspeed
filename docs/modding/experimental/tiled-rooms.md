# Rooms drawn in Tiled

Experimental: a later version may change any of this. A [room](rooms.md)'s set file, `rooms/<name>.json`, may be
written by hand, or drawn in the [Tiled](https://www.mapeditor.org/) map editor and made from the map by the pack
tool:

    starspeed-pack room import rooms/store_room.tmj
    starspeed-pack room preview rooms/store_room.json --out store_room.png

Tiled is only the tool the room is drawn with: the game never reads a map, only the set file the import writes, and
no code of Tiled's is in starspeed (the import reads the map's JSON itself). Paint the backdrop from
[tilesets](#tiles), or put a finished picture behind the map. Draw walkable floors, holes, hotspots and
walk-behinds as shapes over the backdrop, give the objects their names and properties, export the map as JSON (a
`.tmj` file: Tiled 1.10 or later; Tiled's XML form, `.tmx`, is not read: File > Export As, JSON map files), and import
it. What a set file says is told in [rooms](rooms.md); this page tells what each layer, shape and property of a map
becomes. `starspeed-pack room preview` ([below](#the-preview)) draws what a set file says over its backdrop, to see
it without starting the game.

## A map of a room

- **The map**: orthogonal, not infinite, of any tile size; its size in pixels (`width` times `tilewidth`, `height`
  times `tileheight`) is the room's `space`, 16 to 4096 each way. **A pixel of the map is a unit of the room.** Small
  tiles (8 by 8) make the grid easy to snap to.
- **The backdrop**: an image layer whose picture is a PNG of the pack's `pictures/` folder (`../pictures/hall.png`
  from `rooms/`), in [full colour](#full-colour) or a palette picture on the game's
  palette ([drawing](drawing.md)); its name is the set file's `backdrop`. Or, with no image layer, the map's property `backdrop` names it (a picture the import does not read).
  Or **tile layers**, which the import draws into that picture ([tiles](#tiles)).
- **Object layers**, each known by its name (one of each at most):

| Layer | Its objects | Become |
|---|---|---|
| `objects` | rectangles and polygons (an area: a hotspot, or the area of a sprite object), points and tile objects (a sprite's place) | `objects` |
| `actors` | points (where the actor's feet are) and tile objects | `actors` |
| `entries` | points | `entries` |
| `walkable` | polygons and rectangles: each a walkable area's outline; those of the class `hole` its holes | `walkable` |
| `walk_behinds` | polygons and rectangles, each with the property `baseline` | `walk_behinds` |
| `lamps` | points (where the light comes from) | `lamps` |
| `marks` | points that other objects' `walk_to` and `at` name (by Tiled's object reference) | nothing of their own |

The objects of each layer are written in the layer's order (Tiled's order of them, bottom to top in its list).

### Tiles

The game shows one picture behind a room. A map's tile layers are drawn into that picture by the import, with an image
layer's picture among them if the map has one, the lowest layer first: `pictures/<map's name>.png`, or the name the
map's property `backdrop` gives. So a room can be painted tile by tile in Tiled, saved, and imported again:

    starspeed-pack room import rooms/shop.tmj      # writes rooms/shop.json and pictures/shop.png

- **Tilesets**: any number, each in the map or in a file of its own, a `.tsj` or a `.tsx` (the XML that Tiled saves by
  default). A tileset is one picture cut into tiles, with Tiled's Margin and Spacing, or a collection of single
  pictures. A tileset no tile is taken from is not read, nor is a picture of a collection that no cell shows. Pictures are
  PNG files.
- **Where they lie**: in the pack, best in `rooms/tiles/`, and the map names them by a path from its own folder. A file
  outside the pack, or one named by its whole path (`/home/...`), is refused, as nobody else has it there.
- **Colours**: a tileset's picture may be full colour, as most art comes, and the backdrop is drawn in
  [full colour](#full-colour), which keeps every one. Or it is drawn [on the game's palette](#on-the-palette): then a
  palette picture on that palette is drawn as it is, its entry 0 clear, and in any other each pixel takes the nearest colour among entries 1 to 239 of the
  game's palette, and a pixel less than half opaque is clear, as [`starspeed-pack picture`](pack-tool.md#picture) does it;
  the import says so. Keep the original picture in the tileset, so that Tiled shows its clear parts clear. A game whose
  palette was made for the art shows it best.
- **Flipped and turned tiles** are drawn as Tiled draws them. A turned tile must be square.
- **Tiles larger or smaller than the map's grid** stand on the bottom left corner of their cell, moved by the tileset's
  Drawing Offset, as in Tiled. An animated tile is drawn as it is in the tileset, not moving.
- **A hidden layer** is not drawn, and the import says so: a sketch may be kept in one. A layer with no tiles is left
  alone.
- **A place with no tile** is clear, and shows the room's `colour`.
- **Refused**, naming the layer or tileset and what to change in Tiled: tiles stored as base64 (set the map's Tile Layer Format to
  CSV), a tile layer's tint or blend mode (and its opacity, for a backdrop [on the palette](#on-the-palette), which cannot mix colours), Tile Render Size set to Map
  Grid Size where that would change a tile's size, a tileset's transparent colour, and a picture that is not a PNG.

### Full colour

A backdrop is drawn in full colour: `pictures/shop.png` is written as an RGB picture (RGBA where some of it is clear).

- Each pixel of a tile keeps its colour, and a half-clear one is blended with what is under it, so soft shadows, glass
  and smooth edges stay soft. In a palette picture on the game's palette, entry 0 is clear.
- A layer's **Opacity** is kept: a layer of shadows at 50 is half as dark. A Tint Color, and a Blend Mode other than
  Normal, are refused.
- An image layer among the tiles may be a PNG of any kind.
- In a map with an image layer and no tiles, that picture of `pictures/` is the backdrop itself: in full colour, or a
  palette picture on the game's palette. Nothing is drawn or written over it, and the game shows it as the file has
  it: a layer with an Opacity under 100, a Tint Color or a Blend Mode is refused there.
- No palette need be known.

The game shows the picture in its own colours, even where its `game.toml` says `truecolour = false`; see
[a backdrop in full colour](rooms.md#a-backdrop-in-full-colour) for what the sprites and words are drawn in. The
picture's file may be at most 64 MiB.

### On the palette

For a backdrop that is a palette picture on the game's palette (a game drawn in 256 colours throughout, or one whose
rooms are pixel art), say so in one of two ways:

- **by the map**: its custom property `paletted`, of the kind bool, set to true (Map > Map Properties in Tiled). It stays
  with the map, so that every import, the preview and `check` know it;
- **by the command**: `starspeed-pack room import rooms/shop.tmj --paletted`, each time.

Each pixel is then the nearest colour of the palette, or clear where it is less than half opaque, and a layer's Opacity
must be 100. The set file is the same either way. Importing a map again without either draws the picture in full colour,
and says so where it was a palette picture before. `check` takes a palette picture there for what was meant.

**The picture is the import's own.** It carries a mark that says so, with the map's name: two maps cannot be drawn into
one picture, and the second is refused. Importing again draws over it; a picture of that name
that a person drew, or changed since, is never written over: the import stops, says so and writes nothing. To paint over
a picture of your own, put it in an image layer under the tiles and give the map the property `backdrop` with another
name.

**Round trip.** Open the `.tmj` in Tiled, paint, save (Tiled saves it as JSON again), and import. A map kept as `.tmx` is
exported each time (File > Export As, or, in the folder `rooms/`, `tiled --export-map json shop.tmx shop.tmj`; from
another folder Tiled 1.12.2 may write a wrong path of a picture). A test imports a map
saved by Tiled 1.12.2, and the picture is Tiled's own, pixel for pixel.

### Names and properties

An object's **name** (Tiled's own field) is its `id` in the room (in `objects`, `actors`, `entries` and `lamps`; no two
objects or actors share one, and no two lamps). A **custom property** is the set file's key of the same name, its value written as it is:

| Layer | Properties | Of the kind |
|---|---|---|
| `objects` | `name`, `sprite`, `facing`, `exit`, `tag`, `state`, `origin` | string |
|  | `layer`, `baseline`, `shadow`, `light`, `height`, `turn` | int |
|  | `shown`, `scaled` | bool |
|  | `walk_to`, `at` | a string `"x, y"`, or an object (a point of `marks`) |
| `actors` | `name`, `costume`, `facing`, `origin` | string |
|  | `speed`, `layer`, `shadow`, `light`, `height` | int |
|  | `player`, `shown`, `scaled`, `scale_speed` | bool |
| `entries` | `facing` | string |
| `walk_behinds` | `baseline` (needed) | int |
| `lamps` | `colour` (needed) | color |
|  | `reach` (needed), `strength`, `flicker` | int |
| the map | `shape`, `backdrop`, `scale_far`, `scale_near`, `arrows`, `font`, `camera_pixels`, `camera_colours`, `camera_walk` | string |
|  | `seed`, `colour`, `people_shadow`, `people_light`, `camera_down`, `camera_scale`, `camera_wide`, `light_round`, `light_up`, `light_strength`, `light_everywhere` | int |
|  | `outline`, `paletted` | bool |

- `exit` is `leave`, `<room>` or `<room>:<entry>`: `{"room": ..., "entry": ...}` in the set file.
- `scale_far` and `scale_near` are each `"y, percent"`: the set file's `scale`, `{"far": [y, percent], "near": [y,
  percent]}`. Give both or neither.
- A lamp's `colour` is Tiled's own kind `color`, picked in its dialog: `#ffff963c` (or `#ff963c`) is `[255, 150, 60]` in
  the set file. One that is partly clear (its Alpha not 255), or not set, is refused: a weaker light has a darker colour
  or a lower `strength`.
- `people_shadow` and `people_light` are the set file's `people`: `{"shadow": 70, "light": 120}`.
- `arrows` is `walk`, `play` or `things`, as in the [set file](rooms.md#the-set-file).
- The map's properties that begin with `camera_` and `light_` are the keys of the set file's `camera` and `light`, for a room
  with [3D models](rooms.md#3d-models-in-a-room). What holds a model (`held`) is given by the room's script.
- An int may be given as a float with nothing after the point (`300.0`), and a string as Tiled's `file` (a path
  picked in its dialog). A property the layer has not is refused, naming it and the ones the layer has; one of
  another kind is refused, naming the kind it needs and the kind it is. A string is at most 16000 bytes of UTF-8.
- An object reference of 0 (Tiled's reference to nothing) is as if the property were not given.
- The values are judged as the game judges them, when the set file made is read back (below): a `facing` of `up` is
  refused in the game's words, with where in the map it came from.

### Shapes and places

Tiled gives places in fractions of a pixel; the room's are whole units. **Each place is rounded to the nearest whole
unit, a half rounded up** (toward the right and down the picture: 10.5 is 11, -0.5 is 0), as the game rounds an
actor's place:

- A **rectangle** at (x, y), w by h: its corners (x, y) and (x + w, y + h), each rounded; the box is between them.
  One of no size once rounded is refused. In the `objects` layer it is `"area": {"box": [x, y, w, h]}`; in
  `walkable` and `walk_behinds` the polygon of its four corners, from its top left corner round to the right.
- A **polygon**: Tiled gives its points from the object's place; each corner is the place plus the point, rounded. In
  `objects` it is `"area": {"poly": [...]}`.
- A **point**: its place, rounded (an object's `at`, an actor's feet, an entry, a lamp).
- A **tile object** (one drawn with a tile of a tileset, to see the sprite in Tiled): Tiled's place of it is its
  bottom left corner; it stands for the sprite **standing on the middle of its bottom edge**, so `at` is (x + w / 2,
  y), rounded. Put a sprite's origin between its feet, as [costumes](rooms.md#costumes-and-facings) have it. The
  tile is not read: the property `sprite` (or `costume`) names the sprite. A tile flipped in Tiled is refused.
- An object of the `objects` layer with an area is placed at (0, 0) and its area is in the room's units; with the
  property `at`, it is placed there and its area is written from that place (the game measures an area from `at`).
  A sprite object that is a rectangle or a polygon needs `at`; a point or a tile object has its place, and `at` is
  refused on it.
- **Holes**: a walkable polygon or rectangle of the class `hole` (Tiled's Class field of the object) is a hole of the
  area whose outline holds all its corners. One in no area, or in two, is refused. In every other place an object's
  class is left empty, and one given is refused.
- **Not drawn as anything**: ellipses, polylines, texts, turned objects (a rotation that is not 0), objects made from a
  template, an object that says two shapes at once (a point that has a polygon too), one of a size below nothing (a
  tile object of a negative width), and group layers are refused, naming the layer and the object. Draw a turned shape
  as a polygon.
- **What Tiled shows only**: a layer's or object's visibility, opacity, tint and parallax, and the
  map's other fields are the editor's, and are not read (but for the layers [tiles](#tiles) are drawn from). A layer with properties (in either of Tiled's forms of
  them) is refused: put them on its objects, or on the map. A layer moved by an offset is refused (its objects would
  not be where they are drawn).
- A map has no windows: the import never writes a set file's [`windows`](rooms.md#windows), and a set file that a map is
  imported over loses those written into it by hand. A room with windows is one whose set file is written by hand, by a
  script or in the studio.

### Lamps

The light that falls on the people of a room ([the light of lamps](rooms.md#the-light-of-lamps)) is drawn as points of the
object layer `lamps`, one on each lamp, fire or lit window of the picture. Name the point (`stove`), and give it the
properties `colour` (Tiled's kind `color`: the colour of its light) and `reach` (an int: how far its light goes), and
`strength` or `flicker` where wanted:

    "lamps": [
      {"id": "stove", "at": [1056, 455], "colour": [255, 150, 60], "reach": 380, "flicker": 35}
    ]

The import draws nothing for a lamp: its picture is in the tiles, or is an object's sprite. The `shadow` and `light` of an object
or an actor are properties of it, and those of all the room's people are the map's `people_shadow` and `people_light`.
The rooms of [`packs/examples/small-rooms`](../../../packs/examples/small-rooms/README.md) have such lamps. `starspeed-pack
room preview` shows how far each one's light goes.

A set file whose lamps were written by hand loses them as a map is imported over it, as all else the map does not say
(but for the `states`, below): draw them in the map.

### The format, and what is written

The set file is written with the lowest [format](rooms.md#the-set-file) that has what the room has: 6 where the map
says what the `arrows` do, names a `font`, has lamps, or says how people are lit (`people_shadow`, `people_light`), or an
object is `scaled` or an object or an actor has a `shadow` or a `light`; 3 where it has entries or an exit; 2 where it has
walking (walkable areas, walk-behinds, a scale line, actors, or an object's `walk_to`, `facing` or `baseline`); else 1.
Its keys are written in one order (`format`, `space`, `shape`,
`backdrop`, `colour`, `outline`, `arrows`, `font`, `seed`, `objects`, `entries`, `walkable`, `walk_behinds`, `scale`, `actors`, `people`, `lamps`; an object's `id`,
`name`, `sprite`, `costume`, `at`, `area`, `walk_to`, `facing`, `exit`, `layer`, `baseline`, `shown`, `tag`,
`states`, `state`, `speed`, `player`, `scaled`, `scale_speed`, `shadow`, `light`; a lamp's `id`, `at`, `colour`, `reach`, `strength`,
`flicker`), one to a line, each object of a list on a line of
its own, broken onto further lines (five spaces in) where it would be wider than 100 characters.

**What is kept on importing again.** A map cannot hold an object's `states` (a sprite's states by name, and the tag
each plays): write them by hand in the set file, once. Importing again keeps, for each object of the map whose id is
an object's in the set file there before, that object's `states`, and its `state` where the map gives no `state`
(neither is kept where the map gives a `tag`). Everything else comes from the map: an object that is only in the set
file is not kept, and where it had states the import says so (`note: the states of 'wheel' in the set file there
before are not kept: the map has no object 'wheel'`). The import says what it kept. A set file there before that
cannot be read (not JSON, a comma left over, larger than 16 MiB, more than 256 deep, not an object, or its `objects`
not a list) refuses the import, naming it and why: what it holds by hand would be lost. Mend it, or take it away, and
import again.

**Read back first.** What the import makes is read by the game's own reader of set files before anything is
written: a room the game would refuse is refused with the game's words, with where in the map it came from (`(in the
map: layer 'walkable', object 4 'floor')`), and nothing is written. The set file is written whole or not at all: into
a file of its own beside it (`.<name>.json.importing`), then put in its place, so that where writing fails the set file
there before is left as it was. A name, a class or a path of the map is shown in a message with its control
characters as `\xNN`.

## `room import`

    starspeed-pack room import <file.tmj> [--out <dir>] [--palette <picture.png>] [--paletted] [--ledger --licence <id>]

reads the map and writes `<name>.json` beside it (or in `--out`), `<name>` being the map's file name without `.tmj`
(a room's name: 1 to 24 lower case letters, digits and `_`, starting with a letter). A map exported as `.json` is read too, where the set file
would not be written over it (by any name: a link to the map is the map). The backdrop is held to `--palette` (a palette picture, or a `.json` list of colours),
else, for a map in a pack's `rooms/` folder, the pack's palette as the game finds it (that of the picture behind its
menus), else it need only be a palette picture; or it is in [full colour](#full-colour), but with `--paletted` or the map's
property `paletted`. A backdrop of another size than the map is told (the game draws it
from the top left corner). Of a map with [tiles](#tiles) it also writes the backdrop, into the folder `pictures` beside
the map's folder `rooms`, or into `--out` beside the set file; either both files are written or neither. With `--ledger` it also prints the file's entry for the pack's [provenance
ledger](pack-tool.md#--provenance), naming the import as what made it (its command with `--out`, `--palette` and `--paletted` where
they were given; control characters of the TOML strings as `\uXXXX`) and the map as its input:

    [[file]]
    path = "rooms/store_room.json"
    generator = "starspeed-pack room import"
    command = "starspeed-pack room import rooms/store_room.tmj"
    inputs = ["rooms/store_room.tmj"]
    sha256 = "..."
    licence = "CC0-1.0"

Of a map with tiles it prints a second entry, for the backdrop, whose `inputs` are the map, its tileset files and their
pictures. List those in the ledger yourself, with where the art comes from and its licence.

The map itself is listed in the ledger too (what made it: Tiled by hand, or a script). Keep it in `rooms/` beside its
set file: [`starspeed-pack check`](pack-tool.md#check) then warns where the set file is no longer what the map
imports to (the map was changed and not imported again, or the set file was changed by hand: `is not what
rooms/store_room.tmj imports to (they differ at /walk_behinds/0/baseline)`), where the map cannot be imported, of
a map with no set file beside it, and where the backdrop is no longer what the map's tiles are drawn as (`is not what the
tiles of rooms/shop.tmj are drawn as (they differ first at 120, 48)`); a map whose backdrop there is a palette picture is
drawn so to be compared. A map is the author's own file, which no run of the game reads (`check --unused`
leaves it out, and with it the tileset files and pictures that the maps' tilesets name).

## The preview

    starspeed-pack room preview <rooms/name.json | rooms/name.tmj> [--out <file.png>] [--scale 1-4] [--paletted]

draws the room as its set file has it (a map is imported first, writing nothing, its tiles drawn, with the states of the set file
beside it kept as the import keeps them, so that it draws the room the import would write) and writes a PNG, by default
`<name>_preview.png` in the folder it is run in, at `--scale` pixels to a unit (2 by default: 1280 by 720 for a room
of 640 by 360). `--paletted` draws a map as the import with that option would write it. Over the backdrop (and the room's colour where it is clear, and where there is no backdrop; dark grey where no
palette is found for the room's colour) it
draws the objects' and actors' sprites as the room is entered (each object's first frame of its state's tag, each
actor's `stand_<facing>` at the scale for where it stands, walk-behinds over them in the game's order), and then:

| Colour | What |
|---|---|
| green, the floor tinted | walkable areas, labelled `WALK 0`, `WALK 1`... |
| red, tinted | their holes, `HOLE 0`... |
| blue, tinted, and a dashed line | walk-behinds, and the baseline each is drawn in the order of: `BEHIND 0 BASE 300` |
| yellow | objects' areas and hotspots, labelled with their ids (dashed: the frame a sprite object is found by, or a hidden object); a cross at a sprite's place; a dashed line at an object's own `baseline` |
| orange | exits, labelled `doorway > lamp_wheel:store` (or `> LEAVE`) |
| cyan | each `walk_to`, a dotted line to it from its object, and the way the actor then faces |
| pink | entries: a diamond, the way faced, `ENTRY hall` |
| violet | actors: a cross at their feet, the way they face, their frame dashed, `captain (PLAYER)` |
| pale cyan | the panes of the [windows](rooms.md#windows), `WINDOW ahead` (what is seen in them only the game shows) |
| the colour of its light | each [lamp](rooms.md#the-light-of-lamps): a cross, `LAMP red`, and a ring as far as its light goes |
| white, dashed | the scale line's far and near rows, `FAR 90%`, `NEAR 108%` |

It is a picture for the room's author, not the game's: it is full colour (an RGBA PNG, every pixel opaque) with
colours outside the pack's palette, its labels in a tiny font of its own (capitals of 3 by 5 dots, drawn at the
scale), and it is the same bytes every time for the same files. A set file the game refuses is refused with the
game's words, and a map's backdrop the import would refuse (one on another palette than the game's, or in full colour where the map is to be paletted)
with the import's, once its size is held to the ceiling below. A picture of more than 16777216 pixels (4096 by 4096; a technical ceiling) is refused before anything
is decoded, saying so (`its preview would be 65536 by 16384 pixels, more than 16777216 ...: give a lower --scale, or
preview a smaller room`), as is a backdrop of more pixels than that. A sprite that cannot be read is left out (its place still drawn); a sprite's layers are not drawn.

## A worked example: small-trade's store room

[`packs/examples/small-trade`](../../../packs/examples/small-trade/README.md) draws Pell's store room this way.
`tools/tiled_rooms.py` writes the map, `rooms/store_room.tmj` (written by a script so that it is the same bytes on
every run; open it in Tiled to see it), and `starspeed-pack room import rooms/store_room.tmj` makes
`rooms/store_room.json` from it. The map is 80 by 45 tiles of 8 pixels (640 by 360), and has:

- the image layer `backdrop`, `../pictures/store_room.png`;
- in `objects`, three rectangles: `doorway` (`name` "The way back to the lamp hall", `walk_to` a point of `marks`,
  `facing` `w`, `exit` `lamp_wheel:store`), `shelves` and `ledger`;
- in `marks`, the three points the objects walk to;
- in `entries`, the point `hall` (`facing` `e`);
- in `walkable`, the floor (a polygon of four corners) and the walk behind the counter (a rectangle);
- in `walk_behinds`, the counter, a rectangle with `baseline` 300;
- in `actors`, the points `captain` (`costume` `captain`, `facing` `e`, `speed` 100, `player` true) and `keeper`
  (Dobb);
- and the map's properties `seed` 11, `scale_far` "284, 90" and `scale_near` "354, 108".

The set file it makes is the one the pack ships, byte for byte (a test imports the map and compares). It holds what
the store room's hand-written set file held, key for key; the one difference in its text is that the captain's line
is broken where it passed 100 characters. The ledger lists the map (made by `tools/tiled_rooms.py`) and the set file
(made by the import from the map). `starspeed-pack room preview rooms/store_room.json` draws it: the doorway in
orange, the shelves and the ledger in yellow, the floor and the walk behind the counter in green, the counter in
blue with Dobb behind it, the entry and the captain at the doorway.

## Technical ceilings

Kept only so that a damaged or hostile map cannot run the import out of memory or out of its numbers' range; each is
said as such where it is met. The room's own ceilings ([rooms](rooms.md#technical-ceilings)) hold too: a polygon of at
most 256 corners, places within 65536 units either way.

| Technical ceiling | Value |
|---|---|
| a map's size | 16 MiB |
| objects and lists inside each other in a map | 64 deep |
| layers of a map | 256 |
| objects of a map, all its layers' together | 8192 |
| properties of a map or of one object | 64 |
| cells of a tile layer | 1048576 |
| tilesets of a map | 256 |
| a tileset file's size, and its parts inside each other | 16 MiB, 64 deep |
| the tileset files of a map, together | 64 MiB |
| the tiles a map's tilesets list one by one, together | 65536 |
| a tile's width and height, a tileset's margin and spacing | 4096 pixels each |
| the pictures of a map's tilesets | 4096 of them, 16777216 pixels together, 64 MiB each file |
| pixels drawn for a map's layers, all together | 268435456 |
| the file of the backdrop drawn | 64 MiB |
| a map's width and height, in tiles, and its tiles' size, in pixels | 65536 each (and the room's space, 16 to 4096 each way) |
| a whole number given as a property | 4294967296 either way (and the set file's own range of each key) |
| the corners of the walkable layer, its holes' counted | 256 (the room's), judged before the holes are fitted to their areas |
| the preview's picture, and the backdrop it reads | 16777216 pixels each |

A map that is not JSON (cut short, bytes that are no UTF-8, a number past any a double holds) is refused with where
the parser stopped.

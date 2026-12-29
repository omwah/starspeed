# Drawing in true colour

*Experimental.* The original games are drawn as they always were: pictures of palette indices, a pixel to a unit of
their 320 x 200 space, and their own software renderer for their models. A game that draws with the truecolour
presentation (a pack, later HD) is drawn as this page says. The screens of a game that chooses it (a pack with `truecolour` under `[display]`, The Long Ebb) are
drawn this way.

## Two planes

A frame of the truecolour renderer has its screen's space times a whole number of pixels to a unit, the same each way
(`pixels_per_unit`). It keeps two planes:

- the **index plane**, for everything drawn by palette index: pens, lines, filled shapes, text and indexed
  pictures. It is shown through the current palette, so palette effects (cycles, fades, colour swaps, a changed
  entry) work on it as on the original games' screens;
- the **RGBA plane**, for RGBA pictures and the models the mesh painters draw.

Each pixel shows the plane that drew it last. Drawing by index over an RGBA pixel shows the index there again; an RGBA
picture over an indexed pixel hides it, and a palette change no longer touches it. Index 0 of an indexed picture and
alpha 0 of an RGBA one are clear. A pixel partly clear is blended with what is shown under it then, and keeps that
colour. A picture of a pack in a palette PNG is indexed and takes part in palette effects; an RGBA PNG does not, so a
screen that needs an effect on RGBA art (a blinked button, a faded backdrop) names a picture for each state.

What is drawn in units (a pen, a line, an unstretched picture, an original's font) is drawn a block of pixels to a
unit: the frame reduced by `pixels_per_unit` is what the original games' renderer draws. A picture drawn stretched
to a size is sampled at the frame's pixels, so a picture with more pixels than its size in units shows them all.
Places, sizes and text widths are in units whatever `pixels_per_unit` is.

## Choosing the truecolour presentation

A game chooses it in its manifest: [`truecolour` under `[display]`](packs.md#the-window-and-the-picture-display). The
frame is then the reference picture's size, and each screen is drawn at the whole pixels to a unit that fill it, so
screens in spaces of different sizes (960 by 540 units at 2 pixels, 1920 by 1080 at 1) all show as a full frame.

## Fonts

A font's `detail` (1 by default) is how many of its own pixels make a unit, each way. A font of 1 is drawn as the
original games' fonts are. A finer font has every measure (`height`, `descender`, `spacing`, `fixed_width`, `widths`)
in its own pixels; it is drawn that fine where the frame has as many pixels to a unit (coarser where it has fewer),
and a text in it measures the units it reaches: a text 10 of its pixels wide in a font of `detail` 4 is 3 units.

A font whose measures say `"soft": 1` is soft: each pixel of its atlas is how much of it is ink, 0 to 16 (a palette
or grey picture's value; a colour picture's alpha, scaled), so a letter has a solid inside (16) and shaded edges. The
truecolour renderer puts the whole pixels as it always has and lays each shaded pixel over what is shown there in the
text's colour, to the share of ink; such a pixel then shows that colour and no longer follows the palette's changes
(the whole pixels do). The font's bits are the pixels at least half ink, which every other routine draws; a text is
measured and laid out the same either way, and a game's `soft_text = false` draws the bits in the truecolour renderer
too. Only a font drawn by the fine routine is blended: one whose `detail` is above 1 or whose cells are wider than 16
columns; a soft font of narrower cells at `detail` 1 is drawn as its bits. The indexed renderer, which cannot blend,
draws the bits.

A font of `detail` 1 on a screen drawn 2 or more pixels to a unit has each of its pixels drawn as a block of
pixels, so a soft font's shaded edges are shaded in steps of whole blocks and the letters look stair-stepped. A pack
that wants the letters as fine as the picture gives the font a finer finish: the same face drawn `detail` times as
large, listed in the same file with `fine_of` (see below). Where the picture has as many pixels to a unit as the
finish's `detail`, the truecolour renderer draws the finish in place of the font, one of its pixels to one of the
picture's, and everywhere else the font as it is. The finish measures as the font does (the loader refuses it unless
`height + descender`, `spacing` and every width are `detail` times the font's, and the glyphs, `first_char` and `soft`
are the same), so no text is laid out differently, and a font without a finish is drawn as before.

### A font's measures

A font is a picture (the atlas) cut into equal cells, one for each glyph, left to right and then
down, and the measures in `fonts/<name>.json` say how to read it. All are in the font's own pixels.

- `cell_width` and `cell_height`: the size of one cell of the atlas. The atlas is as many cells
  wide as fit across it (`width / cell_width`), and `glyphs` of them are read, from the first.
- `height`: how many rows of each cell the game draws, counted from the top row (row 0). Every
  pixel of a glyph that is to show must be in rows 0 to `height - 1`. This includes the tails of
  g, j, p, q and y.
- `descender`: more rows after those, that the game does not draw. They only add to the height of
  a line (a line of text is `height + descender` rows). Leave them blank in the picture. `0` is
  usual.
- `height + descender` must be no more than `cell_height`; rows of the cell below that are not
  read.
- `spacing`: blank columns after each glyph. `fixed_width`: every glyph advances by this many
  columns (0: each glyph has its own width in `widths`, one for each glyph, at most
  `cell_width`).

- `fine_of`: the place (counting from 0) of another font in the file, which has a `detail` of 1 and no finish
  already, of which this font is the finer finish (see above). The font is then not one of the file's fonts (the
  others keep their places, so the finishes come last in the list) but belongs to the one it finishes. Its `detail`
  is the pixels to a unit it is drawn for (2 or more). Cells and heights up to 128 are read, so that a font of
  `detail` 2 can be as high as 64 units.

There is no setting for the baseline. The baseline is the row the capitals sit on, which you
choose when drawing: draw every letter on the same row, and let the tails of g, j, p, q and y go
below it. The whole of a tail has to be inside `height`, so `height` is the number of the lowest
row any glyph uses, plus one. Example, a g in a cell 8 wide and 12 high, with `height` 11 and
`descender` 1:

        row  0  ........   above the letters
        row  1  ........   (a capital H starts at row 2)
        row  2  ........
        row  3  ........
        row  4  ...####.   top of the body of the g
        row  5  ..#...#.
        row  6  ..#...#.
        row  7  ..#...#.
        row  8  ...####.   last row of the body: the baseline (a capital H ends here)
        row  9  ......#.   the tail: below the baseline
        row 10  ...###..   the lowest row any glyph uses, so `height` is 11
        row 11  ........   the one `descender` row: drawn as nothing, only space between lines

With `height` 9 (rows 0 to 8, which end at the baseline) the game would draw no tail, and the g
would show without it: "Quit" reads as "Ouit".

`starspeed-pack check` says so. For each font it lists the glyphs that have ink in a row from
`height` down, which is not drawn, with their rows (counted from 0 at the top of the cell); a long
list is cut short ("and 8 more"). It also gives the `height` and `descender` that would draw them
whole: `height` is the lowest row with ink plus one, and `descender` what is left of the line
(`height + descender`, as the file has it), or 0. If the file's `height + descender` already
reaches the lowest row, the line is as high as it was and the layouts do not move; if the ink is
below it (rows the game does not even read), the line grows to the new `height`, and the message
says from how many rows to how many. To fix it, either set those two numbers, or redraw the
glyphs higher in the cell. If a file lists several fonts of one picture with different measures,
the problem says which entry it is.

In a soft font any pixel that is not blank counts as ink, even a faint one: the blended drawing
shows it. (A soft font drawn as its bits, see above, shows only the pixels at least half ink, so
the check may name a glyph whose faint tail would not show there; it errs on the side of
reporting.) In a font that is not soft, every pixel that is not blank is ink.

## Transitions

A dissolve over the original's 320 x 200 picture keeps its order and pace exactly. Over any other number of pixels it
visits each pixel once, in a scattered order of the same kind, and takes the same number of frames (141).

## Models

A pack's models are glTF meshes (see [packs](packs.md#formats-the-game-reads)). A mesh is placed as the original games
place their models: its coordinates are in the units of their model space (x across; y and z as an original model's),
turned by the thing's orientation and drawn from the game's camera, zoom, window and pixel shape. What the game works
out in whole numbers about a thing (the target's bracket) falls on what is drawn of it.

The meshes are drawn by the **GPU** (Vulkan) where the game has one: with their pictures, their base colours and the
game's light. Where it has none, or the device is lost while the game runs, the **software painter** draws them:
flat-shaded triangles in their base colours, without their pictures, nearest in front. The two do not look the same,
though they cover nearly the same pixels. A scene is all original models or all meshes.

A material with an **emissive factor** (glTF's `emissiveFactor`, any of the three above 0) is a lamp: its faces show their
base colour however the light falls, and where one is in sight (nothing nearer is drawn over its middle) both painters lay
a soft glow of that colour about it, three discs blended over the picture, each a little stronger than the one outside it,
reaching about two sizes of the lamp out. A model with no emissive material is drawn as it was.

A material may carry a **colour run** in its `extras`: `"colours": [[red, green, blue], ...]`, one to eight rows of whole
numbers from 0 to 255. Where the view is lit, a face of that material shows one of the run's colours as it stands and
not its base colour times the light: the first where it is turned away from the light, and otherwise the entry
`1 + min(N - 2, floor(t * (N - 1)))` of the N, where `t` is how far the face is turned to the light (1 straight at
it). So a face has a night colour of its own, a body can be drawn in a pack's own palette entries however it is lit,
and a face whose first colour is bright is a lit window by night and its ground by day. A run of one shows that
colour however it is lit. Both painters draw it; a material without `colours` (or with anything else there), an
emissive one, and a view that is not lit are drawn as before.

The path is chosen before the window is made: the original games never open a GPU. A build made with
`-DSTARSPEED_GPU=OFF` has no GPU path and always uses the software painter.

## For those who build the game

The GPU path's shaders are written in GLSL (`engine/platform/shaders/*.vert` and `*.frag`; the mesh painter's are
`mesh.vert` and `mesh.frag`). Their SPIR-V, `shaders.h`, is committed, so building the game needs no shader compiler.
Change a shader by editing the GLSL and running `tools/shaders/compile_shaders.sh`, which compiles every shader there
with glslang 16.2.0 or 16.4.0 (which write the same header), checks each with `spirv-val` and rewrites the header (commit the header with the GLSL). That needs glslang and the SPIRV tools; on
Ubuntu they are the packages `glslang-tools` and `spirv-tools` (`glslang-dev` is the library and headers, which is not
what is wanted).

The GPU tests (`starspeed_gpu_tests`) run on SDL's `offscreen` video driver on Linux, with lavapipe if
`VK_ICD_FILENAMES` names no driver and it is installed, and on the `windows` driver on Windows. Without a device they
are skipped with a message; with `STARSPEED_REQUIRE_GPU=1` (as `tools/check.sh` sets) that is a failure.

A test whose picture came out wrong says more before it ends: the blocks of pixels that are wrong and what they hold,
and how many pictures come out wrong when others are drawn on new textures for ten seconds, in each of several ways of
drawing and reading them. To count those for longer on a device in doubt, set `STARSPEED_GPU_FRESH_TARGETS` to a number
of seconds, for example `STARSPEED_GPU_FRESH_TARGETS=600`, and run
`starspeed_gpu_tests --gtest_filter=gpu.pictures_drawn_on_fresh_textures*`; it fails if any was wrong.

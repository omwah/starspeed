# The pilot of a new game

Experimental. A [pack](packs.md) with a `pilot.json` at its top asks the player, at each new game from its menu, to make
the pilot: one of its suits, one of that suit's colour schemes and a name. A pack without the file asks nothing, and
"New game" begins at once, as before. ([Schema](../schemas/pilot.schema.json); `starspeed-pack check` reads the file as
the game does.)

The Long Ebb's own [`pilot.json`](../../../games/long_ebb/pilot.json) is the example.

```json
{
  "words": {"title": "Your pilot", "suit": "Suit", "colours": "Colours", "name": "Name",
            "another": "Random name", "begin": "Begin", "back": "Back"},
  "name_length": 16,
  "names": ["Ada Penn", "Tam Orrery"],
  "suits": [
    {"id": "flight", "name": "Flight suit", "costume": "pilot_flight",
     "ramps": {"first": [144, 4]},
     "schemes": [{"id": "blue", "name": "Blue", "colours": {"first": [17, 19, 21, 23]}}]}
  ]
}
```

| Key | What it is |
|---|---|
| `words` | every word of the page; two may be left out: `looks_title` and `looks_done`, the title and the button of the page as [a room opens it later](#changing-the-looks-later) (without them, `title` and `begin`) |
| `background` | a picture of `pictures/`, [in full colour](packs.md#the-games-palette) (with `format = 12`) or a palette picture, drawn over the whole page (960 by 540: one of twice that size shows every pixel in a window that large); left out, the page is plain |
| `name_length` | the most letters of a name, 16 (the default) to 24 |
| `names` | 1 to 200 suggested names, printable ASCII, none longer than `name_length`; one is filled in as the page opens, and "Random name" (`words.another`) takes another of them by chance, never the one shown; the same run is offered the same names |
| `suits` | 1 to 4 suits; the first is chosen as the page opens |
| `suits[].id`, `name` | what the saved game holds, and what the player reads |
| `suits[].costume` | a [sprite](sprites.md) of `sprites/` with a `stand_s` tag, whose first frame the page shows, cut to what is drawn of it and fitted to 260 by 420; a room's pilot wears it (below), so it has the tags a [costume](rooms.md#walking) needs if a room is to walk it |
| `suits[].ramps` | what a scheme repaints, by name: a cloth, `{"mask": colour, "colours": [colour, ...]}`, or a run of the sheet's palette entries, `[first, count]`; see [below](#a-suits-colours) |
| `suits[].schemes` | 1 to 8 colour schemes: an `id`, a `name`, and for any of the ramps what each of its `colours` becomes, or the palette entry each entry of its run becomes (as many as the ramp has). The page's swatch shows the first two ramps in the order of their names |

## A suit's colours

**A costume [in full colour](sprites.md#a-sprite-in-full-colour)** needs no palette. Its sprite has a
[`dye_mask`](sprites.md#dyes) that shows each cloth in a flat colour of its own. A ramp says which colour that is (`mask`,
not black) and which colours the cloth is drawn in on the sheet, from its darkest to its lightest (`colours`, one or more);
a scheme gives as many colours to put in their place. A colour is `[red, green, blue]` or a name of
[`colours.json`](packs.md#the-colours-file-coloursjson).

```json
"ramps": {"jacket": {"mask": [255, 0, 0], "colours": [[24, 32, 60], [96, 120, 190]]},
          "trousers": {"mask": [0, 255, 0], "colours": [[20, 20, 22], [120, 118, 110]]}},
"schemes": [
  {"id": "navy", "name": "Navy", "colours": {}},
  {"id": "rust", "name": "Rust", "colours": {"jacket": [[60, 20, 14], [200, 90, 60]]}}
]
```

A ramp the scheme leaves out keeps the colours of the sheet. With a palette mask, its entry 0 is of no cloth, whatever colour
the palette has there. `starspeed-pack check` warns of a cloth whose colour the mask
shows nowhere. A display of 256 colours shows the suit in the nearest colours of the palette in use, found by the game.

**A costume that is a palette picture** is dyed by its entries. Keep the parts a scheme may repaint on runs of palette entries that nothing else of the costume uses, each run one
material from dark to light, and name the runs in `ramps`. A scheme puts each run on other entries of
[the game's palette](packs.md#the-games-palette); entries in no run keep their own colours. One sheet so serves every
scheme.

A costume in full colour may be dyed by entries too, with [a palette mask](sprites.md#dyes): its ramps and schemes are then
written this way. All the ramps of a suit are of one kind.

## The name in the words

`{pilot}` in a conversation's words ([`words/<speaker>.json`](dialogue.md)), in what is said or in a reply, is the
pilot's name, in the lettering of whoever says it. A conversation's lines are broken by hand: leave room for
`name_length` letters in a line that names the pilot.

## The pilot in a room

An actor of a [room](rooms.md#walking) with `"pilot": true` wears the chosen suit's costume in place of its own
`costume` (which it wears in a game without a pilot). Every actor or object whose sprite is a suit's costume is drawn
in that suit's colours: the chosen scheme for the chosen suit, the first for the others. The room takes the choice as
it is entered, and again as it is [changed in it](#changing-the-looks-later).

## Changing the looks later

A room's script opens the page again with `r.pilot_looks()`, from the room's function or an `on_click`: at a locker, a
mirror, a shop. It opens on the suit and the colours worn, and only they can be changed: the name is shown and stays. The
call waits until the page closes, and gives back `true` where the player kept a choice (`words.looks_done`), `false`
where they went back. A choice kept is kept with the game at once, and the pilot stands in the room in the new suit as
the page closes; every room entered later has it too.

```lua
r.object("locker").on_click = function()
  if r.pilot_looks() then r.player():face("s") end
end
```

A game with no `pilot.json`, or a room played with no game in hand, has nothing to change: the room ends with an error
that says so. The Long Ebb's [`scripts/boarding.lua`](../../../games/long_ebb/scripts/boarding.lua) has such a locker, in its room `tug_below`.

## What is kept

The choice is three text variables of the game, saved with it: `pilot.suit` and `pilot.scheme` (the ids) and
`pilot.name`. A saved game without them has the first suit, its first colours and the first name. The load and save
dialog writes each saved game's pilot beside its name.

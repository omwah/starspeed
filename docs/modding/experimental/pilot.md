# The pilot of a new game

Experimental. A [pack](packs.md) with a `pilot.json` at its top asks the player, at each new game from its menu, to make
the pilot: one of its suits, one of that suit's colour schemes and a name. A pack without the file asks nothing, and
"New game" begins at once, as before. ([Schema](../schemas/pilot.schema.json); `starspeed-pack check` reads the file as
the game does.)

The Long Ebb's own [`pilot.json`](../../../games/long_ebb/pilot.json) is the example.

```json
{
  "words": {"title": "Your pilot", "suit": "Suit", "colours": "Colours", "name": "Name",
            "another": "Another name", "begin": "Begin", "back": "Back"},
  "name_length": 16,
  "names": ["Ada Penn", "Tam Orrery"],
  "suits": [
    {"id": "flight", "name": "Flight suit", "picture": "pilot_flight",
     "ramps": {"cloth": [16, 16], "trim": [32, 16]},
     "schemes": [{"id": "slate", "name": "Slate", "colours": {"cloth": "#6f7f96", "trim": "#c2a15c"}}]}
  ]
}
```

| Key | What it is |
|---|---|
| `words` | every word of the page |
| `background` | a palette picture of `pictures/` drawn over the whole page (960 by 540); left out, the page is plain |
| `name_length` | the most letters of a name, 16 (the default) to 24 |
| `names` | 1 to 200 suggested names, printable ASCII, none longer than `name_length`; one is filled in as the page opens, and "Another name" steps through them |
| `suits` | 1 to 4 suits; the first is chosen as the page opens |
| `suits[].id`, `name` | what the saved game holds, and what the player reads |
| `suits[].picture` | a palette picture of `pictures/`, drawn to fit 260 by 420 with its feet at the bottom; entry 0 is clear |
| `suits[].ramps` | the runs of the picture's palette that a scheme repaints, each `[first, count]` |
| `suits[].schemes` | 1 to 8 colour schemes: an `id`, a `name`, and a colour for any of the ramps. The page's swatch shows the colours of the first two ramps in the order of their names |

## A suit's picture

Draw the parts a scheme may repaint in runs of palette entries, each run one material from dark to light, and name the
runs in `ramps`. An entry of a run takes the scheme's colour as light or dark as that entry is beside the mean of the
run, so the picture keeps its shading; entries in no run keep their own colours.

## The name in the words

`{pilot}` in a conversation's words ([`words/<speaker>.json`](dialogue.md)), in what is said or in a reply, is the
pilot's name, in the lettering of whoever says it. A conversation's lines are broken by hand: leave room for
`name_length` letters in a line that names the pilot.

## What is kept

The choice is three text variables of the game, saved with it: `pilot.suit` and `pilot.scheme` (the ids) and
`pilot.name`. A saved game without them has the first suit, its first colours and the first name. The load and save
dialog writes each saved game's pilot beside its name.

# The list of items

*Experimental.* A game says what it trades in with `rules/items.json` ([schema](../schemas/items.schema.json)).
Without the file a game has the original games' list of 23 items. A pack with `own_rules = true` in its `game.toml`
must give the file.

```json
{"items": [
  {"id": "hull",  "family": "parts", "kind": "fitted", "name": "Hull plate"},
  {"id": "coin",  "family": "parts", "kind": "fitted", "currency": true},
  {"id": "fuel",  "family": "parts", "kind": "tank"},
  {"id": "ore",   "family": "goods", "kind": "carried"}
]}
```

| Key | What it is |
|---|---|
| `id` | a plain name, unique in the list (1 to 32 of `a-z`, `0-9`, `_`). Prices and rules name an item by it |
| `family` | the family the item is shown in, a plain name. A table of the trading page is one family |
| `kind` | `fitted` (a part of the ship: the ship's components), `carried` (goods in the hold: its resources) or `tank` (the contents of the fuel tank) |
| `name` | optional: the words the item is shown with (up to 64 characters) |
| `currency` | optional, default false: every species buys it, so it is in effect the money |
| `formerly` | optional: ids the item had before (at most 4). A saved game that names one is read as naming this item, so a renamed item keeps its counts |
| `added_later` | optional: the item was added after games had been saved. A saved game with no count or price of it is read with none held and the game's own price; without it such a save is refused |
| `outline` | optional: which outline of the [plain picture](layouts-engine_room.md#a-part-without-a-picture) the item is shown with while it has no picture of its own, for example `"round"`. The names are those of the pack's layouts; one they do not have stops the launcher. Left out, it is the usual plain picture |

**Its picture on the default trade page** is the pack's `pictures/goods/<id>.png`; without one the page takes the
program's own for the id or for the family, where it has one ([the names](packs.md#the-pages-a-pack-gets-by-default)),
and otherwise one of the kind. So `{"id": "hemp", "family": "rope"}` is shown as a rope.
The picture may be in full colour, where what its PNG says is clear (`rgba`) shows the page behind it, or a palette PNG,
in its own colours, where entry 0 is clear and nothing else is: the transparency a palette PNG may carry of its own is not
read, so keep entry 0 for the ground round the good.

**The number of an item** is its place in the list, counted from 0. A price row has one price for each item and a
holding one count for each `fitted` item and each `carried` one, in the order of the list. The list has 1 to 64 items,
at most one `tank` and at most one `currency` (not the tank's).

[starspeed-studio](studio.md#items) adds, changes and removes items in every file of the pack that has to say something of
them.

**The tank.** Asking a species for the `tank` item fills the tank to the game's tank number (`tank` in
`rules/numbers.json`); a species offers it only while the tank is below that, and only once to a table. The tank's
contents is never held or offered. A game with no `tank` item has no fuel to ask for.

**The tables of a deal.** The `fitted` and `tank` items are on the components table, the `carried` ones on the
resources table. On the original pages and on a page of two pages each deal is within one table, unless an offer's
row asks for `one_table`, and each side has the places the rule numbers give. A page of one page
([`one_page`](layouts-trade.md#one-page-for-every-family)) and the default page have one table for every kind of
item and one deal for all of it, always.

## What follows the list

* `prices.json`: each row has one price for each item, as a list of the list's length or as an object keyed by the
  items' ids (`{"hull": 3}`; an item left out is not traded). The file must come after the items (a pack's list is read
  first; a mod cannot give or change items).
* `talk_prices.json` (`{"tables": {name: {"sells": ..., "buys": ...}}}`, see
  [`talk_prices.schema.json`](../schemas/talk_prices.schema.json)): the whole rows a conversation's offer opens the
  trade page with, each written as a row of `prices.json`. A page opened by an offer's name (the screen argument
  `table`) trades at that row in place of the species' own. A row may say `"one_table": true`: the page then
  makes the parts-and-stores table and the resources table one deal (what is on both is offered, requested, judged and
  settled together), so a request of one category may be paid with items of the other. Ordinary pages of two pages never
  do; a page of one page and the default page always do, so there the key changes nothing. It must
  come after the items. A table's name is 1 to 32 characters of `a` to `z`, `0` to `9` and `_`, and a game with its own
  rules must give every table that its conversations open (`trade_special:<name>`): one that is missing stops the launcher,
  naming the dialog file and the name.
* The Lua rules `trade.prices` (`sells`, `buys`) and `mining.mine` (`cargo`) have lists as long as the list of items:
  as many prices as items, as many counts as `carried` items. An answer of another length stops the mod, as a value out
  of range does.
* `rules/trade_refusals.json`: what a species will not give while the player offers something else, by the items'
  ids ([refusing to trade](layouts-trade.md#refusing-to-trade-while-something-is-on-the-table)).
* [The trading page's record](layouts-trade.md) gives a picture and a name for each item.

## What is refused

A key given twice in one object is read once, with its last value, as every file's reader does (the JSON parser keeps the
last). A key the reader does not know, a value of the wrong kind, an id or family that is not plain, a repeated id, a second
`tank` or `currency`, more than 64 items, or text of more than 64 KiB stops the launcher, naming `rules/items.json`
and the place. A mod that gives the file is refused.

## What the original games keep

Their list is the one the program always had, and their saved games keep their form: eighteen component counts, four
resource counts and rows of 23 + 23 prices.

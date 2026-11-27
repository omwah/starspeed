# Trade

How trading works in *Lightspeed* and *Hyperspeed*, as the original's trade code does it, checked against it.
The model is `games::trade::session`.

## Items

Twenty-three items, numbered as the original numbers them:

| Items | What |
|---|---|
| 0 – 17 | ship components (turbine, burners, blasters, targeters, navigators, ..., data casings) |
| 18 | fuel |
| 19 – 22 | resources (radioactives, water, organics, metal) |

Item 17, **data casings**, is bought by every race. It works as the currency: a new game starts with
15 of them, and nothing else.

## Prices

Each of the 17 alien races (29 in Hyperspeed) has a **price row** of 46 bytes in the program file: 23 *sell* prices
(what the race charges for its own item; 0 means it does not sell it), then 23 *buy* prices (what it
pays for the player's item; 0 means it does not buy it). A race's row is indexed by its race number
less 2. Fuel is always 1 where it is sold.

Every race trades something; the Balathide, Jot and Monad sell only fuel. Specialities show in the
rows: the Dignee charge 24 for a Magellan navigator, the Vorticella 15 for a Fel-built item, the
Lutin 10 for a targeter.

## The table

The player puts items on the table one unit at a time. Components and resources are **separate
deals** with separate tables.

* **Offer** an item: the player must have one left, and the race must buy it. It adds the race's
  *buy* price to the offer's value.
* **Request** an item: the race must sell it. It adds the race's *sell* price to the request's value.
* At most **12** units per side for components, **8** for resources.
* **Fuel** can be requested only while the tank is below 500 (full), and once per table. It cannot be
  offered, and the player does not hold it as an item.

## The deal

A deal is accepted when **offer value ≥ request value** and **both are non-zero**. Then the offered
units leave the player's holdings and the requested units arrive; requesting fuel fills the tank to 500
instead of adding an item. A refused deal changes nothing. Clearing the table puts everything back.

Nothing is committed until a deal is accepted: the original takes offered items out of the player's
visible holdings as they are placed and returns them on cancel, which is the same thing seen from the
player's side.

## The page

Trading is reached from a conversation, when the race offers it. The page is the original's: the player's
items and the race's in two lists, the table between them with the value bar, and the buttons (accept,
cancel, the engine room, the values view, exit), played with the pointer as in the original, with a caption
for what the pointer is over. With the keys it also works as in the original: the arrows walk the lists and
select puts the entry on the table; the space bar moves the keys to the buttons, where the arrows move the
mark and select presses the marked button, and the space bar goes back to the lists. In the values view the
keys are always at its buttons. The [controls](../controls.md) add shortcuts: `A` settles the deal, `C`
clears the table and Escape leaves. Some talks trade at special prices or draw the
race's prices afresh.

## Verification

A comparison drives the original's trade routines
and the model through the same random sessions, from the real price rows, and compares
the totals, slot counts, holdings and fuel after every step (about 29,000 steps, 430 accepted deals).
Changing the acceptance rule, a slot limit or the fuel refill each makes it fail.

## What trading leaves behind

A race is traded with from a talk, so the conversation decides who will deal. Opening the trade page marks
the race's record, and the page's values view steps through the races so marked (and those a conversation
has told of). A visit to the home base also adds a data casing for every fifty days away, at most fifteen
(`home_refit`).

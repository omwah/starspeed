# Survey and mining

Each star system has 11 resource deposit slots (the third per-system table in the cluster files).
A deposit byte is `0xFF` for an empty slot; otherwise its low nibble is the deposit type and `0x10` is
added once it has been mined.

## Mining rule (`games/common/survey`)

`survey::mine(hold, site)` tries to mine the selected slot. It refuses, in this order:

1. the system is not on the screen (`not_in_view`);
2. the ship is not at that system (`not_here`);
3. no pods are left (`no_pods`); a new game starts with 3;
4. the system's own flag (trailer byte 2) is clear (`not_minable`);
5. no slot is selected, or the slot is empty (`no_deposit`);
6. the deposit is already mined (`already_mined`).

Otherwise one pod is used, the stock for the deposit type goes up by one, and the deposit gets the
mined marker. Types 0-4 have a stock; types 5-15 are still consumed but add to no stock, as in the
original. `mining_hold` (pods and five stocks) is a player component and is saved.

## Not decoded

- What trailer byte 2 means beyond "must be non-zero".
- How the five ore stocks relate to the four resource items in trade.

A comparison runs the original routine over 4,000 seeded situations and compares the
refusal, pods, stocks and deposit byte; it is mutation-checked.

## In the game

As in the original, mining is done from the star chart: on the information page of a planet (`I`, then
choose the planet), `M` mines that planet's deposit. The ship must be at that system and the system's own flag
set; the refusals come in the original's order and their words are read from the game's files
(`chart.mine_words` in the manifest). What is mined also goes into the hold's resource counts.

The system page (only the tests and a copy of the game without the cockpit's files reach it) has a MINE A
DEPOSIT entry when the ship is at that system: it mines the first deposit that is not yet mined, without the
system's flag.

#!/usr/bin/env python3
"""Solves The Long Ebb's economy by search, from the game's own rule files.

It reads what the game says and nothing else: the items (rules/items.json), the prices
(prices.json, with what single systems change in them), the talk offers (talk_prices.json), the ship and its new fit (rules/ship.json), the
starting goods (content/starting_goods.json), the numbers (rules/numbers.json), the systems
(clusters/1.json) and the numbers its scripts share (numbers.lua: the length of a leg, the days a leg
takes, the deadline, the fuel a leg burns and how far a deal may be over the request).

What it proves, by search, for each ending of the game:

  * Fair wind: three loans handed over at Harbour before the deadline, none of them the stolen weld
    and no deposit mined at Slag (which costs the Orrow's good will).
  * Cast off: the same, by any means (the stolen weld, the Slag deposits).
  * Wintering: the deadline arrives with the tug still flying.

and what it costs: the fewest of the ship's fitted parts a route gives up, and the fewest days.

The model is the economy alone: journeys (a leg for each started leg length, so many days and so much
fuel by the drive's working pairs), mining (one scoop pod for a deposit, Lowwater drowned from its
day), fuel (asking for it fills the tank) and deals. A deal is within one table: a loan, which is a
resource, is paid with resources (ice) at the species' ordinary row, or, through one of a talk's
offers (whose rows ask for one table), with parts. Pods and fuel are paid with one unit of a store the species buys at a price the deal rule allows. Fights and conversations are left out: a route
here is one whose fleets are paid off or never met. The search is over the payment each loan is
bought with (found from the rows, so it follows the files) and over the route, not over every deal
the player could make; the least parts it reports are the least for such routes.

Usage: solve_economy.py [--game DIR] [--no-offers] [--routes] [--strict] [--mining-model]

Its scope: the economy only (journeys, mining, fuel, deals), not fights or conversations, and an
offer is used once in a route. An offer whose name ends in `_second` is a species' second copy of a
loan its first offer already sells (a friend's price after the first deal): a route may not buy its
first copy there, so such an offer is not searched. The checks are printed: Fair wind costs at
least five parts, no winning route keeps every fitted part, the cheapest route ends by day 30,
every journey is one to three legs. With `--strict` a failed check fails the run. Exit status 0 when every ending is reachable (and, with `--strict`, the
checks hold), 1 otherwise.
"""
import argparse
import heapq
import itertools
import json
import math
import re
import sys
from pathlib import Path

START_DAY = 0


def read_json(root, path):
    """Reads a JSON file of the game."""
    return json.loads((root / path).read_text())


def read_numbers_lua(root):
    """Reads the lines `name = whole number` of numbers.lua."""
    out = {}
    for line in (root / "numbers.lua").read_text().splitlines():
        found = re.match(r"^\s*([a-z_]+)\s*=\s*(-?[0-9]+),?\s*(--.*)?$", line)
        if found:
            out[found.group(1)] = int(found.group(2))
    return out


class game:
    """What the game's files say, in the shapes the search wants."""

    def __init__(self, root):
        items = read_json(root, "rules/items.json")["items"]
        self.ids = [i["id"] for i in items]
        self.index = {name: n for n, name in enumerate(self.ids)}
        self.tank_item = next(i["id"] for i in items if i["kind"] == "tank")
        self.resources = {i["id"] for i in items if i["kind"] == "carried"}
        self.numbers = read_numbers_lua(root)
        rules = read_json(root, "rules/numbers.json")
        self.tank = rules["tank"]
        self.places = rules["component_places"]
        self.resource_places = rules["resource_places"]
        ship = read_json(root, "rules/ship.json")
        self.parts = []
        for bay in ship["new_ship"]["fitted"].values():
            for part in bay:
                if part:
                    self.parts.append(part)
        self.part_ids = sorted(set(self.parts))
        self.start_parts = {p: self.parts.count(p) for p in self.part_ids}
        self.stores = dict(read_json(root, "content/starting_goods.json"))
        # (The starting pods are the pods of the search's state, not a store paid away.)
        self.start_pods = self.stores.pop("scoop_pod", 0)
        species = read_json(root, "species.json")["species"]
        self.name_of = {s["number"]: s["name"] for s in species}
        prices = read_json(root, "prices.json")
        self.rows = {n: self._row(r) for n, r in prices["species"].items()}
        offers = read_json(root, "talk_prices.json")["tables"]
        self.offers = {n: (self._row({k: v for k, v in r.items() if k != "one_table"}),
                           bool(r.get("one_table"))) for n, r in offers.items()}
        # (Which species an offer is the row of: the name before its first underscore.)
        self.offer_of = {n: n.split("_")[0] for n in offers}
        self.offers = {n: o for n, o in self.offers.items() if not n.endswith("_second")}
        # (A system taken out of new games is no part of them.)
        self.systems = [s for s in read_json(root, "clusters/1.json")["systems"] if not s.get("retired")]
        # The row each system's people trade at there (None: nobody trades there).
        changes = {n.lower(): c for n, c in prices.get("systems", {}).items()}
        self.rows_at = [self._row_at(s, changes.get(s.get("id", s["name"]).lower(), {})) for s in self.systems]
        self.loans = ["tide_chart", "keel_weld", "wake_line"]

    def _row(self, row):
        """A row of prices.json as (sells, buys) by item id: each is an object keyed by id or a
        list of one price for each item in the order of rules/items.json (a zero is not traded)."""
        def named(prices):
            if isinstance(prices, list):
                return {self.ids[n]: p for n, p in enumerate(prices) if p}
            return dict(prices)
        return (named(row["sells"]), named(row["buys"]))

    def _row_at(self, system, changes):
        """The row of the people who hold a system, with what the system changes in it: a `change`
        leaves a price from 1 to 127 and does nothing to an item that is not traded; a `price` is
        the price (0: not traded there)."""
        row = self.rows.get(self.name_of.get(system.get("species", 0)))
        if row is None:
            return None
        out = []
        for side, prices in zip(("sells", "buys"), row):
            here = {i: p for i, p in prices.items() if p}
            for item, by in changes.get("change", {}).get(side, {}).items():
                if item in here:
                    here[item] = min(127, max(1, here[item] + by))
            here.update(changes.get("price", {}).get(side, {}))
            out.append({i: p for i, p in here.items() if p})
        return tuple(out)

    def distance(self, a, b):
        """The distance between two systems, a whole number of units."""
        pa, pb = self.systems[a]["position"], self.systems[b]["position"]
        return int(math.sqrt(sum((x - y) ** 2 for x, y in zip(pa, pb))))

    def legs(self, a, b):
        """The legs of a journey: one for each started leg length."""
        return max(1, -(-self.distance(a, b) // self.numbers["leg_length"]))

    def burn(self, pairs):
        """The fuel a leg burns with this many working pairs (None: the tug cannot fly)."""
        if pairs >= 3:
            return self.numbers["fuel_three_pairs"]
        if pairs == 2:
            return self.numbers["fuel_two_pairs"]
        if pairs == 1:
            return self.numbers["fuel_one_pair"]
        return None


def multisets(buys, have, low, high, places):
    """Every multiset of the items in `have` (item -> count) that the row `buys` takes, worth from
    `low` to `high` in all, in at most `places` units, with no unit to spare (taking any one away leaves
    it worth less than `low`). As lists of (item, count)."""
    kinds = [i for i in sorted(have) if have[i] > 0 and buys.get(i, 0) > 0]
    found = []

    def go(at, value, units, taken):
        if low <= value <= high and all(value - buys[i] < low for i, _ in taken):
            found.append(list(taken))
        if at == len(kinds) or units == places or value > high:
            return
        item = kinds[at]
        go(at + 1, value, units, taken)
        for count in range(1, min(have[item], places - units) + 1):
            taken.append((item, count))
            go(at + 1, value + buys[item] * count, units + count, taken)
            taken.pop()
            if value + buys[item] * count > high:
                break

    go(0, 0, 0, [])
    return found


def payments(g, at, loan):
    """The ways `loan` is bought at the system `at`, from the people who hold it: (ice, parts as
    {part: count}, offer name or None)."""
    margin = g.numbers["deal_margin"]
    out = []
    species = g.name_of[g.systems[at]["species"]]
    sells, buys = g.rows_at[at]
    if loan in sells:
        # (At the ordinary row a resource is paid with resources: the ice the species buys.)
        ice = "ballast_ice"
        if ice in buys:
            for n in range(1, g.resource_places + 1):
                if sells[loan] <= n * buys[ice] <= sells[loan] + margin:
                    out.append((n, {}, None))
    for name, ((o_sells, o_buys), one_table) in g.offers.items():
        if g.offer_of[name] != species or loan not in o_sells or not one_table:
            continue
        for give in multisets(o_buys, g.start_parts, o_sells[loan], o_sells[loan] + margin, g.places):
            out.append((0, dict(give), name))
    return out


def single_unit(buys, price, margin, have):
    """The items of `have` one unit of which pays `price` (to `price` plus the margin) at a row."""
    return [i for i in sorted(have) if have[i] > 0 and price <= buys.get(i, 0) <= price + margin]


def mine_once(pods, ice, left):
    """What one mining does: a deposit still there and a pod to spend give one ballast ice for one pod.
    Returns the new (pods, ice, left) or None when nothing is mined. The search and `--mining-model`
    both go through this, so that the game's own rule can be compared with the model's."""
    if left < 1 or pods < 1:
        return None
    return pods - 1, ice + 1, left - 1


def mining_model(g):
    """For each system and each number of pods the ship has, what mining there until nothing more
    can be mined leaves: the pods and the ice (what the search assumes), as a JSON-able list."""
    out = []
    for n, s in enumerate(g.systems):
        deposits = len(s.get("deposits", []))
        rows = []
        for pods in range(0, deposits + 3):
            state = (pods, 0, deposits)
            while (step := mine_once(*state)) is not None:
                state = step
            rows.append({"pods": pods, "pods_left": state[0], "ice": state[1], "deposits_left": state[2]})
        out.append({"index": n, "name": s["name"], "deposits": deposits, "results": rows})
    return out


def search(g, target, with_offers, stolen_ok, slag_ok, goal, budget):
    """Best-first search from the start; the state is the place, the day, the fuel, the loans held,
    the pods, ice, deposits, stores and parts. `goal` is 'win' (the three loans handed over at Harbour
    before the deadline; `target` 'fair' also forbids the stolen weld and Slag) or 'winter' (the
    deadline arrives). A route may give up at most `budget` parts. Returns (parts, days, route) or
    None."""
    deadline = g.numbers["deadline"]
    margin = g.numbers["deal_margin"]
    days_a_leg = g.numbers["days_a_leg"]
    names = [s["name"] for s in g.systems]
    harbour = next(n for n, s in enumerate(g.systems) if s.get("species") == 5)
    drowns = [s.get("fields", {}).get("drowns_on", 0) for s in g.systems]
    deposits = tuple(len(s.get("deposits", [])) for s in g.systems)
    store_names = sorted(g.stores)
    part_names = g.part_ids
    traded = [n for n, r in enumerate(g.rows_at) if r is not None]
    holder = {n: g.name_of[g.systems[n]["species"]] for n in traded}
    pods_price = {n: g.rows_at[n][0]["scoop_pod"] for n in traded if "scoop_pod" in g.rows_at[n][0]}
    fuel_price = {n: g.rows_at[n][0][g.tank_item] for n in traded if g.tank_item in g.rows_at[n][0]}
    options = {}  # by the loan and the system it is bought at
    for loan in g.loans:
        for n in traded:
            found = payments(g, n, loan) if with_offers else [
                p for p in payments(g, n, loan) if p[2] is None]
            if found:
                options[(loan, n)] = found
    # State: (system, day, fuel, loans mask, pods, ice, deposits, stores, parts, flags)
    stores0 = tuple(g.stores[n] for n in store_names)
    parts0 = tuple(g.start_parts[n] for n in part_names)
    start = (0, START_DAY, g.tank, 0, g.start_pods, 0, deposits, stores0, parts0, 0)
    counter = itertools.count()
    heap = [(0, START_DAY, next(counter), start, [])]
    seen = {}  # (a state without its day and fuel) -> the (day, fuel) pairs it was reached with
    total_deposits = sum(deposits)
    full = (1 << len(g.loans)) - 1

    def parts_given(parts):
        return sum(g.start_parts.values()) - sum(parts)

    def pairs(parts):
        return min(parts[part_names.index("spin_coil")], parts[part_names.index("thrust_bell")])

    while heap:
        _, day, _, state, route = heapq.heappop(heap)
        at, day, fuel, loans, pods, ice, left, stores, parts, flags = state
        # (A state reached no later and with no less fuel than this one makes it needless.)
        reached = seen.setdefault((at, loans, pods, ice, left, stores, parts, flags), [])
        if any(d <= day and f >= fuel for d, f in reached):
            continue
        reached.append((day, fuel))
        if len(seen) > 1500000:
            raise SystemExit("the search grew past its bound of 1500000 states")
        if goal == "win" and at == harbour and loans == full and day < deadline:
            fair = not (flags & 1) and not (flags & 2)
            if target == "cast" or fair:
                return parts_given(parts), day, route
        if goal == "winter" and day >= deadline:
            return parts_given(parts), day, route
        if day >= deadline:
            continue

        def push(new, step):
            given = parts_given(new[8])
            if given > budget:
                return
            # (Needless if the ice still wanted cannot be had: what is not yet held of the loans
            # needs at least the ice of its cheapest payment the parts left allow, and the
            # deposits that are still open are all the ice there will be.)
            need = 0
            for li, loan in enumerate(g.loans):
                if not new[3] >> li & 1:
                    need += min((o[0] for n in traded for o in options.get((loan, n), [])
                                 if sum(o[1].values()) <= budget - given
                                 and not (loan == "keel_weld" and holder[n] == "sesh" and not stolen_ok)),
                                default=99)
            open_ice = sum(c for i, c in enumerate(new[6])
                           if not (drowns[i] and new[1] >= drowns[i])
                           and (slag_ok or names[i] != "Slag"))
            if need > new[5] + open_ice:
                return
            key = (-bin(new[3]).count("1") * 100 + new[1]) if goal == "win" else -new[1]
            heapq.heappush(heap, (key, new[1], next(counter), new, route + [step]))

        # Journeys.
        burn = g.burn(pairs(parts))
        if burn is not None:
            for to in range(len(g.systems)):
                if to != at and fuel >= burn * g.legs(at, to):
                    legs = g.legs(at, to)
                    push((to, day + days_a_leg * legs, fuel - burn * legs, loans, pods, ice, left,
                          stores, parts, flags),
                         f"fly {names[at]} -> {names[to]} ({legs} legs, day {day + days_a_leg * legs})")
        # Mining.
        mined = mine_once(pods, ice, left[at])
        if mined is not None and not (drowns[at] and day >= drowns[at]):
            is_slag = names[at] == "Slag"
            if slag_ok or not is_slag:
                new_left = left[:at] + (mined[2],) + left[at + 1:]
                push((at, day, fuel, loans, mined[0], mined[1], new_left, stores, parts,
                      flags | (2 if is_slag else 0)), f"mine {names[at]}")
        if at not in holder:
            continue
        sp = holder[at]
        if drowns[at] and day >= drowns[at] and g.systems[at]["kind"] == "colony":
            continue
        buys = g.rows_at[at][1]
        # Pods and fuel: one unit of a store the row buys at a price the rule allows.
        for what, price_of in (("scoop_pod", pods_price), ("fuel", fuel_price)):
            if at not in price_of or (what == "fuel" and fuel >= g.tank):
                continue
            have = {n: stores[store_names.index(n)] for n in store_names}
            for item in single_unit(buys, price_of[at], margin, have):
                new_stores, new_parts = list(stores), list(parts)
                if item in store_names:
                    new_stores[store_names.index(item)] -= 1
                else:
                    new_parts[part_names.index(item)] -= 1
                if what == "scoop_pod" and pods + ice >= total_deposits:
                    continue
                push((at, day, g.tank if what == "fuel" else fuel, loans, pods + (what == "scoop_pod"),
                      ice, left, tuple(new_stores), tuple(new_parts), flags),
                     f"at {names[at]}: {what} for 1 {item}")
        # Loans.
        for li, loan in enumerate(g.loans):
            if loans >> li & 1 or (loan, at) not in options:
                continue
            if loan == "keel_weld" and sp == "sesh" and not stolen_ok:
                continue
            for n_ice, give, offer in options[(loan, at)]:
                if n_ice > ice or any(parts[part_names.index(p)] < c for p, c in give.items()):
                    continue
                if offer and flags >> (2 + sorted(g.offers).index(offer)) & 1:
                    continue
                new_parts = list(parts)
                for p, c in give.items():
                    new_parts[part_names.index(p)] -= c
                new_flags = flags | (1 if loan == "keel_weld" and sp == "sesh" else 0)
                if offer:
                    new_flags |= 1 << (2 + sorted(g.offers).index(offer))
                pay = (f"{n_ice} ice" if n_ice else ", ".join(f"{c} {p}" for p, c in give.items()))
                push((at, day, fuel, loans | 1 << li, pods, ice - n_ice, left, stores,
                      tuple(new_parts), new_flags),
                     f"at {names[at]}: {loan} for {pay}" + (f" (offer {offer})" if offer else ""))
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--game", default=str(Path(__file__).resolve().parent.parent))
    parser.add_argument("--no-offers", action="store_true", help="leave a talk's offers out")
    parser.add_argument("--routes", action="store_true", help="print each route")
    parser.add_argument("--strict", action="store_true", help="fail when a check fails")
    parser.add_argument("--mining-model", action="store_true",
                        help="print what the search assumes mining does, as JSON, and stop")
    args = parser.parse_args()
    g = game(Path(args.game))
    if args.mining_model:
        print(json.dumps(mining_model(g), indent=1))
        return 0
    deadline = g.numbers["deadline"]
    out = {}
    for label, target, goal, stolen, slag in [
        ("Fair wind", "fair", "win", False, False),
        ("Cast off", "cast", "win", True, True),
        ("Wintering", "cast", "winter", True, True),
    ]:
        # (Only Fair wind is asked for its fewest parts, by raising the parts a route may give up until
        # one is found. Cast off is asked whether a route exists with as many as Fair wind's, which
        # it may use as well, and Wintering likewise.)
        out[label] = None
        if label == "Fair wind":
            budgets = range(0, len(g.parts) + 1)
        elif label == "Cast off":
            budgets = [out["Fair wind"][0] if out["Fair wind"] else len(g.parts)]
        else:
            budgets = [out["Fair wind"][0] if out["Fair wind"] else len(g.parts)]
        for budget in budgets:
            out[label] = search(g, target, not args.no_offers, stolen, slag, goal, budget)
            if out[label] is not None:
                break
    for label, found in out.items():
        if found is None:
            print(f"{label}: NOT REACHABLE before day {deadline}")
            continue
        given, day, route = found
        print(f"{label}: reachable, {given} parts given up, on day {day}"
              + (" (the fewest)" if label == "Fair wind" else ""))
        if args.routes:
            for step in route:
                print("   ", step)
    checks = []
    fair = out["Fair wind"]
    if fair:
        checks.append(("Fair wind costs at least five parts", fair[0] >= 5))
        checks.append(("no winning route keeps all the fitted parts", fair[0] >= 1))
        checks.append(("the fewest parts route ends by day 30", fair[1] <= 30))
    longest = max(g.legs(a, b) for a in range(len(g.systems)) for b in range(len(g.systems)) if a != b)
    checks.append(("every journey is one to three legs (the longest is %d)" % longest, longest <= 3))
    for text, holds in checks:
        print(("ok   " if holds else "FAIL ") + text)
    reachable = all(v is not None for v in out.values())
    held = all(holds for _, holds in checks)
    return 0 if reachable and (held or not args.strict) else 1


if __name__ == "__main__":
    sys.exit(main())

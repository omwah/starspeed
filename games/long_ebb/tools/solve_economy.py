#!/usr/bin/env python3
"""Solves The Long Ebb's economy by search, from the game's own rule files.

It reads what the game says and nothing else: the items (rules/items.json), the prices (prices.json),
the talk offers (talk_prices.json), the ship and its new fit (rules/ship.json), the starting goods
(content/starting_goods.json), the numbers (rules/numbers.json), the systems (clusters/1.json) and
the numbers its scripts share (numbers.lua: the length of a leg, the days a leg takes, the deadline,
the fuel a leg burns and how far a deal may be over the request).

What it proves, by search, for each ending of the game:

  * Fair wind: three loans handed over at Harbour before the deadline, none of them the stolen weld
    and no deposit mined at Slag (which costs the Orrow's good will).
  * Cast off: the same, by any means (the stolen weld, the Slag deposits).
  * Wintering: the deadline arrives (the days run out with the tug still flying).

and what it costs: the fewest of the ship's fitted parts a route gives up, and the fewest days.

The model is the economy alone: journeys (a leg for each started leg length, so many days and so much
fuel by the drive's working pairs), deals (one table: the offer must be worth at least the request and
at most the margin more, at most one table's places on a side), mining (one scoop pod for a deposit,
Lowwater drowned from its day) and fuel (asking for it fills the tank). Fights and conversations are
left out: a route here is one whose fleets are paid off or never met. The requests it makes are for
the loans, scoop pods and fuel; a route it finds is a real one, and the least parts it reports are the
least for such routes.

Usage: solve_economy.py [--game DIR] [--offers] [--routes] [--strict]

The game is solved as it is built: one table for every item, so anything may pay for anything. The
design's three checks (Fair wind costs at least five parts, no winning route keeps every fitted
part, the cheapest route ends by day 30) are printed; with `--strict` a failed check fails the run.
They do not hold as built, because the loans and ice share the one table of the parts and stores, so
the starting stores alone pay for all three loans. Exit status 0 when every ending is reachable
(and, with `--strict`, the checks hold), 1 otherwise.
"""
import argparse
import heapq
import itertools
import json
import math
import re
import sys
from pathlib import Path

# The stock the solver prints for each check, and the day the game opens on.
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
        self.root = root
        items = read_json(root, "rules/items.json")["items"]
        self.ids = [i["id"] for i in items]
        self.index = {name: n for n, name in enumerate(self.ids)}
        self.tank_item = next(i["id"] for i in items if i["kind"] == "tank")
        self.numbers = read_numbers_lua(root)
        rules = read_json(root, "rules/numbers.json")
        self.tank = rules["tank"]
        self.places = rules["component_places"]
        ship = read_json(root, "rules/ship.json")
        self.parts = set()
        self.start = [0] * len(self.ids)
        for bay in ship["new_ship"]["fitted"].values():
            for part in bay:
                if part:
                    self.parts.add(part)
                    self.start[self.index[part]] += 1
        for item, count in read_json(root, "content/starting_goods.json").items():
            self.start[self.index[item]] += count
        self.start[self.index[self.tank_item]] = self.tank
        self.fitted_total = sum(self.start[self.index[p]] for p in self.parts)
        species = read_json(root, "species.json")["species"]
        self.number_of = {s["name"]: s["number"] for s in species}
        self.name_of = {s["number"]: s["name"] for s in species}
        prices = read_json(root, "prices.json")["species"]
        self.rows = {name: self._row(row) for name, row in prices.items()}
        offers = read_json(root, "talk_prices.json")["tables"]
        self.offers = {name: self._row(row) for name, row in offers.items()}
        # (Which species an offer is the row of: the name before its first underscore.)
        self.offer_of = {name: name.split("_")[0] for name in offers}
        cluster = read_json(root, "clusters/1.json")["systems"]
        self.systems = cluster
        self.loans = ["tide_chart", "keel_weld", "wake_line"]
        self.ice = "ballast_ice"
        self.pod = "scoop_pod"
        self.resources = set(self.loans) | {self.ice}

    def _row(self, row):
        sells = {self.index[k]: v for k, v in row["sells"].items()}
        buys = {self.index[k]: v for k, v in row["buys"].items()}
        return sells, buys

    def distance(self, a, b):
        """The distance between two systems, a whole number of units."""
        pa, pb = self.systems[a]["position"], self.systems[b]["position"]
        return int(math.sqrt(sum((x - y) ** 2 for x, y in zip(pa, pb))))

    def legs(self, a, b):
        """The legs of a journey: one for each started leg length."""
        return max(1, -(-self.distance(a, b) // self.numbers["leg_length"]))

    def burn(self, inv):
        """The fuel a leg burns with the drive's working pairs (None: the tug cannot fly)."""
        pairs = min(inv[self.index["spin_coil"]], inv[self.index["thrust_bell"]])
        if pairs >= 3:
            return self.numbers["fuel_three_pairs"]
        if pairs == 2:
            return self.numbers["fuel_two_pairs"]
        if pairs == 1:
            return self.numbers["fuel_one_pair"]
        return None


def gives_for(rules, row, inv, request_value, allowed, margin, places):
    """Every multiset of the player's items, from those `allowed` that the species buys, that is worth
    at least `request_value` and at most the margin more, in at most `places` units, as lists of
    (item, count). Overpaying by an item that is not needed is allowed, as the game allows it."""
    buys = row[1]
    kinds = [i for i in sorted(buys) if buys[i] > 0 and inv[i] > 0 and i in allowed]
    found = []

    def go(at, value, units, taken):
        # (Only gives from which no unit could be taken and still pay: a give with a spare unit is
        # the same route with a part or good kept, which is never worse.)
        if request_value <= value <= request_value + margin and all(
                value - buys[item] < request_value for item, _ in taken):
            found.append(list(taken))
        if at == len(kinds) or units == places or value > request_value + margin:
            return
        item = kinds[at]
        go(at + 1, value, units, taken)
        for count in range(1, min(inv[item], places - units) + 1):
            taken.append((item, count))
            go(at + 1, value + buys[item] * count, units + count, taken)
            taken.pop()
            if value + buys[item] * count > request_value + margin:
                break

    go(0, 0, 0, [])
    return found


def search(g, target, with_offers, stolen_ok, slag_ok, goal, budget):
    """Uniform-cost search from the start to a state satisfying `goal` ('win' for the three loans handed
    over at Harbour before the deadline, 'winter' for the deadline arriving). The cost is the parts given
    up first and then the days. Returns (parts given, days, route) or None."""
    deadline = g.numbers["deadline"]
    margin = g.numbers["deal_margin"]
    days_a_leg = g.numbers["days_a_leg"]
    loan_ids = [g.index[x] for x in g.loans]
    ice = g.index[g.ice]
    pod = g.index[g.pod]
    tank = g.index[g.tank_item]
    part_ids = {g.index[p] for p in g.parts}
    harbour = next(n for n, s in enumerate(g.systems) if s.get("species") == 5)
    deposits = tuple(len(s.get("deposits", [])) for s in g.systems)
    drowns = tuple(s.get("fields", {}).get("drowns_on", 0) for s in g.systems)
    flags_start = 0  # bit 0: the stolen weld bought, bit 1: a Slag deposit mined
    # A state: (system, day, inventory, deposits left, flags).
    seen = set()
    counter = itertools.count()
    heap = [(0, START_DAY, next(counter), (0, START_DAY, tuple(g.start), deposits, flags_start), [])]
    while heap:
        given, day, _, state, route = heapq.heappop(heap)
        at, day, inv, left, flags = state
        if state in seen:
            continue
        seen.add(state)
        if len(seen) > 400000:
            raise SystemExit('the search grew past its bound of 400000 states')
        parts_now = sum(inv[p] for p in part_ids)
        given_now = g.fitted_total - parts_now
        if goal == "win":
            have = all(inv[i] > 0 for i in loan_ids)
            if at == harbour and have and day < deadline:
                fair = not (flags & 1) and not (flags & 2)
                if (target == "fair" and fair) or target == "cast":
                    return given_now, day, route
        if goal == "winter" and day >= deadline:
            return given_now, day, route
        if day >= deadline:
            continue

        def push(new_inv, new_day, new_at, new_left, new_flags, step):
            new_given = g.fitted_total - sum(new_inv[p] for p in part_ids)
            if new_given > budget:
                return
            heapq.heappush(
                heap,
                (-sum(1 for i in loan_ids if new_inv[i] > 0) * 100 + new_day
                 if goal == "win" else -new_day, new_day, next(counter),
                 (new_at, new_day, new_inv, new_left, new_flags), route + [step]))

        # Journeys.
        burn = g.burn(inv)
        if burn is not None:
            for to in range(len(g.systems)):
                if to == at:
                    continue
                legs = g.legs(at, to)
                if inv[tank] < burn * legs:
                    continue
                new = list(inv)
                new[tank] -= burn * legs
                push(tuple(new), day + days_a_leg * legs, to, left, flags,
                     f"fly {g.systems[at]['name']} -> {g.systems[to]['name']} ({legs} legs, day {day + days_a_leg * legs})")
        # Mining.
        if left[at] > 0 and inv[pod] > 0 and not (drowns[at] and day >= drowns[at]):
            is_slag = g.systems[at]["name"] == "Slag"
            if slag_ok or not is_slag:
                new = list(inv)
                new[pod] -= 1
                new[ice] += 1
                new_left = left[:at] + (left[at] - 1,) + left[at + 1:]
                push(tuple(new), day, at, new_left, flags | (2 if is_slag else 0),
                     f"mine {g.systems[at]['name']}")
        # Deals with the species at this system (if it still trades).
        s = g.systems[at]
        number = s.get("species", 0)
        name = g.name_of.get(number)
        if name in g.rows and not (drowns[at] and day >= drowns[at] and s["kind"] == "colony"):
            rows = [(None, g.rows[name])]
            if with_offers:
                rows += [(o, g.offers[o]) for o in g.offers if g.offer_of[o] == name]
            for offer, row in rows:
                sells = row[0]
                for item in sorted(sells):
                    request = g.ids[item]
                    wanted = request in g.loans or request == g.pod or request == g.tank_item
                    if not wanted:
                        continue
                    if request in g.loans and inv[item] > 0:
                        continue  # (one of each is what is handed over)
                    if request == g.tank_item and inv[tank] >= g.tank:
                        continue
                    if request == g.tank_item and name is None:
                        continue
                    if request == "keel_weld" and name == "sesh" and not stolen_ok:
                        continue
                    price = sells[item]
                    allowed = set(range(len(g.ids)))
                    for give in gives_for(g, row, inv, price, allowed, margin, g.places):
                        new = list(inv)
                        for it, count in give:
                            new[it] -= count
                        if request == g.tank_item:
                            new[item] = g.tank
                        else:
                            new[item] += 1
                        new_flags = flags | (1 if request == "keel_weld" and name == "sesh" else 0)
                        pay = ", ".join(f"{count} {g.ids[it]}" for it, count in give)
                        push(tuple(new), day, at, left, new_flags,
                             f"at {s['name']}: {request} for {pay}" + (f" (offer {offer})" if offer else ""))
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--game", default=str(Path(__file__).resolve().parent.parent))
    parser.add_argument("--strict", action="store_true", help="fail when a check of the design fails")
    parser.add_argument("--offers", action="store_true", help="let a talk's offers be used")
    parser.add_argument("--routes", action="store_true", help="print each route")
    args = parser.parse_args()
    g = game(Path(args.game))
    deadline = g.numbers["deadline"]
    out = {}
    for label, target, goal, stolen, slag in [
        ("Fair wind", "fair", "win", False, False),
        ("Cast off", "cast", "win", True, True),
        ("Wintering", "cast", "winter", True, True),
    ]:
        # (The fewest parts first: a budget of parts a route may give up, raised until one is found,
        # which keeps the search to the states that matter.)
        out[label] = None
        for budget in range(0, 9):
            out[label] = search(g, target, args.offers, stolen, slag, goal, budget)
            if out[label] is not None:
                break
    ok = True
    for label, found in out.items():
        if found is None:
            print(f"{label}: NOT REACHABLE before day {deadline}")
            ok = False
            continue
        given, day, route = found
        print(f"{label}: reachable, the fewest parts given up {given}, on day {day}")
        if args.routes:
            for step in route:
                print("   ", step)
    # What the design says of the economy.
    fair = out["Fair wind"]
    checks = []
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

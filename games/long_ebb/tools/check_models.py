"""Checks the ship models against content/ships.json, and the models of the systems' worlds and suns.

    python3 tools/check_models.py

For each model: gltf_validator reports no errors or warnings; trimesh reads it; it has under 2,000
triangles (the tug under 3,000: see tools/models.md), as many as ships.json says; its bounds are the written bounds; every point is inside
one of its written boxes; every colour is one of the shared colours. Needs trimesh, numpy and
gltf_validator on the path. Exits 1 on any failure.

For each model of a world or a sun (tools/bodies3d.py, tools/bodies3d.md): the validator reports nothing; it
has fewer triangles than bodies3d.py allows it (a sun, a station and the comet's tails under 2,000, a world
under 20,000, and the ark under her own number, ark_mk2.py's LIMIT) and no more colours; no point is further
than 1 from its origin; every triangle has an area, its own three points, and normals that are its own face's, the way its
corners wind; every material is named by its colour run, its base colour is the run's last entry in the
shared palette, the colours it lists are its entries', and every entry of the run is in a ramp its place (or,
for a sun, its sun) may use; a face that is lit steps from dark to light. The ark is what ark_mk2.py builds: as
many triangles (each place's once, as bodies3d.py writes them), as long as it says along its +z about its origin,
the great ring the highest and the widest of it and nothing standing over her back but the deckhouses; and so is the ark with her sails spread
(models/ark_unfurled.glb, which is not of the set, has a number of triangles of its own and alone may reach
further than 1 from its origin), whose sails reach as far up as down and to each side; her hit boxes are at most 64 with numbers the game takes, nine tenths of her surface is within 60
units of one, and none stands where the docked tug lies or in its way in down her right side (her pictures are
drawn from the same builder: tools/bodies3d.md). The set's list (models/bodies.json) and the keys for the cockpit
(tools/scenery_next.json) are what bodies3d.py writes and name the models there are: a world and a sun for every
place, and the ark as Harbour's second body; and a second body is lit as its world is and lies clear of the world
between it and the arriving ship.
"""

import collections
import glob
import json
import os
import subprocess
import sys

sys.dont_write_bytecode = True

import numpy as np
import trimesh

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import glb_read  # noqa: E402
import ark_mk2  # noqa: E402
import bodies3d  # noqa: E402
import detail_levels  # noqa: E402
import stations  # noqa: E402

NAMES = ["hammer", "spark", "skiff", "kite", "gnat", "hornet", "maul", "hail_buoy", "bolt", "tug"]
NEAR = 2e-4
# The most triangles a model may have, less one: 2,000, and for the tug, which is five bays, three launch bays and
# a hull of 43 m, 3,000.
LIMIT = 2000
LIMITS = {"tug": 3000}


def lightness(entry):
    red, green, blue = bodies3d.P["colours"][entry]
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def normals_of(data, doc):
    """Each primitive's normals, in the order glb_read gives the parts."""
    blob = data[20 + int.from_bytes(data[12:16], "little") + 8:]
    out = []
    for prim in doc["meshes"][0]["primitives"]:
        a = doc["accessors"][prim["attributes"]["NORMAL"]]
        view = doc["bufferViews"][a["bufferView"]]
        start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        out.append(np.frombuffer(blob, dtype="<f4", count=a["count"] * 3, offset=start).reshape(-1, 3))
    return out


def the_stations():
    """The three stations (tools/stations.py): what is wrong with their record, their boxes and their docks."""
    failures = []
    path = os.path.join(ROOT, "content", "stations.json")
    with open(path, encoding="utf-8", newline="") as f:
        if f.read() != stations.record_text(bodies3d.B.LIGHTS):
            failures.append("content/stations.json is not what bodies3d.py writes")
    for name in stations.NAMES:
        made = stations.build(name)
        boxes = stations.hull(made)
        bad = []
        longest = max(stations.size(made))
        # (larger than the ark, which is 31,050 units long, and not so large that the tug, 100,000 units off
        # at its arrival, is near it: from 40,000 to 400,000 units)
        if not 40000 <= longest <= 400000:
            bad.append("is %d units at its longest" % longest)
        if len(boxes) > 192:
            bad.append("%d boxes" % len(boxes))
        # (a box's numbers are the game's: a corner from -32,768 to 32,767, a size to 32,767)
        if any(not -32768 <= v <= 32767 for b in boxes for v in b["from"]) or \
                any(not 1 <= v <= 32767 for b in boxes for v in b["size"]):
            bad.append("a box's numbers are out of range")
        covered = stations.coverage(made, boxes)
        if covered < 0.9:
            bad.append("%.3f of its surface is in a box" % covered)
        if not stations.way_in_is_clear(made, boxes):
            bad.append("a box stands in the tug bay or in the way into it")
        # (the tug, 1,040 long, 430 wide and 373 high, lies in the bay nose inward with room on every side)
        (x0, x1), (y0, y1), (z0, z1) = made.bay
        long, wide, high = (z1 - z0, x1 - x0, y1 - y0) if made.nose == (0, 0, 1) else (x1 - x0, y1 - y0, z1 - z0)
        if long < 1040 + 600 or wide < 430 + 300 or high < 373 + 300:
            bad.append("the bay is %d x %d x %d" % (x1 - x0, y1 - y0, z1 - z0))
        at = stations.dock(made)["at"]
        if not (x0 < at[0] < x1 and y0 < at[1] < y1 and z0 < at[2] < z1) or max(abs(v) for v in at) > 1 << 20:
            bad.append("the dock's mark %s is not in the bay" % at)
        if not made.lamps:
            bad.append("no lamps")
        print("%-14s %6d units long  %2d boxes  %.3f covered  %2d lamps  dock %s  %s" % (
            stations.BODIES[name]["model"], longest, len(boxes), covered, len(made.lamps), at,
            "FAIL: " + "; ".join(bad) if bad else "ok"))
        failures += [stations.BODIES[name]["model"] + ": " + b for b in bad]
    return failures


def the_ark():
    """The ark's hit boxes and her dock (tools/ark_mk2.py): what is wrong with them."""
    boxes, dock, bad = ark_mk2.hull(), ark_mk2.DOCK, []
    with open(os.path.join(ROOT, "content", "cockpit.json"), encoding="utf-8") as f:
        live = json.load(f)["scenery"]["second"]["places"]["harbour"]
    if live.get("hull") != boxes or live.get("dock") != dock:
        bad.append("content/cockpit.json has other boxes or another dock than ark_mk2.py gives")
    if len(boxes) > 64:
        bad.append("%d boxes" % len(boxes))
    if any(not -32768 <= v <= 32767 for b in boxes for v in b["from"]) or \
            any(not 1 <= v <= 32767 for b in boxes for v in b["size"]):
        bad.append("a box's numbers are out of range")
    if any(b.get("turn", [0, 0, 0])[:2] != [0, 0] for b in boxes):
        bad.append("a box is turned otherwise than rolled")
    covered = ark_mk2.coverage(ark_mk2.build(1), boxes, 60)
    if covered < 0.9:
        bad.append("%.3f of its surface is within 60 units of a box" % covered)
    if not ark_mk2.way_is_clear(boxes):
        bad.append("a box stands where the docked tug lies or in its way in")
    # (the tug lies beside the airlock: its near side DOCK_GAP units off the collar's face)
    face, (y0, y1), (z0, z1) = ark_mk2.airlock_face()
    at = dock["at"]
    if at[0] - ark_mk2.TUG["side"] - face != ark_mk2.DOCK_GAP or not (y0 < at[1] < y1 and z0 < at[2] < z1):
        bad.append("the dock's mark %s is not beside the airlock" % at)
    print("%-14s %2d boxes  %.3f covered  dock %s  %s" % ("ark", len(boxes), covered, at, "FAIL: " + "; ".join(bad) if bad else "ok"))
    return ["ark: " + b for b in bad]


def bodies():
    """The models of the systems' worlds and suns: what is wrong with them."""
    failures = []
    palette = bodies3d.P
    for name in [n for n in bodies3d.MODELS + bodies3d.BESIDE if n not in bodies3d.ROUND]:
        path = os.path.join(ROOT, "models", name + ".glb")
        ramps = bodies3d.ramps_of(name)
        bad = []
        report = json.loads(subprocess.run(["gltf_validator", "-o", path], capture_output=True, text=True).stdout)
        issues = report["issues"]
        if issues["numErrors"] or issues["numWarnings"] or issues["numInfos"] or issues["numHints"]:
            bad.append("validator: %d errors, %d warnings, %d notes" % (
                issues["numErrors"], issues["numWarnings"], issues["numInfos"] + issues["numHints"]))
        if any(r.get("storage") != "glb" for r in report["info"].get("resources", [])):
            bad.append("names data outside the file")
        allowed = set()
        for ramp in ramps:
            first, count = palette["ramps"][ramp]
            allowed |= set(range(first, first + count))
        with open(path, "rb") as f:
            data = f.read()
        doc = json.loads(data[20:20 + int.from_bytes(data[12:16], "little")])
        if len(doc["nodes"]) != 1 or any(k in doc["nodes"][0] for k in ("matrix", "translation", "rotation", "scale")):
            bad.append("its node moves it")
        triangles, far, colours = 0, 0.0, 0
        low, high = np.full(3, np.inf), np.full(3, -np.inf)
        for part, normal in zip(glb_read.read(path), normals_of(data, doc)):
            colours += 1
            run = part["extras"].get("ramp")
            if not run or part["name"] != bodies3d.name_of(run):
                bad.append("material %s is not named by its colour run %s" % (part["name"], run))
                continue
            if tuple(round(c * 255) for c in part["colour"]) != tuple(palette["colours"][run[-1]]):
                bad.append("material %s: its base colour is not entry %d" % (part["name"], run[-1]))
            if part["extras"].get("colours") != [list(palette["colours"][e]) for e in run]:
                bad.append("material %s: its colours are not its entries'" % part["name"])
            if not set(run) <= allowed:
                bad.append("material %s names an entry outside %s" % (part["name"], "/".join(ramps)))
            if len(run) not in (1, len(bodies3d.STEPS)):
                bad.append("material %s has %d entries" % (part["name"], len(run)))
            # (a lit face gets no darker as it turns to the light. Its first entry is its night's; a lamp, whose
            # night is brighter than its day, is still lit at dusk, so its second entry is the lamp's too)
            lit = run[2:] if lightness(run[0]) > lightness(run[-1]) else run[1:]
            if any(lightness(a) > lightness(b) + 1e-6 for a, b in zip(lit, lit[1:])):
                bad.append("material %s does not step from dark to light" % part["name"])
            points = np.array(part["points"], dtype=np.float64)
            order = np.array(part["triangles"])
            if sorted(order.reshape(-1).tolist()) != list(range(len(points))):
                bad.append("material %s: triangles share points" % part["name"])
                continue
            far = max(far, float(np.sqrt((points * points).sum(-1)).max()))
            low, high = np.minimum(low, points.min(axis=0)), np.maximum(high, points.max(axis=0))
            corners = points[order]
            face = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
            area = np.sqrt((face * face).sum(-1))
            triangles += len(order)
            if (area < 1e-9).any():
                bad.append("material %s: %d triangles with no area" % (part["name"], int((area < 1e-9).sum())))
                continue
            off = np.abs(np.array(normal, dtype=np.float64)[order] - (face / area[:, None])[:, None, :]).max()
            if off > 2e-3:
                bad.append("material %s: normals are not the faces' own (%.4f off)" % (part["name"], off))
        if triangles >= bodies3d.limit_of(name):
            bad.append("%d triangles" % triangles)
        # (a lamp, which the game gives a glow, is a colour of one entry)
        for material in doc["materials"]:
            if "emissiveFactor" in material and len(material["extras"]["ramp"]) != 1:
                bad.append("material %s glows and is not of one colour" % material["name"])
        if colours > bodies3d.MOST_COLOURS:
            bad.append("%d colours" % colours)
        # (a model of the set fits the picture's circle. The ark with her sails spread, which is beside the set and
        # which nothing draws, does not: her sails stand 1.04 from her axis, and she is kept at the ark's own
        # scale so that the two are one ship. Whoever draws her gives her a radius of her reach. Nor does the wake
        # line at the ark's bow, which runs out ahead of her: she stays at her own scale with it too.)
        if far > 1.0 and name not in bodies3d.BESIDE and not name.endswith("_line"):
            bad.append("reaches %.4f from its origin" % far)
        if name in bodies3d.ARKS or name in bodies3d.BESIDE:
            size = high - low
            loans = bodies3d.ARKS.get(name, ark_mk2.LOANS)
            built = ark_mk2.build(1, sails=name == "ark_unfurled", loans=loans)
            # (Less the second face of each plate built with a face each way: bodies3d.once_each.)
            once = len(bodies3d.once_each(built.tris)[1])
            if triangles != once:
                bad.append("%d triangles, ark_mk2.py builds %d once each" % (triangles, once))
            if abs(far - ark_mk2.reach(built)) > 1e-4:
                bad.append("reaches %.4f, ark_mk2.py's %.4f" % (far, ark_mk2.reach(built)))
            if "line" in loans:
                if abs(low[2] + ark_mk2.LENGTH / 2) > 1e-3 or not high[2] > ark_mk2.LENGTH / 2:
                    bad.append("the wake line does not run out ahead of her bow")
            elif abs(size[2] - ark_mk2.LENGTH) > 1e-3 or abs(high[2] + low[2]) > 1e-3:
                bad.append("is %.4f long about %.4f, not %.4f about its origin" % (
                    size[2], (high[2] + low[2]) / 2, ark_mk2.LENGTH))
            # (the great ring is the highest and the widest of her, as far up as down and to each side: she has no
            # mast; with the sails spread it is their tips that are, the same four ways; her hull lies along z)
            ring = (ark_mk2.RING["radius"] + ark_mk2.RING["half_out"]) * ark_mk2.K
            if name != "ark_unfurled" and abs(high[1] - ring) > 1e-3:
                bad.append("something stands %.4f up, over the great ring's %.4f" % (high[1], ring))
            if name == "ark_unfurled" and not high[1] > 2 * ring:
                bad.append("its sails are not spread")
            if not (max(abs(high[1] + low[1]), abs(high[0] + low[0]), abs(high[1] - high[0])) < 1e-3 and
                    (size[2] > 1.7 * size[1] or name == "ark_unfurled")):
                bad.append("it is not the same up, down and to each side, or its hull is not along z")
        if len(trimesh.load(path, force="mesh").faces) != triangles:
            bad.append("trimesh reads another number of triangles")
        print("%-14s %4d triangles  %2d colours  reach %.3f  %s" % (
            name, triangles, colours, far, "FAIL: " + "; ".join(bad) if bad else "ok"))
        failures += [name + ": " + b for b in bad]
    for path, want in ((os.path.join(ROOT, "models", "bodies.json"), bodies3d.set_list()),
                       (os.path.join(HERE, "scenery_next.json"), bodies3d.looks())):
        with open(path, encoding="utf-8", newline="") as f:
            if f.read() != want:
                failures.append(os.path.relpath(path, ROOT) + " is not what bodies3d.py writes")
    with open(os.path.join(HERE, "scenery_next.json"), encoding="utf-8") as f:
        scenery = json.load(f)["scenery"]
    places, seconds = scenery["models"]["places"], scenery["second"]["places"]
    if list(places) != list(bodies3d.PLACES):
        failures.append("scenery_next.json does not name the seven places in order")
    named = [m for look in places.values() for m in (look["model"], look.get("still"), look.get("sun")) if m]
    named += [look["model"] for look in seconds.values()]
    # (and the ark as the loans change her, which content/stand_ins.json names)
    with open(os.path.join(ROOT, "content", "stand_ins.json"), encoding="utf-8") as f:
        stood = json.load(f)["models"]["ark"]["of"]
    if stood != list(bodies3d.ARKS):
        failures.append("content/stand_ins.json names %s for the ark" % stood)
    if sorted(named + stood[1:]) != sorted(bodies3d.MODELS):
        failures.append("scenery_next.json names %s" % named)
    # (a second body: of a place there is, lit as its world is, not behind the arriving ship, and clear of the
    # world where the world is a body of the fight's space: there its place is halved, as the world stands at half
    # the place distance)
    with open(os.path.join(ROOT, "content", "cockpit.json"), encoding="utf-8") as f:
        resting = json.load(f)["scenery"]["second"]["place_distance"]
    if list(seconds) != ["harbour"] + list(stations.NAMES):
        failures.append("scenery_next.json: the second bodies are %s" % list(seconds))
    for place, look in seconds.items():
        across, up, near = look["place"]
        if place not in places or look["light"][0] >= 0 or look["light"][1] != 0:
            failures.append("scenery_next.json: the second body of %s is not lit from exactly the left" % place)
        if near >= resting or \
                (across * across + up * up + near * near) ** 0.5 / 2 <= scenery["world"]["body_radius"] + look["body_radius"]:
            failures.append("scenery_next.json: the second body of %s is behind the arriving ship or in the world" % place)
    for place, look in places.items():
        if look.get("sun") != place + "_sun":
            failures.append("scenery_next.json: %s has no sun of its own" % place)
        if look["light"][0] >= 0 or look["light"][1] != 0:
            failures.append("scenery_next.json: %s is not lit from exactly the left" % place)
    return failures


def round_worlds():
    """Harbour's world, and the world the ark is bound for and its sun: files the validator has nothing to say of, that
    lie within the radius their lists give, the two worlds round (each point's normal the way to it)."""
    failures = []
    for name, reach in (("harbour_world", 0.76), ("far_world", 19.0), ("far_sun", 0.77)):
        path = os.path.join(ROOT, "models", name + ".glb")
        issues = json.loads(subprocess.run(["gltf_validator", "-o", path], capture_output=True, text=True).stdout)["issues"]
        if issues["numErrors"] or issues["numWarnings"] or issues["numInfos"] or issues["numHints"]:
            failures.append(name + ": the validator does not pass it")
        with open(path, "rb") as f:
            data = f.read()
        doc = json.loads(data[20:20 + int.from_bytes(data[12:16], "little")])
        triangles = 0
        for part, normal in zip(glb_read.read(path), normals_of(data, doc)):
            points = np.array(part["points"], dtype=np.float64)
            out = np.sqrt((points * points).sum(-1))
            triangles += len(part["triangles"])
            if out.max() > reach + 1e-4:
                failures.append("%s: reaches %.4f from its origin" % (name, out.max()))
            if name != "far_sun" and np.abs(np.array(normal) - points / out[:, None]).max() > 1e-4:
                failures.append("%s: material %s is not round" % (name, part["name"]))
        print("%-14s %5d triangles  %2d colours" % (name, triangles, len(doc["materials"])))
    return failures


def closed_meshes():
    """A mesh a set's list marks `closed` closes on itself everywhere: each edge between two places is run along as
    often one way as the other, so that leaving out the faces turned away leaves no hole."""
    failures = []
    for listed in sorted(glob.glob(os.path.join(ROOT, "models", "*.json"))):
        with open(listed, encoding="utf-8") as f:
            meshes = json.load(f)["meshes"]
        forms = [(m["name"], file) for m in meshes if m.get("closed")
                 for file in [m["file"]] + [level["file"] for level in m.get("levels", ())]]
        for name, file in forms:
            edges = collections.Counter()
            for part in glb_read.read(os.path.join(ROOT, "models", file)):
                for triangle in part["triangles"]:
                    at = [tuple(round(float(c), 5) for c in part["points"][i]) for i in triangle]
                    edges.update((at[k], at[(k + 1) % 3]) for k in range(3))
            if any(edges[(b, a)] != count for (a, b), count in edges.items()):
                failures.append("%s: %s is marked closed and is open" % (os.path.basename(listed), name))
    return failures


def main():
    with open(os.path.join(ROOT, "content", "ships.json"), encoding="utf-8") as f:
        written = json.load(f)
    with open(os.path.join(HERE, "ships_colours.json"), encoding="utf-8") as f:
        colours = json.load(f)["colours"]
    failures = []
    # (Every colour is an entry of the shared palette: tools/colours.py --check.)
    if subprocess.run([sys.executable, os.path.join(HERE, "colours.py"), "--check"], capture_output=True).returncode:
        failures.append("the colours of ships_colours.json are not the palette's: run tools/colours.py")
    if list(written["ships"]) != NAMES:
        failures.append("ships.json does not list exactly the ten models in order")
    # (The lists of the sets, models/<set>.json, stand beside the models: tools/fight_tables.py writes the fleets'.)
    found = sorted(n for n in os.listdir(os.path.join(ROOT, "models")) if n.endswith(".glb"))
    coarser = [level["file"] for n in list(detail_levels.LEVELS) + list(detail_levels.BUILT) for level in detail_levels.levels_of(ROOT, n)]
    if found != sorted([n + ".glb" for n in NAMES + list(bodies3d.MODELS + bodies3d.BESIDE) + ["far_world", "far_sun"]]
                       + coarser):
        failures.append("models/ holds %s" % found)
    for name in NAMES:
        path = os.path.join(ROOT, "models", name + ".glb")
        entry = written["ships"][name]
        bad = []
        report = json.loads(subprocess.run(["gltf_validator", "-o", path], capture_output=True, text=True).stdout)
        issues = report["issues"]
        if issues["numErrors"] or issues["numWarnings"]:
            bad.append("validator: %d errors, %d warnings" % (issues["numErrors"], issues["numWarnings"]))
        if any(r.get("storage") != "glb" for r in report["info"].get("resources", [])):
            bad.append("names data outside the file")
        mesh = trimesh.load(path, force="mesh")
        mesh.merge_vertices()
        triangles = len(mesh.faces)
        if triangles >= LIMITS.get(name, LIMIT) or triangles != entry["triangles"]:
            bad.append("%d triangles, ships.json says %d" % (triangles, entry["triangles"]))
        lo, hi = mesh.bounds
        if not (np.allclose(lo, entry["bounds"]["min"], atol=NEAR) and np.allclose(hi, entry["bounds"]["max"], atol=NEAR)):
            bad.append("bounds %s %s differ from ships.json" % (lo, hi))
        radius = float(np.linalg.norm(mesh.vertices, axis=1).max())
        if abs(radius - entry["radius"]) > NEAR:
            bad.append("radius %.4f, ships.json says %.4f" % (radius, entry["radius"]))
        inside = np.zeros(len(mesh.vertices), dtype=bool)
        for b in entry["boxes"]:
            inside |= np.all((mesh.vertices >= np.array(b["min"]) - NEAR) & (mesh.vertices <= np.array(b["max"]) + NEAR), axis=1)
        if not inside.all():
            bad.append("%d points outside every box" % int((~inside).sum()))
        box_lo = np.min([b["min"] for b in entry["boxes"]], axis=0)
        box_hi = np.max([b["max"] for b in entry["boxes"]], axis=0)
        if not (np.allclose(box_lo, lo, atol=NEAR) and np.allclose(box_hi, hi, atol=NEAR)):
            bad.append("the boxes together do not span the bounds")
        if abs(lo[0] + hi[0]) > NEAR:
            bad.append("not centred across")
        for part in glb_read.read(path):
            want = colours.get(part["name"])
            got = "#%02x%02x%02x" % tuple(round(c * 255) for c in part["colour"])
            if want is None or want.lower() != got:
                bad.append("colour %s is %s, not %s" % (part["name"], got, want))
        print("%-10s %4d triangles  size %-28s radius %7.3f  boxes %d  closed %s  %s" % (
            name, triangles, np.round(hi - lo, 2).tolist(), radius, len(entry["boxes"]),
            "yes" if mesh.is_watertight else "no", "FAIL: " + "; ".join(bad) if bad else "ok"))
        failures += [name + ": " + b for b in bad]
    failures += bodies()
    failures += round_worlds()
    failures += the_ark()
    failures += the_stations()
    failures += closed_meshes()
    for f in failures:
        print("FAIL", f)
    sys.exit(1 if failures else 0)


main()

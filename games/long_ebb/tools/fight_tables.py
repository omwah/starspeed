"""Writes the tables the game's fights are made from, from the ten models' own numbers (content/ships.json):

    models/ships.json            the player's side's meshes, in the places the fight code asks for them by number,
                                 and after them the ark's and the three stations', which the ship viewer shows
    models/fleet.<name>.json     one fleet's meshes: kites, hammers, skiffs
    content/hit_boxes.json       the boxes shots are tested against, in game units, in the fight's axes, each with its mass

    python3 tools/fight_tables.py            # writes the files
    python3 tools/fight_tables.py --check    # exits 1 if the files differ from what this would write, or if the
                                             # places of rules/fight_shape.json differ from the tug's marks

A metre of a model is `SCALE` units of the fight, so the tug (43 m, 1,040 units) is as long as the ship the fight
code gives the player (a radius of 512). The meshes keep the glTF's axes of the models (+Y up, +Z the nose); the boxes
are given in the fight's own axes (x across, y ahead, z up), so a box is a box of the model with its y and z
exchanged.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

SCALE = 24
# The enemy fleets' ships are drawn and boxed this many times as large as a model's own size, so that a fleet is
# readable across the view from the distance a fight begins at.
ENEMY = 1.5

with open(os.path.join(ROOT, "content", "ships.json"), encoding="utf-8") as f:
    SHIPS = json.load(f)["ships"]

# The player's side's models by the number the fight code gives a thing: 0 the craft that is flown and the pod, 1
# the tug (seen from a craft it has launched), 2 a missile that does damage, 3 and 4 the bolts of the cannon and the lance,
# 5 a spark that a glancing bolt becomes, 6 to 12 the frames of an explosion, 13 the hail buoy, 14 to 16 the three
# craft that are launched (the maul and the gnat are launched as 14 and 15, by `model` in rules/fight_shape.json; the hornet stays 0, which is the same mesh and boxes as 16), 17 the heavy bolt. Each is (name, model,
# scale as a fraction of SCALE).
PLAYER_SIDE = [
    ("hornet", "hornet", 1.0),
    ("tug", "tug", 1.0),
    ("missile", "gnat", 1.0),
    ("cannon_bolt", "bolt", 0.5),
    ("lance_bolt", "bolt", 0.4),
    ("glance", "bolt", 0.2),
] + [("explosion_%d" % i, "bolt", 0.5 + 0.5 * i) for i in range(7)] + [
    ("hail_buoy", "hail_buoy", 1.0),
    ("maul", "maul", 1.0),
    ("gnat", "gnat", 1.0),
    ("hornet_flown", "hornet", 1.0),
    ("heavy_bolt", "bolt", 1.0),
]

# What the ship viewer shows besides (content/viewer.json): Harbour's ark, which is a body of scenery in a fight
# (the set `bodies`) and not a thing of the player's side, and after her the three stations (tools/stations.py), which
# are listed as she is: at a scale of 1,000, far under their own size (a unit of the forge's model is 59,000 units
# of the fight). Her mesh comes after the others in the player's set. A
# set's list takes a scale of at most 1,000 and a unit of her model is 17,000 units of the fight (tools/ark.py; her
# shape is tools/ark_mk2.py), so she is listed at a seventeenth of her size, and her radius is how far she reaches
# from her middle at that. The
# viewer brings each model as near as it is large, so she fills its picture as she would at her own size, and as
# the others fill it; in a fight she is the set `bodies`' mesh at her own size. Each is (name, file, scale, radius).
sys.path.insert(0, HERE)
import ark_mk2  # noqa: E402
import detail_levels  # noqa: E402
import stations  # noqa: E402

SHOWN_SCALE = 1000.0
SHOWN = [("ark", "ark.glb", SHOWN_SCALE, math.ceil(ark_mk2.reach(ark_mk2.build(1)) * SHOWN_SCALE))] + [
    (stations.BODIES[name]["model"], stations.BODIES[name]["model"] + ".glb", SHOWN_SCALE,
     math.ceil(stations.reach(stations.build(name)) * SHOWN_SCALE)) for name in stations.NAMES]
# Last, for the game's 3D scenes (scenes/3d): the ark with her sails spread (models/ark_unfurled.glb, which
# tools/bodies3d.py writes beside the set `bodies`) at the same seventeenth of her size, and the tug at a seventeenth
# of its own, so that the two are as large beside each other as they are at their own sizes. A scene's ship is
# drawn at its mesh's size, and a set's list takes no scale above 1,000.
ARK_UNIT = 17000
SHOWN += [("ark_unfurled", "ark_unfurled.glb", SHOWN_SCALE,
           math.ceil(ark_mk2.reach(ark_mk2.build(1, sails=True, loans=ark_mk2.LOANS)) * SHOWN_SCALE)),
          # (and the world she is bound for and its sun, tools/far_world.py, for the same scenes)
          ("far_world", "far_world.glb", SHOWN_SCALE, 19000), ("far_sun", "far_sun.glb", SHOWN_SCALE, 760),
          ("tug_beside_ark", "tug.glb", round(SCALE * SHOWN_SCALE / ARK_UNIT, 4),
           max(1, math.ceil(SHIPS["tug"]["radius"] * SCALE * SHOWN_SCALE / ARK_UNIT)))]

# How the meshes' lamps glow (each list's `lamp_glow`; tools/lamp_glow.json, which tools/bodies3d.py also writes into
# models/bodies.json), and how far in front of a face of the ark a face lies and is drawn as on it (a mesh's
# `decal_gap`, in her model's own units: her windows and lamps stand 0.4 to 2.6 thousandths of a unit out of her hull,
# which a distant view's depth cannot tell apart).
with open(os.path.join(HERE, "lamp_glow.json"), encoding="utf-8") as f:
    LAMP_GLOW = json.load(f)
DECAL_GAP = {"ark": 0.004, "ark_unfurled": 0.004, "anvil_station": 0.004, "lectern_station": 0.004}

# The meshes whose surface closes on itself everywhere (a mesh's `closed`: its faces turned away are not drawn).
# tools/check_models.py checks each.
CLOSED = {"tug", "hornet", "gnat", "bolt", "hail_buoy", "maul", "kite", "hammer", "spark", "skiff", "far_sun",
          "far_world"}

FLEETS = {
    "kites": ["kite"],
    "hammers": ["hammer", "spark"],
    "skiffs": ["skiff"],
}
# The enemy species by number: the fleet whose models its ships use.
SPECIES = {2: "kites", 3: "hammers", 4: "skiffs"}


def mesh(name, model, fraction):
    scale = SCALE * fraction
    radius = max(1, min(32767, round(SHIPS[model]["radius"] * scale)))
    return {"name": name, "file": model + ".glb", "scale": round(scale, 4), "radius": radius}


def to_fight(point):
    """A point of a model (x across, y up, z the nose) in the fight's axes (x across, y ahead, z up)."""
    return [point[0], point[2], point[1]]


def boxes_of(model, fraction=1.0):
    out = []
    for box in SHIPS[model]["boxes"]:
        a, b = to_fight(box["min"]), to_fight(box["max"])
        low = [min(a[i], b[i]) * SCALE * fraction for i in range(3)]
        high = [max(a[i], b[i]) * SCALE * fraction for i in range(3)]
        # Rounded outward, so that a point of the model on a box's face is never left outside it by the rounding.
        low = [math.floor(v + 1e-6) for v in low]
        out.append({"from": low, "size": [max(1, math.ceil(high[i] - 1e-6) - low[i]) for i in range(3)]})
    return out


def with_masses(boxes):
    """Each box with a `mass`: the volume of it that no box before it in the list holds, scaled so that the largest is
    1000 (the boxes of a hull lie inside each other, and a ship's mass is its solid, not the sum of its boxes). A list
    of nothing is left as it is."""
    if not boxes:
        return boxes
    cuts = [sorted({b["from"][a] for b in boxes} | {b["from"][a] + b["size"][a] for b in boxes}) for a in range(3)]
    exclusive = [0] * len(boxes)
    for ix in range(len(cuts[0]) - 1):
        for iy in range(len(cuts[1]) - 1):
            for iz in range(len(cuts[2]) - 1):
                low = (cuts[0][ix], cuts[1][iy], cuts[2][iz])
                size = (cuts[0][ix + 1] - low[0], cuts[1][iy + 1] - low[1], cuts[2][iz + 1] - low[2])
                for n, b in enumerate(boxes):
                    if all(b["from"][a] <= low[a] and low[a] + size[a] <= b["from"][a] + b["size"][a] for a in range(3)):
                        exclusive[n] += size[0] * size[1] * size[2]
                        break
    biggest = max(exclusive)
    return [dict(b, mass=round(1000 * e / biggest)) for b, e in zip(boxes, exclusive)]


# The far world and its sun, painted as balls, each from a picture beside the models (the sun is Margin's).
BALLS = {"far_world": "far_world_ball.png", "far_sun": "margin_sun_ball.png"}


def marked(meshes):
    """Each of `meshes`, with `closed` where its file's model is in CLOSED and `ball` where it is in BALLS."""
    out = []
    for m in meshes:
        model = m["file"][:-len(".glb")]
        m = dict(m, closed=True) if model in CLOSED else dict(m)
        if model in BALLS:
            m["ball"] = BALLS[model]
        coarser = detail_levels.levels_of(ROOT, model)
        if coarser:
            m["levels"] = coarser
        out.append(m)
    return out


def files():
    out = {}
    shown = []
    for name, file, scale, radius in SHOWN:
        shown.append({"name": name, "file": file, "scale": scale, "radius": radius})
        if name in DECAL_GAP:
            shown[-1]["decal_gap"] = DECAL_GAP[name]
        if name == "lectern_station":
            shown[-1]["smooth"] = True   # (as in the set of bodies: its rings are round)
    out["models/ships.json"] = {"meshes": marked([mesh(*entry) for entry in PLAYER_SIDE] + shown),
                                "lamp_glow": LAMP_GLOW}
    for fleet, models in FLEETS.items():
        out["models/fleet.%s.json" % fleet] = {"meshes": marked([mesh(m, m, ENEMY) for m in models]),
                                               "lamp_glow": LAMP_GLOW}
    # The player's side's boxes: the boxes of the tug and of the craft that are flown or launched, none for the
    # rest. A shot or a ship touches the tug where its model is: its hull, its two keels, its stern and its cabin.
    player = [[] for _ in PLAYER_SIDE]
    for number, (_, model, fraction) in enumerate(PLAYER_SIDE):
        if model in ("tug", "hornet", "gnat", "maul"):
            player[number] = [{"from": [round(v * fraction) for v in b["from"]],
                               "size": [round(v * fraction) for v in b["size"]]} for b in boxes_of(model)]
    species = [[] for _ in range(max(SPECIES) + 1)]
    for number, fleet in SPECIES.items():
        species[number] = [boxes_of(model, ENEMY) for model in FLEETS[fleet]]
    player = [with_masses(boxes) for boxes in player]
    species = [[with_masses(boxes) for boxes in models] for models in species]
    out["content/hit_boxes.json"] = {"player": player, "species": species}
    return out


# The tug's mark each kind of launched craft leaves from, in the order of rules/fight_shape.json's launch_types.
LAUNCH_MARKS = ["maul_bay", "gnat_magazine", "cradle"]


def launch_places():
    """Where each launched craft starts, as rules/fight_shape.json's launch_at: its mark in the fight's axes and units."""
    marks = SHIPS["tug"]["marks"]
    return [[round(v * SCALE) for v in to_fight(marks[name])] for name in LAUNCH_MARKS]


def check_launch_places():
    with open(os.path.join(ROOT, "rules", "fight_shape.json"), encoding="utf-8") as f:
        kinds = json.load(f)["launch_types"]
    return [k.get("launch_at") for k in kinds] == launch_places()


def main():
    check = "--check" in sys.argv
    bad = False
    if check and not check_launch_places():
        print("rules/fight_shape.json's launch_at differs from the tug's marks: " + json.dumps(launch_places()))
        bad = True
    for path, record in files().items():
        text = json.dumps(record, indent=1) + "\n"
        full = os.path.join(ROOT, path)
        if check:
            if not os.path.exists(full) or open(full, encoding="utf-8").read() != text:
                print(path + " differs from what fight_tables.py writes")
                bad = True
        else:
            with open(full, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()

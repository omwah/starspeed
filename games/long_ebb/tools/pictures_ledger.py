"""Writes ledger/pictures.toml: every picture, scene, sprite and font the game ships, with the script that
makes it, the command, what it is made from and its SHA-256. Usage: pictures_ledger.py (no
arguments; it finds the game's directory from its own place). Standard library only."""
import hashlib
import os

GAME = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BLENDER = "blender --background --factory-startup --python "
ROOMS = BLENDER + "tools/rooms.py -- all tools/build && python3 tools/pictures.py tools/build ."
ICONS = BLENDER + "tools/icons.py -- tools/build && python3 tools/sheets.py tools/build ."
ROOM_INPUTS = ["tools/rooms.py", "tools/machines.py", "tools/cockpit_art.py", "tools/views.py", "tools/blend.py", "tools/places.py",
               "tools/quantise.py", "tools/palette.json"]
SHEET_INPUTS = ["tools/icons.py", "tools/keepsake_art.py", "tools/held_art.py", "tools/mind_art.py", "tools/outline_art.py", "tools/glb_read.py", "models/hornet.glb", "tools/broken_art.py", "tools/blend.py", "tools/places.py", "tools/quantise.py",
                "tools/palette.json"]
SYSTEM_INPUTS = ["tools/rooms.py", "tools/systems.py", "tools/blend.py", "tools/quantise.py", "tools/palette.json"]
SYSTEM_BODY_INPUTS = ["tools/system_bodies.py", "tools/bodies.py", "tools/suns.py", "tools/ark.py", "tools/ark_mk2.py"]
HARBOUR_FIRST = "python3 tools/harbour_world.py --page tools/build && "
# What the windows of the ark's bridge show is worked out first: Harbour's world as its page has it, and its sun.
WINDOW_FIRST = HARBOUR_FIRST + "python3 tools/system_bodies.py . tools/build harbour --suns && "
WINDOW_INPUTS = ["content/cockpit.json", "tools/systems.py", "tools/system_bodies.py", "tools/suns.py", "tools/bodies.py",
                 "tools/harbour_world.py", "tools/far_world.py", "tools/ark.py", "tools/ark_mk2.py", "tools/glb_read.py"]
HARBOUR_INPUTS = ["tools/ark.py", "tools/ark_mk2.py", "tools/harbour_world.py", "tools/far_world.py", "tools/bodies.py",
                  "tools/glb_read.py", "models/tug.glb"]
SYSTEMS = ("harbour", "margin", "lectern", "anvil", "slag", "shepherd", "lowwater")
ENDING = BLENDER + "tools/rooms.py -- %s tools/build && python3 tools/pictures.py tools/build . %s"
ENDING_INPUTS = ["tools/rooms.py", "tools/views.py", "tools/ending_art.py", "tools/ending_places.py", "tools/systems.py",
                 "tools/ark.py", "tools/ark_mk2.py", "tools/glb_read.py", "models/tug.glb", "tools/blend.py", "tools/quantise.py",
                 "tools/palette.json"]
# The sets of the game's 3D scenes, written by hand (a hand-written file names its author).
SCENES_3D = ("first_departure", "first_sight", "home_with_loan", "leaving_the_shoal")
HAND = "hand-written"
AUTHOR = "the Long Ebb writers"
SPEAKER_SPRITES = "python3 tools/speaker_sprites.py ."
FONT_INPUTS = ["tools/strokes/base.json", "tools/strokes/faces.json", "tools/quantise.py", "tools/palette.json"]


# The three pilots: rendered frame by frame with the bridge's camera and light, then cut into sheets whose schemes'
# colours are kept on entries of their own (tools/pilot_schemes.json).
PILOTS = (BLENDER + "tools/bridge_pilots.py -- <A|B|C> tools/build/pilots frames && "
          "python3 tools/bridge_pilot_sheets.py tools/build/pilots .")
PILOT_INPUTS = ["tools/bridge_pilot_sheets.py", "tools/bridge_pilots.py", "tools/pilot_frames.py", "tools/pilot_rig.py",
                "tools/pilot_schemes.json", "tools/pilots.py", "tools/parts.py", "tools/sdf.py", "tools/suit_a.py",
                "tools/suit_b.py", "tools/suit_c.py", "tools/bridge_room.py", "tools/blend.py", "tools/quantise.py",
                "tools/palette.json"]


def entries():
    out = [("tools/palette.json", "tools/palette.py", "python3 tools/palette.py", [], None)]
    for n in ("cockpit", "hornet_panel", "trade_back", "room_back", "frame"):
        out.append(("pictures/%s.png" % n, "tools/pictures.py", ROOMS, ROOM_INPUTS, sum(n.encode())))
    # the ark's bridge as a room: its picture and its set file (the three pilots' sheets are below)
    bridge = (WINDOW_FIRST + BLENDER + "tools/rooms.py -- bridge_room,bridge_glass tools/build --gpu && python3 tools/pictures.py tools/build . bridge_room")
    inputs = ROOM_INPUTS + ["tools/bridge_room.py", "tools/warden.py", "clusters/1.json", *WINDOW_INPUTS]
    out.append(("pictures/bridge_room.png", "tools/pictures.py", bridge, inputs, sum(b"bridge_room")))
    out.append(("pictures/bridge_glass.png", "tools/pictures.py", bridge, inputs, sum(b"bridge_glass")))
    out.append(("rooms/bridge.json", "tools/bridge_room.py", "python3 tools/bridge_room.py .", ["tools/bridge_room.py"], None))
    body = ["tools/warden_body/%s" % n for n in ("bridge_warden.py", "bridge_warden_sheet.py", "warden_frames.py", "figure.py", "owl.py", "eyes.py",
                                                 "poses.py", "shots.py", "lib/parts.py", "lib/mouth_track.py")] + ["tools/warden.py"]
    for end in ("png", "json"):
        out.append(("sprites/bridge_warden.%s" % end, "tools/warden_body/bridge_warden_sheet.py",
                    BLENDER + "tools/warden_body/bridge_warden.py -- tools/build/warden_body frames && "
                              "python3 tools/warden_body/bridge_warden_sheet.py tools/build/warden_body .",
                    body + ["tools/%s" % n for n in ("sdf.py", "blend.py", "quantise.py", "palette.json", "bridge_room.py")], None))
    # and seen from near at its desk, for a talk or a call
    figure = [n for n in body if "bridge_warden" not in n and "warden_frames" not in n]
    call = figure + ["tools/warden_body/bridge_warden_sheet.py", "tools/warden_body/warden_frames.py", "tools/warden_body/call_warden.py",
                     "tools/warden_body/call_warden_sheet.py", "tools/warden_call.py", "tools/speaker_sprites.py", "tools/vellid.py",
                     "tools/orrow.py", "tools/sesh.py", "tools/sdf.py", *ROOM_INPUTS, "tools/bridge_room.py", *WINDOW_INPUTS]
    out.append(("sprites/warden.png", "tools/warden_body/call_warden_sheet.py",
                WINDOW_FIRST + BLENDER + "tools/warden_body/call_warden.py -- tools/build frames && "
                "python3 tools/warden_body/call_warden_sheet.py tools/build .", list(dict.fromkeys(call)), sum(b"bridge")))
    # the automatons: the porter's sheet has two costumes and the part it carries
    for kind, names in (("fitter", ("fitter.png", "fitter.json")),
                        ("porter", ("porter.png", "porter.json", "porter_loaded.json", "part.png", "part.json"))):
        for n in names:
            out.append(("sprites/automaton_" + n, "tools/automaton_sheets.py",
                        BLENDER + "tools/automaton_frames.py -- %s tools/build/automatons && "
                                  "python3 tools/automaton_sheets.py tools/build/automatons . %s" % (kind, kind),
                        ["tools/%s" % t for t in ("automaton.py", "automaton_frames.py", "automaton_kit.py", "automaton_poses.py",
                                                  "automaton_sheets.py", "bridge_pilots.py", "bridge_pilot_sheets.py", "pilots.py",
                                                  "bridge_room.py", "blend.py", "quantise.py", "palette.json")], None))
    # the engine room's fans turning: the room built again for each step, with the room's own seed
    out.append(("pictures/room_fans.png", "tools/pictures.py",
                BLENDER + "tools/rooms.py -- room_fans tools/build && python3 tools/pictures.py tools/build . room_fans",
                ROOM_INPUTS, sum(b"room_back")))
    # (the title's sky is the seven suns, worked out large by system_bodies.py before the scene is rendered, where
    # the chart has the systems; its tug is the game's model)
    out.append(("pictures/title.png", "tools/pictures.py",
                "python3 tools/system_bodies.py . tools/build --suns && " + BLENDER
                + "tools/rooms.py -- title tools/build && python3 tools/pictures.py tools/build . title",
                ROOM_INPUTS + ["tools/systems.py", "tools/system_bodies.py", "tools/bodies.py", "tools/suns.py", "tools/ark.py",
                               "tools/ark_mk2.py", "tools/glb_read.py", "models/tug.glb", "clusters/1.json", "tools/font.py",
                               "tools/strokes/base.json", "tools/strokes/faces.json"], sum(b"title")))
    for n in SYSTEMS:
        scene = "system_" + n
        # (Harbour's world, by harbour_world.py, and the others' worlds and suns, by system_bodies.py, are the cockpit's
        # own, worked out large before the scene is rendered)
        first = HARBOUR_FIRST if n == "harbour" else "python3 tools/system_bodies.py . tools/build %s && " % n
        out.append(("pictures/systems/%s.png" % n, "tools/pictures.py",
                    "%s%stools/rooms.py -- %s tools/build && python3 tools/pictures.py tools/build . %s" % (
                        first, BLENDER, scene, scene),
                    SYSTEM_INPUTS + (HARBOUR_INPUTS if n == "harbour" else SYSTEM_BODY_INPUTS), sum(scene.encode())))
    # Harbour with each set of loans home to the ark, each with the seed of Harbour's own
    for n in ("chart", "weld", "chart_weld", "line", "chart_line", "weld_line", "chart_weld_line"):
        scene = "system_harbour_" + n
        out.append(("pictures/systems/harbour_%s.png" % n, "tools/pictures.py",
                    "%s%stools/rooms.py -- %s tools/build && python3 tools/pictures.py tools/build . %s" % (
                        HARBOUR_FIRST, BLENDER, scene, scene),
                    SYSTEM_INPUTS + HARBOUR_INPUTS, sum(b"system_harbour")))
    out.append(("pictures/chart_table.png", "tools/pictures.py", ROOMS,
                ROOM_INPUTS + ["tools/chart_table.py", "tools/chart_dial.py", "tools/compass.py", "tools/font.py", "tools/strokes/base.json",
                               "tools/strokes/faces.json", "fonts/body.json", "fonts/body_large.png",
                               "clusters/1.json", "content/screen_words.json"], sum(b"chart_table")))
    # the same map with every star dim, drawn again by the same code (the chart draws a square of it over a drowned system)
    out.append(("pictures/chart_table_dim.png", "tools/chart_table.py", "python3 tools/chart_table.py .",
                ["pictures/chart_table.png", "tools/chart_table.py", "tools/places.py", "tools/quantise.py",
                 "tools/palette.json", "tools/font.py", "tools/strokes/base.json", "tools/strokes/faces.json",
                 "fonts/body.json", "fonts/body_large.png", "clusters/1.json"], None))
    # the ending: what rises at the end (the ark alone, three times), and the three scenes
    out.append(("pictures/ending.png", "tools/pictures.py", ENDING % ("ending_fair_sail,ending_cast_sail,ending_winter_sail", "ending"),
                ENDING_INPUTS, None))
    for n in ("winter", "cast", "fair"):
        scene = ENDING % ("ending_" + n, "ending_scene")
        out.append(("scenes/2d/ending_%s.png" % n, "tools/pictures.py", scene, ENDING_INPUTS, sum(b"ending_" + n.encode())))
        out.append(("scenes/2d/ending%s.json" % ("" if n == "winter" else "_" + n), "tools/pictures.py", scene, ENDING_INPUTS, None))
    for n in ("trade_sheet", "room_parts", "room_marks", "talk_buttons", "cockpit_sheet", "stars_sheet", "planets_sheet"):
        out.append(("pictures/%s.png" % n, "tools/sheets.py", ICONS, SHEET_INPUTS, 1))
    out.append(("pictures/sheets.cuts.json", "tools/sheets.py", ICONS, SHEET_INPUTS, None))
    # the star compass and the two gauges: drawn, not rendered, so they have no seed
    for n in ("compass_sheet.png", "compass.cuts.json", "gauge_sheet.png", "gauge.cuts.json"):
        out.append(("pictures/" + n, "tools/compass.py", "python3 tools/compass.py .", ["tools/quantise.py", "tools/palette.json"], None))
    # the fighter's and the kamikaze craft's views (panel and frame each): drawn, not rendered, so no seed
    for n in ("craft_hornet", "craft_hornet_frame", "craft_maul", "craft_maul_frame"):
        out.append(("pictures/%s.png" % n, "tools/craft_art.py", "python3 tools/craft_art.py .",
                    ["tools/places.py", "tools/quantise.py", "tools/tide_art.py", "tools/palette.json"], None))
    # the sprites of a blow (strips of frames and the window's marks): drawn, not rendered; the seeds are damage_art.py's own
    for n in ("hit_effects.png", "hit_effects.cuts.json"):
        out.append(("pictures/" + n, "tools/damage_art.py", "python3 tools/damage_art.py .",
                    ["tools/quantise.py", "tools/palette.json"], None))
    # the Ebb over the star chart: drawn, not rendered, so no seed
    out.append(("pictures/chart_tide.png", "tools/tide_art.py", "python3 tools/tide_art.py .",
                ["tools/places.py", "tools/quantise.py", "tools/palette.json"], None))
    # the day's needle for the chart's dial (the face is painted into chart_table.png by the same script)
    out.append(("pictures/chart_dial.png", "tools/chart_dial.py", "python3 tools/chart_dial.py .",
                ["tools/compass.py", "tools/quantise.py", "tools/palette.json"], None))
    for terrain, speaker in (("lectern", "vellid"), ("anvil", "orrow"), ("shepherd", "sesh"), ("bridge", "warden")):
        inputs = ROOM_INPUTS + {"lectern": ["tools/vellid.py", "tools/orrow.py"], "anvil": ["tools/orrow.py"],
                                "shepherd": ["tools/sesh.py", "tools/orrow.py"],
                                "bridge": ["tools/warden.py"]}[terrain]
        hall, read = ROOMS, inputs
        if terrain == "bridge":
            hall = (WINDOW_FIRST + BLENDER + "tools/rooms.py -- bridge tools/build --gpu && "
                    "python3 tools/pictures.py tools/build . bridge_hall")
            read = inputs + ["tools/bridge_room.py", *WINDOW_INPUTS]
        for ext in ("png", "json"):
            out.append(("scenes/2d/%s.%s" % (terrain, ext), "tools/pictures.py", hall, read, sum(terrain.encode())))
        # the speaker: its frames, rendered with its terrain, and the sprite cut from them (the tags it
        # plays silent and speaking) with the scene that names it, written from the figure's own file
        # (the Warden's sheet is above)
        if speaker != "warden":
            out.append(("sprites/%s.png" % speaker, "tools/pictures.py", ROOMS, inputs, sum(terrain.encode())))
        for n in ("sprites/%s.json" % speaker, "scenes/2d/%s.json" % speaker):
            out.append((n, "tools/speaker_sprites.py", SPEAKER_SPRITES,
                        ["tools/speaker_sprites.py", "tools/places.py", "tools/warden_call.py", "tools/warden_body/lib/mouth_track.py", "tools/vellid.py", "tools/orrow.py",
                         "tools/sesh.py"], None))
    # the ark's bridge with the world she is bound for shown over a desk: laid into the bridge's own picture
    for ext in ("png", "json"):
        out.append(("scenes/2d/bridge_planet." + ext, "tools/bridge_planet.py",
                    BLENDER + "tools/bridge_planet.py -- tools/build && python3 tools/bridge_planet.py tools/build .",
                    ["tools/bridge_planet.py", "tools/blend.py", "tools/far_world.py", "models/far_world.glb",
                     "scenes/2d/bridge.png", "scenes/2d/bridge.json", "tools/palette.json"], 1))
    # and laid into the picture of the room walked about
    out.append(("pictures/bridge_room_planet.png", "tools/bridge_planet.py",
                BLENDER + "tools/bridge_planet.py -- tools/build && python3 tools/bridge_planet.py tools/build .",
                ["tools/bridge_planet.py", "tools/blend.py", "tools/far_world.py", "models/far_world.glb",
                 "pictures/bridge_room.png", "tools/pilot_schemes.json", "tools/palette.json"], 1))
    out.append(("pictures/bridge_glass_planet.png", "tools/bridge_planet.py",
                BLENDER + "tools/bridge_planet.py -- tools/build && python3 tools/bridge_planet.py tools/build .",
                ["tools/bridge_planet.py", "tools/bridge_room.py", "tools/blend.py", "tools/far_world.py", "models/far_world.glb",
                 "pictures/bridge_room.png", "pictures/bridge_glass.png", "tools/pilot_schemes.json", "tools/palette.json"], 1))
    # the three peoples' ships from inside: a second terrain for each speaker (cabins.py builds them
    # round the thing the speaker's own file stands before it)
    for people, files in (("vellid", ["tools/vellid.py", "tools/orrow.py"]), ("orrow", ["tools/orrow.py"]),
                          ("sesh", ["tools/sesh.py", "tools/orrow.py"])):
        scene = people + "_ship"
        for ext in ("png", "json"):
            out.append(("scenes/2d/%s.%s" % (scene, ext), "tools/pictures.py",
                        "%stools/rooms.py -- %s tools/build && python3 tools/pictures.py tools/build . %s" % (BLENDER, scene, scene),
                        ROOM_INPUTS + ["tools/cabins.py"] + files, sum(scene.encode())))
    for n in ("body.json", "talk.json", "closing.json", "body_small.png", "body_large.png", "body_large_fine.png", "talk_vellid.png", "talk_orrow.png",
              "talk_sesh.png", "talk_warden.png", "closing_text.png", "closing_title.png"):
        out.append(("fonts/" + n, "tools/font.py", "python3 tools/font.py fonts", FONT_INPUTS, None))
    # the rooms of the walk aboard the ark: pictures, their doors and the tug's hoist, and the set files
    walk = BLENDER + "tools/boarding_rooms.py -- tools/build/boarding all && python3 tools/boarding_sheets.py tools/build/boarding ."
    inputs = ["tools/%s" % n for n in ("boarding_sheets.py", "boarding_rooms.py", "boarding_clip.py", "bridge_room.py", "pictures.py", "ark_mk2.py",
                                       "ships.py", "blend.py", "quantise.py", "palette.json")] + ["models/ark.glb"]
    for n in ("tug_bridge", "tug_lock", "ark_lock"):
        out.append(("pictures/%s_room.png" % n, "tools/boarding_sheets.py", walk, inputs, None))
        out.append(("rooms/%s.json" % n, "tools/boarding_sheets.py", "python3 tools/boarding_sheets.py --places .",
                    ["tools/boarding_sheets.py", "tools/boarding_rooms.py", "tools/bridge_room.py"], None))
    for n in ("tug_below", "tug_cockpit"):
        out.append(("rooms/%s.json" % n, "tools/boarding_sheets.py", "python3 tools/boarding_sheets.py --places .",
                    ["tools/boarding_sheets.py", "tools/boarding_rooms.py", "tools/bridge_room.py"], None))
    for n in ("hoist_tug_bridge", "hoist_tug_lock", "tug_hatch", "tug_hatch_over", "ark_hatch", "ark_hatch_over", "ark_elevator",
              "ark_elevator_over"):
        for kind in ("png", "json"):
            out.append(("sprites/boarding_%s.%s" % (n, kind), "tools/boarding_sheets.py", walk, inputs, None))
    # the suit locker of the tug's airlock room, laid over the room's picture
    locker = BLENDER + "tools/suit_locker.py -- tools/build/locker all && python3 tools/suit_locker.py tools/build/locker ."
    inputs = ["tools/%s" % n for n in ("suit_locker.py", "boarding_rooms.py", "boarding_clip.py", "bridge_room.py", "pictures.py", "blend.py", "quantise.py", "palette.json")]
    for n in ("suit_locker", "suit_locker_floor"):
        for kind in ("png", "json"):
            out.append(("sprites/%s.%s" % (n, kind), "tools/suit_locker.py", locker, inputs, sum(b"tug_lock")))
    # the seat of the tug's bridge, and the glass of its windows (which are painted anew in its picture, too)
    about = BLENDER + "tools/tug_cockpit.py -- tools/build/tug_cockpit all && python3 tools/tug_cockpit.py tools/build/tug_cockpit ."
    inputs = ["tools/%s" % n for n in ("tug_cockpit.py", "boarding_rooms.py", "boarding_clip.py", "bridge_room.py", "cockpit_art.py", "pictures.py", "ark_mk2.py", "blend.py", "quantise.py", "palette.json")]
    for n in ("tug_chair",):
        for kind in ("png", "json"):
            out.append(("sprites/%s.%s" % (n, kind), "tools/tug_cockpit.py", about, inputs, sum(b"tug_bridge")))
    for n in ("ahead", "left", "right"):
        out.append(("pictures/tug_glass_%s.png" % n, "tools/tug_cockpit.py", about, inputs, sum(b"tug_bridge")))
    # the sets of the game's 3D scenes (scripts/scenes.lua), written by hand
    for n in SCENES_3D:
        out.append(("scenes/3d/%s.json" % n, HAND, "", [], None))
    # (the first scene is a timeline of starspeed-studio, which a tool makes)
    out.append(("scenes/3d/ark_at_harbour.json", "tools/opening_scene.py", "python3 tools/opening_scene.py", [], None))
    for n in (1, 2, 3):
        for kind in ("png", "json"):
            out.append(("sprites/bridge_pilot_%d.%s" % (n, kind), "tools/bridge_pilot_sheets.py", PILOTS, PILOT_INPUTS, None))
    return out


def main():
    lines = ["# The pictures, scenes, sprites and fonts of the game: what makes each, and its hash.",
             "# Written by tools/pictures_ledger.py; checked by tools/check_ledger_pictures.py pictures.",
             'area = "pictures"', 'directories = ["pictures", "scenes", "sprites", "fonts", "rooms"]', ""]
    for path, gen, cmd, inputs, seed in entries():
        with open(os.path.join(GAME, path), "rb") as f:
            digest = hashlib.sha256(f.read()).hexdigest()
        lines += ["[[file]]", 'path = "%s"' % path, 'generator = "%s"' % gen]
        if gen == HAND:
            lines.append('author = "%s"' % AUTHOR)
        lines += ['command = "%s"' % cmd, "inputs = [%s]" % ", ".join('"%s"' % i for i in inputs)]
        if seed is not None:
            lines.append("seed = %d" % seed)
        lines += ['sha256 = "%s"' % digest, 'licence = "CC0-1.0"', ""]
    os.makedirs(os.path.join(GAME, "ledger"), exist_ok=True)
    with open(os.path.join(GAME, "ledger", "pictures.toml"), "w") as f:
        f.write("\n".join(lines))


if __name__ == "__main__":
    main()

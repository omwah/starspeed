# Docking ports

A docking port is a place on a body of a system's scenery where the player's ship can dock. The ship has docked when,
for a number of frames in a row, its middle is near enough the port's mark, its nose and up are lined up with the
mark's, and it is slow enough. The console then says a line, and scripts are told (`docked`; also `dock_approach` and
`undocked`, see [the events](README.md)). A port may also [hold the ship](#holding-the-ship). Ports are in the wide
world only ([the wide world](fight-world.md)).

A port is two things: a mark on the body, and the terms of docking there.

The example pack [`packs/examples/small-flight`](../../../packs/examples/small-flight/README.md#docking-at-havens-depot)
has one that holds the ship, with a room behind it and a recording that docks there.

## The mark: on the body's record

A body is a `scenery.second.places.<system>` entry of `content/cockpit.json` ([the tables a fight is made
from](ship-content.md)). Its `place` is measured from the middle of the system's world, not from the ship or from where
the ship arrives: the ship arrives `bodies.world_distance` away from the world, so a station with a small `place` is as
far off as the world is. Its third number, `towards`, brings the station nearer the arriving ship: with a
`world_distance` of 25000 and no `place_distance`, `[0, 0, 21000]` is 4000 units ahead of it (24 units are a metre). It gives one port by `dock`, or one to eight by the list `ports`; giving both is refused.

```json
"ports": [
  {"id": "airlock", "at": [2529, 832, -28], "turn": [-32768, 0, 0]},
  {"id": "cradle", "at": [-900, 0, -400]}
]
```

| Key | Meaning | Values | Default |
|---|---|---|---|
| `id` | the port's name on this body | a plain name (letters, digits, `.`, `-`, `_`), each once on a body | needed |
| `at` | the mark, in the body's own frame (x right, y ahead, z up), whole units | three numbers, -1048576 to 1048576 | needed |
| `turn` | the ship's yaw, pitch and roll at the mark, in the body's frame (65536 to the turn) | three numbers, -32768 to 32767 | zero |
| `out` | the way a ship that a [clamp](#holding-the-ship) lets go is pushed, in the body's frame | three numbers, -32768 to 32767, not all zero | from the body's middle through the mark |

`dock` is one port with the id `dock`. It has `at`, `turn` and `out`, and may give the limits below and `docked`.

A port's full name is `<system>.<id>` (`harbour.airlock`, or `harbour.dock` for a `dock`), at most 64 characters. In
[3D scenes](scenes-3d.md), `sys.second.dock` is the body's first port, whatever its id.

Each port of a body is met and left by itself. `dock_approach`, `docked` and `undocked` name the body (`body`) and the
port's `id` on it (`port`).

## The terms: `rules/ports.json`

```json
{
  "ports": {
    "harbour.airlock": {"tolerance": 72, "lined": 2731, "speed": 13, "docked": "Docked."},
    "harbour.cradle": {"tolerance": 48, "approach": 200, "camera": "dock"}
  }
}
```

| Key | Meaning | Values | The engine's default |
|---|---|---|---|
| `tolerance` | how near the mark the ship's middle must be, in units (24 to a metre) | 1 to 65536 | 20 |
| `lined` | how far off the mark's attitude the nose and up may be, 65536 to the turn | 0 to 32767 | 2048 (11 degrees) |
| `speed` | the most speed to dock at, in the fight's speed units | 0 to 255 | 2 |
| `hold` | frames in a row the three must be met | 1 to 65535 | 15 |
| `guide` | within this distance of the mark the pilot is shown [the readout](#the-readout); not under `tolerance` | 1 to 65536 | `approach` |
| `approach` | within this distance of the mark the ship is not kept out of the hull boxes; `dock_approach` is told here | 1 to 65536 | 80 |
| `capture` | `clamp`: the ship is held on docking; `none`: docking is only told | `clamp` or `none` | `none` |
| `settle_frames` | frames the clamp takes to draw the ship to the mark | 0 to 600 | 15 |
| `release_speed` | the speed of the push away when the ship is let go, in the fight's speed units | 0 to 255 | 13 (about 1 m/s) |
| `release_frames` | frames the push lasts | 0 to 600 | 30 |
| `docked` | what the console says on docking here | up to 80 characters | `docked` of `content/fight_words.json` |
| `board` | the [room](rooms.md) that goes aboard through this port: `{"room": "airlock", "entry": "hatch"}` (`entry` may be left out) | a room a script registers, on a port with `"capture": "clamp"` | none |
| `camera` | the view of [`layouts/cinematic.json`](layouts-cinematic.md#docking-ports) that the cinematic key shows first near this port (no view comes up by itself) | a view's `id` | |

For each value, `rules/ports.json` goes over the body's record (`dock`), and the record over the engine's default. A
pack without the file docks as its records say. A mod's `rules/ports.json` replaces the whole file.

Once a ship has docked, it must go farther than twice `tolerance` from the mark before it can dock there again. A ship
anywhere within `tolerance` should be clear of the hull, so give `approach` room for that.

## The readout

Where the cockpit layout gives a `dock_readout` ([the cockpit layout](layouts-cockpit.md#the-docking-readout)), the
pilot is shown the nearest port within its `guide`, in the ship's own view. It reads, in three rows: the distance to
the mark; how far the mark is to the right, above and ahead of the ship, along the ship's own axes (negative for left,
below and behind); and the angle off and the speed toward the mark (negative going away). Under them three lamps,
position, angle and speed, are filled when `tolerance`, `lined` and `speed` are met. All three lit for `hold` frames
docks the ship. The position lamp is judged from the middle of the ship, the angle off is the worse of the nose's and
the up's, and the speed lamp is judged by the ship's whole speed, not only the part toward the mark.

Distances are in metres (24 units to one), speeds in metres a second and angles in degrees. The words are
`port_readout` of `content/fight_words.json`; each one left out is said in English:

```json
"port_readout": {
  "distance": "DIST", "right": "RIGHT", "up": "UP", "ahead": "AHEAD", "angle": "OFF", "closing": "CLOSING",
  "metres": "m", "metres_a_second": "m/s", "degrees": "deg",
  "position_lamp": "POS", "angle_lamp": "ANG", "speed_lamp": "SPD"
}
```

No readout is shown while a clamp holds the ship, for a port the ship has docked at and not left, or for one that has
let it go and that it has not yet cleared. A cinematic view shows it too, where `hud.port_readout` of
[`layouts/cinematic.json`](layouts-cinematic.md#docking-ports) puts it, or where the cockpit's `dock_readout` does.

## Trying the approach

    starspeed --data <pack> --station harbour.airlock

starts a new game that is thrown away, with the ship coming out of the drive at that system in its cockpit, as it does
on arriving there: no fleet, no encounter and no scene is in the way, no `arrived` is told, and nothing of the game is
saved. `--station harbour` takes the first port there. It prints how far off the port is, which tells a slip in `place`
before anything is flown:

    station harbour.airlock: 4322 units (180 metres) from where the ship starts

With `--shot picture.png` it draws the cockpit into a picture with no window, 140 ticks in or `--shot-tick N`. An
unknown name lists the ports there are.

## Holding the ship

With `"capture": "clamp"` the port holds the ship once it has docked:

- The ship is drawn to the mark and its attitude over `settle_frames` frames, and is placed there every frame after,
  so it goes with a body that turns. For such a port `speed` is measured against the mark's own motion.
- While it is held the ship has no speed, drift or spin, and its throttle, steering and thrusters do nothing.
  Gravity, the recoil of its guns, shots and rams do not move it. Shots and rams still do their damage.
- When it is let go it is pushed along `out` at `release_speed` for `release_frames` frames, during which its engines
  are not heard. Scripts are told `undocked` then, and the port cannot take the ship again until it has been farther
  than twice `tolerance` from the mark.

The player lets the ship go with the action `flight.undock` (U, or the gamepad's right stick click; see
[the controls](../../controls.md)), from any view. The throttle is at zero as the ship is the pilot's again. Nothing
else lets it go: the spindrive and the emergency spindrive are refused with the line `undock_first` of
`content/fight_words.json` ("Undock first. %s undocks." if absent; `%s`, as below, may be left out). The docking line of such a port is followed by `undock_hint`
("%s undocks." if absent), `%s` being the key that undocks, or the pad's control where a pad was used last. The guns, the craft, the hail, the engine room, the chart,
saving and the escape pod work as ever, and a held ship may be attacked.

A ship that is held stays held as the cockpit gives way to a talk or a page and another cockpit of the same system
comes. In a game with [`rules/saving.json`](saves.md) a game saved while the ship is held loads with it held: see
[saving while docked](saves.md#saving-while-docked). A game without that file saves no place to resume at, and loads
with the ship free.

```json
{"ports": {"harbour.airlock": {"capture": "clamp", "release_speed": 13, "release_frames": 30}}}
```

## Going aboard

Where a port that holds the ship has a `board`, the action `flight.board` (B without Alt, or the gamepad's left stick
click) opens that room over the cockpit, from the ship's own view. The cockpit waits under it: as the room, or the last
of the rooms it goes on to (`r.go_to`), is left with `r.leave`, the ship is where it was, still held. The docking line
names the key after the one that undocks, in the words `board_hint` of `content/fight_words.json` ("%s goes aboard." if
absent). While a fleet is near the room is not opened, and the console says `fleet_near`. A ship that is already
held as its cockpit begins (a saved game loaded, or `starspeed.dock_ship`) has the docking line said once too, before the
other lines the console has waiting.

```json
{"ports": {"harbour.airlock": {"capture": "clamp", "board": {"room": "airlock", "entry": "hatch"}}}}
```

## Docking by a script

`starspeed.dock_ship("harbour.airlock")` puts the ship in a port that holds it, at the system the ship is at: at once in
the cockpit shown, where a ship coming out of the drive stands still at once, and otherwise in the next cockpit there.
It is for a scene that ends with the ship docked. No `docked` or `drive_exit` is told for it. It answers true, or false
and a sentence saying why the ship was not put there: the system has no such port, or there is a fight.

A ship that then sets out for another system leaves the port behind it. A new game that opens on the chart begins with
the ship a little way off its first system, and its first journey may be to that system: a port asked for at
`game_started` then holds the ship as it arrives there, just before `arrived` is told, unless a fight waits for it. A
game saved on that journey does not keep the port asked for; ask at `arrived` where that matters.

`starspeed.docked_port()` gives the name of the port that holds the ship now, as `dock_ship` takes it, or `nil` where
none does. In a room opened over the cockpit it tells whether the ship waits docked.

## Hitting the hull

Two keys of `rules/ports.json`, beside `ports`, say what running into a station does:

```json
{"bump_speed": 26, "bump_percent": 100, "ports": {}}
```

| Key | Meaning | Values | Default |
|---|---|---|---|
| `bump_speed` | the speed into the hull at which damage begins, in the fight's speed units (13 is about 1 m/s) | 0 to 255; 0 is none | 0 |
| `bump_percent` | the strength of that damage against the energy rule of a ram, a percent | 0 to 1000 | 100 |

With `bump_speed` above 0, for the player's ship and every body that has ports and hull boxes:

- The whole hull counts, not only the parts near a port. The speed counted is the part of the ship's motion straight
  into the face it meets, against the hull's own turning.
- Below `bump_speed` nothing changes: the ship slides along the hull, and within a port's `approach` it goes through.
- At or above it the hull is solid within `approach` too, and the blow does the damage a ram at that speed does to a
  body that does not give ([`damage_ref` and the keys with it](fight-world.md)), times `bump_percent`, through the
  shields. It has a ram's sound, shake, sparks and strike mark. `damage_floor_speed` does not apply.
- One blow to a contact: no new one until the ship has been clear of the hull for `bump_rest_frames`. Until then the
  hull stays solid within `approach` as well.

A held ship, and one being pushed away from a port, takes no blow.

## What is refused and warned

`starspeed-pack check` and the game refuse: a key the file does not know, a value of the wrong kind or out of range, a
name that no body has, an `approach` or a `guide` under the `tolerance` (once the two files are joined), a `camera` that
names no view, and the file in a game whose fights are not in the wide world.

`starspeed-pack check` warns of a game that shows the readout and gives it no words (`port_readout`), and of a port on a body that is never placed: the fight's `scenery_bodies` or `sky_bodies`
([`rules/fight_world.json`](fight-world.md)) do not allow the system's bodies, or `scenery` has no `bodies`. It also
warns of a `clamp` on a body with hull boxes whose push away goes farther than `approach`: the hull is solid again
before the push is over. It warns of a port whose `speed` is `bump_speed` or more on a body with hull boxes, where a
good docking could do damage.

The schema is [ports.schema.json](../schemas/ports.schema.json).

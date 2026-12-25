# Docking ports

A docking port is a place on a body of a system's scenery where the player's ship can dock. The ship has docked when,
for a number of frames in a row, its middle is near enough the port's mark, its nose and up are lined up with the
mark's, and it is slow enough. The console then says a line, and scripts are told (`docked`; also `dock_approach` and
`undocked`, see [the events](README.md)). The ship is not held. Ports are in the wide world only
([the wide world](fight-world.md)).

A port is two things: a mark on the body, and the terms of docking there.

## The mark: on the body's record

A body is a `scenery.second.places.<system>` entry of `content/cockpit.json` ([the tables a fight is made
from](ship-content.md)). It gives one port by `dock`, or one to eight by the list `ports`; giving both is refused.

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
| `out` | the way a released ship is to be pushed, in the body's frame; checked, and not used yet | three numbers, -32768 to 32767, not all zero | |

`dock` is one port with the id `dock`. It has `at` and `turn`, and may give the limits below and `docked`.

A port's full name is `<system>.<id>` (`harbour.airlock`, or `harbour.dock` for a `dock`), at most 64 characters. In
[3D scenes](scenes-3d.md), `sys.second.dock` is the body's first port, whatever its id.

Each port of a body is met and left by itself. `dock_approach`, `docked` and `undocked` name the body and not yet the
port.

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
| `approach` | within this distance of the mark the ship is not kept out of the hull boxes; `dock_approach` is told here | 1 to 65536 | 80 |
| `docked` | what the console says on docking here | up to 80 characters | `docked` of `content/fight_words.json` |
| `camera` | a view of [`layouts/cinematic.json`](layouts-cinematic.md#docking-ports); checked, and not used yet | a view's `id` | |

For each value, `rules/ports.json` goes over the body's record (`dock`), and the record over the engine's default. A
pack without the file docks as its records say. A mod's `rules/ports.json` replaces the whole file.

Once a ship has docked, it must go farther than twice `tolerance` from the mark before it can dock there again. A ship
anywhere within `tolerance` should be clear of the hull, so give `approach` room for that.

## What is refused and warned

`starspeed-pack check` and the game refuse: a key the file does not know, a value of the wrong kind or out of range, a
name that no body has, an `approach` under the `tolerance` (once the two files are joined), a `camera` that names no
view, and the file in a game whose fights are not in the wide world.

`starspeed-pack check` warns of a port on a body that is never placed: the fight's `scenery_bodies` or `sky_bodies`
([`rules/fight_world.json`](fight-world.md)) do not allow the system's bodies, or `scenery` has no `bodies`.

The schema is [ports.schema.json](../schemas/ports.schema.json).

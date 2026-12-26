# Where a system's bodies stand

Experimental. A pack whose scenery shows bodies (`scenery` of `content/cockpit.json`, with `models` and `bodies`) has
up to three at each system: its world (`sys.world`), a second body such as a station (`sys.second`) and its sun
(`sys.sun`). The scenery works out where they stand. A pack may put them elsewhere, system by system, with a file
`bodies/<name>.json` ([schema](../schemas/system_bodies.schema.json)):

```json
{
  "system": "Harbour",
  "bodies": {
    "sys.world": {"place": [-9000, 30000, -2000]},
    "sys.sun": {"place": [600000, 700000, 40000]}
  }
}
```

A pack without such files, and a system without one, plays exactly as before. The file's own name is free; `system`
says which system it is, and each system has at most one file. A key that begins with `_` and holds text is a comment.

## The places

A `place` is three whole numbers: across, ahead and up from the middle of the space, where the ship arrives, as an
[encounter](encounters.md) places its ships. It is where the body's middle is, not all 0 and at most 4000000 units
from the middle of the space along the straight line. The command `body.list` of [the studio](studio.md) tells where
each body stands now.

- A body not named stays where the scenery puts it. Moving the world moves neither the second body nor the sun.
- The world and the second body keep their radius, so one put nearer looks larger. The sun's radius is worked out
  from the scenery's `sun_distance`, and stays.
- Where the scenery's `sky` gives a world or a sun its true size, the place says in which direction it lies and how
  large it looks: it looks as large as a body of the scenery's radius would at that place, and stands as much farther
  off as that needs.
- The world's face stays turned to where the ship arrives. The second body keeps its attitude, so its docking place
  faces the same way wherever it is.
- Where a world or a second body is lit by a `light` of its own, and it or the sun has been moved, its light comes
  from the sun instead.
- The compass points at a chosen system whose world is moved in the direction the world now lies.
- Gravity follows: the pull of a body is worked out from where it stands.

`starspeed-pack check` refuses a system or a body there is not, a world or a sun over where the ship arrives and a
body farther than the sky reaches, and tells of bodies that lie in one another.

## For as long as an encounter lasts

An encounter may move bodies while it is on, over the pack's own layout of the system; they are back once the cockpit
the encounter is in is left:

```json
"bodies": {"sys.world": {"place": [0, 14000, 0], "mass_percent": 500}}
```

A 3D scene shows the pack's layout, and not an encounter's places.

## What does not follow

These are made beforehand and go on showing the old places: the pictures of the systems' pages
(`pictures/systems/`), pictures painted for the cockpit's window or a room's window (a room's [live windows](rooms.md#windows) do follow),
and the fixed places a
[3D scene](scenes-3d.md) gives its own things, cameras and movements (those given from a body, such as
`{"of": "sys.second", ...}`, follow it). The ship still arrives at the middle of the space, so a second body moved far
off is a long flight away, and one moved close may be in the way. An encounter's ships stay where its file puts them.
The masses of `rules/fight_world.json` and the scenery were chosen for the old distances: a body twice as near pulls
four times as hard.

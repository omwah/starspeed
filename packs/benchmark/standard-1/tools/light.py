"""Lays the light of one sun, of the sky about it and of what stands near on the faces of a model that does not turn.

Each face is given a shade from 0 to 1: how much of the sun it gets (a ray to it tells whether something is in the way)
and how much of the sky it sees. A material becomes a run of colours by the shade, cool and dark in the shadow, warm in
the sun, and a face takes the colour of its shade, so the engine draws it with no light of its own to work out.
"""

import rays
from mesh import add, centre, cross, dot, frame, mul, normal, sub, unit

LEVELS = 14
SHADOW = (0.42, 0.62, 1.05)
SUNLIT = (1.10, 1.00, 0.88)


def tone(rgb, shade):
    """The colour of a surface of this colour at this shade."""
    k = max(0.0, min(1.0, shade))
    out = []
    for c, dark, bright in zip(rgb, SHADOW, SUNLIT):
        tint = dark + (bright - dark) * k ** 0.8
        out.append(max(0, min(255, round(c * tint * (0.10 + 0.98 * k ** 0.85)))))
    return out


def turns(rgb, steps=6, low=0.24, high=1.0, gain=1.15):
    """A run of colours for a thing that turns: from away from the light to full in it."""
    return [tone([min(255, c * gain) for c in rgb], low + (high - low) * (i / (steps - 1)) ** 0.75) for i in range(steps)]


def _spots(points, size):
    """The middle of a small face; of one larger than `size`, places over all of it."""
    a = points[0]
    wide = max(dot(sub(p, a), sub(p, a)) for p in points) ** 0.5
    if wide <= size:
        return [centre(points)]
    out = []
    k = min(6, 2 + int(wide / size))
    for t in range(1, len(points) - 1):
        b, c = points[t], points[t + 1]
        for i in range(k):
            for j in range(k - i):
                u, v = (i + 0.33) / k, (j + 0.33) / k
                out.append(add(a, add(mul(sub(b, a), u), mul(sub(c, a), v))))
    return out


def bake(faces, colours, lamps, sun, reach, sky_rays=10, fill=(0, 0, 0), alive=3):
    """The faces with materials by shade, and those materials. `reach` is how far off a thing still dims the sky."""
    sun = unit(sun)
    fill_dir = unit(fill) if fill != (0, 0, 0) else None
    triangles = []
    for points, _ in faces:
        for i in range(1, len(points) - 1):
            triangles.append((points[0], points[i], points[i + 1]))
    tree = rays.Tree(triangles)
    dome = rays.around(sky_rays)

    def shade(i):
        points, material = faces[i]
        if material in lamps:
            return 0.0
        n = normal(points)
        spots = _spots(points, reach * 0.4)
        if len(spots) == 1:
            return seen_from(spots[0], n)
        # A large face lies under other things in places: it takes the shade of its open part.
        found = sorted(seen_from(p, n) for p in spots)
        return found[len(found) * 4 // 5]

    def seen_from(p, n):
        at = add(p, mul(n, reach * 2e-4))
        facing = dot(n, sun)
        lit = 0.0
        if facing > 0 and not tree.blocked(at, sun):
            lit = facing
        u, v = frame(n)
        seen = 0.0
        for x, y, z in dome:
            d = (u[0] * x + v[0] * y + n[0] * z, u[1] * x + v[1] * y + n[1] * z, u[2] * x + v[2] * y + n[2] * z)
            found = tree.hit(at, d, reach)
            seen += 1.0 if found is None else 0.7 * found[0] / reach
        seen /= len(dome)
        back = max(0.0, dot(n, fill_dir)) * 0.16 if fill_dir else 0.0
        return seen * (0.20 + back) + lit * (0.55 + 0.25 * seen)

    shades = rays.share(shade, len(faces), 256)
    out, materials = [], {}
    for (points, material), s in zip(faces, shades):
        if material in lamps:
            materials[material] = {"colours": [colours[material]], "lamp": True}
            out.append((points, material))
            continue
        level = max(0, min(LEVELS - 1, round(s * (LEVELS - 1))))
        name = "%s_%02d" % (material, level)
        if name not in materials:
            k = level / (LEVELS - 1)
            run = [tone(colours[material], k * (0.92 + 0.16 * j / max(1, alive - 1))) for j in range(alive)]
            materials[name] = {"colours": run if alive > 1 else [tone(colours[material], k)]}
        out.append((points, name))
    return out, materials

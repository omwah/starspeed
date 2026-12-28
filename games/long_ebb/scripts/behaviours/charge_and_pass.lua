-- Charge, then pass: the Orrow's hammer. It charges the tug at its top speed and fires from its weapon's reach in. At a gap
-- of `pass_gap` it stops steering at the tug: it takes a line that passes it at a clear distance (not at its middle) and
-- holds it, so that a tug that moves out of the line has dodged it. When the tug is well behind it, it comes about for
-- another charge. A ram turns it away for a while, and it draws off before it comes about.
--
-- What a ship keeps of its own: `passes`, how many it has made, and `x`, `y`, `z`, the line it holds on the one it is
-- making.
local fly = require("scripts.flying")
local abs, length = fly.abs, fly.length

-- How near the tug must be to the ship's nose for it to take the line it will pass on.
local AHEAD = 0x2000
-- While the tug is further than this off its nose a ship coming about asks for a part of its speed (`turning_speed`): it
-- brakes the way that takes it off and turns short. A gap under NEAR with the nose not yet on it starts a new pull-away.
local CHARGE_ON, NEAR = 0x1800, 500
-- Under this pace a ship has no way to go on along.
local SOME_WAY = 40
-- The line passes the tug's middle by this many of the tug's radii at least, so that a small ship's does not go through it.
local CLEAR_OF_PLAYER = 3
-- A pass that goes on to this gap or further makes for a very long fight.
local FAR_OUT = 10000

-- The ship takes a line and holds it, whatever the tug does: a pass.
local function take_line(s, ship, x, y, z, frames)
  local far = math.max(1, length(x, y, z))
  ship.x, ship.y, ship.z = x * 4000 // far, y * 4000 // far, z * 4000 // far
  s.mode, s.timer = 1, frames
end

starspeed.register_behaviour{
  name = "ebb.charge_and_pass", version = 1, title = "Charge, then pass",
  about = "Charges the player's ship firing, goes by it on a line it holds, and comes about for another charge.",
  needs = { "thrust", "turning" },
  params = {
    { name = "weapon", type = "weapon", title = "Fires" },
    { name = "fire_within", type = "number", unit = "angle", title = "Fires with its aim within", default = 0x0600, min = 1, max = 0x4000,
      about = "How far off its nose the place it aims at may be when it fires. A larger number fires sooner and misses more." },
    { name = "pass_gap", type = "number", unit = "distance", title = "Stops charging at", default = 1400, min = 0, max = 20000, around = true,
      about = "The gap to the player's ship at which it takes the line it will pass on. A larger gap is easier to dodge." },
    { name = "first_pass", type = "number", unit = "percent", title = "First pass goes by at", default = 100, min = 0, max = 2000,
      about = "How far from the middle of the player's ship its first line passes, in percent of its own radius. "
        .. "It never passes nearer than three times the player's ship's radius, so on a small ship a low number changes nothing." },
    { name = "later_passes", type = "number", unit = "percent", title = "Later passes go by at", default = 150, min = 0, max = 2000,
      about = "The same for every pass after the first, with the same least distance." },
    { name = "come_about_gap", type = "number", unit = "distance", title = "Comes about at", default = 1500, min = 0, max = 20000, around = true,
      about = "The gap, with the player's ship behind it, at which a pass is over and it turns for another charge." },
    { name = "pass_frames", type = "number", unit = "frames", title = "Gives up a pass after", default = 750, min = 1, max = 10000,
      about = "A pass that has not got clear by then, because the player's ship follows, is ended too." },
    { name = "turning_speed", type = "number", unit = "percent", title = "Speed while coming about", default = 25, min = 0, max = 100,
      about = "In percent of its top speed. A slower ship turns in less room." },
    { name = "draw_off", type = "number", unit = "frames", title = "Draws off after a ram for", default = 45, min = 0, max = 1000 },
    { name = "run_after", type = "number", unit = "ships", title = "Runs after its people lose", default = 0, min = 0, max = 16,
      about = "It leaves the fight once so many ships of its people are gone. 0: it never runs." },
  },
  notes = function(v, ship, player)
    local out = {}
    fly.aim_notes(out, v)
    if v.pass_gap >= v.weapon.reach then
      out[#out + 1] = "It stops charging at " .. v.pass_gap .. " and its weapon reaches " .. v.weapon.reach .. ", so it never fires."
    end
    if v.come_about_gap >= FAR_OUT then
      out[#out + 1] = "It flies on to " .. v.come_about_gap .. " after each pass before it comes back, so a fight may take many minutes."
    end
    -- (The least share of its radius that takes its line further out than the least distance.)
    local least = (player.radius * CLEAR_OF_PLAYER * 100 + ship.radius - 1) // ship.radius
    local first, later = v.first_pass < least, v.later_passes < least
    if first or later then
      out[#out + 1] = (first and later and "Its passes go" or first and "Its first pass goes" or "Its later passes go")
        .. " by at the least distance, three times the player's ship's radius: on this ship a percent under " .. least
        .. " changes nothing."
    end
    return out
  end,
  think = function(i, v, group, ship)
    local s = fight.object(i)
    fly.cool(s)
    if fly.running(i, s, group, v.run_after) then return end
    local was = s.mode
    if fly.drawing_off(i, s, ship, v.draw_off) then return end
    local t = fight.object(0)
    local dx, dy, dz = t.x - s.x, t.y - s.y, t.z - s.z
    local a = fight.aim_at(i, 0)
    if was == fly.DRAWING_OFF then take_line(s, ship, -dx, -dy, -dz, v.pass_frames) end
    s.want_speed = s.top_speed
    if s.mode == 1 then
      fly.head_for(i, s.x + ship.x, s.y + ship.y, s.z + ship.z, 2)
      s.timer = s.timer - 1
      local behind = ship.x * dx + ship.y * dy + ship.z * dz < 0
      if (behind and a.gap >= v.come_about_gap) or s.timer <= 0 then s.mode = 0 end
      return
    end
    local x, y, z = fly.bolt_place(i, 0, v.weapon)
    local sighted = fly.head_for(i, x, y, z, 2)
    if abs(sighted.yaw_error) > CHARGE_ON then s.want_speed = s.top_speed * v.turning_speed // 100 end
    if a.gap <= v.pass_gap and abs(a.yaw_error) < AHEAD then
      local passes = ship.passes or 0
      local offset = math.max(s.radius * (passes == 0 and v.first_pass or v.later_passes) // 100, t.radius * CLEAR_OF_PLAYER)
      local across = (passes & 1) == 0 and 1 or -1
      local flat = math.max(1, fly.root(dx * dx + dy * dy))
      take_line(s, ship, dx - dy * offset * across // flat, dy + dx * offset * across // flat, dz, v.pass_frames)
      ship.passes = passes + 1
      return
    end
    if a.gap < group:distance(NEAR) then
      -- (Close in and not lined up: it goes on the way it is going, and out.)
      local way = fight.velocity(i)
      if way.x * dx + way.y * dy + way.z * dz < 0 and length(way.x, way.y, way.z) > group:speed(SOME_WAY) then
        take_line(s, ship, way.x, way.y, way.z, v.pass_frames)
      else
        take_line(s, ship, -dx, -dy, -dz, v.pass_frames)
      end
      return
    end
    if fight.phase == 2 and s.cooldown == 0 and a.gap < v.weapon.reach and abs(sighted.yaw_error) < v.fire_within
        and abs(sighted.pitch_error) < v.fire_within then
      fly.fire(i, v.weapon, 0, a.gap + group:distance(2400))
    end
  end,
}

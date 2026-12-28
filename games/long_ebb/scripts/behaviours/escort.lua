-- Escort: the Orrow's sparks. A ship that holds formation on a ship of another kind (the hammer) and fires as it goes,
-- and breaks off to chase a craft the tug has launched. With nobody left to follow it closes on the tug itself, slows to a
-- stand-off short of it and holds its place there firing.
local fly = require("scripts.flying")
local abs = fly.abs

-- Under this pace the ship it follows has no way to follow, and it turns to the tug. It closes on that ship at this
-- speed at least.
local FOLLOW_PACE, CLOSE_PACE = 40, 60

-- From this gap on the tug's shots seldom hit a ship that keeps its distance.
local OUT_OF_REACH = 4000

starspeed.register_behaviour{
  name = "ebb.escort", version = 1, title = "Escort another ship",
  about = "Flies in formation on a ship of another kind, and leaves it to chase a craft the player's ship has launched. "
    .. "With nobody to follow, it closes on the player's ship and holds off.",
  needs = { "thrust", "turning" },
  params = {
    { name = "follow", type = "ship", title = "Follows",
      about = "The kind of ship it keeps with. A fleet then has at most one of that kind." },
    { name = "weapon", type = "weapon", title = "Fires" },
    { name = "fire_within", type = "number", unit = "angle", title = "Fires with its aim within", default = 0x0600, min = 1, max = 0x4000,
      about = "How far off its nose the place it aims at may be when it fires. A larger number fires sooner and misses more." },
    { name = "formation_gap", type = "number", unit = "distance", title = "Keeps up within", default = 1400, min = 0, max = 20000,
      about = "The gap to the ship it follows beyond which it closes up." },
    { name = "chase_gap", type = "number", unit = "distance", title = "Chases a craft within", default = 3000, min = 0, max = 20000,
      about = "The gap to a craft of the player's under which it leaves the formation to chase it. 0: it chases none." },
    { name = "stand_off", type = "number", unit = "distance", title = "Alone, holds off at", default = 1500, min = 0, max = 20000, around = true,
      about = "The gap to the player's ship at which it stops when it has nobody to follow." },
    { name = "clear_gap", type = "number", unit = "distance", title = "Turns away at", default = 900, min = 0, max = 20000, around = true,
      about = "Under this gap to the player's ship it turns away, whatever it is doing." },
    { name = "draw_off", type = "number", unit = "frames", title = "Draws off after a ram for", default = 45, min = 0, max = 1000 },
    { name = "run_after", type = "number", unit = "ships", title = "Runs after its people lose", default = 0, min = 0, max = 16,
      about = "It leaves the fight once so many ships of its people are gone. 0: it never runs." },
  },
  notes = function(v, ship, player)
    local out, reach = {}, v.weapon.reach
    fly.aim_notes(out, v)
    if v.clear_gap >= reach then
      out[#out + 1] = "It turns away at " .. v.clear_gap .. " and its weapon reaches " .. reach
        .. ", so it never fires at the player's ship. The fight may never end."
    elseif v.stand_off >= reach then
      out[#out + 1] = "Alone it holds off at " .. v.stand_off .. " and its weapon reaches " .. reach
        .. ", so it never fires. The fight may never end."
    elseif v.clear_gap >= OUT_OF_REACH and player.top_speed and ship.top_speed >= player.top_speed then
      out[#out + 1] = "It turns away at " .. v.clear_gap .. " and is as fast as the player's ship or faster, so it cannot be "
        .. "caught. The fight may never end."
    end
    if v.stand_off <= v.clear_gap then
      out[#out + 1] = "It turns away at " .. v.clear_gap .. ", before it is nearer than it holds off at (" .. v.stand_off
        .. "), so alone it flies to and fro and does not hold off."
    end
    return out
  end,
  think = function(i, v, group, ship)
    local s = fight.object(i)
    fly.cool(s)
    if fly.running(i, s, group, v.run_after) then return end
    if fly.drawing_off(i, s, ship, v.draw_off) then return end
    if fight.aim_at(i, 0).gap < v.clear_gap then
      fly.turn_from(i, 0)
      return
    end
    fight.retarget_nearest(i, v.chase_gap)
    local leader = group.last[v.follow]
    if s.target ~= 0 or not leader or not fly.alive(leader) then
      local x, y, z = fly.bolt_place(i, s.target, v.weapon)
      fly.head_for(i, x, y, z, 2)
      -- (It closes on the tug but slows to a stand-off short of it, and holds its place there firing.)
      if s.target == 0 then
        local gap = fight.aim_at(i, 0).gap - v.stand_off
        s.want_speed = gap > 0 and fly.slowing(s, gap, 0) or 0
      else
        s.want_speed = s.top_speed
      end
    else
      -- In formation it wants the leader's velocity, and while it is far from the leader a speed toward it as well, no
      -- more than it can take off again by the time it is there.
      local head = fight.object(leader)
      local way = fight.velocity(leader)
      local vx, vy, vz = way.x, way.y, way.z
      local gap = fight.aim_at(i, leader).gap
      if gap > v.formation_gap then
        local far = math.max(1, fight.distance(i, leader))
        local close = fly.slowing(s, gap - v.formation_gap, group:speed(CLOSE_PACE))
        vx = vx + (head.x - s.x) * close // far
        vy = vy + (head.y - s.y) * close // far
        vz = vz + (head.z - s.z) * close // far
      end
      local fast = fly.length(vx, vy, vz)
      if fast >= group:speed(FOLLOW_PACE) then
        fly.head_for(i, s.x + vx * 8, s.y + vy * 8, s.z + vz * 8, 2)
      else
        local x, y, z = fly.bolt_place(i, 0, v.weapon)
        fly.head_for(i, x, y, z, 2)
      end
      s.want_speed = math.min(fast, s.top_speed)
    end
    if fly.steer_clear(i, group, s.top_speed // 2, 40) then return end
    local at = fight.aim_at(i, s.target)
    local line = fly.shot_at(i, s.target, v.weapon)
    if fight.phase == 2 and s.cooldown == 0 and at.gap < v.weapon.reach and abs(line.yaw_error) < v.fire_within
        and abs(line.pitch_error) < v.fire_within then
      fly.fire(i, v.weapon, i & 3, at.gap + group:distance(1600))
    end
  end,
}

-- Circle, then dart in: the Sesh's skiffs. They circle the tug at a set gap, dart in one at a time and break away to one
-- side before they reach it, and all run when the first of them is destroyed. (Their hits upset the tug's controls: the
-- species' `hits`.)
--
-- What the ships share (`group.darts`): `darter`, the one that is darting in now, `last`, the one that did before, and
-- `wait`, the frames until the next may.
local fly = require("scripts.flying")
local abs, wrap, urge = fly.abs, fly.wrap, fly.urge

-- How far round from the tug a ship turns to break away (a little over a quarter of a turn, so that it goes by to one side
-- and well clear).
local BREAK_TURN = 0x5000
-- A dart is flown at the circling speed until the tug is within this of the nose.
local DART_LINED_UP = 0x1000
-- How far wide of its circle a ship is when it flies straight back at the tug.
local WIDE = 1000
-- A ship that breaks away as far as this is out of the fight for most of it.
local FAR_OFF = 20000

starspeed.register_behaviour{
  name = "ebb.circle_and_dart", version = 1, title = "Circle, then dart in",
  about = "Circles the player's ship. The ships take turns to dart in firing, and break away to one side.",
  needs = { "thrust", "turning" },
  params = {
    { name = "weapon", type = "weapon", title = "Fires" },
    { name = "fire_within", type = "number", unit = "angle", title = "Fires with its aim within", default = 0x0700, min = 1, max = 0x4000,
      about = "How far off its nose, to either side, the place it aims at may be when it fires." },
    { name = "circle_gap", type = "number", unit = "distance", title = "Circles at", default = 2600, min = 0, max = 20000, around = true,
      about = "The gap to the player's ship that it circles at." },
    { name = "circle_speed", type = "number", unit = "percent", title = "Speed while circling", default = 50, min = 0, max = 100,
      about = "In percent of its top speed." },
    { name = "first_dart", type = "number", unit = "frames", title = "First dart after", default = 60, min = 0, max = 10000,
      about = "How long the fight has gone on before the first of them darts in." },
    { name = "between_darts", type = "number", unit = "frames", title = "Wait between darts", default = 20, min = 0, max = 10000,
      about = "The least wait after one has broken away before the next darts in. It is up to 30 frames longer." },
    { name = "dart_speed", type = "number", unit = "percent", title = "Speed of a dart", default = 75, min = 0, max = 100,
      about = "In percent of its top speed. One that comes in faster may not get out of the way in time." },
    { name = "break_gap", type = "number", unit = "distance", title = "Breaks off at", default = 1400, min = 0, max = 20000, around = true,
      about = "The gap at which a dart is over once it has fired." },
    { name = "break_close", type = "number", unit = "distance", title = "Breaks off for certain at", default = 900, min = 0, max = 20000, around = true,
      about = "The gap at which a dart is over whether it has fired or not." },
    { name = "dart_frames", type = "number", unit = "frames", title = "Gives up a dart after", default = 110, min = 1, max = 10000 },
    { name = "break_frames", type = "number", unit = "frames", title = "Breaks away for", default = 40, min = 1, max = 10000,
      about = "How long it flies off before it circles again." },
    { name = "draw_off", type = "number", unit = "frames", title = "Draws off after a ram for", default = 45, min = 0, max = 1000 },
    { name = "run_after", type = "number", unit = "ships", title = "Runs after its people lose", default = 1, min = 0, max = 16,
      about = "It leaves the fight once so many ships of its people are gone. 0: it never runs." },
  },
  notes = function(v, ship)
    local out = {}
    fly.aim_notes(out, v)
    if v.break_close >= v.circle_gap then
      out[#out + 1] = "It breaks off for certain at " .. v.break_close .. " and circles at " .. v.circle_gap
        .. ", so every dart is over as it begins."
    elseif v.break_gap >= v.circle_gap then
      out[#out + 1] = "It breaks off at " .. v.break_gap .. " and circles at " .. v.circle_gap
        .. ", so a dart is over with its first shot."
    end
    if v.weapon.reach <= v.break_close then
      out[#out + 1] = "Its weapon reaches " .. v.weapon.reach .. " and it breaks off for certain at " .. v.break_close
        .. ", so it seldom or never fires."
    end
    -- (A dart begins with a quarter turn, and then flies from the circle to where the weapon reaches. A speed unit is an
    -- eighth of a unit a frame.)
    local turn = fly.QUARTER * 15 // ship.turn_rate
    local way, pace = v.circle_gap - v.weapon.reach, ship.top_speed * v.dart_speed // 100
    if way > 0 and pace == 0 then
      out[#out + 1] = "It circles at " .. v.circle_gap .. ", its weapon reaches " .. v.weapon.reach .. " and its dart has no speed, "
        .. "so it seldom or never fires."
    elseif v.dart_frames < turn + (way > 0 and way * 8 // pace or 0) then
      out[#out + 1] = "It gives up a dart after " .. v.dart_frames .. " frames and needs about "
        .. turn + (way > 0 and way * 8 // pace or 0) .. " to turn and come within reach, so it seldom or never fires. "
        .. "The fight may never end."
    end
    local away = ship.top_speed * v.break_frames // 8
    if away >= FAR_OFF then
      out[#out + 1] = "It breaks away for " .. v.break_frames .. " frames and flies some " .. away .. " units in that time, so it is "
        .. "seldom near. The fight may never end."
    end
    return out
  end,
  think = function(i, v, group, ship)
    local s = fight.object(i)
    fly.cool(s)
    if fly.running(i, s, group, v.run_after) then return end
    if fly.drawing_off(i, s, ship, v.draw_off) then return end
    group.darts = group.darts or { darter = -1, last = -1, wait = v.first_dart }
    local darts = group.darts
    local a = fly.face(i, 0, 2)
    if s.mode == 0 then
      -- Circling: close on the gap, then turn along it, leaning in while it is wide of the gap (a ship that drifts runs
      -- wide of the way its nose goes). The first to be ready, and only when none is darting, darts in.
      local slow = s.top_speed * v.circle_speed // 100
      s.want_speed = slow
      local wide = v.circle_gap + group:distance(WIDE)
      if a.gap > wide then
        s.want_yaw = urge(a.yaw_error, 2)
        s.want_speed = fly.slowing(s, a.gap - wide, slow)
      else
        -- (Six angle units for each unit wide of the gap at a pace of 100: the same lean for the same share of it.)
        local lean = fly.between((a.gap - v.circle_gap) * 600 // group:pace(), -0x1000, 0x2000)
        local side = (i & 1) == 0 and 1 or -1
        s.want_yaw = urge(wrap(a.yaw_error + side * (fly.QUARTER - lean)), 1)
      end
      if darts.darter >= 0 and not (fly.alive(darts.darter) and fight.object(darts.darter).mode == 1) then
        darts.darter = -1
        darts.wait = v.between_darts + 10 * (i & 3)
      end
      if darts.darter < 0 then
        darts.wait = darts.wait - 1
        -- (Not the one that darted last, so long as there is another: else the first in the table would always be it.)
        if darts.wait <= 0 and fight.phase == 2
            and (i ~= darts.last or fly.ships_left(s) < 2 or not fly.alive(darts.last)) then
          darts.darter, darts.last = i, i
          s.mode, s.flag_36 = 1, 0
          s.timer = v.dart_frames
        end
      end
    elseif s.mode == 1 then
      -- Darting: at the tug, firing as it comes; then away to one side.
      -- (At the circling speed until the tug is near the nose: a ship that is still coming round does not fly past.)
      local x, y, z = fly.bolt_place(i, 0, v.weapon)
      local line = fly.head_for(i, x, y, z, 2)
      s.want_speed = s.top_speed * (abs(line.yaw_error) < DART_LINED_UP and v.dart_speed or v.circle_speed) // 100
      s.timer = s.timer - 1
      if fight.phase == 2 and s.cooldown == 0 and a.gap < v.weapon.reach and abs(line.yaw_error) < v.fire_within then
        fly.fire(i, v.weapon, 0, a.gap + group:distance(1600))
        s.flag_36 = 1
      end
      if a.gap < v.break_close or (a.gap < v.break_gap and s.flag_36 ~= 0) or s.timer <= 0 then
        s.mode = 2
        s.timer = v.break_frames
      end
    else
      -- Breaking away: round to one side, the tug on the quarter behind, for a while.
      s.want_speed = s.top_speed
      s.want_yaw = urge(wrap(a.yaw_error + ((i & 1) == 0 and BREAK_TURN or -BREAK_TURN)), 2)
      s.want_pitch = urge(-wrap(s.pitch), 1)
      s.timer = s.timer - 1
      if s.timer <= 0 then s.mode = 0 end
    end
    -- (A dart looks less far ahead: it is meant to come near, and breaks away of itself.)
    fly.steer_clear(i, group, s.top_speed // 2, s.mode == 1 and 12 or 30)
  end,
}

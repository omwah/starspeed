-- Close in, then hold off: a behaviour of a ship (starspeed.behaviours), here the raiders'. rules/fleet_ships.json says
-- which kind of ship has it, and gives its values where they are not the usual ones below.
local PHASE_FIGHT = 2   -- the fight's phase once shots may be exchanged

starspeed.register_behaviour{
  name = "small_flight.close_and_hold", version = 1, title = "Close in, then hold off",
  about = "Flies at the player's ship, stops short of it and fires.",
  needs = { "engines", "turning" },
  params = {
    { name = "weapon", type = "weapon", title = "Fires" },
    { name = "fire_within", type = "number", unit = "angle", title = "Fires with its aim within", default = 0x0500, min = 1, max = 0x4000,
      about = "How far off its nose the player's ship may be when it fires. A larger number fires sooner and misses more." },
    -- (It is a gap, as the gun's reach is: the distance between the two ships less their two radii, which `fight.aim_at`
    -- tells. So a stand-off of 250 is 666 units centre to centre.)
    { name = "stand_off", type = "number", unit = "distance", title = "Holds off at", default = 250, min = 0, max = 20000, around = true,
      about = "The gap to the player's ship at which it stops." },
  },
  -- `i` is the ship's index in the fight, and `v` the values above by name.
  think = function(i, v)
    local s = fight.object(i)
    local look = fight.aim_at(i, 0)            -- how this ship sees the courier (object 0)
    s.want_yaw, s.want_pitch = look.yaw_error, look.pitch_error
    -- Close in until the courier is near, then hold off.
    s.speed = look.gap > v.stand_off and s.top_speed or 0
    if s.cooldown > 0 then s.cooldown = s.cooldown - 1 end
    local gun = v.weapon
    if fight.phase == PHASE_FIGHT and s.cooldown == 0 and look.gap < gun.reach
        and math.abs(look.yaw_error) < v.fire_within and math.abs(look.pitch_error) < v.fire_within then
      -- The bolt is aimed to cross the nose line this far ahead. A ship touching the courier has a gap below nothing, which
      -- is no distance to aim at: its own size is taken then.
      local n = fight.fire_bolt(i, 0, look.gap >= 0 and look.gap or s.radius, gun.damage, gun.life)
      if n >= 0 then
        local bolt = fight.object(n)
        bolt.category, bolt.owner, bolt.model = 1, s.owner, gun.model
        if gun.speed > 0 then bolt.speed = gun.speed end -- (else it flies as fast as the fight's bolts do)
      end
      s.cooldown = gun.cooldown
    end
  end,
  -- What starspeed-studio tells of values that do not go together.
  notes = function(v)
    local out = {}
    if v.weapon.reach <= v.stand_off then
      out[1] = "It holds off at " .. v.stand_off .. " and its weapon reaches " .. v.weapon.reach .. ", so it never fires."
    end
    if v.fire_within < 16 then
      out[#out + 1] = "It fires only with its aim within " .. v.fire_within .. ", less than a tenth of a degree, so it seldom or never fires."
    end
    return out
  end,
}

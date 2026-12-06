-- The numbers of The Long Ebb's own rules that the program's rule files have no place for. The
-- economy solver (tools/solve_economy.py) reads this file too, so there is one copy: keep each line
-- as `name = whole number`.
return {
  -- a journey is one leg for each started 60 units of its length
  leg_length = 60,
  -- each leg flown takes two days
  days_a_leg = 2,
  -- the Ebb arrives on day 40
  deadline = 40,
  -- a deal is made when the offer is worth at least the request and at most this much more
  deal_margin = 3,
  -- the fuel a leg burns with three, two or one working pair of coil and bell
  fuel_three_pairs = 40,
  fuel_two_pairs = 55,
  fuel_one_pair = 80,
  -- the meeting roll (encounters.json says the same, for the program's own data): one leg in
  -- `meet_one_in` meets a fleet; a draw below `sesh_to` is the Sesh, then the Orrow below `orrow_to`,
  -- the Vellid below `vellid_to`, and `near_from` or more is the nearest home within `near_radius`
  meet_one_in = 3,
  pick_modulus = 8,
  sesh_to = 4,
  orrow_to = 6,
  vellid_to = 7,
  near_from = 7,
  near_radius = 60,
  -- fleets met before this day are the small ones
  small_fleets_until = 20,
  -- the Ebb's stages (long_ebb_story.h says the same): a system within this many days of drowning shows
  -- the Ebb coming (a warning on arrival, a mark on the chart); a tug in it on or after the day
  -- this many before its day is stranded, and no jump can end later than the day before its day
  tide_warning_days = 10,
  tide_grace_days = 1,
  -- the system (its place in clusters/1.json) whose ice the Orrow guard: each deposit mined there is
  -- counted, as `slag_mined`, for the story to answer
  guarded_system = 4,
}

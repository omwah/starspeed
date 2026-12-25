-- Made by tools/log_words.py from words/screens.json and clusters/1.json: do not edit.
-- The words of the Log page, the loans' names, the peoples' names and the systems that drown.
return {
  log = {
    title = "Log",
    day = "Day %d of 40",
    days_left = "%d days until the Ebb",
    one_day_left = "One day until the Ebb",
    no_days_left = "The Ebb is here",
    ebb_close = "The Ebb is near: %d days left here.",
    ebb_close_one = "The Ebb is near: one day left here.",
    stranded = "The Ebb has stilled your drive.",
    drowns_unknown = "Nobody has told you which suns drown first.",
    drowns = "%s drowns on day %d",
    drowned = "%s is under the Ebb",
    loans_heading = "Loans",
    loan_aboard = "%s: aboard",
    loan_wanted = "%s: not yet",
    peoples_heading = "The three peoples",
    unmet = "The %s have not met you.",
    treaty = "The %s are bound to you by treaty.",
    grievance = "The %s are %s.",
    grievance_words = {
      {
        from = 0,
        words = "at ease with you",
      },
      {
        from = 6,
        words = "wary of you",
      },
      {
        from = 14,
        words = "angry with you",
      },
      {
        from = 18,
        words = "set against you",
      },
    },
    notes = {
      archive_aboard = "Two cases of the Vellid archive are aboard the ark.",
      copies_aboard = "A case of Margin's copies is aboard, for Lectern.",
      oath = "You have sworn the Oath of Cold Barrels.",
      oath_broken = "You broke the Oath of Cold Barrels.",
      bounty = "The Orrow have a bounty on two Sesh skiffs.",
      gauntlet = "The Sesh gauntlet waits on the way out of Shepherd.",
      skiffs_beaten = "You broke two Sesh skiffs.",
      wing_wager = "The Sesh wager for a Wingman waits outside Shepherd.",
      knows_debt = "The Orrow like to hear that you come to incur a debt.",
      knows_name = "The Sesh honour the name Ula-of-the-Long-Fall.",
      saw_herd = "The Sesh herd grazes behind Slag's far shadow.",
    },
  },
  calls = {
    warden = "Warden: The line dropped. Call when you can; the days do not wait.",
    vellid = "Vellid: Clause one: you closed the record. It is entered.",
    orrow = "Orrow: You walked off mid-weighing. The clans weigh that too.",
    sesh = "Sesh: Gone already? Rude, little tug. We will remember. A bit.",
  },
  items = {
    tide_chart = {"Tide chart", "Tide charts"},
    keel_weld = {"Keel weld", "Keel welds"},
    wake_line = {"Wake line", "Wake lines"},
  },
  loans = {"tide_chart", "keel_weld", "wake_line"},
  peoples = {
    {
      key = "vellid",
      name = "Vellid",
    },
    {
      key = "orrow",
      name = "Orrow",
    },
    {
      key = "sesh",
      name = "Sesh",
    },
  },
  drowning = {
    {
      name = "Lowwater",
      day = 16,
    },
    {
      name = "Margin",
      day = 30,
    },
  },
}

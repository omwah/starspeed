# How long a run takes

`tests/long_ebb_timing_test.cpp` plays the three ways a run ends (a fair wind, a cast off and a wintering) from
the title to the ending through the real screens, and adds up what each part would cost a person. Set
`EBB_TIMING_REPORT` to a file to have its table written there. The fights are flown by the pilot of
`tests/long_ebb_pilot.h` (see `fights.md` for how long a fight lasts).

## What is counted

| Part | How |
|---|---|
| Title | the ticks to the menu, at least 10 s (the tune plays) |
| Talk | the letters of each node shown, at 15 letters a second |
| Choices | 6 s for each line said or button pressed (the options are read, then one chosen) |
| Trading | 40 s for each trade page (parts taken off the board, offers made) |
| Charting | 20 s for each journey planned (the chart, a probe's system page, fuel and days) |
| Engine room | 30 s a look; mining a deposit 45 s |
| Journeys | the ticks waited through after the drive is started (the game plays no drive scene: it is about a second a trip) |
| Meetings | measured: the meeting's ten seconds (a fleet that attacks ambushes at their end; the tug is never held), the fight as the pilot flew it, a hail 2 s plus its talk |
| More meetings | one leg in three but the last of a journey meets someone; the scripted meetings count among them; each further one is taken as 35 s |
| Ending | the ticks to the hold, plus the page and the narration read at 15 letters a second |

A journey's last leg brings the tug in without a roll, so a journey of two legs has one chance of a meeting.

## The three runs

Each run has two meetings played for real: the Vellid hailed and left (avoided), and the Sesh's skiffs fought
and won (the gauntlet, asked for on the way out of Shepherd; in the wintering run, on the leg out to Anvil).

| Run | Total | Talk | Choices | Trading | Charting | Meetings | More meetings | Other | Ending |
|---|---|---|---|---|---|---|---|---|---|
| Fair wind (10 legs, 7 journeys) | 15.9 min | 370 s | 192 s (32) | 40 s (1) | 140 s | 52 s | 47 s | 30 s | 62 s |
| Cast off (11 legs, 8 journeys) | 14.7 min | 221 s | 126 s (21) | 80 s (2) | 160 s | 87 s | 58 s | 75 s | 54 s |
| Wintering (20 legs, 13 journeys) | 14.6 min | 177 s | 108 s (18) | 0 | 260 s | 57 s | 163 s | 30 s | 49 s |

These are a player who knows what to do and does not hesitate: the floor of the range. A first run reads
more of each page, tries the talks that lead nowhere, looks at the Log and fights more, and takes the longer
way, so it comes out near twenty minutes: inside the design's fifteen to thirty. No change to the story or the
economy is proposed.

## The gauntlet

Settled by `a_pending_gauntlet_meets_the_tug_on_each_journey_until_the_skiffs_are_beaten`: with the gauntlet
asked for and not yet won, the skiffs meet the tug on each journey (the next leg out of Shepherd, and again
after a toll is paid in ice), and the fight, once won, puts the wake line in the hold and ends it. This
matches the design (the next leg out meets two skiffs, the small size, and the win is the wage); a toll puts
the fight off, it does not cancel it, so a player who never fights keeps meeting them.

The cast off run's gauntlet fight is the longest (74 s plus the 10 s hold): the tug has sold two emitters and a
lens for the keel weld, so its lance fires slowly. That is the price of that route, not a fault.

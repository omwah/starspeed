# Fight pins

A pin freezes how a fight goes, and for the original games' fights how it looks. A fixed script of
keys is flown in a practice fight, and every thirty frames the state of the fight's objects is hashed
(`combat::hash_of` in `games/common/combat/fight_hash.h` for a fight in the original games' world,
the fight's own `hash()` for one in the wide world, as The Long Ebb's are). For the original games'
fights the picture is hashed too, every hundred and fifty frames; The Long Ebb's pins hold the
objects only, so a repaint or a remodel moves none of them (the script is told not to take the
pictures, and the picture is not drawn for the pin). The hashes are kept in the tests and compared on
every run, so a change that was meant for some other part of the code, and moved a fight, is found by
the test that follows it.

The script is in `tests/fight_pin_script.h`: turn left, throttle up, fire, launch a craft and fly
it with its gun going, give it up, then steer at the nearest ship at full throttle. Nothing in it
reads a clock or a random number, and each pin is flown twice in the test before it is compared:
the two must agree.

## The pins

- `games/long_ebb/tests/long_ebb_pins_test.cpp`: The Long Ebb's fights against the hammers, the
  skiffs and the kites, 900 frames each, with the hashes of the objects only. The pins are in the
  test. It needs the game's own large files (Git LFS) and nothing else.
- `tests/assets/fight_pins_test.cpp`: the fights of every species of Lightspeed and of Hyperspeed
  at level 2, 600 frames each. The pins are in `tests/assets/fight_pins.txt`. It reads the games'
  files named by `STARSPEED_DATA` and is skipped without them, as the other tests of the games'
  files are.
- `tests/assets/fight_pictures_test.cpp`: the pictures of the original games' fights at every tick.
  Ten fights, five of each game: the pins' script (two species each, 450 frames), a script of the
  views (the turret's, a guided missile launched, a kamikaze flown and given up, then the chase; two
  species each, 360 frames) and the ship left still, 520 frames: in Lightspeed's fight of species
  11, whose enemies are destroyed without it (to the fight's end and the screen after it), and in
  Hyperspeed's of species 27, one of its own, whose ships come into the view and stay near it
  (Hyperspeed's species 11 drew Lightspeed's very pictures). The picture, its pixels and its
  palette, is drawn and hashed after every tick, not every hundred and fifty frames as the pins
  take it, and the hashes of each 70 pictures (a second of the game's clock) are folded into one.
  They are in `tests/assets/fight_pictures.txt`; a failure names the fight and the ticks whose
  pictures first differ. It needs the games' files, as the pins do.

## When a pin fails

A failing pin means a fight changed. If you did not mean to change a fight, the change is wrong:
find what moved it (the message names the pin; the line shows at which frame the hashes first
differ, the first hash being the frame 0). Do not edit the pins to make a test pass.

## Taking the pins anew

Only when a change to how the fights go has been approved by the owner. Run the test with
`STARSPEED_RECORD_PINS=1`; it writes the pin lines to standard error instead of comparing them:

    STARSPEED_RECORD_PINS=1 build/linux-debug/tests/starspeed_unit_tests \
        --gtest_filter='long_ebb_pins.*' 2>&1 | grep -E '^(hammers|skiffs|kites) '
    STARSPEED_DATA=... STARSPEED_RECORD_PINS=1 build/linux-debug/tests/starspeed_slice_tests \
        --gtest_filter='fight_pins.*' 2>&1 | grep -E '^(first|second)_'
    STARSPEED_DATA=... STARSPEED_RECORD_PINS=1 build/linux-debug/tests/starspeed_slice_tests \
        --gtest_filter='fight_pictures.*' 2>&1 | grep -E '^(first|second)_'

Replace the lines of the pins that changed in the test, or in `fight_pins.txt` or
`fight_pictures.txt`, and say in the commit which fights moved and why. A change that is not meant
to move the originals' fights or their pictures must leave both files as they are.

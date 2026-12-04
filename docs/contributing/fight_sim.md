# The fight behind an interface: `fight_sim` and `dos_fight`

`fight_sim` (`games/common/combat/fight_sim.h`) is the interface the combat screen reads and drives
a fight through: the table of objects (`count`, `at`), the orders (`set_speed`, `face`, the weapons),
one frame (`step`, given what the ship brings in as a `frame_input`), the events of the frame and
the blows that landed. A simulation other than the original games' can be put behind it.

`dos_fight` (`games/common/combat/dos_fight.h`) is the one that exists for the original games'
fights: it holds a `world` and forwards every call to it, in the order the combat screen has always
made them (the ship's fields come in, the approach, the beat, every object moves, every ship thinks,
the frame ends).

## dos_fight forwards and never changes behaviour

`dos_fight` adds nothing of its own. It must not reorder the steps of a frame, skip one, add one or
alter a number on the way through: the original games' fights have to go exactly as they did before
the interface was there. If a change needs the fight to go differently, it belongs in the `world`
(and then in the pins, with the owner's approval), not in `dos_fight`.

The tests that keep it so are in `tests/unit/dos_fight_test.cpp`. They fly a fight of toy ships
through the interface and again on a `world` driven directly in the screen's order, and compare,
after every frame, the hash of the fight, the status the screen reads and the events of the frame.
There is a fight that begins in the approach as well, with the ship stopping and moving again. A
test that compares only the hash is not enough: what the ship brings in (the shields, the power, the
fifth group's third) and the beat are not all in the hash, so the status and the events are
compared too. Drop one of the forwards in `dos_fight::step` on a scratch copy to see the tests
fail.

The pins that freeze how the original games' fights go are described in
[fight_pins.md](fight_pins.md): they run through the combat screen, so through `dos_fight`. A change
to `dos_fight` that moves a pin is a mistake.

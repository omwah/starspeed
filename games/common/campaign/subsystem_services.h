#pragma once
// What one subsystem of the campaign asks of another. A subsystem does not reach into another's
// state: the owner implements the interface here, and the campaign hands it to whoever asks. When
// a game has no such subsystem the interface gives a declared answer (no ship: "nothing to take");
// until a game may leave one out, every one of them is present.
namespace starspeed::games::common {} // namespace starspeed::games::common

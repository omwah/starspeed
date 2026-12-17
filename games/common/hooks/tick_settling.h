#pragma once
/// Told on the event bus by the session as each tick's screens settle, before the screens' own
/// events and the scripts' requests: the game tells then what it finds changed by comparing
/// (the hold, the ship's parts, the standings, the systems) that no cause of its own has told yet.
/// No script hears it.
namespace starspeed::games::hooks {

struct tick_settling {};

} // namespace starspeed::games::hooks

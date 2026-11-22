#pragma once

#include <cstdint>
#include <map>
#include <string>

namespace starspeed::games::lightspeed {

/// What Hyperspeed's races take stock of whenever a conversation opens: from the bytes of the
/// races' records (the standings, who has been met, the one-time events the conversations
/// leave behind) the stage of the expedition (`conversation_stage`, `expedition_stage`, `fel_contact_stage`) and the
/// races' standings are worked out, and the one-time events are cleared.
/// The bytes are named `raw.<address>` as the conversations name them; those of the races'
/// records are at 0x0 plus their offset.
void hyperspeed_race_events(std::map<std::string, std::int64_t>& vars);

} // namespace starspeed::games::lightspeed

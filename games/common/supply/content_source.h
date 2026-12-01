#pragma once
// What a game is made of, asked for by what it is. The program's screens and rules ask here, and
// need not know which files an answer was read from.

#include "content/content.h"
#include "games/common/supply/cockpit_content.h"
#include "games/common/supply/ending_content.h"
#include "games/common/supply/fight_words.h"
#include "games/common/supply/opening_content.h"
#include "games/common/supply/room_content.h"
#include "games/common/supply/screen_words.h"
#include "games/common/supply/ship_tables.h"
#include "games/common/supply/trade_content.h"
#include "games/common/supply/world_names.h"

#include <optional>

namespace starspeed::games::supply {

class content_source {
public:
    virtual ~content_source() = default;
    virtual const content::string_table& strings() const = 0; ///< the game's words, by name
    virtual const cockpit_content& cockpit() const = 0;
    virtual const fight_words& fight() const = 0;
    virtual const world_names& names() const = 0;
    virtual const screen_words& screens() const = 0;
    virtual const opening_content& opening() const = 0;
    virtual const ending_content& ending() const = 0;
    virtual const ship_tables& ships() const = 0;
    virtual const trade_content& trading() const = 0;
    virtual const std::optional<engine_room_content>& engine_room() const = 0;
    virtual const translator_content& translator() const = 0;
};

} // namespace starspeed::games::supply

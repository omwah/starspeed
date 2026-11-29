// The hooks compile, and a listener can call off what may be called off.
#include "games/common/hooks/events.h"
#include "games/common/hooks/host_view.h"
#include "games/common/hooks/mod_host.h"

#include <gtest/gtest.h>

using namespace starspeed;
namespace hooks = starspeed::games::hooks;

TEST(hooks, a_listener_can_call_off_a_meeting) {
    ext::event_bus bus;
    int heard = 0;
    (void)bus.subscribe<hooks::before_encounter>([](hooks::before_encounter& e) { e.cancelled = true; });
    (void)bus.subscribe<hooks::before_encounter>([&](hooks::before_encounter&) { ++heard; }, ext::event_bus::last);
    hooks::before_encounter meeting{5, 2};
    EXPECT_FALSE(bus.publish(meeting));
    EXPECT_EQ(heard, 0);
}

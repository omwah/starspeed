#include "games/common/trade/trade.h"

#include <gtest/gtest.h>

#include <vector>

using namespace starspeed::games::trade;

namespace {

/// A species that sells items 0 (price 3) and 5 (price 2) and fuel (1), and buys items 1 (2), 2 (1),
/// 17 (1) and the resource 19 (3).
price_row make_row() {
    price_row r;
    r.sells[0] = 3, r.sells[5] = 2, r.sells[fuel_item] = 1, r.sells[20] = 2;
    r.buys[1] = 2, r.buys[2] = 1, r.buys[17] = 1, r.buys[19] = 3;
    return r;
}

holdings make_holdings() {
    holdings h;
    h.components[1] = 3;
    h.components[2] = 1;
    h.components[17] = 15;
    h.resources[0] = 5; // item 19
    return h;
}

} // namespace

TEST(trade_price_row, reads_the_originals_46_byte_rows) {
    std::vector<std::uint8_t> bytes(46, 0);
    bytes[3] = 7;      // sells item 3
    bytes[23 + 4] = 9; // buys item 4
    auto r = price_row::from_bytes(bytes);
    ASSERT_TRUE(r);
    EXPECT_EQ(r->sells[3], 7);
    EXPECT_EQ(r->buys[4], 9);
    EXPECT_FALSE(price_row::from_bytes(std::vector<std::uint8_t>(45)));
}

TEST(trade_reshuffle, a_component_from_the_reshuffled_species_allows_another) {
    const std::vector<int> component{3}, others{fuel_item, first_resource}, none;
    EXPECT_TRUE(allows_another_reshuffle(reshuffled_row, component));
    EXPECT_FALSE(allows_another_reshuffle(reshuffled_row, others));
    EXPECT_FALSE(allows_another_reshuffle(reshuffled_row, none));
    EXPECT_FALSE(allows_another_reshuffle(reshuffled_row - 1, component));
}

TEST(trade_holdings, counts_components_and_resources_by_item_number) {
    holdings h = make_holdings();
    EXPECT_EQ(h.count(17), 15);
    EXPECT_EQ(h.count(19), 5);
    EXPECT_EQ(h.count(fuel_item), 0); // fuel is not held
    EXPECT_EQ(h.count(99), 0);
    h.add(19, -2);
    h.add(0, 4);
    h.add(18, 7); // ignored
    EXPECT_EQ(h.count(19), 3);
    EXPECT_EQ(h.count(0), 4);
}

TEST(trade_session, a_deal_needs_the_offer_to_be_worth_the_request) {
    session s(make_row(), make_holdings(), 100);
    EXPECT_EQ(s.offer(1), status::ok);   // pays 2
    EXPECT_EQ(s.request(0), status::ok); // costs 3
    EXPECT_EQ(s.offered_value(category::components), 2);
    EXPECT_EQ(s.requested_value(category::components), 3);
    EXPECT_FALSE(s.acceptable(category::components));
    EXPECT_FALSE(s.accept(category::components).accepted);
    EXPECT_EQ(s.committed().count(0), 0); // nothing changed

    EXPECT_EQ(s.offer(2), status::ok); // pays 1 more: 3 >= 3
    EXPECT_TRUE(s.acceptable(category::components));
    const deal d = s.accept(category::components);
    ASSERT_TRUE(d.accepted);
    EXPECT_EQ(d.given, (std::vector<int>{1, 2}));
    EXPECT_EQ(d.received, (std::vector<int>{0}));
    EXPECT_EQ(s.committed().count(1), 2);
    EXPECT_EQ(s.committed().count(2), 0);
    EXPECT_EQ(s.committed().count(0), 1);
    EXPECT_TRUE(s.offered(category::components).empty());
    EXPECT_TRUE(s.requested(category::components).empty());
}

TEST(trade_session, both_sides_must_be_non_empty) {
    session s(make_row(), make_holdings(), 100);
    EXPECT_FALSE(s.acceptable(category::components));
    s.offer(1);
    EXPECT_FALSE(s.acceptable(category::components)); // nothing requested
    session t(make_row(), make_holdings(), 100);
    t.request(0);
    EXPECT_FALSE(t.acceptable(category::components)); // nothing offered
}

TEST(trade_session, offers_are_limited_by_what_the_player_has) {
    session s(make_row(), make_holdings(), 100);
    EXPECT_EQ(s.available(2), 1);
    EXPECT_EQ(s.offer(2), status::ok);
    EXPECT_EQ(s.available(2), 0);
    EXPECT_EQ(s.offer(2), status::none_left);
    EXPECT_EQ(s.offer(0), status::not_traded); // the species does not buy item 0
    EXPECT_EQ(s.offer(fuel_item), status::invalid_item);
    EXPECT_EQ(s.offer(-1), status::invalid_item);
    EXPECT_EQ(s.offer(40), status::invalid_item);
    EXPECT_EQ(s.request(1), status::not_traded); // and does not sell item 1
    EXPECT_EQ(s.request(99), status::invalid_item);
}

TEST(trade_session, the_table_holds_twelve_components_and_eight_resources) {
    holdings h;
    h.components[17] = 100;
    h.resources[0] = 100;
    session s(make_row(), h, 100);
    for (int i = 0; i < max_component_slots; ++i)
        EXPECT_EQ(s.offer(17), status::ok);
    EXPECT_EQ(s.offer(17), status::table_full);
    for (int i = 0; i < max_component_slots; ++i)
        EXPECT_EQ(s.request(0), status::ok);
    EXPECT_EQ(s.request(0), status::table_full);
    for (int i = 0; i < max_resource_slots; ++i)
        EXPECT_EQ(s.offer(19), status::ok);
    EXPECT_EQ(s.offer(19), status::table_full);
    for (int i = 0; i < max_resource_slots; ++i)
        EXPECT_EQ(s.request(20), status::ok);
    EXPECT_EQ(s.request(20), status::table_full);
    EXPECT_EQ(s.offered(category::components).size(), 12u);
    EXPECT_EQ(s.requested(category::resources).size(), 8u);
}

TEST(trade_session, components_and_resources_are_separate_deals) {
    session s(make_row(), make_holdings(), 100);
    s.offer(19);   // resource: pays 3
    s.request(20); // resource: costs 2
    s.offer(1);
    s.request(0); // components: 2 vs 3, not enough
    EXPECT_TRUE(s.acceptable(category::resources));
    EXPECT_FALSE(s.acceptable(category::components));
    const deal d = s.accept(category::resources);
    ASSERT_TRUE(d.accepted);
    EXPECT_EQ(d.kind, category::resources);
    EXPECT_EQ(s.committed().count(19), 4);
    EXPECT_EQ(s.committed().count(20), 1);
    EXPECT_EQ(s.offered(category::components).size(), 1u); // the other table is untouched
    s.cancel(category::components);
    EXPECT_TRUE(s.offered(category::components).empty());
    EXPECT_EQ(s.committed().count(1), 3); // nothing was lost by cancelling
}

TEST(trade_session, with_one_table_a_resource_is_paid_with_components_and_settled_together) {
    // Ordinarily a resource asked for is judged by the resources on the table alone.
    session ordinary(make_row(), make_holdings(), 100);
    EXPECT_FALSE(ordinary.one_table());
    ordinary.offer(1);    // a component: pays 2
    ordinary.request(20); // a resource: costs 2
    EXPECT_FALSE(ordinary.acceptable(category::resources));
    EXPECT_FALSE(ordinary.accept(category::resources).accepted);
    EXPECT_EQ(ordinary.committed().count(20), 0);
    EXPECT_EQ(ordinary.offered(category::components).size(), 1u);

    // With one table the same table is a deal in either category, and it settles whole.
    session one(make_row(), make_holdings(), 100);
    one.set_one_table(true);
    one.offer(1);
    one.request(20);
    EXPECT_EQ(one.offered_value(category::resources), 2);
    EXPECT_EQ(one.requested_value(category::components), 2);
    EXPECT_TRUE(one.acceptable(category::resources));
    const deal d = one.accept(category::resources);
    ASSERT_TRUE(d.accepted);
    EXPECT_EQ(d.given, std::vector<int>({1}));
    EXPECT_EQ(d.received, std::vector<int>({20}));
    EXPECT_EQ(one.committed().count(1), 2);
    EXPECT_EQ(one.committed().count(20), 1);
    EXPECT_TRUE(one.offered(category::components).empty());
    EXPECT_TRUE(one.requested(category::resources).empty());

    // Each table still lists and limits its own items, and a refused deal changes nothing.
    one.offer(2);    // 1
    one.request(20); // 2
    EXPECT_FALSE(one.accept(category::components).accepted);
    EXPECT_EQ(one.offered(category::components).size(), 1u);
    EXPECT_EQ(one.requested(category::resources).size(), 1u);
    one.cancel(category::resources);
    EXPECT_TRUE(one.offered(category::components).empty());
    EXPECT_TRUE(one.requested(category::resources).empty());
}

TEST(trade_session, fuel_is_offered_only_below_a_full_tank_and_only_once) {
    {
        session full(make_row(), make_holdings(), full_fuel);
        EXPECT_FALSE(full.species_sells(fuel_item));
        EXPECT_EQ(full.request(fuel_item), status::fuel_unavailable);
    }
    session s(make_row(), make_holdings(), 120);
    EXPECT_TRUE(s.species_sells(fuel_item));
    EXPECT_EQ(s.request(fuel_item), status::ok); // costs 1
    EXPECT_FALSE(s.species_sells(fuel_item));       // already on the table
    EXPECT_EQ(s.request(fuel_item), status::fuel_unavailable);
    EXPECT_EQ(s.requested_value(category::components), 1);
    s.offer(17); // pays 1
    const deal d = s.accept(category::components);
    ASSERT_TRUE(d.accepted);
    EXPECT_TRUE(d.refilled_fuel);
    EXPECT_EQ(s.fuel_level(), full_fuel);
    EXPECT_EQ(s.committed().count(17), 14);
    EXPECT_FALSE(s.species_sells(fuel_item)); // the tank is full now

    session none(price_row{}, make_holdings(), 120);
    EXPECT_EQ(none.request(fuel_item), status::not_traded); // this species sells none
}

TEST(trade_session, cancelling_returns_everything_and_changes_nothing) {
    session s(make_row(), make_holdings(), 120);
    s.offer(17), s.offer(1), s.request(fuel_item), s.request(5);
    s.cancel(category::components);
    EXPECT_TRUE(s.offered(category::components).empty());
    EXPECT_TRUE(s.requested(category::components).empty());
    EXPECT_EQ(s.available(17), 15);
    EXPECT_EQ(s.fuel_level(), 120);
    EXPECT_TRUE(s.species_sells(fuel_item)); // fuel can be asked for again
}

TEST(trade_session, a_refused_deal_leaves_the_table_as_it_was) {
    session s(make_row(), make_holdings(), 120);
    s.offer(2);
    s.request(0);
    const auto before = s.offered(category::components);
    EXPECT_FALSE(s.accept(category::components).accepted);
    EXPECT_EQ(s.offered(category::components), before);
    EXPECT_EQ(s.requested(category::components).size(), 1u);
}

TEST(trade_session, a_price_is_a_signed_byte_in_the_totals) {
    auto row = make_row();
    row.buys[1] = 249;  // -7 as the original reads it
    session s(row, make_holdings(), 100);
    EXPECT_EQ(s.offer(1), status::ok);
    EXPECT_EQ(s.offered_value(category::components), -7);
}

TEST(trade_session, takes_another_test_of_a_deal) {
    EXPECT_TRUE(deal_is_fair(3, 3));
    EXPECT_FALSE(deal_is_fair(2, 3));
    EXPECT_FALSE(deal_is_fair(0, 0));
    EXPECT_FALSE(deal_is_fair(3, 0));
    session s(make_row(), make_holdings(), 120);
    EXPECT_FALSE(s.acceptable(category::components));
    int asked = 0;
    s.set_rule([&](int offered, int requested) {
        ++asked;
        return offered == 0 && requested == 0;
    });
    EXPECT_TRUE(s.acceptable(category::components));
    EXPECT_EQ(asked, 1);
}

TEST(trade_session, a_tank_changed_away_from_the_table_is_taken_and_a_full_one_drops_the_request) {
    session s(make_row(), make_holdings(), 120);
    ASSERT_EQ(s.request(fuel_item), status::ok);
    s.set_fuel(60); // (not full: the request stays, and the level is the new one)
    EXPECT_EQ(s.fuel_level(), 60);
    EXPECT_EQ(s.requested(category::components).size(), 1u);
    s.set_fuel(full_fuel); // (filled elsewhere: nothing is left to buy)
    EXPECT_EQ(s.fuel_level(), full_fuel);
    EXPECT_TRUE(s.requested(category::components).empty());
    EXPECT_FALSE(s.species_sells(fuel_item));
    s.set_fuel(10); // (and emptied again: it can be asked for again)
    EXPECT_TRUE(s.species_sells(fuel_item));
    EXPECT_EQ(s.request(fuel_item), status::ok);
}

TEST(trade_refusals, a_refused_item_is_judged_over_the_whole_table_after_every_change) {
    // While item 1 is offered the species will not give item 0.
    const std::vector<refusal_row> rows{{{1}, {0, 7}, "NOT FOR THAT"}};
    session s(make_row(), make_holdings(), 100);
    s.set_one_table(true);
    s.set_refusals([&](const std::vector<int>& offered, const std::vector<int>&) {
        return refusals_by(rows, offered);
    });
    EXPECT_TRUE(s.refusals().empty());
    // Asked for first, then made refused: it stays on the table, and no deal is made however the
    // values stand.
    ASSERT_EQ(s.request(0), status::ok);
    const auto before = s.refusals();
    ASSERT_EQ(s.offer(1), status::ok);
    ASSERT_EQ(s.offer(1), status::ok);
    ASSERT_NE(s.refusal_new_since(before), nullptr);
    EXPECT_EQ(*s.refusal_new_since(before), "NOT FOR THAT");
    // (Item 7 is not one the species sells: it is not told of.)
    EXPECT_EQ(s.refusals().size(), 1u);
    ASSERT_NE(s.refusal_on_table(), nullptr);
    EXPECT_GE(s.offered_value(category::components), s.requested_value(category::components));
    EXPECT_FALSE(s.acceptable(category::components));
    EXPECT_FALSE(s.accept(category::components).accepted);
    EXPECT_EQ(s.request(0), status::refused);
    EXPECT_EQ(s.request(5), status::ok);
    // Taking the refused one off lifts it; so does taking the other off.
    ASSERT_TRUE(s.take_back(category::components, true, 0));
    EXPECT_EQ(s.refusal_on_table(), nullptr);
    ASSERT_TRUE(s.take_back(category::components, false, 0));
    ASSERT_TRUE(s.take_back(category::components, false, 0));
    EXPECT_TRUE(s.refusals().empty());
    EXPECT_EQ(s.request(0), status::ok);
    // A change of what the ship holds, which takes the offered item off the table, lifts it too.
    ASSERT_EQ(s.offer(1), status::ok);
    EXPECT_NE(s.refusal_on_table(), nullptr);
    auto held = make_holdings();
    held.add(1, -3);
    s.set_holdings(held);
    EXPECT_EQ(s.refusal_on_table(), nullptr);
}

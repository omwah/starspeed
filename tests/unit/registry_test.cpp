#include "core/rng.h"
#include "ext/registry.h"

#include <gtest/gtest.h>

using namespace starspeed::ext;

namespace {

/// A tiny policy used to exercise the registry.
class price_formula {
public:
    virtual ~price_formula() = default;
    virtual int price(int base) const = 0;
};

class plain_price final : public price_formula {
public:
    int price(int base) const override { return base; }
};

/// Adds a surcharge on top of whatever it wraps (call-base).
class surcharge final : public price_formula {
public:
    surcharge(std::unique_ptr<price_formula> inner, int extra)
        : inner_(std::move(inner)), extra_(extra) {}
    int price(int base) const override { return inner_->price(base) + extra_; }

private:
    std::unique_ptr<price_formula> inner_;
    int extra_;
};

/// Ignores what it wraps (full replacement).
class fixed_price final : public price_formula {
public:
    int price(int) const override { return 42; }
};

std::unique_ptr<price_formula> add(std::unique_ptr<price_formula> base, int extra) {
    return std::make_unique<surcharge>(std::move(base), extra);
}

} // namespace

TEST(registry, provides_and_resolves_default) {
    registry r;
    r.provide<price_formula>("base", std::make_unique<plain_price>());
    service_ref<price_formula> p(r);
    EXPECT_EQ(p->price(10), 10);
}

TEST(registry, decorator_can_call_base) {
    registry r;
    r.provide<price_formula>("base", std::make_unique<plain_price>());
    r.decorate<price_formula>("tax", [](auto b) { return add(std::move(b), 5); });
    EXPECT_EQ(service_ref<price_formula>(r)->price(10), 15);
}

TEST(registry, decorator_can_replace_without_delegating) {
    registry r;
    r.provide<price_formula>("base", std::make_unique<plain_price>());
    r.decorate<price_formula>("flat", [](auto) { return std::make_unique<fixed_price>(); });
    EXPECT_EQ(service_ref<price_formula>(r)->price(10), 42);
}

TEST(registry, decorators_apply_in_registration_order) {
    registry r;
    r.provide<price_formula>("base", std::make_unique<plain_price>());
    r.decorate<price_formula>("a", [](auto b) { return add(std::move(b), 1); });
    r.decorate<price_formula>("flat", [](auto) { return std::make_unique<fixed_price>(); });
    r.decorate<price_formula>("b", [](auto b) { return add(std::move(b), 100); });
    // base -> +1 -> replaced by 42 -> +100
    EXPECT_EQ(service_ref<price_formula>(r)->price(0), 142);
    EXPECT_EQ(r.chain<price_formula>(), (std::vector<std::string>{"base", "a", "flat", "b"}));
}

TEST(registry, existing_refs_see_later_decorations) {
    registry r;
    r.provide<price_formula>("base", std::make_unique<plain_price>());
    service_ref<price_formula> p(r);
    EXPECT_EQ(p->price(1), 1);
    r.decorate<price_formula>("late", [](auto b) { return add(std::move(b), 7); });
    EXPECT_EQ(p->price(1), 8);
}

TEST(registry, services_are_independent_per_interface) {
    registry r;
    r.provide<price_formula>("base", std::make_unique<plain_price>());
    r.provide<starspeed::core::rng>("base", std::make_unique<starspeed::core::msc_lcg>(1));
    EXPECT_TRUE(r.has<price_formula>());
    EXPECT_EQ(service_ref<starspeed::core::rng>(r)->next15(), 41);
}

TEST(registry, reports_misuse) {
    registry r;
    EXPECT_FALSE(r.has<price_formula>());
    EXPECT_THROW(service_ref<price_formula>{r}, registry_error);
    EXPECT_THROW(r.decorate<price_formula>("x", [](auto b) { return b; }), registry_error);
    r.provide<price_formula>("base", std::make_unique<plain_price>());
    EXPECT_THROW(r.provide<price_formula>("again", std::make_unique<plain_price>()),
                 registry_error);
    EXPECT_THROW(r.decorate<price_formula>("x", [](auto) { return nullptr; }), registry_error);
}

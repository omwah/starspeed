#pragma once

#include "games/common/combat/fight_sim.h"
#include "games/common/combat/world.h"

namespace starspeed::games::combat {

/// The original games' fight: the table of objects of a `world`, with every call a forward to what
/// the world does, in the order the combat screen has always made them.
class dos_fight final : public fight_sim {
public:
    explicit dos_fight(environment env) : w_(env) {}

    /// The world itself, for the parts of the screen that draw from it.
    world& world_ref() { return w_; }
    const world& world_ref() const { return w_; }

    std::unique_ptr<fight_sim> clone() const override;
    dos_fight* dos() override { return this; }
    const dos_fight* dos() const override { return this; }

    void begin(const fight_setup& setup, const enemy_species* species) override;

    int count() const override { return w_.count; }
    int capacity() const override { return w_.capacity(); }
    sim_object at(int index) const override;
    sim_aim aim(int from, int to) const override;
    sim_aim aim_from_eye(int from, int to) const override;
    sighting in_sight(int eye) const override { return w_.in_sight(eye); }
    int next_target(int current, const fight_traits& traits, int species) const override;
    bool target_held(const fight_traits& traits, int species) const override;
    std::span<const int> unguided() const override { return w_.unguided; }
    fight_status status() const override;

    int viewpoint() const override { return w_.viewpoint; }
    void set_viewpoint(int index) override;
    void set_speed(int index, int speed) override;
    void set_top_speed(int index, int top) override;
    void face(int index, std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll) override;
    void to_origin(int index) override;
    int matching_speed(int craft, int target) const override {
        return w_.matching_speed(craft, target);
    }

    void step(const frame_input& in, const enemy_species* species) override;
    void clear_lights() override { w_.clear_lights(); }
    std::span<const event> events() const override { return w_.events; }
    void clear_events() override { w_.events.clear(); }

    bool weapon_chosen(int weapon) override { return w_.weapon_chosen(weapon); }
    int fire_main_gun(int damage) override { return w_.fire_main_gun(damage); }
    void fire_cannon(int index, int side, int range, bool heavy) override {
        w_.fire_cannon(index, side, range, heavy);
    }
    void fire_blasters(int index, int count, int range) override {
        w_.fire_blasters(index, count, range);
    }
    int launch_missile(int type, int target) override { return w_.launch_missile(type, target); }
    int launch_pod() override { return w_.launch_pod(); }
    int launch_probe() override { return w_.launch_probe(); }
    bool give_up(int craft) override { return w_.give_up(craft); }
    int surrender() override { return w_.surrender(); }
    int take_back_unguided(std::array<int, weapon_stats::types>* by_type) override {
        return w_.take_back_unguided(by_type);
    }
    void absorb(int amount) override { w_.absorbed += amount; }

    std::uint64_t hash() const override;

private:
    world w_;
};

} // namespace starspeed::games::combat

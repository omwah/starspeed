#pragma once
// A crowd of ships on a grid that all chase the player's ship, the same crowd for the wide world
// and for the original games' one: what the speed measure and the tests that throw too much at the
// wide world are built from.

#include "wide_fight_toys.h"

#include <cstddef>
#include <cstdint>

namespace starspeed::test::toys {

/// A crowd of ships on a grid (`side` to an edge, `spacing` units apart, so that boxes of 150 units
/// overlap when it is below that; 0 puts them all in one place).
struct crowd {
    int count = 62, side = 4, spacing = 120;
    int hull = 30000, radius = 40, speed = 30, top_speed = 60, turn_rate = 2048;
    int away = 800; ///< how far ahead of the player the crowd's middle is (units)
    /// Where ship `k` stands on `axis` (0 right, 1 ahead, 2 up), in units from the crowd's middle.
    int place(int k, int axis) const {
        const int along = axis == 0 ? k % side : axis == 1 ? k / side % side : k / (side * side);
        return (along - side / 2) * spacing;
    }
};

/// The crowd for the wide world.
class wide_crowd final : public enemy_species {
public:
    explicit wide_crowd(crowd c) : c_(c) {}
    int number() const override { return 2; }
    bool flies_wide() const override { return true; }
    void spawn_encounter(world&, int, int) const override {}
    void think(world&, int, const senses&) const override {}
    void spawn_wide(wide::wide_world& w, int, int) const override {
        for (int k = 0; k < c_.count; ++k) {
            const int n = w.allocate();
            if (n < 0)
                return;
            auto& b = w.bodies[static_cast<std::size_t>(n)];
            b.set_state(0x205);
            b.model = 0x100;
            b.at = {c_.place(k, 0) * 256, (c_.away + c_.place(k, 1)) * 256, c_.place(k, 2) * 256};
            b.previous = b.at;
            b.hull = c_.hull, b.radius = c_.radius, b.speed = c_.speed, b.top_speed = c_.top_speed;
            b.turn_rate = c_.turn_rate;
        }
    }
    void think_wide(wide::wide_world& w, int index, const senses&) const override {
        auto& b = w.bodies[static_cast<std::size_t>(index)];
        const auto a = w.aim_at(index, 0);
        b.want_yaw = a.yaw_error;
        b.want_pitch = a.pitch_error;
    }

private:
    crowd c_;
};

/// The crowd for the original games' world.
class narrow_crowd final : public enemy_species {
public:
    explicit narrow_crowd(crowd c) : c_(c) {}
    int number() const override { return 2; }
    void spawn_encounter(world& w, int, int) const override {
        for (int k = 0; k < c_.count; ++k) {
            const int n = w.allocate();
            if (n < 0)
                return;
            auto& o = w.objects[static_cast<std::size_t>(n)];
            o.set_state(0x205);
            o.model = 0x100;
            o.x = static_cast<std::int16_t>(c_.place(k, 0));
            o.y = static_cast<std::int16_t>(c_.away + c_.place(k, 1));
            o.z = static_cast<std::int16_t>(c_.place(k, 2));
            o.previous_x = o.x, o.previous_y = o.y, o.previous_z = o.z;
            o.hull = static_cast<std::int16_t>(c_.hull);
            o.radius = static_cast<std::int16_t>(c_.radius);
            o.speed = static_cast<std::int16_t>(c_.speed);
            o.top_speed = static_cast<std::int16_t>(c_.top_speed);
            o.turn_rate = static_cast<std::int16_t>(c_.turn_rate);
        }
    }
    void think(world& w, int index, const senses&) const override {
        auto& o = w.objects[static_cast<std::size_t>(index)];
        const auto a = aim_at(o, w.objects[0]);
        o.want_yaw = a.yaw_error;
        o.want_pitch = a.pitch_error;
    }

private:
    crowd c_;
};

} // namespace starspeed::test::toys

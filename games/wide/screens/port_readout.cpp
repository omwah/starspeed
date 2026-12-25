// The docking readout (see the header).
#include "games/wide/screens/port_readout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace starspeed::games::screens {

namespace {

/// A unit of distance is 1/24 of a metre, and the world counts it in 256ths.
constexpr double fine_a_metre = 24.0 * 256.0;

/// `tenths` of something, written with one decimal ("-1.2"; never "-0.0").
std::string one_decimal(double value) {
    const long long tenths = std::llround(value * 10);
    const long long size = tenths < 0 ? -tenths : tenths;
    return (tenths < 0 ? "-" : "") + std::to_string(size / 10) + "." + std::to_string(size % 10);
}

const std::string& or_english(const std::string& word, const std::string& english) {
    return word.empty() ? english : word;
}

/// `words` with each one left empty given in English.
supply::port_readout_words filled(const supply::port_readout_words& words) {
    const supply::port_readout_words english{"DIST", "RIGHT", "UP",  "AHEAD", "OFF", "CLOSING",
                                             "m",    "m/s",   "deg", "POS",   "ANG", "SPD"};
    supply::port_readout_words out;
    for (auto word :
         {&supply::port_readout_words::distance, &supply::port_readout_words::right,
          &supply::port_readout_words::up, &supply::port_readout_words::ahead,
          &supply::port_readout_words::angle, &supply::port_readout_words::closing,
          &supply::port_readout_words::metres, &supply::port_readout_words::metres_a_second,
          &supply::port_readout_words::degrees, &supply::port_readout_words::position_lamp,
          &supply::port_readout_words::angle_lamp, &supply::port_readout_words::speed_lamp})
        out.*word = or_english(words.*word, english.*word);
    return out;
}

} // namespace

std::array<std::string, 3> port_readout_rows(const supply::port_readout_words& words,
                                             const combat::wide::wide_world::port_reading& reading,
                                             int frames_a_second) {
    const auto w = filled(words);
    const auto metres = [](std::int64_t fine) {
        return one_decimal(static_cast<double>(fine) / fine_a_metre);
    };
    const double cosine =
        std::clamp(static_cast<double>(reading.cosine) / static_cast<double>(1 << 30), -1.0, 1.0);
    const auto degrees = std::llround(std::acos(cosine) * 180.0 / 3.14159265358979323846);
    return {w.distance + " " + metres(reading.distance) + " " + w.metres,
            w.right + " " + metres(reading.off[0]) + "   " + w.up + " " + metres(reading.off[2]) +
                "   " + w.ahead + " " + metres(reading.off[1]),
            w.angle + " " + std::to_string(degrees) + " " + w.degrees + "   " + w.closing + " " +
                metres(reading.closing * frames_a_second) + " " + w.metres_a_second};
}

void draw_port_readout(render::renderer& r, const content::font& font,
                       const port_readout_place& place, const supply::port_readout_words& words,
                       const combat::wide::wide_world::port_reading& reading, int frames_a_second) {
    const auto w = filled(words);
    const auto text = [&](int x, int y, const std::string& line, std::uint8_t colour) {
        render::text_style st;
        if (place.shadow >= 0) {
            st.fg = static_cast<std::uint8_t>(place.shadow);
            r.draw_text({}, font, st, x + 1, y + 1, line);
        }
        st.fg = colour;
        r.draw_text({}, font, st, x, y, line);
    };
    int y = place.y;
    for (const auto& row : port_readout_rows(words, reading, frames_a_second)) {
        text(place.x - r.text_width(font, row) / 2, y, row, place.colour);
        y += place.line;
    }

    // The lamps: a square and its word each, side by side. A lit one is filled and an unlit one
    // empty, so that they are told apart without their colours.
    const std::array<std::pair<const std::string*, bool>, 3> lamps{
        {{&w.position_lamp, reading.in_position},
         {&w.angle_lamp, reading.lined_up},
         {&w.speed_lamp, reading.slow_enough}}};
    const int side = std::max(5, font.height * 2 / 3), gap = side / 2 + 2, apart = 2 * side;
    int width = -apart;
    for (const auto& [word, lit] : lamps)
        width += side + gap + r.text_width(font, *word) + apart;
    int x = place.x - width / 2;
    const auto fill = [&](int left, int top, int across, int down, std::uint8_t colour) {
        r.fill_rect({}, {colour, render::color_op::replace}, {left, top, across, down});
    };
    const auto frame = [&](int left, int top, std::uint8_t colour) {
        const int stroke = std::max(1, side / 8);
        fill(left, top, side, stroke, colour);
        fill(left, top + side - stroke, side, stroke, colour);
        fill(left, top, stroke, side, colour);
        fill(left + side - stroke, top, stroke, side, colour);
    };
    for (const auto& [word, lit] : lamps) {
        const std::uint8_t colour = lit ? place.lit : place.colour;
        if (place.shadow >= 0) {
            const auto dark = static_cast<std::uint8_t>(place.shadow);
            if (lit)
                fill(x + 1, y + 1, side, side, dark);
            else
                frame(x + 1, y + 1, dark);
        }
        if (lit)
            fill(x, y, side, side, colour);
        else
            frame(x, y, colour);
        text(x + side + gap, y, *word, colour);
        x += side + gap + r.text_width(font, *word) + apart;
    }
}

} // namespace starspeed::games::screens

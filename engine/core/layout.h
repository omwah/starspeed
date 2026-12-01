#pragma once

namespace starspeed::core {

/// The space a screen lays itself out in: what is drawn and where the pointer is are told in its
/// units. A screen that says nothing has the original games' space.
struct layout_space {
    static constexpr int default_width = 320;
    static constexpr int default_height = 200;

    /// The shape of a pixel the layout is drawn for.
    enum class pixel_shape { tall, square };

    int width = default_width;   ///< units across
    int height = default_height; ///< units down
    pixel_shape shape = pixel_shape::tall;

    friend constexpr bool operator==(const layout_space&, const layout_space&) = default;
};

} // namespace starspeed::core

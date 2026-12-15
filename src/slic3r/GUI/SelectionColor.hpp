#pragma once

#include "libslic3r/Color.hpp"
#include "Widgets/SnorcaTheme.hpp"

namespace Slic3r::GUI {
inline const ColorRGB& selection_outline_color()
{
    static const ColorRGB color = [] {
        ColorRGB value;
        decode_color(SnorcaTheme::primary, value);
        return value;
    }();
    return color;
}
}

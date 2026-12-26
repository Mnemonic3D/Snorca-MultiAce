#pragma once
#include "SnorcaTheme.hpp"
#include <wx/colour.h>
namespace Slic3r::GUI::SnorcaTheme {
// Day-only chrome. Original blue tokens remain the canonical dark palette.
inline constexpr char day_primary[] = "#FFB326";
inline constexpr char day_hover[] = "#F2A21A";
inline constexpr char day_pressed[] = "#D28B10";
inline constexpr char day_focus[] = "#A25F00";
inline constexpr char day_selection[] = "#FFF0CF";
inline constexpr char day_field_focus[] = "#FFF7E7";
inline constexpr char day_text[] = "#171816";
inline constexpr char night_text[] = "#FFFFFF";
inline wxColour dayColorFor(const wxColour& color)
{
    if (color == wxColour(primary)) return wxColour(day_primary);
    if (color == wxColour(primary_hover)) return wxColour(day_hover);
    if (color == wxColour(primary_pressed)) return wxColour(day_pressed);
    if (color == wxColour(focus)) return wxColour(day_focus);
    if (color == wxColour(selection)) return wxColour(day_selection);
    if (color == wxColour(field_focus)) return wxColour(day_field_focus);
    return color;
}
inline wxColour accentTextFor(const wxColour& background, const wxColour& fallback)
{
    if (background == wxColour(day_primary) || background == wxColour(day_hover) || background == wxColour(day_pressed))
        return wxColour(day_text);
    if (background == wxColour(primary_dark) || background == wxColour(primary_hover_dark) || background == wxColour(primary_pressed))
        return wxColour(night_text);
    return fallback;
}
}

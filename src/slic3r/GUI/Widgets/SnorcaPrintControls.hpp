#pragma once

#include "SnorcaDayTheme.hpp"
#include <wx/checkbox.h>
#include <wx/radiobut.h>
#include <wx/gauge.h>

#ifdef __WXMSW__
#include <wx/dcclient.h>
#include <wx/graphics.h>
#include <memory>
#include <cmath>
#include <wx/image.h>
#include <wx/renderer.h>
#include <wx/msw/wrapwin.h>
#include <algorithm>
#include <type_traits>
#include <utility>
#endif

namespace Slic3r::GUI {
#ifdef __WXMSW__
inline bool snorca_high_contrast()
{
    HIGHCONTRASTW state{sizeof(HIGHCONTRASTW)};
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(state), &state, 0) &&
           (state.dwFlags & HCF_HIGHCONTRASTON);
}

// wxMSW draws the label, mnemonic and keyboard focus. Override just the indicator.
template<class NativeControl>
class SnorcaPrintChoice : public NativeControl {
public:
    template<class... Args>
    SnorcaPrintChoice(wxWindow *parent, Args&&... args)
        : NativeControl(parent, std::forward<Args>(args)...)
    {
        if (!snorca_high_contrast()) {
            this->SetBackgroundColour(parent->GetBackgroundColour());
            this->SetForegroundColour(parent->GetForegroundColour());
        }
    }

protected:
    void MSWDrawButtonBitmap(wxDC &dc, const wxRect &rect, int flags) override
    {
        if (snorca_high_contrast()) {
            NativeControl::MSWDrawButtonBitmap(dc, rect, flags);
            return;
        }
        const bool checked = this->GetValue();
        const bool enabled = !(flags & wxCONTROL_DISABLED);
        const bool dark = this->GetBackgroundColour().GetLuminance() < 0.5;
        const bool hot = enabled && (flags & wxCONTROL_CURRENT);
        const bool focused = enabled && this->HasFocus();
        const wxColour surface = this->GetBackgroundColour();
        const wxColour normal_edge(dark ? "#A5B1C1" : "#718198");
        const wxColour disabled_edge(dark ? "#616B78" : "#AEB8C5");
        const wxColour accent(hot ? (dark ? SnorcaTheme::primary_hover_dark : SnorcaTheme::day_hover) : (dark ? SnorcaTheme::primary_dark : SnorcaTheme::day_primary));
        const wxColour outline = !enabled ? disabled_edge : checked || hot ? accent :
                                 focused ? wxColour(dark ? SnorcaTheme::focus_dark : SnorcaTheme::focus) : normal_edge;
        const int edge = std::min(rect.width, rect.height);
        if (edge < 5) return;
        if constexpr (std::is_same_v<NativeControl, wxRadioButton>) {
            // Sample the whole disc inside its integer paint bounds, including
            // the two end caps. Small GDI ellipses can lose the bottom scan line.
            wxImage indicator(edge, edge, false);
            auto *pixel = indicator.GetData();
            const double radius = (edge - 1) * 0.5;
            const double rim = std::clamp(edge / 7.0, 1.5, 3.0);
            const auto blend = [](double a, double b, double amount) {
                return a + (b - a) * amount;
            };
            for (int row = 0; row < edge; ++row) {
                for (int col = 0; col < edge; ++col) {
                    const double distance = std::hypot(col - radius, row - radius);
                    const double outer = std::clamp(radius + 0.5 - distance, 0.0, 1.0);
                    const double inner_radius = checked ? radius * 0.40 : radius - rim;
                    const double inner = std::clamp(inner_radius + 0.5 - distance, 0.0, 1.0);
                    const auto channel = [&](unsigned char bg, unsigned char line) {
                        return static_cast<unsigned char>(std::lround(
                            blend(blend(bg, line, outer), checked ? 255 : bg, inner)));
                    };
                    *pixel++ = channel(surface.Red(), outline.Red());
                    *pixel++ = channel(surface.Green(), outline.Green());
                    *pixel++ = channel(surface.Blue(), outline.Blue());
                }
            }
            dc.DrawBitmap(wxBitmap(indicator), rect.x + (rect.width - edge) / 2,
                          rect.y + (rect.height - edge) / 2);
            return;
        }
        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::CreateFromNativeHDC(dc.GetHDC()));
        if (!gc) {
            NativeControl::MSWDrawButtonBitmap(dc, rect, flags);
            return;
        }
        // Inset the entire glyph into the native paint rectangle. wxMSW's
        // unbuffered GDI ellipse includes the right and bottom endpoints.
        const double x = rect.x + (rect.width - edge) * 0.5 + 0.5;
        const double y = rect.y + (rect.height - edge) * 0.5 + 0.5;
        const double size = edge - 1.0;
        const double rim = std::clamp(size / 9.0, 1.2, 3.0);
        gc->SetPen(*wxTRANSPARENT_PEN);
        auto shape = [&](double inset, const wxColour &color) {
            gc->SetBrush(wxBrush(color));
            const double width = size - 2 * inset;
            gc->DrawRoundedRectangle(x + inset, y + inset, width, width, width / 6.0);
        };
        shape(0, outline);
        if (!checked) {
            shape(rim, surface);
        } else {
            const wxPoint2DDouble tick[] = {{x + size * 0.18, y + size * 0.50},
                                            {x + size * 0.41, y + size * 0.71},
                                            {x + size * 0.82, y + size * 0.28}};
            gc->SetPen(wxPen(wxColour(dark ? SnorcaTheme::night_text : SnorcaTheme::day_text), std::max(2, edge / 7)));
            gc->StrokeLines(3, tick);
        }
    }
};
using SnorcaPrintCheck = SnorcaPrintChoice<wxCheckBox>;
using SnorcaPrintRadio = SnorcaPrintChoice<wxRadioButton>;

// Keep the native progress control's range and accessible value. Draw its
// bar explicitly because visual styles and Wine may ignore PBM_SETBARCOLOR.
class SnorcaPrintGauge : public wxGauge {
public:
    SnorcaPrintGauge(wxWindow *parent, wxWindowID id, int range)
        : wxGauge(parent, id, range), dark(parent->GetBackgroundColour().GetLuminance() < 0.5)
    {
        Bind(wxEVT_PAINT, [this](wxPaintEvent &event) {
            if (snorca_high_contrast()) { event.Skip(); return; }
            wxPaintDC dc(this);
            const wxSize size = GetClientSize();
            dc.SetBackground(wxBrush(wxColour(dark ? SnorcaTheme::surface_dark : SnorcaTheme::surface)));
            dc.Clear();
            const int w = pulsing ? std::min(size.x, std::max(1, size.x / 4))
                                  : size.x * GetValue() / std::max(1, GetRange());
            const int x = pulsing ? (size.x - w) * (phase <= 10 ? phase : 20 - phase) / 10 : 0;
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(wxColour(dark ? SnorcaTheme::primary_dark : SnorcaTheme::day_primary)));
            if (w > 0) dc.DrawRectangle(x, 0, w, size.y);
        });
    }
    void SetValue(int value) override { pulsing = false; wxGauge::SetValue(value); Refresh(false); }
    void Pulse() override
    {
        if (snorca_high_contrast()) { wxGauge::Pulse(); return; }
        pulsing = true;
        phase = (phase + 1) % 20;
        Refresh(false);
    }
private:
    bool dark, pulsing = false;
    int phase = 0;
};
#else
using SnorcaPrintCheck = wxCheckBox;
using SnorcaPrintRadio = wxRadioButton;
using SnorcaPrintGauge = wxGauge;
#endif
}

#pragma once

#include "SnorcaTheme.hpp"
#include <wx/checkbox.h>
#include <wx/radiobut.h>
#include <wx/gauge.h>

#ifdef __WXMSW__
#include <wx/dcclient.h>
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
template<class Base>
class SnorcaPrintChoice : public Base {
public:
    template<class... Args>
    SnorcaPrintChoice(wxWindow *parent, Args&&... args)
        : Base(parent, std::forward<Args>(args)...)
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
            Base::MSWDrawButtonBitmap(dc, rect, flags);
            return;
        }
        const bool checked = this->GetValue();
        const bool enabled = !(flags & wxCONTROL_DISABLED);
        const bool dark = this->GetBackgroundColour().GetLuminance() < 0.5;
        const wxColour border(dark ? SnorcaTheme::muted_dark : SnorcaTheme::muted);
        const wxColour fill(checked && enabled ? wxColour(SnorcaTheme::primary) :
                            checked ? border : this->GetBackgroundColour());
        const int edge = std::min(rect.width, rect.height);
        if (edge < 4) return;
        const int x = rect.x + (rect.width - edge) / 2, y = rect.y + (rect.height - edge) / 2;
        dc.SetPen(wxPen(checked ? fill : border));
        dc.SetBrush(wxBrush(fill));
        if constexpr (std::is_same_v<Base, wxRadioButton>) {
            dc.DrawEllipse(x, y, edge, edge);
            if (checked) {
                const int inset = std::max(1, edge / 3);
                dc.SetPen(*wxWHITE_PEN);
                dc.SetBrush(*wxWHITE_BRUSH);
                dc.DrawEllipse(x + inset, y + inset, edge - 2 * inset, edge - 2 * inset);
            }
        } else {
            dc.DrawRoundedRectangle(x, y, edge, edge, this->FromDIP(2));
            if (checked) {
                wxPoint tick[] = {{x + edge / 5, y + edge / 2},
                                  {x + edge * 2 / 5, y + edge * 7 / 10},
                                  {x + edge * 4 / 5, y + edge * 3 / 10}};
                dc.SetPen(wxPen(*wxWHITE, std::max(2, edge / 8)));
                dc.DrawLines(3, tick);
            }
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
            dc.SetBrush(wxBrush(wxColour(SnorcaTheme::primary)));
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

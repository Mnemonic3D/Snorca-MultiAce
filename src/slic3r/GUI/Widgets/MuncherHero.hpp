#pragma once

#include <gtk/gtk.h>
#include <wx/dcbuffer.h>
#include <wx/panel.h>
#include <wx/timer.h>
#include <algorithm>
#include <cstring>

namespace Slic3r::GUI {

class MuncherHero final : public wxPanel {
public:
    MuncherHero(wxWindow *parent, const wxString &directory)
        : wxPanel(parent), m_title(directory + "/muncher-title.png", wxBITMAP_TYPE_PNG), m_timer(this)
    {
        m_animation = gdk_pixbuf_animation_new_from_file((directory + "/orca_hero.gif").fn_str(), nullptr);
        SetName("Munch-3MF. Eats any 3MF. Spits out a project ready for your printer.");
        AtkObject *accessible = gtk_widget_get_accessible(GTK_WIDGET(GetHandle()));
        atk_object_set_role(accessible, ATK_ROLE_HEADING);
        atk_object_set_name(accessible, "Munch-3MF");
        atk_object_set_description(accessible, "Eats any 3MF. Spits out a project ready for your printer.");
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetMinSize(wxSize(-1, FromDIP(184)));
        Bind(wxEVT_PAINT, &MuncherHero::Paint, this);
        Bind(wxEVT_TIMER, [this](wxTimerEvent &) {
            if (m_iter) {
                gdk_pixbuf_animation_iter_advance(m_iter, nullptr);
                Refresh(false);
                ScheduleFrame();
            }
        });
    }

    ~MuncherHero() override
    {
        m_timer.Stop();
        if (m_iter) g_object_unref(m_iter);
        if (m_animation) g_object_unref(m_animation);
    }

    void SetConverting(bool converting)
    {
        m_timer.Stop();
        if (m_iter) { g_object_unref(m_iter); m_iter = nullptr; }
        m_busy = converting;
        gboolean animate = TRUE;
        if (auto *settings = gtk_settings_get_default())
            g_object_get(settings, "gtk-enable-animations", &animate, nullptr);
        if (m_busy && m_animation && animate) {
            m_iter = gdk_pixbuf_animation_get_iter(m_animation, nullptr);
            ScheduleFrame();
        }
        Refresh(false);
    }

private:
    void ScheduleFrame()
    {
        int delay = gdk_pixbuf_animation_iter_get_delay_time(m_iter);
        if (delay >= 0) m_timer.StartOnce(std::max(16, delay));
    }

    void Paint(wxPaintEvent &)
    {
        wxAutoBufferedPaintDC dc(this);
        dc.SetBackground(wxBrush(wxColour(12, 18, 31)));
        dc.Clear();
        const auto size = GetClientSize();
        const int height = size.y - FromDIP(16);
        if (height < 1 || size.x < 1) return;
        const int margin = FromDIP(12);
        const int title_width = std::min(size.x, height * 354 / 210);
        if (!m_busy) {
            if (m_title.IsOk()) {
                const int h = std::max(1, title_width * 210 / 354);
                dc.DrawBitmap(wxBitmap(m_title.Scale(title_width, h, wxIMAGE_QUALITY_HIGH)),
                              std::min(margin, size.x - title_width), (size.y - h) / 2);
            } else {
                dc.SetTextForeground(*wxWHITE);
                dc.DrawText("Munch-3MF", margin, margin);
            }
        }
        if (!m_animation || (!m_busy && size.x < title_width + height + 3 * margin)) return;
        GdkPixbuf *frame = m_iter ? gdk_pixbuf_animation_iter_get_pixbuf(m_iter) :
                                   gdk_pixbuf_animation_get_static_image(m_animation);
        // Only the machine and its shadow appear in this part of the original GIF.
        constexpr int x = 158, y = 161, w = 276, h = 307;
        if (!frame || gdk_pixbuf_get_width(frame) < x + w || gdk_pixbuf_get_height(frame) < y + h) return;
        const int dw = std::max(1, std::min(size.x, height * w / h));
        const int dh = std::max(1, dw * h / w);
        GdkPixbuf *crop = gdk_pixbuf_new_subpixbuf(frame, x, y, w, h);
        GdkPixbuf *scaled = gdk_pixbuf_scale_simple(crop, dw, dh, GDK_INTERP_BILINEAR);
        g_object_unref(crop);
        if (!scaled) return;
        wxImage image(dw, dh);
        auto *pixels = gdk_pixbuf_get_pixels(scaled);
        int stride = gdk_pixbuf_get_rowstride(scaled), channels = gdk_pixbuf_get_n_channels(scaled);
        for (int row = 0; row < dh; ++row) {
            auto *src = pixels + row * stride;
            auto *dst = image.GetData() + row * dw * 3;
            if (channels == 3) std::memcpy(dst, src, dw * 3);
            else for (int col = 0; col < dw; ++col) std::memcpy(dst + 3 * col, src + channels * col, 3);
        }
        g_object_unref(scaled);
        dc.DrawBitmap(wxBitmap(image), m_busy ? (size.x - dw) / 2 : size.x - dw - margin, (size.y - dh) / 2);
    }

    wxImage m_title;
    wxTimer m_timer;
    GdkPixbufAnimation *m_animation = nullptr;
    GdkPixbufAnimationIter *m_iter = nullptr;
    bool m_busy = false;
};

} // namespace Slic3r::GUI

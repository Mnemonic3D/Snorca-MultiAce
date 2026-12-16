#pragma once

#ifdef __WXMSW__
#include <objidl.h>
// The Windows SDK uses unqualified byte in its GDI+ path declarations.
// Bind that name to the SDK byte type even if a caller imported std::byte.
namespace Gdiplus { using byte = BYTE; }
#include <gdiplus.h>
#include <vector>
#include <memory>
#pragma comment(lib, "gdiplus.lib")
#else
#include <gtk/gtk.h>
#endif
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
        SetName("Munch-3MF. Eats any 3MF. Spits out a project ready for your printer.");
#ifdef __WXMSW__
        Gdiplus::GdiplusStartupInput startup;
        if (Gdiplus::GdiplusStartup(&m_gdiplus, &startup, nullptr) == Gdiplus::Ok) {
            m_gif = std::make_unique<Gdiplus::Image>((directory + "/orca_hero.gif").wc_str());
            if (m_gif->GetLastStatus() == Gdiplus::Ok) {
                m_count = m_gif->GetFrameCount(&Gdiplus::FrameDimensionTime);
                const UINT bytes = m_gif->GetPropertyItemSize(PropertyTagFrameDelay);
                if (bytes >= sizeof(Gdiplus::PropertyItem)) {
                    std::vector<unsigned char> storage(bytes);
                    auto *prop = reinterpret_cast<Gdiplus::PropertyItem *>(storage.data());
                    if (m_gif->GetPropertyItem(PropertyTagFrameDelay, bytes, prop) == Gdiplus::Ok &&
                        prop->type == PropertyTagTypeLong && prop->length / sizeof(UINT) >= m_count) {
                        const auto *first = static_cast<const UINT *>(prop->value);
                        m_delays.assign(first, first + m_count);
                    }
                }
            }
        }
#else
        m_animation = gdk_pixbuf_animation_new_from_file((directory + "/orca_hero.gif").fn_str(), nullptr);
        AtkObject *accessible = gtk_widget_get_accessible(GTK_WIDGET(GetHandle()));
        atk_object_set_role(accessible, ATK_ROLE_HEADING);
        atk_object_set_name(accessible, "Munch-3MF");
        atk_object_set_description(accessible, "Eats any 3MF. Spits out a project ready for your printer.");
#endif
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetMinSize(wxSize(-1, FromDIP(184)));
        Bind(wxEVT_PAINT, &MuncherHero::Paint, this);
        Bind(wxEVT_TIMER, [this](wxTimerEvent &) {
#ifdef __WXMSW__
            if (!m_busy || m_count < 2) return;
            m_frame = (m_frame + 1) % m_count;
            m_gif->SelectActiveFrame(&Gdiplus::FrameDimensionTime, m_frame);
            Refresh(false);
            ScheduleFrame();
#else
            if (m_iter) {
                gdk_pixbuf_animation_iter_advance(m_iter, nullptr);
                Refresh(false);
                ScheduleFrame();
            }
#endif
        });
    }

    ~MuncherHero() override
    {
        m_timer.Stop();
#ifdef __WXMSW__
        m_gif.reset();
        if (m_gdiplus) Gdiplus::GdiplusShutdown(m_gdiplus);
#else
        if (m_iter) g_object_unref(m_iter);
        if (m_animation) g_object_unref(m_animation);
#endif
    }

    void SetConverting(bool converting)
    {
        m_timer.Stop();
        m_busy = converting;
#ifdef __WXMSW__
        m_frame = 0;
        if (m_count) m_gif->SelectActiveFrame(&Gdiplus::FrameDimensionTime, 0);
        BOOL animate = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
        if (m_busy && m_count > 1 && animate) ScheduleFrame();
#else
        if (m_iter) { g_object_unref(m_iter); m_iter = nullptr; }
        gboolean animate = TRUE;
        if (auto *settings = gtk_settings_get_default())
            g_object_get(settings, "gtk-enable-animations", &animate, nullptr);
        if (m_busy && m_animation && animate) {
            m_iter = gdk_pixbuf_animation_get_iter(m_animation, nullptr);
            ScheduleFrame();
        }
#endif
        Refresh(false);
    }

private:
    void ScheduleFrame()
    {
#ifdef __WXMSW__
        const int delay = m_delays.empty() ? 100 : static_cast<int>(m_delays[m_frame] * 10);
#else
        int delay = gdk_pixbuf_animation_iter_get_delay_time(m_iter);
#endif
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
        if (!m_busy && size.x < title_width + height + 3 * margin) return;
        // Only the machine and its shadow appear in this part of the original GIF.
        constexpr int x = 158, y = 161, w = 276, h = 307;
        const int dw = std::max(1, std::min(size.x, height * w / h));
        const int dh = std::max(1, dw * h / w);
        const int left = m_busy ? (size.x - dw) / 2 : size.x - dw - margin;
#ifdef __WXMSW__
        if (!m_count) return;
        Gdiplus::Graphics graphics(static_cast<HDC>(dc.GetHDC()));
        graphics.DrawImage(m_gif.get(), Gdiplus::Rect(left, (size.y - dh) / 2, dw, dh),
                           x, y, w, h, Gdiplus::UnitPixel);
#else
        if (!m_animation) return;
        GdkPixbuf *frame = m_iter ? gdk_pixbuf_animation_iter_get_pixbuf(m_iter) :
                                   gdk_pixbuf_animation_get_static_image(m_animation);
        if (!frame || gdk_pixbuf_get_width(frame) < x + w || gdk_pixbuf_get_height(frame) < y + h) return;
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
        dc.DrawBitmap(wxBitmap(image), left, (size.y - dh) / 2);
#endif
    }

    wxImage m_title;
    wxTimer m_timer;
#ifdef __WXMSW__
    ULONG_PTR m_gdiplus = 0;
    std::unique_ptr<Gdiplus::Image> m_gif;
    std::vector<UINT> m_delays;
    UINT m_count = 0, m_frame = 0;
#else
    GdkPixbufAnimation *m_animation = nullptr;
    GdkPixbufAnimationIter *m_iter = nullptr;
#endif
    bool m_busy = false;
};

} // namespace Slic3r::GUI

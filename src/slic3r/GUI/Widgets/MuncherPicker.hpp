#pragma once

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif
#include <wx/choice.h>

namespace Slic3r::GUI {

// Use the native list presentation so GTK anchors the dropdown at its field
// instead of centering a tall menu around the selected preset.
class MuncherPicker final : public wxChoice {
public:
    MuncherPicker(wxWindow *parent, const wxString &name)
        : wxChoice(parent, wxID_ANY)
    {
        SetName(name);
#ifdef __WXGTK__
        auto *widget = GTK_WIDGET(GetHandle());
        atk_object_set_name(gtk_widget_get_accessible(widget), name.utf8_str());
        auto *context = gtk_widget_get_style_context(widget);
        gtk_style_context_add_class(context, "muncher-native");
        static GtkCssProvider *provider = [] {
            auto *css = gtk_css_provider_new();
            gtk_css_provider_load_from_data(css, R"css(
                combobox.muncher-native { -GtkComboBox-appears-as-list: true; }
                combobox.muncher-native button:checked {
                    background-image: none;
                    background-color: @theme_base_color;
                    color: @theme_text_color;
                    border-color: #0c63e2;
                }
            )css", -1, nullptr);
            gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
                                                       GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
            return css;
        }();
        (void)provider;
        g_signal_connect(widget, "key-press-event", G_CALLBACK(OnKeyPress), this);
#endif
    }

private:
#ifdef __WXGTK__
    static gboolean OnKeyPress(GtkWidget *widget, GdkEventKey *key, gpointer data)
    {
        auto &self = *static_cast<MuncherPicker *>(data);
        gboolean open = FALSE;
        g_object_get(widget, "popup-shown", &open, nullptr);
        if (open || (key->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SUPER_MASK))) return FALSE;
        const auto now = g_get_monotonic_time();
        if (now - self.last_key > G_USEC_PER_SEC) self.query.clear();
        const auto ch = gdk_keyval_to_unicode(key->keyval);
        if (!g_unichar_isprint(ch) || (ch == ' ' && self.query.empty())) return FALSE;
        self.last_key = now;
        self.query += wxUniChar(ch);
        const auto needle = self.query.Lower();
        for (unsigned i = 0; i < self.GetCount(); ++i) {
            if (self.GetString(i).Lower().Contains(needle)) {
                // GTK emits the normal changed signal, including wxEVT_CHOICE.
                gtk_combo_box_set_active(GTK_COMBO_BOX(widget), i);
                break;
            }
        }
        return TRUE;
    }

    wxString query;
    gint64 last_key = 0;
#endif
};

} // namespace Slic3r::GUI

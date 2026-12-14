#pragma once

#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>
#include <wx/button.h>
#include <wx/intl.h>
#include <algorithm>
#include <vector>

namespace Slic3r::GUI {

// A native GTK popover is anchored to the field. Only its results scroll,
// independently of the number or position of the selected printer.
class MuncherPicker final : public wxButton {
public:
    MuncherPicker(wxWindow *parent, const wxString &name, bool open_at_top = false)
        : wxButton(parent, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxBU_LEFT), m_name(name), m_open_at_top(open_at_top)
    {
        SetName(name);
        Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Open(); });
        Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent &e) {
            const bool closed = !m_popup || !gtk_widget_get_visible(m_popup);
            if (closed && e.GetKeyCode() == WXK_DOWN) Open();
            else if (closed && !e.HasModifiers() && e.GetUnicodeKey() > WXK_SPACE &&
                     e.GetUnicodeKey() < WXK_START) Open(wxString(wxUniChar(e.GetUnicodeKey())));
            else e.Skip();
        });
    }

    ~MuncherPicker() override { if (m_popup) gtk_widget_destroy(m_popup); }

    int Append(const wxString &text) { m_items.push_back(text); return int(m_items.size()) - 1; }
    int FindString(const wxString &text) const
    {
        auto it = std::find(m_items.begin(), m_items.end(), text);
        return it == m_items.end() ? wxNOT_FOUND : int(it - m_items.begin());
    }
    void Clear()
    {
        if (m_popup) gtk_widget_destroy(m_popup);
        m_items.clear();
        SetSelection(wxNOT_FOUND);
    }
    int GetSelection() const { return m_selection; }
    wxString GetStringSelection() const { return m_selection == wxNOT_FOUND ? wxString() : m_items[m_selection]; }
    bool SetStringSelection(const wxString &text)
    {
        const int i = FindString(text);
        if (i == wxNOT_FOUND) return false;
        SetSelection(i);
        return true;
    }
    void SetSelection(int i)
    {
        m_selection = i;
        SetLabelText(GetStringSelection() + wxString::FromUTF8("  ▾"));
        auto *a = gtk_widget_get_accessible(GTK_WIDGET(GetHandle()));
        atk_object_set_name(a, (m_name + "  " + GetStringSelection()).utf8_str());
    }

private:
    static void SetStyle(GtkWidget *popup)
    {
        static GtkCssProvider *provider = [] {
            auto *css = gtk_css_provider_new();
            gtk_css_provider_load_from_data(css, R"css(
                popover.muncher-picker, .muncher-picker list, .muncher-picker row {
                    background-color: #181f2e; color: #f2f5fa;
                }
                popover.muncher-picker { border: 1px solid #536177; padding: 5px; }
                .muncher-picker entry { background-image: none; background-color: #222c3c; color: #f2f5fa; }
                .muncher-picker label { color: #f2f5fa; }
                .muncher-picker row:hover { background-color: #344259; }
                .muncher-picker row:selected { background-color: #115fce; }
                .muncher-picker scrollbar slider { background-color: #8795aa; min-width: 7px; }
            )css", -1, nullptr);
            gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
                                                       GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
            return css;
        }();
        (void)provider;
        gtk_style_context_add_class(gtk_widget_get_style_context(popup), "muncher-picker");
    }

    GtkListBoxRow *FirstVisible() const
    {
        for (unsigned i = 0; i < m_items.size(); ++i) {
            auto *row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(m_list), i);
            if (gtk_widget_get_child_visible(GTK_WIDGET(row))) return row;
        }
        return nullptr;
    }

    void Choose(GtkListBoxRow *row)
    {
        if (!row) return;
        const int index = gtk_list_box_row_get_index(row);
        gtk_widget_hide(m_popup);
        const bool changed = index != m_selection;
        SetSelection(index);
        SetFocus();
        if (changed) {
            wxCommandEvent e(wxEVT_CHOICE, GetId());
            e.SetEventObject(this);
            e.SetInt(index);
            e.SetString(GetStringSelection());
            ProcessWindowEvent(e);
        }
    }

    void Open(const wxString &query = {})
    {
        if (m_items.empty()) return;
        if (m_popup) gtk_widget_destroy(m_popup);
        m_popup = gtk_popover_new(GTK_WIDGET(GetHandle()));
        gtk_popover_set_position(GTK_POPOVER(m_popup), GTK_POS_BOTTOM);
        const int width = std::clamp(GetClientSize().x - FromDIP(16), FromDIP(150), FromDIP(420));
        GdkRectangle anchor{0, 0, std::min(GetClientSize().x, width + FromDIP(16)), GetClientSize().y};
        gtk_popover_set_pointing_to(GTK_POPOVER(m_popup), &anchor);
        SetStyle(m_popup);
        auto *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        gtk_container_add(GTK_CONTAINER(m_popup), box);
        const auto prompt = wxString::Format(_("Search %s"), m_name.Lower());
        auto *caption = gtk_label_new(prompt.utf8_str());
        gtk_label_set_xalign(GTK_LABEL(caption), 0);
        gtk_box_pack_start(GTK_BOX(box), caption, FALSE, FALSE, 0);
        auto *entry = gtk_search_entry_new();
        gtk_entry_set_placeholder_text(GTK_ENTRY(entry), prompt.utf8_str());
        atk_object_set_name(gtk_widget_get_accessible(entry), prompt.utf8_str());
        gtk_box_pack_start(GTK_BOX(box), entry, FALSE, FALSE, 0);
        auto *scroll = gtk_scrolled_window_new(nullptr, nullptr);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        const int row_height = std::max(FromDIP(28), GetCharHeight() + FromDIP(8));
        const int height = int(std::min<size_t>(m_items.size(), 6)) * row_height;
        gtk_widget_set_size_request(scroll, width, height);
        gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
        m_list = gtk_list_box_new();
        auto *list = GTK_LIST_BOX(m_list);
        auto *empty = gtk_label_new(_("No matches").utf8_str());
        gtk_widget_show(empty);
        gtk_list_box_set_placeholder(list, empty);
        gtk_list_box_set_selection_mode(list, GTK_SELECTION_SINGLE);
        gtk_list_box_set_activate_on_single_click(list, TRUE);
        gtk_container_add(GTK_CONTAINER(scroll), m_list);
        for (const auto &item : m_items) {
            auto *row = gtk_list_box_row_new();
            auto *label = gtk_label_new(item.utf8_str());
            gtk_label_set_xalign(GTK_LABEL(label), 0);
            gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
            gtk_widget_set_margin_start(label, 8);
            gtk_widget_set_margin_end(label, 8);
            gtk_widget_set_size_request(row, -1, row_height);
            gtk_container_add(GTK_CONTAINER(row), label);
            gtk_container_add(GTK_CONTAINER(list), row);
        }
        gtk_list_box_set_filter_func(list, [](GtkListBoxRow *row, gpointer ptr) -> gboolean {
            auto *self = static_cast<MuncherPicker *>(ptr);
            return self->m_items[gtk_list_box_row_get_index(row)].Lower().Contains(self->m_query);
        }, this, nullptr);
        g_signal_connect(entry, "stop-search", G_CALLBACK(+[](GtkSearchEntry *, gpointer data) {
            auto *self = static_cast<MuncherPicker *>(data);
            gtk_widget_hide(self->m_popup);
            self->SetFocus();
        }), this);
        g_signal_connect(entry, "changed", G_CALLBACK(+[](GtkEntry *entry, gpointer data) {
            auto *self = static_cast<MuncherPicker *>(data);
            self->m_query = wxString::FromUTF8(gtk_entry_get_text(entry)).Lower();
            gtk_list_box_invalidate_filter(GTK_LIST_BOX(self->m_list));
        }), this);
        g_signal_connect(entry, "activate", G_CALLBACK(+[](GtkEntry *, gpointer data) {
            auto *self = static_cast<MuncherPicker *>(data);
            auto *current = gtk_list_box_get_selected_row(GTK_LIST_BOX(self->m_list));
            if (!current || !gtk_widget_get_child_visible(GTK_WIDGET(current))) current = self->FirstVisible();
            self->Choose(current);
        }), this);
        g_signal_connect(entry, "key-press-event", G_CALLBACK(+[](GtkWidget *, GdkEventKey *key, gpointer data) -> gboolean {
            auto *self = static_cast<MuncherPicker *>(data);
            if (key->keyval == GDK_KEY_Down) {
                if (auto *row = self->FirstVisible()) gtk_widget_grab_focus(GTK_WIDGET(row));
                return TRUE;
            }
            return FALSE;
        }), this);
        g_signal_connect(list, "row-activated", G_CALLBACK(+[](GtkListBox *, GtkListBoxRow *row, gpointer data) {
            static_cast<MuncherPicker *>(data)->Choose(row);
        }), this);
        g_signal_connect(m_popup, "destroy", G_CALLBACK(+[](GtkWidget *, gpointer data) {
            auto *self = static_cast<MuncherPicker *>(data);
            self->m_popup = self->m_list = nullptr;
        }), this);
        m_query = query.Lower();
        gtk_entry_set_text(GTK_ENTRY(entry), query.utf8_str());
        gtk_list_box_invalidate_filter(list);
        if (m_selection != wxNOT_FOUND) gtk_list_box_select_row(list, gtk_list_box_get_row_at_index(list, m_selection));
        gtk_widget_show_all(m_popup);
        // GTK has final row positions after layout. Reveal the current selection
        // without moving keyboard focus out of the search field.
        if (m_open_at_top) g_object_set_data(G_OBJECT(list), "muncher-open-at-top", GINT_TO_POINTER(1));
        g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, [](gpointer data) -> gboolean {
            auto *list = GTK_LIST_BOX(data);
            auto *row = gtk_list_box_get_selected_row(list);
            auto *scroller = gtk_widget_get_ancestor(GTK_WIDGET(list), GTK_TYPE_SCROLLED_WINDOW);
            if (!scroller) return G_SOURCE_REMOVE;
            auto *adjustment = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller));
            if (g_object_get_data(G_OBJECT(list), "muncher-open-at-top"))
                gtk_adjustment_set_value(adjustment, gtk_adjustment_get_lower(adjustment));
            else if (row && gtk_widget_get_child_visible(GTK_WIDGET(row))) {
                GtkAllocation rect;
                gtk_widget_get_allocation(GTK_WIDGET(row), &rect);
                gtk_adjustment_clamp_page(adjustment, rect.y, rect.y + rect.height);
            }
            return G_SOURCE_REMOVE;
        }, g_object_ref(list), g_object_unref);
        gtk_widget_grab_focus(entry);
        gtk_editable_set_position(GTK_EDITABLE(entry), -1);
    }

    wxString m_name, m_query;
    bool m_open_at_top;
    std::vector<wxString> m_items;
    int m_selection = wxNOT_FOUND;
    GtkWidget *m_popup = nullptr, *m_list = nullptr;
};

} // namespace Slic3r::GUI

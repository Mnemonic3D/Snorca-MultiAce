#ifndef slic3r_SnorcaFilamentReview_hpp_
#define slic3r_SnorcaFilamentReview_hpp_

#include <wx/app.h>
#include <wx/intl.h>

#include "nlohmann/json.hpp"
#include "Widgets/SnorcaDayTheme.hpp"
#include "Widgets/StateColor.hpp"
#include <wx/button.h>
#include <wx/bmpcbox.h>
#include <wx/dcmemory.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/graphics.h>
#include <wx/statbmp.h>
#include <wx/settings.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/timer.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <set>

namespace Slic3r::GUI {

// The same RGB values still go to validation and printing. The bitmap is presentation only.
inline wxBitmap snorca_review_swatch(wxWindow &window, const std::string &rgb)
{
    const int size = window.FromDIP(16);
    wxBitmap bitmap(size, size, 32);
    wxMemoryDC dc(bitmap);
    dc.SetBackground(wxBrush(window.GetBackgroundColour()));
    dc.Clear();

    const bool valid = rgb.size() == 7 && rgb[0] == '#' &&
        rgb.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos;
    const wxColour color = valid ? wxColour(wxString::FromUTF8(rgb)) : wxNullColour;
    const wxColour outline = wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT);
    dc.SetPen(wxPen(outline));
    if (color.IsOk()) {
        dc.SetBrush(wxBrush(color));
    } else {
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
    }
    dc.DrawEllipse(1, 1, size - 2, size - 2);
    if (!color.IsOk()) {
        dc.DrawLine(3, 3, size - 3, size - 3);
        dc.DrawLine(3, size - 4, size - 3, 2);
    }
    dc.SelectObject(wxNullBitmap);
    return bitmap;
}

// Run on the GUI thread. Choices stay alive across Back. Closing either page
// returns an empty assignment and the upload worker discards this queued job.
inline nlohmann::json review_filaments(const std::string &destination, const nlohmann::json &filaments,
    const nlohmann::json &targets, const std::map<std::string, std::string> &suggested,
    int base, const std::atomic<bool> &abandoned)
{
    using nlohmann::json;
    wxDialog dialog(wxTheApp->GetTopWindow(), wxID_ANY, wxGetTranslation("Filament Selection"),
                    wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxFRAME_SHAPED);
    // Shape the modal itself, not just the scrolling content. Keep its
    // accessible window title and standard keyboard/Cancel handling.
    const auto shape_dialog = [&dialog] {
        const auto size = dialog.GetClientSize();
        if (size.x <= 0 || size.y <= 0) return;
        if (auto *renderer = wxGraphicsRenderer::GetDefaultRenderer()) {
            auto path = renderer->CreatePath();
            path.AddRoundedRectangle(0, 0, size.x, size.y, dialog.FromDIP(6));
            dialog.SetShape(path);
        }
    };
    dialog.Bind(wxEVT_SIZE, [shape_dialog](wxSizeEvent &event) {
        shape_dialog();
        event.Skip();
    });
    dialog.Bind(wxEVT_SHOW, [shape_dialog](wxShowEvent &event) {
        if (event.IsShown()) shape_dialog();
        event.Skip();
    });
    const auto themed = [](const char *color) { return StateColor::darkModeColorFor(wxColour(color)); };
    const wxColour surface = themed(SnorcaTheme::surface);
    const wxColour satin = themed(SnorcaTheme::satin);
    const wxColour text = themed(SnorcaTheme::text);
    const wxColour muted = themed(SnorcaTheme::muted);
    dialog.SetBackgroundColour(surface);
    dialog.SetForegroundColour(text);
    auto *layout = new wxBoxSizer(wxVERTICAL);
    auto *heading = new wxStaticText(&dialog, wxID_ANY, dialog.GetTitle());
    heading->SetForegroundColour(text);
    heading->SetFont(heading->GetFont().Scaled(1.15).Bold());
    // The shaped window has no system title bar. Let users still move it
    // by its heading, including between monitors.
    struct DragState { wxPoint pointer; wxPoint origin; };
    auto drag = std::make_shared<DragState>();
    heading->Bind(wxEVT_LEFT_DOWN, [heading, &dialog, drag](wxMouseEvent &) {
        drag->pointer = wxGetMousePosition();
        drag->origin = dialog.GetPosition();
        if (!heading->HasCapture()) heading->CaptureMouse();
    });
    heading->Bind(wxEVT_LEFT_UP, [heading](wxMouseEvent &) {
        if (heading->HasCapture()) heading->ReleaseMouse();
    });
    heading->Bind(wxEVT_MOUSE_CAPTURE_LOST, [](wxMouseCaptureLostEvent &) {});
    heading->Bind(wxEVT_MOTION, [heading, &dialog, drag](wxMouseEvent &event) {
        if (heading->HasCapture() && event.LeftIsDown())
            dialog.Move(drag->origin + wxGetMousePosition() - drag->pointer);
    });
    layout->Add(heading, 0, wxLEFT | wxRIGHT | wxTOP, dialog.FromDIP(16));
    auto *destination_text = new wxStaticText(&dialog, wxID_ANY, wxString::FromUTF8(destination));
    destination_text->SetForegroundColour(muted);
    layout->Add(destination_text, 0, wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, dialog.FromDIP(12));
    // Inset the native scrolling child past the radius so its rectangular
    // background never covers the panel's outer corners.
    auto *panel = new wxPanel(&dialog);
    panel->SetName("SnorcaFilamentPanel");
    panel->SetBackgroundStyle(wxBG_STYLE_PAINT);
    panel->SetBackgroundColour(surface);
    panel->Bind(wxEVT_PAINT, [panel, surface, satin](wxPaintEvent &) {
        wxAutoBufferedPaintDC buffer(panel);
        wxGCDC dc(buffer);
        dc.SetBackground(wxBrush(surface));
        dc.Clear();
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(satin));
        const auto size = panel->GetClientSize();
        if (size.x > 0 && size.y > 0)
            dc.DrawRoundedRectangle(0, 0, size.x, size.y, panel->FromDIP(6));
    });
    panel->Bind(wxEVT_SIZE, [panel](wxSizeEvent &event) { panel->Refresh(); event.Skip(); });
    auto *scroll = new wxScrolledWindow(panel);
    scroll->SetBackgroundColour(satin);
    scroll->SetForegroundColour(text);
    scroll->SetScrollRate(0, dialog.FromDIP(12));
    auto *rows = new wxFlexGridSizer(2, dialog.FromDIP(6), dialog.FromDIP(12));
    rows->AddGrowableCol(1);
    struct Row {
        std::string tool;
        wxBitmapComboBox *choice;
        wxPanel *review;
        wxStaticBitmap *review_swatch;
        wxStaticText *review_label;
        std::vector<json> feeds;
    };
    std::vector<Row> entries;
    for (const auto &f : filaments) {
        const int tool = f.at("t");
        auto *source = new wxBoxSizer(wxHORIZONTAL);
        auto *source_swatch = new wxStaticBitmap(scroll, wxID_ANY,
            snorca_review_swatch(*scroll, f.at("hex").get<std::string>()));
        source_swatch->SetName(wxGetTranslation("Project filament color"));
        source->Add(source_swatch, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, dialog.FromDIP(6));
        source->Add(new wxStaticText(scroll, wxID_ANY, wxString::Format(wxGetTranslation("Filament %d - %s"),
            tool + 1, wxString::FromUTF8(f.at("material").get<std::string>()))), 0, wxALIGN_CENTER_VERTICAL);
        rows->Add(source, 0, wxALIGN_CENTER_VERTICAL);

        auto *choice = new wxBitmapComboBox(scroll, wxID_ANY, wxEmptyString,
            wxDefaultPosition, wxDefaultSize, 0, nullptr, wxCB_READONLY);
        choice->SetBackgroundColour(satin);
        choice->SetForegroundColour(text);
        auto *review = new wxPanel(scroll);
        review->SetBackgroundColour(satin);
        review->SetForegroundColour(text);
        auto *review_swatch = new wxStaticBitmap(review, wxID_ANY, snorca_review_swatch(*review, {}));
        review_swatch->SetName(wxGetTranslation("Selected spool color"));
        auto *review_label = new wxStaticText(review, wxID_ANY, wxEmptyString);
        auto *review_row = new wxBoxSizer(wxHORIZONTAL);
        review_row->Add(review_swatch, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, dialog.FromDIP(6));
        review_row->Add(review_label, 0, wxALIGN_CENTER_VERTICAL);
        review->SetSizer(review_row);
        Row row{std::to_string(tool), choice, review, review_swatch, review_label, {}};
        for (const auto &target : targets) {
            if (target.at("material") != f.at("material")) continue;
            if (f.contains("nozzle") && (!target.contains("nozzle") ||
                std::abs(f.at("nozzle").get<double>() - target.at("nozzle").get<double>()) >= 0.001)) continue;
            const int head = target.at("head");
            const wxString where = target.at("kind") == "pin"
                ? wxString::Format(wxGetTranslation("Head %d feeder"), head + base)
                : wxString::Format(wxGetTranslation("ACE %d, slot %d - Head %d"), target.at("ace").get<int>() + base,
                               target.at("slot").get<int>() + base, head + base);
            const int index = row.choice->Append(where + " - " + wxString::FromUTF8(target.at("material").get<std::string>()),
                snorca_review_swatch(*scroll, target.at("color").get<std::string>()));
            row.feeds.push_back(target);
            if (suggested.at(row.tool) == target.at("id")) row.choice->SetSelection(index);
        }
        auto *cell = new wxBoxSizer(wxVERTICAL);
        cell->Add(row.choice, 0, wxEXPAND);
        cell->Add(row.review, 0, wxALIGN_LEFT);
        row.review->Hide();
        rows->Add(cell, 1, wxEXPAND);
        entries.push_back(std::move(row));
    }
    scroll->SetSizer(rows);
    scroll->SetMinSize(wxSize(rows->GetMinSize().x + dialog.FromDIP(32),
                              std::min(rows->GetMinSize().y + dialog.FromDIP(12), dialog.FromDIP(340))));
    auto *panel_layout = new wxBoxSizer(wxVERTICAL);
    panel_layout->Add(scroll, 1, wxEXPAND | wxALL, panel->FromDIP(12));
    panel->SetSizer(panel_layout);
    layout->Add(panel, 1, wxEXPAND | wxLEFT | wxRIGHT, dialog.FromDIP(12));
    auto *status = new wxStaticText(&dialog, wxID_ANY, "");
    status->SetForegroundColour(muted);
    layout->Add(status, 0, wxLEFT | wxTOP, dialog.FromDIP(12));
    auto *buttons = new wxBoxSizer(wxHORIZONTAL);
    auto *cancel = new wxButton(&dialog, wxID_CANCEL, wxGetTranslation("Cancel"));
    auto *back = new wxButton(&dialog, wxID_ANY, wxGetTranslation("Back to Filament Selection"));
    auto *next = new wxButton(&dialog, wxID_ANY, wxGetTranslation("Review Filaments"));
    auto *start = new wxButton(&dialog, wxID_ANY, wxGetTranslation("Start Print"));
    for (auto *primary : {next, start}) {
        primary->SetBackgroundColour(themed(SnorcaTheme::primary));
        primary->SetForegroundColour(SnorcaTheme::accentTextFor(primary->GetBackgroundColour(), *wxWHITE));
    }
    for (auto *secondary : {cancel, back}) {
        secondary->SetBackgroundColour(satin);
        secondary->SetForegroundColour(text);
    }
    buttons->AddStretchSpacer();
    for (auto *button : {cancel, back, next, start}) buttons->Add(button, 0, wxLEFT, dialog.FromDIP(6));
    layout->Add(buttons, 0, wxEXPAND | wxALL, dialog.FromDIP(12));
    dialog.SetSizer(layout);
    auto page = [&](bool review) {
        dialog.SetTitle(review ? wxGetTranslation("Review Print") : wxGetTranslation("Filament Selection"));
        heading->SetLabel(dialog.GetTitle());
        for (auto &r : entries) {
            if (review) {
                const int selected = r.choice->GetSelection();
                r.review_label->SetLabel(r.choice->GetStringSelection());
                if (selected != wxNOT_FOUND)
                    r.review_swatch->SetBitmap(snorca_review_swatch(*r.review, r.feeds.at(selected).at("color").get<std::string>()));
                r.review->GetSizer()->Fit(r.review);
            }
            r.choice->Show(!review);
            r.review->Show(review);
        }
        back->Show(review); start->Show(review); next->Show(!review);
        (review ? back : next)->SetDefault();
        (review ? back : next)->SetFocus();
        status->SetLabel(wxEmptyString);
        scroll->Layout(); dialog.Layout(); dialog.Fit();
    };
    next->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) {
        std::set<std::string> used;
        for (const auto &r : entries) {
            const int i = r.choice->GetSelection();
            if (i == wxNOT_FOUND || !used.insert(r.feeds.at(i).at("id").get<std::string>()).second) {
                status->SetLabel(wxGetTranslation("Select a different loaded spool for each filament."));
                dialog.Fit(); return;
            }
        }
        page(true);
    });
    back->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) { page(false); });
    start->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) { dialog.EndModal(wxID_OK); });
    wxTimer timer(&dialog);
    dialog.Bind(wxEVT_TIMER, [&](wxTimerEvent &) { if (abandoned && dialog.IsModal()) dialog.EndModal(wxID_CANCEL); });
    timer.Start(200);
    page(false); dialog.CenterOnParent();
    json chosen = json::object();
    if (!abandoned && dialog.ShowModal() == wxID_OK && !abandoned)
        for (const auto &r : entries) chosen[r.tool] = r.feeds.at(r.choice->GetSelection());
    return chosen;
}
}
#endif

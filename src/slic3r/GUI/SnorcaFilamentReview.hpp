#ifndef slic3r_SnorcaFilamentReview_hpp_
#define slic3r_SnorcaFilamentReview_hpp_

#include <wx/app.h>
#include <wx/intl.h>

#include "nlohmann/json.hpp"
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/dialog.h>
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
#include <set>

namespace Slic3r::GUI {

// Run on the GUI thread. Choices stay alive across Back. Closing either page
// returns an empty assignment and the upload worker discards this queued job.
inline nlohmann::json review_filaments(const std::string &destination, const nlohmann::json &filaments,
    const nlohmann::json &targets, const std::map<std::string, std::string> &suggested,
    int base, const std::atomic<bool> &abandoned)
{
    using nlohmann::json;
    wxDialog dialog(wxTheApp->GetTopWindow(), wxID_ANY, wxGetTranslation("Filament Selection"),
                    wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    auto *layout = new wxBoxSizer(wxVERTICAL);
    auto *heading = new wxStaticText(&dialog, wxID_ANY, wxString::FromUTF8(destination));
    layout->Add(heading, 0, wxALL, dialog.FromDIP(12));
    auto *scroll = new wxScrolledWindow(&dialog);
    scroll->SetScrollRate(0, dialog.FromDIP(12));
    auto *rows = new wxFlexGridSizer(2, dialog.FromDIP(6), dialog.FromDIP(12));
    rows->AddGrowableCol(1);
    struct Row { std::string tool; wxChoice *choice; wxStaticText *review; std::vector<json> feeds; };
    std::vector<Row> entries;
    for (const auto &f : filaments) {
        const int tool = f.at("t");
        rows->Add(new wxStaticText(scroll, wxID_ANY, wxString::Format(wxGetTranslation("Filament %d · %s"), tool + 1,
            wxString::FromUTF8(f.at("material").get<std::string>() + " " + f.at("hex").get<std::string>()))), 0, wxALIGN_CENTER_VERTICAL);
        Row row{std::to_string(tool), new wxChoice(scroll, wxID_ANY), new wxStaticText(scroll, wxID_ANY, ""), {}};
        for (const auto &target : targets) {
            if (target.at("material") != f.at("material")) continue;
            if (f.contains("nozzle") && (!target.contains("nozzle") ||
                std::abs(f.at("nozzle").get<double>() - target.at("nozzle").get<double>()) >= 0.001)) continue;
            const int head = target.at("head");
            const wxString where = target.at("kind") == "pin"
                ? wxString::Format(wxGetTranslation("Head %d feeder"), head + base)
                : wxString::Format(wxGetTranslation("ACE %d, slot %d · Head %d"), target.at("ace").get<int>() + base,
                               target.at("slot").get<int>() + base, head + base);
            const int index = row.choice->Append(where + " · " + wxString::FromUTF8(target.at("material").get<std::string>() +
                                                                         " " + target.at("color").get<std::string>()));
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
    layout->Add(scroll, 1, wxEXPAND | wxLEFT | wxRIGHT, dialog.FromDIP(12));
    auto *status = new wxStaticText(&dialog, wxID_ANY, "");
    layout->Add(status, 0, wxLEFT | wxTOP, dialog.FromDIP(12));
    auto *buttons = new wxBoxSizer(wxHORIZONTAL);
    auto *cancel = new wxButton(&dialog, wxID_CANCEL, wxGetTranslation("Cancel"));
    auto *back = new wxButton(&dialog, wxID_ANY, wxGetTranslation("Back to Filament Selection"));
    auto *next = new wxButton(&dialog, wxID_ANY, wxGetTranslation("Review Filaments"));
    auto *start = new wxButton(&dialog, wxID_ANY, wxGetTranslation("Start Print"));
    buttons->AddStretchSpacer();
    for (auto *button : {cancel, back, next, start}) buttons->Add(button, 0, wxLEFT, dialog.FromDIP(6));
    layout->Add(buttons, 0, wxEXPAND | wxALL, dialog.FromDIP(12));
    dialog.SetSizer(layout);
    auto page = [&](bool review) {
        dialog.SetTitle(review ? wxGetTranslation("Review Print") : wxGetTranslation("Filament Selection"));
        for (auto &r : entries) {
            r.review->SetLabel(r.choice->GetStringSelection());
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

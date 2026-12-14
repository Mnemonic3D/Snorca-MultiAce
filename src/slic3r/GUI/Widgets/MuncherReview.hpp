#pragma once

#include "nlohmann/json.hpp"
#include <wx/base64.h>
#include <wx/statbmp.h>
#include <wx/checkbox.h>
#include <cstring>
#include <wx/choice.h>
#include <wx/clrpicker.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <algorithm>
#include <wx/intl.h>
#include <vector>

namespace Slic3r { namespace GUI {

class MuncherReview final : public wxScrolledWindow
{
    using Json = nlohmann::json;
    struct FilamentRow {
        wxChoice* profile;
        wxColourPickerCtrl* color;
    };
    wxBoxSizer* content;
    std::string signature;
    std::vector<FilamentRow> filaments;
    std::vector<std::pair<std::string, wxCheckBox*>> groups;
    wxCheckBox* supports = nullptr;

    static wxString str(const Json& value)
    {
        return value.is_string() ? wxString::FromUTF8(value.get<std::string>()) : wxString();
    }
    void heading(const wxString& name)
    {
        auto* title = new wxStaticText(this, wxID_ANY, name);
        title->SetFont(title->GetFont().Bold());
        content->Add(title, 0, wxEXPAND | wxTOP | wxBOTTOM, FromDIP(6));
    }

public:
    explicit MuncherReview(wxWindow* parent)
        : wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL),
          content(new wxBoxSizer(wxVERTICAL))
    {
        SetSizer(content);
        SetScrollRate(0, FromDIP(12));
        SetMinSize(FromDIP(wxSize(220, 150)));
    }

    void Clear()
    {
        signature.clear();
        filaments.clear();
        groups.clear();
        supports = nullptr;
        content->Clear(true);
        Scroll(0, 0);
        Layout();
        FitInside();
    }

    void Load(const Json& report)
    {
        Clear();
        signature = report.at("signature").get<std::string>();
        heading(_("Plates"));
        for (const auto& plate : report.at("plates")) {
            const int count = plate.at("objects").get<int>();
            auto name = str(plate.at("name"));
            if (!name.empty()) name.Prepend("  ");
            auto label = wxString::Format(_("Plate %d"), plate.at("id").get<int>()) + name +
                wxString::Format(count == 1 ? _("  ·  %d object") : _("  ·  %d objects"), count);
            auto* row = new wxBoxSizer(wxHORIZONTAL);
            if (plate.contains("pixels")) {
                const auto pixels = wxBase64Decode(str(plate.at("pixels")));
                if (pixels.GetDataLen() == 64 * 64 * 3) {
                    wxImage image(64, 64);
                    std::memcpy(image.GetData(), pixels.GetData(), pixels.GetDataLen());
                    row->Add(new wxStaticBitmap(this, wxID_ANY, wxBitmap(image)), 0, wxRIGHT, FromDIP(8));
                }
            }
            row->Add(new wxStaticText(this, wxID_ANY, label, wxDefaultPosition, wxDefaultSize,
                wxST_ELLIPSIZE_END), 1, wxALIGN_CENTER_VERTICAL);
            content->Add(row, 0, wxEXPAND | wxBOTTOM, FromDIP(3));
        }

        heading(_("Colors and filaments"));
        wxArrayString profiles;
        for (const auto& p : report.at("profiles")) {
            auto name = str(p.at("name"));
            if (name.empty()) name = str(p.at("type"));
            if (p.at("n").is_number_integer())
                name = wxString::Format(_("Slot %d  ·  "), p.at("n").get<int>()) + name;
            profiles.Add(name);
        }
        for (const auto& slot : report.at("files").at(0).at("slots")) {
            if (slot.at("src").empty()) continue;
            auto* row = new wxBoxSizer(wxHORIZONTAL);
            auto* color = new wxColourPickerCtrl(this, wxID_ANY, wxColour(str(slot.at("color"))));
            row->Add(color, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
            const auto description = str(slot.at("name")) + "  " + str(slot.at("type"));
            auto* material = new wxStaticText(this, wxID_ANY, description, wxDefaultPosition,
                                               FromDIP(wxSize(115, -1)), wxST_ELLIPSIZE_END);
            material->SetToolTip(str(slot.at("preset")));
            row->Add(material, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
            auto* profile = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, profiles);
            profile->SetMinSize(FromDIP(wxSize(80, -1)));
            profile->SetSelection(slot.at("base").get<int>());
            row->Add(profile, 1, wxALIGN_CENTER_VERTICAL);
            content->Add(row, 0, wxEXPAND | wxBOTTOM, FromDIP(4));
            filaments.push_back({profile, color});
        }

        const auto& author = report.at("author");
        if (author.is_object() || report.at("supports").is_object()) heading(_("Before converting"));
        if (author.is_object()) {
            for (const auto& group : author.at("groups")) {
                auto id = group.at("id").get<std::string>();
                wxString label;
                if (id == "quality") label = _("Keep the author's quality settings");
                else if (id == "strength") label = _("Keep the author's strength settings");
                else if (id == "speed") label = _("Keep the author's speeds");
                else continue;
                auto* box = new wxCheckBox(this, wxID_ANY, label);
                box->SetToolTip(str(group.at("text")));
                content->Add(box, 0, wxBOTTOM, FromDIP(3));
                groups.emplace_back(id, box);
            }
        }
        if (report.at("supports").is_object()) {
            supports = new wxCheckBox(this, wxID_ANY, _("Keep the author's supports"));
            content->Add(supports, 0, wxBOTTOM, FromDIP(3));
        }
        for (const auto& warning : report.at("warnings")) {
            auto* text = new wxStaticText(this, wxID_ANY, str(warning));
            text->Wrap(std::max(FromDIP(180), GetClientSize().x - FromDIP(25)));
            content->Add(text, 0, wxTOP, FromDIP(4));
        }
        Layout();
        FitInside();
    }

    Json Options() const
    {
        Json options = {{"signature", signature}, {"slots", Json::array()},
                        {"author", Json::array()}, {"supports", supports && supports->GetValue()}};
        for (const auto& f : filaments)
            options["slots"].push_back({{"base", f.profile->GetSelection()},
                {"color", f.color->GetColour().GetAsString(wxC2S_HTML_SYNTAX).ToStdString()}});
        for (const auto& g : groups)
            if (g.second->GetValue()) options["author"].push_back(g.first);
        return options;
    }
};

}} // namespace Slic3r::GUI

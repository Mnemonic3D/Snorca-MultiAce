#pragma once

#include "MuncherHero.hpp"
#include "MuncherPicker.hpp"
#include "MuncherReview.hpp"
#include "../MuncherTargets.hpp"
#ifdef __WXMSW__
#include "MuncherWindowsProcess.hpp"
#else
#include <gio/gio.h>
#endif
#include <wx/file.h>
#include <set>
#include <wx/choice.h>
#include <wx/clipbrd.h>
#include <wx/scrolwin.h>
#include <wx/weakref.h>

namespace Slic3r::GUI {

class MuncherPanel final : public wxScrolledWindow {
public:
    MuncherPanel(wxWindow *parent, wxString converter, std::function<void(const wxString &)> open)
        : wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxTAB_TRAVERSAL),
          m_converter(std::move(converter)), m_open(std::move(open))
    {
        SetScrollRate(0, FromDIP(10));
        const int gap = FromDIP(12);
        auto *layout = new wxBoxSizer(wxVERTICAL);
        // Limit line length on wide screens and let all form controls shrink with the viewport.
        m_body = new wxPanel(this);
        auto *body = new wxBoxSizer(wxVERTICAL);
        m_hero = new MuncherHero(m_body, wxFileName(m_converter).GetPath());
        body->Add(m_hero, 0, wxEXPAND | wxBOTTOM, gap);

        auto add_label = [&](const wxString &text) {
            auto *label = new wxStaticText(m_body, wxID_ANY, text);
            auto font = label->GetFont();
            font.SetWeight(wxFONTWEIGHT_BOLD);
            label->SetFont(font);
            // wxGTK can round the bold label allocation down at fractional text sizes.
            const int line_height = std::max(label->GetCharHeight(), label->GetTextExtent(text).GetHeight());
            label->SetMinSize(wxSize(-1, line_height + FromDIP(4)));
            body->Add(label, 0, wxEXPAND | wxTOP | wxBOTTOM, FromDIP(5));
        };
        const wxString format = _L("3MF project files") + "|*.3mf;*.3MF";
        add_label(_L("Source 3MF"));
        m_source = new wxFilePickerCtrl(m_body, wxID_ANY, "", _L("Choose a 3MF project"), format,
            wxDefaultPosition, wxDefaultSize, wxFLP_OPEN | wxFLP_FILE_MUST_EXIST | wxFLP_USE_TEXTCTRL);
        m_source->SetName(_L("Source 3MF"));
        body->Add(m_source, 0, wxEXPAND | wxBOTTOM, gap);
        add_label(_L("Printer manufacturer"));
        m_vendor = new MuncherPicker(m_body, _L("Printer manufacturer"));
        RouteChoiceScroll(m_vendor);
        body->Add(m_vendor, 0, wxEXPAND | wxBOTTOM, gap);
        add_label(_L("Target printer"));
        m_target = new MuncherPicker(m_body, _L("Target printer"));
        RouteChoiceScroll(m_target);
        body->Add(m_target, 0, wxEXPAND | wxBOTTOM, gap);
        m_analyze = new wxButton(m_body, wxID_ANY, _L("Review colors and plates"));
        body->Add(m_analyze, 0, wxBOTTOM, gap);
        m_review = new MuncherReview(m_body);
        m_review->SetScrollRate(0, 0);
        m_review->ShowScrollbars(wxSHOW_SB_NEVER, wxSHOW_SB_NEVER);
        body->Add(m_review, 0, wxEXPAND | wxBOTTOM, gap);
        m_review->Hide();
        add_label(_L("Converted 3MF"));
        m_output = new wxFilePickerCtrl(m_body, wxID_ANY, "", _L("Save converted project"), format,
            wxDefaultPosition, wxDefaultSize, wxFLP_SAVE | wxFLP_USE_TEXTCTRL);
        m_output->SetName(_L("Converted 3MF"));
        body->Add(m_output, 0, wxEXPAND | wxBOTTOM, gap);
        m_convert = new wxButton(m_body, wxID_ANY, _L("Convert project"));
        body->Add(m_convert, 0, wxBOTTOM, gap);
        m_status = new wxStaticText(m_body, wxID_ANY, "");
        body->Add(m_status, 0, wxEXPAND | wxBOTTOM, gap);
        auto *actions = new wxBoxSizer(wxHORIZONTAL);
        m_reopen = new wxButton(m_body, wxID_ANY, _L("Open converted project"));
        m_copy = new wxButton(m_body, wxID_ANY, _L("Copy path"));
        actions->Add(m_reopen, 0, wxRIGHT, gap);
        actions->Add(m_copy);
        body->Add(actions);
        m_body->SetSizer(body);
        layout->Add(m_body, 0, wxALIGN_CENTER_HORIZONTAL | wxALL, gap);
        SetSizer(layout);
        Bind(wxEVT_SIZE, [this, gap](wxSizeEvent &event) {
            const int width = std::clamp(GetClientSize().x - 2 * gap, 1, FromDIP(820));
            m_body->SetMinSize(wxSize(width, -1));
            m_body->SetMaxSize(wxSize(width, -1));
            event.Skip();
        });
        m_source->Bind(wxEVT_FILEPICKER_CHANGED, [this](wxFileDirPickerEvent &) {
            wxFileName input(m_source->GetPath());
            if (input.FileExists() && (m_output->GetPath().empty() || m_output->GetPath() == m_default_path)) {
                m_default_path = wxFileName(input.GetPath(), input.GetName() + " - Muncher.3mf").GetFullPath();
                m_output->SetPath(m_default_path);
            }
            ResetReview();
        });
        m_vendor->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
            ShowPrinterModels({});
            ResetReview();
        });
        m_target->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) { ResetReview(); });
        m_output->Bind(wxEVT_FILEPICKER_CHANGED, [this](wxFileDirPickerEvent &) { m_result.clear(); UpdateControls(); });
        m_analyze->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Run(false); });
        m_convert->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Run(true); });
        m_reopen->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { if (wxFileExists(m_result)) m_open(m_result); });
        m_copy->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
            if (wxTheClipboard->Open()) {
                bool copied = wxTheClipboard->SetData(new wxTextDataObject(m_result));
                wxTheClipboard->Close();
                if (copied) m_status->SetLabelText(_L("Converted project path copied."));
            }
        });
        Bind(wxEVT_SHOW, [this](wxShowEvent &e) {
            if (e.IsShown()) CallAfter([this] { PopulateTargets(); });
            e.Skip();
        });
        UpdateControls();
    }

private:
    void RouteChoiceScroll(wxChoice *choice)
    {
#ifdef __WXGTK__
        // GTK changes a closed combo's selection on wheel events. Forward those
        // events to the page while preserving native scrolling inside its popup.
        GtkWidget *widget = GTK_WIDGET(choice->GetHandle());
        if (!GTK_IS_COMBO_BOX(widget)) return;
        g_signal_connect(widget, "scroll-event", G_CALLBACK(+[](GtkWidget *combo, GdkEventScroll *event, gpointer owner) -> gboolean {
            gboolean open = FALSE;
            g_object_get(combo, "popup-shown", &open, nullptr);
            if (open) return FALSE;
            GtkWidget *scroll = GTK_WIDGET(static_cast<MuncherPanel *>(owner)->GetHandle());
            if (scroll != combo) gtk_widget_event(scroll, reinterpret_cast<GdkEvent *>(event));
            return TRUE;
        }), this);
#endif
    }

    struct Files {
        wxString setup = wxFileName::CreateTempFileName("snorca-muncher-");
        wxString options;
        ~Files() {
            if (!setup.empty()) wxRemoveFile(setup);
            if (!options.empty()) wxRemoveFile(options);
        }
    };
    struct Request {
        wxWeakRef<MuncherPanel> page;
        std::shared_ptr<Files> files;
        bool conversion;
        wxString output;
    };

    void PopulateTargets()
    {
        if (m_running) return;
        auto &bundle = *wxGetApp().preset_bundle;
        try {
            std::set<std::string> saved;
            for (const auto &preset : bundle.printers.get_presets())
                if (preset.is_user() && !preset.is_external && preset.printer_technology() == ptFFF)
                    saved.insert(preset.name);
            if (!m_targets.empty() && saved == m_saved_printers) return;

            const std::string previous = into_u8(m_target->GetStringSelection());
            const auto &active = bundle.printers.get_edited_preset().name;
            const auto &preferred = previous.empty() ? active : previous;
            m_targets = muncher_targets(bundle);
            m_saved_printers = std::move(saved);
            m_vendor->Clear();
            const wxString custom = _L("My Custom Printers");
            m_vendor->Append(custom);
            wxString selected_vendor;
            wxArrayString manufacturers;
            for (const auto &target : m_targets) {
                wxString vendor = VendorLabel(target);
                if (vendor != custom && manufacturers.Index(vendor) == wxNOT_FOUND) manufacturers.Add(vendor);
                if (target.name == preferred) selected_vendor = vendor;
            }
            std::sort(manufacturers.begin(), manufacturers.end(), [](const wxString &a, const wxString &b) {
                return a.CmpNoCase(b) < 0;
            });
            for (const auto &vendor : manufacturers) m_vendor->Append(vendor);
            if (!m_vendor->SetStringSelection(selected_vendor)) m_vendor->SetSelection(0);
            ShowPrinterModels(preferred);
            ResetReview();
        } catch (const std::exception &e) { m_status->SetLabelText(from_u8(e.what())); }
        UpdateControls();
    }

    wxString VendorLabel(const MuncherTarget &target) const
    {
        if (m_saved_printers.count(target.name)) return _L("My Custom Printers");
        if (target.vendor == "Custom") return _L("Generic firmware templates");
        if (target.vendor.empty()) return _L("Other printers");
        if (target.vendor == "BBL") return "Bambu Lab";
        return from_u8(target.vendor);
    }

    void ShowPrinterModels(const std::string &preferred)
    {
        m_target->Clear();
        m_visible_targets.clear();
        int selected = 0;
        for (size_t i = 0; i < m_targets.size(); ++i) {
            const auto &target = m_targets[i];
            if (VendorLabel(target) != m_vendor->GetStringSelection()) continue;
            int row = m_target->Append(from_u8(target.name));
            m_visible_targets.push_back(i);
            if (target.name == preferred) selected = row;
        }
        if (!m_visible_targets.empty()) m_target->SetSelection(selected);
        else if (m_vendor->GetStringSelection() == _L("My Custom Printers"))
            m_target->SetSelection(m_target->Append(_L("No saved printers")));
    }

    void ResetReview()
    {
        m_files.reset();
        m_result.clear();
        m_review->Clear();
        m_status->SetLabelText("");
        UpdateControls();
    }

    void UpdateControls()
    {
        m_source->Enable(!m_running);
        m_vendor->Enable(!m_running);
        m_target->Enable(!m_running && !m_visible_targets.empty());
        m_review->Enable(!m_running);
        m_output->Enable(!m_running);
        m_analyze->Enable(!m_running && !m_visible_targets.empty() && m_target->GetSelection() != wxNOT_FOUND && wxFileExists(m_source->GetPath()));
        m_review->Show(bool(m_files));
        m_convert->Enable(!m_running && bool(m_files) && !m_output->GetPath().empty());
        m_copy->Show(!m_result.empty());
        m_reopen->Show(!m_result.empty());
        m_body->Layout();
        Layout();
        FitInside();
    }

    void Run(bool conversion)
    {
        if (m_running || m_visible_targets.empty() || m_target->GetSelection() == wxNOT_FOUND || (conversion && !m_files)) return;
        const wxString input = m_source->GetPath(), output = m_output->GetPath();
        if (conversion && wxFileName(input).SameAs(wxFileName(output))) {
            m_status->SetLabelText(_L("Choose a destination different from the source project."));
            return;
        }
        if (conversion && wxFileExists(output)) {
            m_status->SetLabelText(_L("Choose a new output filename. This project already exists."));
            return;
        }
        std::shared_ptr<Files> files;
        std::vector<std::string> args{into_u8(m_converter)};
        try {
            if (conversion) {
                files = m_files;
                if (files->options.empty()) files->options = wxFileName::CreateTempFileName("snorca-muncher-options-");
                const auto options = m_review->Options().dump();
                wxFile file(files->options, wxFile::write);
                if (!file.IsOpened() || file.Write(options.data(), options.size()) != options.size() || !file.Close())
                    throw std::runtime_error("Could not save the color and plate settings.");
                args.insert(args.end(), {"--review-settings", into_u8(input), into_u8(files->setup), into_u8(output), into_u8(files->options)});
            } else {
                ResetReview();
                files = std::make_shared<Files>();
                if (files->setup.empty()) throw std::runtime_error("Could not create a temporary printer setup.");
                muncher_target_config(*wxGetApp().preset_bundle, m_targets.at(m_visible_targets.at(m_target->GetSelection()))).save_to_json(
                    into_u8(files->setup), "project_settings", "project", Snapmaker_VERSION);
                args.insert(args.end(), {"--analyze-settings", into_u8(input), into_u8(files->setup)});
            }
        } catch (const std::exception &e) { m_status->SetLabelText(from_u8(e.what())); return; }
#ifdef __WXMSW__
        auto request = std::make_shared<Request>(Request{this, files, conversion, output});
        if (!MuncherWindowsProcess::Start(args,
            [request](bool success, const std::string &out, const std::string &err) {
                if (auto *page = request->page.get()) page->Finish(*request, success, out.c_str(), err.c_str());
            })) {
            m_status->SetLabelText(_L("Could not start the bundled Munch-3MF converter."));
            return;
        }
#else
        std::vector<const char *> argv;
        for (const auto &arg : args) argv.push_back(arg.c_str());
        argv.push_back(nullptr);
        GError *error = nullptr;
        auto flags = GSubprocessFlags(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE);
        GSubprocess *process = g_subprocess_newv(argv.data(), flags, &error);
        if (!process) {
            m_status->SetLabelText(from_u8(error->message));
            g_error_free(error);
            return;
        }
#endif
        m_result.clear();
        m_running = true;
        m_hero->SetConverting(conversion);
        m_status->SetLabelText(conversion ? _L("Converting project…") : _L("Reading colors and plates…"));
        UpdateControls();
        if (conversion) Scroll(0, 0);
#ifndef __WXMSW__
        auto *request = new Request{this, files, conversion, output};
        g_subprocess_communicate_utf8_async(process, nullptr, nullptr, [](GObject *obj, GAsyncResult *res, gpointer data) {
            std::unique_ptr<Request> request(static_cast<Request *>(data));
            gchar *out = nullptr, *err = nullptr;
            GError *error = nullptr;
            auto *process = G_SUBPROCESS(obj);
            bool success = g_subprocess_communicate_utf8_finish(process, res, &out, &err, &error) &&
                           g_subprocess_get_successful(process);
            if (auto *page = request->page.get()) {
                page->Finish(*request, success, out ? out : "", error ? error->message : (err ? err : ""));
            }
            if (error) g_error_free(error);
            g_free(out);
            g_free(err);
        }, request);
        g_object_unref(process);
#endif
    }

    void Finish(const Request &request, bool success, const char *out, const char *err)
    {
        m_running = false;
        m_hero->SetConverting(false);
        try {
            if (!success) throw std::runtime_error(*err ? err : "The converter could not complete this project.");
            if (request.conversion) {
                if (!wxFileExists(request.output)) throw std::runtime_error("The converter produced no project.");
                m_result = request.output;
                m_status->SetLabelText(_L("Project ready. Review filament assignments before printing."));
            } else {
                m_review->Load(nlohmann::json::parse(out));
                // The page owns vertical scrolling, including long multi-plate reviews.
                m_review->SetMinSize(wxSize(-1, m_review->GetSizer()->CalcMin().y));
                for (auto *child : m_review->GetChildren())
                    if (auto *choice = dynamic_cast<wxChoice *>(child)) RouteChoiceScroll(choice);
                m_body->InvalidateBestSize();
                m_files = request.files;
                m_status->SetLabelText("");
            }
        } catch (const std::exception &e) {
            m_status->SetLabelText(from_u8(e.what()).Strip(wxString::both).Left(400));
            m_status->Wrap(std::max(FromDIP(160), m_body->GetClientSize().x));
        }
        UpdateControls();
        if (request.conversion) Scroll(0, GetScrollRange(wxVERTICAL));
    }

    wxString m_converter, m_default_path, m_result;
    std::function<void(const wxString &)> m_open;
    std::vector<MuncherTarget> m_targets;
    std::set<std::string> m_saved_printers;
    std::shared_ptr<Files> m_files;
    wxPanel *m_body;
    MuncherHero *m_hero;
    wxFilePickerCtrl *m_source, *m_output;
    MuncherPicker *m_vendor, *m_target;
    std::vector<size_t> m_visible_targets;
    wxButton *m_analyze, *m_convert, *m_reopen, *m_copy;
    MuncherReview *m_review;
    wxStaticText *m_status;
    bool m_running = false;
};

} // namespace Slic3r::GUI

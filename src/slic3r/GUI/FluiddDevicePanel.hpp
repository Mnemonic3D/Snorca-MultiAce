// Optional printer-hosted UI. It never receives the Snapmaker JS bridge or API key.
#pragma once

#include <wx/button.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textdlg.h>
#include <wx/timer.h>
#include <wx/uri.h>
#include <wx/webview.h>

#include "libslic3r/AppConfig.hpp"
#include "libslic3r/PresetBundle.hpp"

namespace Slic3r::GUI {
namespace {

class FluiddDevicePanel final : public wxPanel {
public:
    FluiddDevicePanel(wxWindow* parent, wxWebView* snapmaker)
        : wxPanel(parent), m_snapmaker(snapmaker), m_refresh(this)
    {
        auto* layout = new wxBoxSizer(wxVERTICAL);
        auto* buttons = new wxBoxSizer(wxHORIZONTAL);
        m_vendor = new wxButton(this, wxID_ANY, "Snapmaker");
        m_fluidd = new wxButton(this, wxID_ANY, "Fluidd");
        m_multiace = new wxButton(this, wxID_ANY, "MultiACE");
        m_address = new wxButton(this, wxID_ANY, _L("Fluidd address…"));
        m_status = new wxStaticText(this, wxID_ANY, wxEmptyString);
        const int margin = FromDIP(6);
        for (auto* button : {m_vendor, m_fluidd, m_multiace, m_address})
            buttons->Add(button, 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, margin);
        layout->Add(buttons, 0, wxEXPAND | wxALL, margin);
        layout->Add(m_status, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, margin);
        m_status->Hide();
        SetSizer(layout);

        m_vendor->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { if (refresh_identity()) select_view(View::Snapmaker); });
        m_fluidd->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            if (refresh_identity() && !m_serial.empty()) {
                if (saved_url().empty()) edit_address();
                else select_view(View::Fluidd);
            }
        });
        m_multiace->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            if (refresh_identity() && !m_serial.empty())
                select_view(View::MultiACE);
        });
        m_address->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { edit_address(); });
        Bind(wxEVT_TIMER, [this](wxTimerEvent&) { refresh_identity(); }, m_refresh.GetId());
        m_refresh.Start(400);
        Hide();
    }

private:
    // Reparse each candidate and compare normalized origins; no credentials in URLs.
    static wxString origin(const wxString& address)
    {
        if (address.empty() || address.find_first_of("\\ \t\r\n") != wxString::npos)
            return {};
        wxURI uri;
        if (!uri.Create(address) || !uri.HasServer() || uri.GetServer().empty() ||
            uri.HasUserInfo())
            return {};
        const wxString scheme = uri.GetScheme().Lower();
        if (scheme != "http" && scheme != "https")
            return {};
        wxString port = uri.GetPort();
        if (!port.empty()) {
            unsigned long value;
            if (!port.ToULong(&value) || value == 0 || value > 65535)
                return {};
            port = wxString::Format("%lu", value);
        } else {
            port = scheme == "https" ? "443" : "80";
        }
        return scheme + "://" + uri.GetServer().Lower() + "|" + port;
    }

    static constexpr const char* url_section = "fluidd_device_urls";
    static constexpr const char* choice_section = "fluidd_device_enabled";

    wxString saved_url() const
    {
        return wxString::FromUTF8(wxGetApp().app_config->get(url_section, m_serial));
    }

    void edit_address()
    {
        if (!refresh_identity() || m_serial.empty())
            return;
        const std::string serial = m_serial;
        wxTextEntryDialog dialog(this,
            _L("Paste the local Fluidd dashboard address you use in your browser, including http:// or https://. This will not change where Snorca sends prints."),
            _L("Fluidd address"), saved_url());
        if (dialog.ShowModal() != wxID_OK)
            return;
        if (!refresh_identity() || m_serial != serial)
            return;
        wxString address = dialog.GetValue();
        address.Trim(true).Trim(false);
        if (origin(address).empty()) {
            wxMessageBox(_L("Enter an HTTP or HTTPS dashboard address without a username or password in the URL."),
                         _L("Invalid Fluidd address"), wxOK | wxICON_WARNING, this);
            return;
        }
        // Do not store a token in the URL's query; logins belong in Fluidd itself.
        if (wxURI(address).HasQuery()) {
            wxMessageBox(_L("Use the Fluidd dashboard address without a query string."),
                         _L("Invalid Fluidd address"), wxOK | wxICON_WARNING, this);
            return;
        }
        wxGetApp().app_config->set(url_section, m_serial, address.ToStdString());
        select_view(View::Fluidd);
    }

    bool refresh_identity()
    {
        auto* bundle = wxGetApp().preset_bundle;
        bool is_u1 = false;
        std::string expected_host;
        if (bundle != nullptr) {
            const auto& cfg = bundle->printers.get_edited_preset().config;
            if (const auto* model = cfg.option<ConfigOptionString>("printer_model")) {
                const auto name = wxString::FromUTF8(model->value).Lower();
                is_u1 = name.Contains("snapmaker") && name.Contains("u1");
                if (is_u1 && !bundle->printers.get_selected_preset_name().empty()) {
                    const auto& selected = bundle->printers.get_selected_preset().config;
                    if (const auto* host = selected.option<ConfigOptionString>("mms_host"))
                        expected_host = host->value;
                }
            }
        }
        std::string serial = is_u1 ? wxGetApp().gateway_serial_number() : std::string{};
        wxString lan_host = serial.empty() ? wxString() : wxString::FromUTF8(wxGetApp().gateway_lan_address());
        if (!serial.empty() && !expected_host.empty()) {
            // During a preset change the gateway can still report the old serial.
            // Suppress the old view until the connected LAN host matches the new preset.
            wxString wanted = wxString::FromUTF8(expected_host);
            if (!wanted.Contains("://")) wanted.Prepend("http://");
            if (lan_host.empty() || wxURI(wanted).GetServer().CmpNoCase(lan_host) != 0)
                serial.clear();
        }
        if (serial.empty())
            lan_host.clear();
        if (is_u1 == m_is_u1 && serial == m_serial && lan_host == m_lan_host)
            return is_u1;
        m_is_u1 = is_u1;
        m_serial = std::move(serial);
        m_lan_host = lan_host;
        choose_view(View::Snapmaker);
        clear_hosted(m_dashboard);
        clear_hosted(m_ace);
        Show(is_u1);
        m_fluidd->Enable(!m_serial.empty());
        m_address->Enable(!m_serial.empty());
        m_multiace->Enable(!multiace_url().empty());
        if (!m_serial.empty()) {
            const auto choice = wxGetApp().app_config->get(choice_section, m_serial);
            if (choice == "fluidd") open_hosted(View::Fluidd);
            if (choice == "multiace") open_hosted(View::MultiACE);
        }
        GetParent()->Layout();
        return is_u1;
    }

    enum class View { Snapmaker, Fluidd, MultiACE };
    struct HostedPage {
        wxWebView* web = nullptr;
        wxString address;
        wxString allowed_origin;
        wxString status;
    };

    wxString multiace_url() const
    {
        if (m_serial.empty() || m_lan_host.empty() ||
            m_lan_host.find_first_of("/?#@\\ \t\r\n") != wxString::npos)
            return {};
        // The gateway yields a bare LAN host. IPv6 literals need brackets in URLs.
        wxString host = m_lan_host;
        if (host.Contains(":") && !host.StartsWith("["))
            host = "[" + host + "]";
        const wxString address = "http://" + host + "/multiace/";
        return origin(address).empty() ? wxString() : address;
    }

    void clear_hosted(HostedPage& page)
    {
        page.allowed_origin.clear();
        page.address.clear();
        page.status.clear();
        if (page.web) {
            page.web->Stop();
            page.web->LoadURL("about:blank");
        }
    }

    void select_view(View view)
    {
        if (m_serial.empty()) return;
        if (view == View::Snapmaker)
            choose_view(view);
        else if (!open_hosted(view))
            return;
        const char* choice = view == View::Snapmaker ? "snapmaker" :
                             view == View::Fluidd ? "fluidd" : "multiace";
        wxGetApp().app_config->set(choice_section, m_serial, std::string(choice));
    }

    bool open_hosted(View view)
    {
        const bool fluidd = view == View::Fluidd;
        HostedPage& page = fluidd ? m_dashboard : m_ace;
        const wxString address = fluidd ? saved_url() : multiace_url();
        const wxString next_origin = origin(address);
        if (next_origin.empty()) return false;
        const wxString name = fluidd ? "Fluidd" : "MultiACE";
        if (!page.web) {
#if wxUSE_WEBVIEW_EDGE
            page.web = wxWebView::New(this, wxID_ANY, "about:blank", wxDefaultPosition,
                                      wxDefaultSize, wxWebViewBackendEdge);
#else
            page.web = wxWebView::New(this, wxID_ANY, "about:blank");
#endif
            if (!page.web) {
                show_status(wxString::Format(_L("%s could not open because the embedded browser is unavailable."), name));
                return false;
            }
            page.web->EnableAccessToDevTools(false);
            if (view == View::MultiACE) {
                // GTK paints native select surfaces according to the OS shade unless
                // the page opts in. Keep the upstream native arrow and option list.
                page.web->AddUserScript(R"SNORCA((() => {
    if (window.top !== window || !/^\/multiace\/?$/.test(location.pathname)) return;
    function addStyle() {
        if (document.getElementById('snorca-multiace-select-style')) return;
        const style = document.createElement('style');
        style.id = 'snorca-multiace-select-style';
        style.textContent = `
            html:not([data-shade="light"]) select { color-scheme: dark; }
            html[data-shade="light"] select { color-scheme: light; }
            html[data-theme="new"] header select.lang-select { color: var(--fg); }
            html[data-theme="new"] .snapshot-row select { padding-block: 0; }
        `;
        document.head.appendChild(style);
    }
    if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', addStyle, { once: true });
    else addStyle();
})();)SNORCA", wxWEBVIEW_INJECT_AT_DOCUMENT_START);
            }
            page.web->Bind(wxEVT_WEBVIEW_NAVIGATING, [this, &page, view, name](wxWebViewEvent& event) {
                if (event.GetURL() == "about:blank") return;
                if (page.allowed_origin.empty() || origin(event.GetURL()) != page.allowed_origin) {
                    event.Veto();
                    if (view == m_selected)
                        show_status(wxString::Format(_L("%s tried to open a different site."), name));
                }
            });
            page.web->Bind(wxEVT_WEBVIEW_NEWWINDOW, [](wxWebViewEvent& event) { event.Veto(); });
            page.web->Bind(wxEVT_WEBVIEW_LOADED, [this, &page, view](wxWebViewEvent& event) {
                if (page.allowed_origin.empty() || origin(event.GetURL()) != page.allowed_origin) return;
                page.status.clear();
                if (view == m_selected) show_status(wxEmptyString);
            });
            page.web->Bind(wxEVT_WEBVIEW_ERROR, [this, &page, view, name](wxWebViewEvent& event) {
                if (page.allowed_origin.empty() || origin(event.GetURL()) != page.allowed_origin ||
                    event.GetInt() == wxWEBVIEW_NAV_ERR_USER_CANCELLED) return;
                page.address.clear(); // reselecting this view retries a failed load
                page.status = wxString::Format(_L("Can't reach %s. Check the printer connection and select the tab to retry."), name);
                if (view == m_selected) show_status(page.status);
            });
            GetSizer()->Add(page.web, 1, wxEXPAND);
        }
        choose_view(view);
        if (page.address != address) {
            page.allowed_origin = next_origin;
            page.address = address;
            page.status = wxString::Format(_L("Opening %s…"), name);
            page.web->LoadURL(address);
        }
        show_status(page.status);
        return true;
    }

    void show_status(const wxString& message)
    {
        m_status->SetLabel(message);
        m_status->Show(!message.empty());
        Layout();
        GetParent()->Layout();
    }

    void choose_view(View view)
    {
        m_selected = view;
        m_vendor->SetLabel(view == View::Snapmaker ? "● Snapmaker" : "Snapmaker");
        m_fluidd->SetLabel(view == View::Fluidd ? "● Fluidd" : "Fluidd");
        m_multiace->SetLabel(view == View::MultiACE ? "● MultiACE" : "MultiACE");
        m_status->Hide();
        if (m_dashboard.web) m_dashboard.web->Show(view == View::Fluidd);
        if (m_ace.web) m_ace.web->Show(view == View::MultiACE);
        m_snapmaker->Show(view == View::Snapmaker);
        if (auto* sizer = GetContainingSizer())
            sizer->GetItem(this)->SetProportion(view == View::Snapmaker ? 0 : 1);
        Layout();
        GetParent()->Layout();
    }

    wxWebView* m_snapmaker;
    HostedPage m_dashboard;
    HostedPage m_ace;
    wxTimer m_refresh;
    wxButton* m_vendor;
    wxButton* m_fluidd;
    wxButton* m_multiace;
    wxButton* m_address;
    wxStaticText* m_status;
    std::string m_serial;
    wxString m_lan_host;
    View m_selected = View::Snapmaker;
    bool m_is_u1 = false;
};

} // namespace
} // namespace Slic3r::GUI

// Optional printer-hosted UI. It never receives the Snapmaker JS bridge or API key.
#pragma once

#include <wx/button.h>
#include <wx/base64.h>
#include <wx/image.h>
#include <wx/imagjpeg.h>
#include <wx/imagpng.h>
#include <wx/mstream.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/timer.h>
#include <wx/uri.h>
#include <wx/webview.h>
#include <wx/filesys.h>
#include <wx/filename.h>
#include <wx/msgdlg.h>
#include <wx/file.h>
#include <wx/filedlg.h>
#include <wx/choicdlg.h>
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include "SnorcaDeviceCanvasData.hpp"
#include "SnorcaDirectFilament.hpp"
#include "SnorcaDeviceMonitoring.hpp"
#include "Widgets/WebView.hpp"
#include "slic3r/Utils/Http.hpp"
#include "slic3r/Utils/SnorcaInventoryHttp.hpp"
#include "libslic3r/LocalesUtils.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/libslic3r.h"

#include "SnorcaPresetConnection.hpp"
#include "slic3r/Utils/SnorcaFilamentSync.hpp"
#include "libslic3r/AppConfig.hpp"
#include "libslic3r/AppConfigChecksum.hpp"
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
        m_canvas_button = new wxButton(this, wxID_ANY, "Device Canvas");
        m_vendor = new wxButton(this, wxID_ANY, "Snapmaker");
        m_fluidd = new wxButton(this, wxID_ANY, "Fluidd");
        m_assign_profile = new wxButton(this,wxID_ANY,_L("Assign filament profile"));m_assign_profile->Hide();
        m_status = new wxStaticText(this, wxID_ANY, wxEmptyString);
        const int margin = FromDIP(6);
        for (auto* button : {m_canvas_button, m_fluidd, m_vendor,m_assign_profile})
            buttons->Add(button, 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, margin);
        layout->Add(buttons, 0, wxEXPAND | wxALL, margin);
        layout->Add(m_status, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, margin);
        m_status->Hide();
        // Keep a stable native surface while identity and the local Canvas
        // are being prepared. Never expose the unrelated vendor page or an
        // about:blank WebKit surface during a MultiACE default transition.
        m_waiting = new wxPanel(this, wxID_ANY);
        m_waiting->SetBackgroundColour(wxColour(200,202,199));
        auto* wait_layout = new wxBoxSizer(wxVERTICAL);
        m_wait_label = new wxStaticText(m_waiting,wxID_ANY,_L("Connecting to the selected printer…"));
        m_wait_label->SetForegroundColour(wxColour(37,39,36));
        wait_layout->AddStretchSpacer(1);
        wait_layout->Add(m_wait_label,0,wxALIGN_CENTER|wxALL,FromDIP(16));
        wait_layout->AddStretchSpacer(1);
        m_waiting->SetSizer(wait_layout);
        layout->Add(m_waiting,1,wxEXPAND);m_waiting->Hide();
        SetSizer(layout);

        m_canvas_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { if (refresh_identity() && !m_serial.empty()) select_view(View::Canvas); });
        m_vendor->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { if (refresh_identity()) { if(m_serial.empty()){m_user_selected=true;choose_view(View::Snapmaker);}else select_view(View::Snapmaker); } });
        m_fluidd->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            if (refresh_identity() && !m_serial.empty())
                select_view(View::Fluidd);
        });
        m_assign_profile->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){if(refresh_identity()&&m_selected==View::MultiACE)choose_hosted_profile();});
        Bind(wxEVT_TIMER, [this](wxTimerEvent&) { refresh_identity(); sync_canvas_theme(); tick_canvas(); tick_monitoring(); }, m_refresh.GetId());
        m_refresh.Start(400);
        m_canvas_button->Hide();
        Hide();
    }

    ~FluiddDevicePanel() override { m_refresh.Stop(); ++*m_generation; ++*m_monitor_generation; }
    bool show_confirmed_print(const std::string& host)
    {
        if (!refresh_identity() || m_serial.empty()) return false;
        try {
            if (SnorcaFilamentSync::printer_address(host) != std::string(m_lan_host.ToUTF8())) return false;
        } catch (const std::invalid_argument&) { return false; }
        // The upload path already matched this specific print's confirmed identity.
        m_canvas_capable = true;
        if (!open_canvas()) return false;
        m_user_selected = true;
        m_next_poll = {};
        return true;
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

    static constexpr const char* choice_section = "snorca_device_canvas_view_v1";

    bool refresh_identity()
    {
        auto* bundle = wxGetApp().preset_bundle;
        bool is_u1 = false;
        bool multi_preset = false;
        if (bundle != nullptr) {
            const auto& cfg = bundle->printers.get_edited_preset().config;
            if (const auto* type = cfg.option<ConfigOptionEnum<PrintHostType>>("host_type"))
                multi_preset = type->value == htMultiACE;
            if (const auto* model = cfg.option<ConfigOptionString>("printer_model")) {
                const auto name = wxString::FromUTF8(model->value).Lower();
                is_u1 = name.Contains("snapmaker") && name.Contains("u1");
            }
        }
        const auto matched_host = is_u1 ? connected_selected_preset_address() : std::string{};
        std::string serial = matched_host.empty() ? std::string{} : wxGetApp().gateway_serial_number();
        const wxString lan_host = serial.empty() ? wxString{} : wxString::FromUTF8(matched_host);
        if (is_u1 == m_is_u1 && serial == m_serial && lan_host == m_lan_host && multi_preset == m_multi_preset)
            return is_u1;
        m_is_u1 = is_u1;
        m_multi_preset = multi_preset;
        m_canvas_capable = multi_preset;
        ++*m_generation;
        stop_monitoring();
        m_direct={}; m_direct_pending=false;
        m_last_state = Json(); m_telemetry = Json(); m_requested_edit = Json();m_profile_edit_pending=false;
        m_last_read = {}; m_next_poll = {}; m_probe_wait = {}; m_thumb_file.clear(); m_thumb_url.clear(); m_thumb_checked={};
        m_user_selected = false;
        m_serial = std::move(serial);
        m_lan_host = lan_host;
        m_canvas_presented=false;
        clear_hosted(m_dashboard);
        clear_hosted(m_ace);
        clear_canvas();
        Show(is_u1);
        m_canvas_button->Show(m_canvas_capable);
        m_canvas_button->Enable(!m_serial.empty());
        m_fluidd->Enable(!m_serial.empty());
        if (!is_u1) choose_view(View::Snapmaker);
        else if (m_serial.empty()) {
            choose_view(View::Canvas); // hold the U1 page until the matched identity resolves
        } else {
            const auto choice = wxGetApp().app_config->get(choice_section, m_serial);
            if (choice == "fluidd") { m_user_selected = true; if(!open_hosted(View::Fluidd))choose_view(View::Snapmaker); }
            else if (choice == "multiace") { m_user_selected = true; if(!open_hosted(View::MultiACE))choose_view(View::Snapmaker); }
            else if (choice == "snapmaker") {m_user_selected = true;choose_view(View::Snapmaker);}
            else if (m_canvas_capable) { choose_view(View::Canvas);open_canvas(); }
            else choose_view(View::Canvas); // confirm ACE capability before exposing the stock page
        }
        GetParent()->Layout();
        return is_u1;
    }

    enum class View { Canvas, Snapmaker, Fluidd, MultiACE };
    using Json = DeviceCanvasData::Json;
    using Clock = std::chrono::steady_clock;
    struct CanvasReply { unsigned generation=0; DirectFilament::Snapshot direct; bool direct_edit=false,direct_sent=false; Json state, telemetry, profile_binding; bool edited=false; bool edit_ok=false; bool weight_edit=false; bool profile_edit=false; bool profile_provider_unreachable=false; bool dryer_edit=false; bool dryer_sent=false; std::string thumb_file,thumb_url; Clock::time_point thumb_checked{},sample_start{}; };
    struct HostedPage {
        wxWebView* web = nullptr;
        wxString address;
        wxString allowed_origin;
        wxString status;
    };

    void clear_hosted(HostedPage& page)
    {
        auto* old = page.web;
        page = HostedPage{};
        if (old) {
            GetSizer()->Detach(old);
            old->Hide();
            old->Stop();
            old->Destroy();
        }
    }

    void select_view(View view)
    {
        if (m_serial.empty()) return;
        if (view == View::Snapmaker)
            choose_view(view);
        else if (view == View::Canvas) { if (!open_canvas()) return; }
        else if (!open_hosted(view))
            return;
        m_user_selected = true;
        const char* choice = view == View::Canvas ? "canvas" : view == View::Snapmaker ? "snapmaker" :
                             view == View::Fluidd ? "fluidd" : "multiace";
        wxGetApp().app_config->set(choice_section, m_serial, std::string(choice));
    }

    bool open_hosted(View view)
    {
        const bool fluidd = view == View::Fluidd;
        HostedPage& page = fluidd ? m_dashboard : m_ace;
        if (m_lan_host.empty()) return false;
        const wxString address = "http://" + m_lan_host + (fluidd ? "/" : "/multiace/");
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
                if (event.GetEventObject() != page.web) { event.Veto(); return; }
                if (event.GetURL() == "about:blank") return;
                if (page.allowed_origin.empty() || origin(event.GetURL()) != page.allowed_origin) {
                    event.Veto();
                    if (view == m_selected)
                        show_status(wxString::Format(_L("%s tried to open a different site."), name));
                }
            });
            page.web->Bind(wxEVT_WEBVIEW_NEWWINDOW, [](wxWebViewEvent& event) { event.Veto(); });
            page.web->Bind(wxEVT_WEBVIEW_LOADED, [this, &page, view](wxWebViewEvent& event) {
                if (event.GetEventObject() != page.web || page.allowed_origin.empty() || origin(event.GetURL()) != page.allowed_origin) return;
                page.status.clear();
                if (view == m_selected) show_status(wxEmptyString);
            });
            page.web->Bind(wxEVT_WEBVIEW_ERROR, [this, &page, view, name](wxWebViewEvent& event) {
                if (event.GetEventObject() != page.web || page.allowed_origin.empty() || origin(event.GetURL()) != page.allowed_origin ||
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

    static Json request_json(const std::string& host, const std::string& key, const char* endpoint, const Json& body=Json(),int timeout=4)
    {
        Json result;
        // Only fixed local API endpoints; never a URL, script, or token supplied by the web surface.
        try {
            std::unique_lock<std::mutex> inventory_lock(SnorcaInventoryHttp::read_mutex(),std::defer_lock);
            if(body.is_null() && std::string(endpoint)=="/multiace/api/state")inventory_lock.lock();
            auto http = body.is_null() ? Http::get(host + endpoint) : Http::post(host + endpoint);
            http.direct_no_redirects().timeout_connect(2).timeout_max(timeout).size_limit(1024*1024);
            if (!key.empty()) http.header("X-Api-Key", key);
            if (!body.is_null()) http.header("Content-Type", "application/json").set_post_body(body.dump());
            http.on_complete([&](std::string data,unsigned status){ if(status>=200 && status<300) result=Json::parse(data,nullptr,false); });
            http.on_error([](std::string,std::string,unsigned){}).perform_sync();
        } catch (...) { return Json(); }
        return result.is_discarded() ? Json() : result;
    }

    struct MonitorFrame {
        DeviceMonitoring::Availability capability = DeviceMonitoring::Availability::Unknown;
        std::string image;
    };
    struct MonitorReply {
        unsigned generation = 0;
        Clock::time_point checked{};
        MonitorFrame camera, display;
    };

    static std::string monitor_frame(const std::string& host, const char* endpoint)
    {
        using namespace DeviceMonitoring;
        std::string data;
        auto http = Http::get(host + endpoint);
        http.direct_no_redirects().timeout_connect(1).timeout_max(2).size_limit(max_frame_bytes);
        http.on_complete([&](std::string bytes, unsigned status) {
            if (status == 200) data = std::move(bytes);
        });
        http.on_error([](std::string,std::string,unsigned){}).perform_sync();

        const auto type = raster(data);
        if (type == Raster::Invalid) return {};
        wxMemoryInputStream input(data.data(), data.size());
        wxImage image;
        // Re-encode decoded raster pixels so the page receives no metadata,
        // foreign content, response MIME type, or provider-supplied URL.
        std::unique_ptr<wxImageHandler> handler;
#if wxUSE_LIBPNG
        if (type == Raster::PNG) handler = std::make_unique<wxPNGHandler>();
#endif
#if wxUSE_LIBJPEG
        if (type == Raster::JPEG) handler = std::make_unique<wxJPEGHandler>();
#endif
        if (!handler || !handler->LoadFile(&image, input, false) || !image.IsOk() ||
            !bounded_dimensions(image.GetWidth(), image.GetHeight())) return {};
        const double scale = std::min({1.0, 1024.0 / image.GetWidth(), 768.0 / image.GetHeight()});
        if (scale < 1.0)
            image.Rescale(std::max(1, int(image.GetWidth() * scale)), std::max(1, int(image.GetHeight() * scale)));
        wxImage pixels(image.GetWidth(), image.GetHeight());
        if (!image.IsOk() || !pixels.IsOk()) return {};
        std::copy_n(image.GetData(), std::size_t(image.GetWidth()) * image.GetHeight() * 3, pixels.GetData());
        wxMemoryOutputStream output;
        if (!handler->SaveFile(&pixels, output, false) || output.GetSize() == 0 || output.GetSize() > 1024 * 1024) return {};
        std::string clean(output.GetSize(), '\0');
        output.CopyTo(clean.data(), clean.size());
        const char* prefix = type == Raster::PNG ? "data:image/png;base64," : "data:image/jpeg;base64,";
        return prefix + std::string(wxBase64Encode(clean.data(), clean.size()).ToUTF8());
    }

    bool monitoring_visible() const
    {
        return m_selected == View::Canvas && m_canvas_loaded && m_canvas_presented && m_canvas_web &&
               m_canvas_web->IsShownOnScreen() && !m_serial.empty() &&
               DeviceCanvasData::valid_state(m_last_state) && Clock::now() - m_last_read <= std::chrono::seconds(8);
    }

    void publish_monitoring()
    {
        if (!m_canvas_loaded || !m_canvas_web || !canvas_location(m_canvas_web->GetCurrentURL())) return;
        const auto payload = [checked=m_monitor_data.checked](const MonitorFrame& frame) {
            using DeviceMonitoring::Availability;
            const char* capability = frame.capability == Availability::Available ? "available" :
                                     frame.capability == Availability::Unavailable ? "unavailable" :
                                     checked == Clock::time_point{} ? "checking" : "unknown";
            return Json{{"capability",capability},{"image",frame.image}};
        };
        const std::string script = std::string("window.snorcaMonitoring(") + (m_monitoring ? "true," : "false,")
            + payload(m_monitor_data.camera).dump() + "," + payload(m_monitor_data.display).dump() + ");";
        WebView::RunScript(m_canvas_web, wxString::FromUTF8(script));
    }

    void stop_monitoring()
    {
        if (!m_monitoring) return;
        m_monitoring = false;
        ++*m_monitor_generation;
        m_monitor_data = {};
        m_next_monitor = {};
        publish_monitoring();
    }

    void tick_monitoring()
    {
        if (m_monitoring && (!monitoring_visible() || wxGetApp().gateway_serial_number() != m_serial ||
            connected_selected_preset_address() != std::string(m_lan_host.ToUTF8())))
            stop_monitoring();
        if (m_monitor_pending.valid()) {
            if (m_monitor_pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            try {
                auto reply = m_monitor_pending.get();
                if (m_monitoring && reply.generation == m_monitor_generation->load()) {
                    m_monitor_data = std::move(reply);
                    publish_monitoring();
                }
            } catch (...) {
                if (m_monitoring) {
                    m_monitor_data = {};
                    publish_monitoring();
                }
            }
        }
        if (!m_monitoring || Clock::now() < m_next_monitor) return;
        const auto host = wxString("http://") + m_lan_host;
        if (origin(host).empty()) { stop_monitoring(); return; }
        const std::string base(host.ToUTF8());
        const auto guard = m_monitor_generation;
        const unsigned gen = guard->load();
        const auto checked = m_monitor_data.checked;
        const auto camera = m_monitor_data.camera.capability, display = m_monitor_data.display.capability;
        m_next_monitor = Clock::now() + std::chrono::seconds(3);
        m_monitor_pending = std::async(std::launch::async, [base, guard, gen, checked, camera, display] {
            using namespace DeviceMonitoring;
            MonitorReply reply;
            reply.generation = gen;
            reply.checked = checked;
            reply.camera.capability = camera;
            reply.display.capability = display;
            try {
                if (checked == Clock::time_point{} || Clock::now() - checked >= std::chrono::seconds(20)) {
                    if (guard->load() != gen) return reply;
                    reply.camera.capability = availability(request_json(base, {}, camera_info, Json(), 2), true);
                    if (guard->load() != gen) return reply;
                    reply.display.capability = availability(request_json(base, {}, display_info, Json(), 2), false);
                    reply.checked = Clock::now();
                }
                if (guard->load() == gen && reply.camera.capability == Availability::Available)
                    reply.camera.image = monitor_frame(base, camera_snapshot);
                if (guard->load() == gen && reply.display.capability == Availability::Available)
                    reply.display.image = monitor_frame(base, display_snapshot);
            } catch (...) {}
            return reply;
        });
    }

    static std::string fetch_thumbnail(const std::string& base,const std::string& key,const std::string& file,const std::shared_ptr<std::atomic<unsigned>>& guard,unsigned gen)
    {
        using namespace DeviceCanvasData;
        if(!safe_file_path(file)||!ends_with(file,".gcode")||guard->load()!=gen)return {};
        try {
            const auto query="/server/files/metadata?filename="+Http::url_encode(file);
            const auto meta=request_json(base,key,query.c_str());
            if(!meta.is_object()||!meta.contains("result")||guard->load()!=gen)return {};
            const auto path=thumbnail_path(file,meta["result"]);
            if(path.empty()||guard->load()!=gen)return {};
            std::string encoded;size_t i=0;
            while(i<path.size()){const auto end=path.find('/',i);if(!encoded.empty())encoded+="/";encoded+=Http::url_encode(path.substr(i,end==std::string::npos?end:end-i));if(end==std::string::npos)break;i=end+1;}
            std::string image;auto http=Http::get(base+"/server/files/gcodes/"+encoded);
            http.direct_no_redirects().timeout_connect(2).timeout_max(4).size_limit(524288);
            if(!key.empty())http.header("X-Api-Key",key);
            http.on_complete([&](std::string data,unsigned status){if(status>=200&&status<300&&valid_preview_png(data))image=std::move(data);});
            http.on_error([](std::string,std::string,unsigned){}).perform_sync();
            if(image.empty()||guard->load()!=gen)return {};
            return "data:image/png;base64,"+std::string(wxBase64Encode(image.data(),image.size()).ToUTF8());
        }catch(...){return {};}
    }

    static Json canvas_public_state(const Json& state)
    {
        using namespace DeviceCanvasData;
        if(!valid_state(state)) return {{"error","State unavailable"},{"klippy",string(state,"klippy")}};
        Json out=Json::object();
        const auto copy=[](const Json& src, std::initializer_list<const char*> keys){Json dst=Json::object();for(const auto* k:keys)if(src.is_object()&&src.contains(k))dst[k]=src[k];return dst;};
        out=copy(state,{"mode","printer_state","ace_head","ace_heads","head_ace","head_feeder"});out["normal_direct_verified"]=verified_normal_direct(state);
        const auto& busy=DirectFilament::field(DirectFilament::field(state,"bg_swap"),"busy");
        out["routing_stable"]=DirectFilament::field(state,"swap_in_progress")==false &&
            DirectFilament::field(state,"unload_all_active")==false && busy.is_array() && busy.empty();
        out["aces"]=Json::array();out["toolheads"]=Json::array();
        for (const auto& a : state["aces"]) {
            const int ace = index(a, "idx");
            if (ace < 0) {
                if (a.is_object() && a.contains("idx") && a["idx"].is_number_integer() &&
                    a["idx"].get<long long>() >= 4 && yes(a, "connected"))
                    out["expanded_topology"] = true;
                continue;
            }
            auto unit = copy(a, {"idx","connected","unit_present","unit_removed","unit_name","model",
                                 "kind","temp","humidity","humidity_effective","has_humidity","has_dryer","status"});
            if (a.contains("dryer") && a["dryer"].is_object())
                unit["dryer"] = copy(a["dryer"], {"status","target_temp","duration","remain_time"});
            if (a.contains("auto_dry") && a["auto_dry"].is_object())
                unit["auto_dry"] = copy(a["auto_dry"], {"temp"});
            unit["slots"] = Json::array();
            if (a.contains("slots") && a["slots"].is_array()) {
                for (const auto& sl : a["slots"]) {
                    const int slot = index(sl, "idx");
                    if (slot < 0) continue;
                    auto row = copy(sl, {"idx","state","raw","color","material","brand","subtype","source","ident_src","weight"});
                    const auto id = bound_spool(state, ace, slot);
                    if (!id.empty()) {
                        row["spool_id"] = id;
                        row["weight"] = spool_weight(state, id);
                        const auto identity = SnorcaProfileIdentity::slot_identity(state, ace, slot);
                        if (!identity.is_null()) {
                            const bool supported = SnorcaProfileIdentity::supported_registry(state, identity);
                            row["spool_label"] = string(identity, "label");
                            row["external_profile"] = SnorcaProfileIdentity::external_identity(identity);
                            row["profile_import_available"] = supported && profile_idle(state, ace, slot);
                            if (supported)
                                row["inventory_source"] = SnorcaProfileIdentity::external_identity(identity)
                                    ? string(identity, "authority") : "local";
                        }
                    }
                    unit["slots"].push_back(row);
                }
            }
            out["aces"].push_back(unit);
        }
        for (const auto& h : state["toolheads"])
            if (index(h, "idx") >= 0)
                out["toolheads"].push_back(copy(h, {"idx","ace","slot","module_exist","filament_detected",
                    "filament_at_extruder","channel_state","head_source_known","load_failed","manual","feeder","material","brand","color"}));
        return out;
    }

    static Json canvas_public_telemetry(const Json& raw)
    {
        Json out=Json::object();if(!raw.is_object()||!raw.contains("result")||!raw["result"].is_object()||!raw["result"].contains("status")||!raw["result"]["status"].is_object())return out;
        const auto& status=raw["result"]["status"];
        for(const auto* name:{"extruder","extruder1","extruder2","extruder3","print_stats","display_status"})if(status.contains(name)&&status[name].is_object()){
            const auto& item=status[name];Json dst=Json::object();for(const auto* key:{"temperature","target","nozzle_diameter","filename","state","print_duration","progress","info"})if(item.contains(key))dst[key]=item[key];out[name]=dst;
        }
        for (const auto& item : {std::make_pair("toolhead","extruder"), std::make_pair("virtual_sdcard","is_active"), std::make_pair("pause_resume","is_paused")})
            if (status.contains(item.first) && status[item.first].is_object() && status[item.first].contains(item.second))
                out[item.first]={{item.second,status[item.first][item.second]}};
        for (const char* key : {"head_loading","head_source","swap_in_progress"})
            if (status.contains("ace") && status["ace"].is_object() && status["ace"].contains(key))
                out["ace"][key]=status["ace"][key];
        return out;
    }

    // AppConfig::save() has a void return and can log an I/O error. Check the
    // exact bytes of our own field in the current profile file before claiming success.
    bool persist_profile_registry(const Json& next,const std::string& old){
        if(next.is_null())return false;
        const auto value=next.dump();
        auto* config=wxGetApp().app_config;
        try{
            config->set(SnorcaProfileIdentity::registry_key,value);config->save();
            wxFile file(wxString::FromUTF8(config->config_path()));
            const auto len=file.IsOpened()?file.Length():-1;
            if(len>0&&len<=16*1024*1024){
                std::string data(static_cast<size_t>(len),'\0');
                if(file.Read(data.data(),data.size())==data.size()){
                    const auto body=AppConfigChecksum::saved_json_body(data);
                    if(body&&SnorcaProfileIdentity::persisted_registry_matches(*body,value))return true;
                }
            }
        }catch(...){}
        config->set(SnorcaProfileIdentity::registry_key,old);
        return false;
    }
    void tick_canvas()
    {
        using namespace DeviceCanvasData;
        if(m_pending.valid()){
            if(m_pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            try { const auto reply=m_pending.get(); if(reply.generation==m_generation->load()){
                m_direct=reply.direct;
                m_last_state=reply.state;m_telemetry=reply.telemetry;m_canvas_sample_start=reply.sample_start;m_thumb_file=reply.thumb_file;m_thumb_url=reply.thumb_url;m_thumb_checked=reply.thumb_checked;m_last_read=Clock::now();
                if((has_connected_ace(reply.state)||verified_normal_direct(reply.state)||verified_offline_managed(reply.state,m_serial,std::string(m_lan_host.ToUTF8())))&&!m_canvas_capable){m_canvas_capable=true;m_canvas_button->Show();m_canvas_button->Enable(true);Layout();GetParent()->Layout();if(!m_user_selected)open_canvas();}
                else if(!m_canvas_capable&&!m_user_selected&&m_selected==View::Canvas){choose_view(View::Snapmaker);}
                publish_canvas();
                if (reply.direct_edit) {
                    m_direct_pending=false;
                    const char* message=reply.edit_ok ? "Filament saved and verified on the printer." :
                        reply.direct_sent ? "Save was attempted, but the result could not be verified. Refresh before retrying." :
                        "Printer or filament state changed. Refresh and reopen the editor.";
                    direct_result(reply.edit_ok,message);
                }
                else if(reply.edited&&m_canvas_loaded&&reply.dryer_edit) WebView::RunScript(m_canvas_web, reply.edit_ok ? "window.snorcaDryerResult('Dryer state confirmed.');" : reply.dryer_sent ? "window.snorcaDryerResult('Request sent; waiting for printer status.');" : "window.snorcaDryerResult('Command not verified. Check live status before retrying.');");
                else if(reply.edited&&reply.profile_edit){
                    m_profile_edit_pending=false;bool assigned=false;
                    if(reply.edit_ok&&!reply.profile_binding.is_null()){
                        const auto old=wxGetApp().app_config->get(SnorcaProfileIdentity::registry_key);
                        const auto registry=SnorcaProfileIdentity::parse_registry(old);
                        const auto next=SnorcaProfileIdentity::binding_registry(registry,reply.profile_binding,reply.state,m_serial,std::string(m_lan_host.ToUTF8()));
                        assigned=persist_profile_registry(next,old);
                    }
                    const bool external=SnorcaProfileIdentity::external_identity(reply.profile_binding);
                    const char* message=reply.profile_provider_unreachable?"External inventory unavailable or connection check unsupported. No assignment saved.":external?(assigned?"Exact Snorca profile saved locally. External spool name and inventory unchanged. Use Prepare Sync to apply.":"Local profile assignment not verified. External inventory unchanged."):assigned?"Profile name and exact local assignment saved and verified. Use Prepare Sync to apply the profile.":reply.edit_ok?"Spool name saved, but the local profile assignment was not saved. Check settings before retrying.":"Profile name not verified. Refresh before retrying.";
                    if(m_canvas_loaded){const auto script=std::string("window.snorcaProfileResult(")+(assigned?"true,":"false,")+Json(message).dump()+");";WebView::RunScript(m_canvas_web,wxString::FromUTF8(script));}
                    if(m_selected==View::MultiACE)show_status(wxString::FromUTF8(message));
                }
                else if(reply.edited&&m_canvas_loaded) WebView::RunScript(m_canvas_web, reply.weight_edit
                    ? (reply.edit_ok ? "window.snorcaActionResult(true,'Spool weight saved and verified.');" : "window.snorcaActionResult(false,'Weight not verified. Refresh before retrying.');")
                    : (reply.edit_ok ? "window.snorcaActionResult(true,'Spool label saved.');" : "window.snorcaActionResult(false,'Label not saved. Check printer and slot state.');"));
            }} catch (...) {
                if(m_direct_pending){m_direct_pending=false;direct_result(false,"Could not verify the filament change. Refresh before retrying.");}
                m_direct={};m_profile_edit_pending=false;m_last_state=Json();publish_canvas();
            }
        }
        // Non-MultiACE U1s must still expose their stock page if identity
        // cannot be resolved. Start this bounded wait only when visible;
        // the explicit Snapmaker tab always remains available.
        if(m_is_u1&&!m_canvas_capable&&m_serial.empty()&&m_selected==View::Canvas){
            if(!IsShownOnScreen())m_probe_wait={};
            else if(m_probe_wait==Clock::time_point{})m_probe_wait=Clock::now();
            else if(Clock::now()-m_probe_wait>std::chrono::seconds(4))choose_view(View::Snapmaker);
        }
        if(!m_is_u1||m_serial.empty()||m_lan_host.empty()||!IsShownOnScreen())return;
        if(Clock::now()<m_next_poll&&m_requested_edit.is_null())return;
        const auto host=wxString("http://")+m_lan_host;if(origin(host).empty())return;
        // Verify the connected identity again when dispatching; do not let a stale selected preset supply authentication or a destination.
        if(wxGetApp().gateway_serial_number()!=m_serial||connected_selected_preset_address()!=std::string(m_lan_host.ToUTF8()))return;
        std::string key; if(const auto* bundle=wxGetApp().preset_bundle){const auto& cfg=bundle->printers.get_edited_preset().config;if(const auto* opt=cfg.option<ConfigOptionString>("printhost_apikey"))key=opt->value;}
        const Json edit=std::move(m_requested_edit);m_requested_edit=Json();const auto gen=m_generation->load();const auto guard=m_generation;const std::string base=std::string(host.ToUTF8());const auto thumb_file=m_thumb_file,thumb_url=m_thumb_url;const auto thumb_checked=m_thumb_checked;
        const auto previous_direct=m_direct;
        const auto direct_deadline=m_direct_deadline;
        const auto serial=m_serial;
        const bool canvas_selected=m_selected==View::Canvas;
        m_next_poll=Clock::now()+std::chrono::seconds(3);
        m_pending=std::async(std::launch::async,[base,key,gen,guard,edit,thumb_file,thumb_url,thumb_checked,previous_direct,serial,canvas_selected,direct_deadline](){
            CanvasReply r;r.generation=gen;r.sample_start=Clock::now();r.state=request_json(base,key,"/multiace/api/state");
            const auto read=[&](const char* endpoint){return gen==guard->load()?request_json(base,key,endpoint):Json();};
            r.direct_edit=DeviceCanvasData::string(edit,"action")=="edit-direct";
            if((canvas_selected && edit.is_null()) || r.direct_edit) r.direct=DirectFilament::read(read,r.state,serial,gen,previous_direct,r.direct_edit);
            if(!edit.is_null()){
                r.edited=true;const auto ace=DeviceCanvasData::index(edit,"ace"),slot=DeviceCanvasData::index(edit,"slot");
                r.weight_edit=edit.contains("weight_g");r.profile_edit=edit.contains("profile_name");r.dryer_edit=edit.contains("dryer_action");
                // Recheck the fresh state before dispatch; a saved offline ACE is read-only.
                if(DeviceCanvasData::verified_offline_managed(r.state,serial,base.substr(7))) { /* no mutation */ }
                else if(r.direct_edit){
                    const auto macro=DirectFilament::command(r.direct,edit);
                    if(!macro.is_null() && gen==guard->load() && Clock::now()<=direct_deadline){
                        r.direct_sent=true;
                        const auto response=request_json(base,key,"/multiace/api/macro",macro);
                        r.state=read("/multiace/api/state");
                        r.direct=DirectFilament::read(read,r.state,serial,gen,r.direct);
                        r.edit_ok=response.is_object() && response.contains("result") && DirectFilament::verified(r.direct,edit);
                    }
                }else if(r.dryer_edit&&gen==guard->load()){
                    const auto verified=DeviceCanvasData::dryer_payload(edit,r.state);
                    if(!verified.is_null()&&gen==guard->load()){
                        const bool start=DeviceCanvasData::string(verified,"dryer_action")=="start";
                        Json args={{"ACE",ace}};if(start){args["TEMP"]=verified["temp"];args["DURATION"]=verified["duration"];}
                        // Only these two existing printer-controller dryer commands;
                        // no script or macro name comes from the web surface.
                        const auto result=request_json(base,key,"/multiace/api/macro",{{"name",start?"ACE_DRY":"ACE_STOP_DRYING"},{"args",args}});
                        r.dryer_sent=result.is_object()&&result.contains("result");
                        if(gen==guard->load()){
                            r.state=request_json(base,key,"/multiace/api/state");
                            const auto* unit=DeviceCanvasData::dryer_unit(r.state,ace);
                            if(unit&&DeviceCanvasData::string(*unit,"unit_key")==DeviceCanvasData::string(verified,"unit_key")){
                                const auto phase=DeviceCanvasData::dryer_status(*unit);
                                r.edit_ok=start?DeviceCanvasData::dryer_running(phase):(phase=="stop"||phase=="stopping");
                            }
                        }
                    }
                }else if(r.profile_edit&&gen==guard->load()){
                    const auto verified=DeviceCanvasData::profile_payload(edit,r.state);
                    if(!verified.is_null()&&gen==guard->load()){
                        const bool external=SnorcaProfileIdentity::external_identity(verified);
                        r.profile_binding=verified;
                        bool accepted=false;
                        if(external){
                            // Ask the printer's documented provider probe, never the configured URL directly.
                            const auto ping=request_json(base,key,"/multiace/api/spoolman/ping",Json(),7);
                            accepted=SnorcaProfileIdentity::verified_external_ping(ping);
                            r.profile_provider_unreachable=!accepted;
                        }else{
                            const auto result=request_json(base,key,"/multiace/api/macro",{{"name","ACE_SPOOL_SET"},{"args",{{"ID",verified["spool_id"]},{"LABEL",verified["profile_name"]}}}});
                            accepted=result.is_object()&&result.contains("result");
                        }
                        if(gen==guard->load()){
                            r.state=request_json(base,key,"/multiace/api/state");
                            r.edit_ok=accepted&&SnorcaProfileIdentity::verified_readback(verified,r.state)&&(!external||DeviceCanvasData::profile_idle(r.state,ace,slot));if(r.edit_ok)r.profile_binding=verified;
                        }
                    }
                }else if(!r.dryer_edit&&!r.profile_edit&&gen==guard->load()&&DeviceCanvasData::can_edit(r.state,ace,slot)){
                    if(r.weight_edit){
                        // Only the fixed, non-motion inventory command, for a freshly rechecked bound spool.
                        const auto verified=DeviceCanvasData::weight_payload(edit,r.state);
                        if(!verified.is_null()&&gen==guard->load()){
                            const auto result=request_json(base,key,"/multiace/api/macro",{{"name","ACE_SPOOL_SET"},{"args",{{"ID",verified["spool_id"]},{"WEIGHT",verified["weight_g"]}}}});
                            if(gen==guard->load()){
                                r.state=request_json(base,key,"/multiace/api/state");
                                const auto id=DeviceCanvasData::bound_spool(r.state,ace,slot);
                                const auto weight=DeviceCanvasData::spool_weight(r.state,id);
                                r.edit_ok=result.is_object()&&result.contains("result")&&id==DeviceCanvasData::string(verified,"spool_id")&&weight.is_number()&&std::abs(weight.get<double>()-verified["weight_g"].get<double>())<0.05;
                            }
                        }
                    }else{
                        const auto result=request_json(base,key,"/multiace/api/slot-override",edit);r.edit_ok=DeviceCanvasData::yes(result,"ok");
                        if(r.edit_ok&&gen==guard->load())r.state=request_json(base,key,"/multiace/api/state");
                    }
                }
            }
            if(gen==guard->load()&&DeviceCanvasData::valid_state(r.state)){
                r.telemetry=request_json(base,key,"/printer/objects/query?extruder&extruder1&extruder2&extruder3&print_stats&display_status&toolhead=extruder&virtual_sdcard=is_active&pause_resume=is_paused&ace=head_loading,head_source,swap_in_progress");
                const auto tele=canvas_public_telemetry(r.telemetry);
                if(tele.contains("print_stats")){
                    const auto file=DeviceCanvasData::string(tele["print_stats"],"filename"),phase=DeviceCanvasData::string(tele["print_stats"],"state");
                    if(!file.empty()&&(phase=="printing"||phase=="paused"||phase=="complete")){
                        r.thumb_file=file;
                        if(file==thumb_file&&Clock::now()-thumb_checked<std::chrono::seconds(60)){r.thumb_url=thumb_url;r.thumb_checked=thumb_checked;}
                        else{r.thumb_url=fetch_thumbnail(base,key,file,guard,gen);r.thumb_checked=Clock::now();}
                    }
                }
            }return r;
        });
    }

    bool canvas_location(const wxString& url) const
    {
        wxURI actual(url), expected(m_canvas_url);return actual.GetScheme()=="file" && !actual.HasServer() && !actual.HasQuery() && wxURI::Unescape(actual.GetPath())==wxURI::Unescape(expected.GetPath());
    }
    void clear_canvas()
    {
        auto* old=m_canvas_web;m_canvas_web=nullptr;m_canvas_loaded=false;m_canvas_presented=false;m_native_theme=-1;m_canvas_url.clear();if(old){GetSizer()->Detach(old);old->Hide();old->Stop();old->Destroy();}
    }
    bool open_canvas()
    {
        if(!m_canvas_capable||m_serial.empty())return false;
        if(!m_canvas_web){
            m_canvas_url=wxFileSystem::FileNameToURL(wxFileName(wxString::FromUTF8(Slic3r::resources_dir())+"/web/device_canvas/index.html"));
#if wxUSE_WEBVIEW_EDGE
            m_canvas_web=wxWebView::New(this,wxID_ANY,"about:blank",wxDefaultPosition,wxDefaultSize,wxWebViewBackendEdge);
#else
            m_canvas_web=wxWebView::New(this,wxID_ANY,"about:blank");
#endif
            if(!m_canvas_web){show_status(_L("Device Canvas could not open."));return false;}
            auto* web=m_canvas_web;web->Hide();web->SetBackgroundColour(wxColour(200,202,199));web->EnableAccessToDevTools(false);web->AddScriptMessageHandler("deviceCanvas");
            web->Bind(wxEVT_WEBVIEW_NAVIGATING,[this,web](wxWebViewEvent& e){if(web!=m_canvas_web||(!canvas_location(e.GetURL())&&e.GetURL()!="about:blank"))e.Veto();});
            web->Bind(wxEVT_WEBVIEW_NEWWINDOW,[](wxWebViewEvent& e){e.Veto();});
            web->Bind(wxEVT_WEBVIEW_LOADED,[this,web](wxWebViewEvent& e){if(web==m_canvas_web&&canvas_location(e.GetURL())){m_canvas_loaded=true;publish_canvas();}});
            web->Bind(wxEVT_WEBVIEW_ERROR,[this,web](wxWebViewEvent& e){if(web==m_canvas_web&&canvas_location(e.GetURL()))show_status(_L("Unable to load local Device Canvas."));});
            web->Bind(wxEVT_WEBVIEW_SCRIPT_MESSAGE_RECEIVED,[this,web](wxWebViewEvent& e){if(web!=m_canvas_web||!canvas_location(web->GetCurrentURL())||e.GetString().size()>2048)return;handle_canvas_message(std::string(e.GetString().ToUTF8()));});
            GetSizer()->Add(web,1,wxEXPAND);web->LoadURL(m_canvas_url);
        }
        choose_view(View::Canvas);publish_canvas();return true;
    }
    void sync_canvas_theme()
    {
        const bool dark=wxGetApp().dark_mode();
        const wxColour bg(dark?"#303234":"#F2F4F8"), fg(dark?"#F5F6F7":"#24282D");
        for(auto* button:{m_canvas_button,m_fluidd,m_vendor,m_assign_profile}) {
            if (button->GetBackgroundColour()!=bg) button->SetBackgroundColour(bg);
            if (button->GetForegroundColour()!=fg) button->SetForegroundColour(fg);
        }
        if (m_canvas_web && m_canvas_loaded && canvas_location(m_canvas_web->GetCurrentURL()) && m_native_theme != int(dark)) {
            m_native_theme=int(dark);
            WebView::RunScript(m_canvas_web, dark ? "window.snorcaSetTheme(true);" : "window.snorcaSetTheme(false);");
        }
    }
    void direct_result(bool ok,const char* message)
    {
        if(!m_canvas_web || !m_canvas_loaded || !canvas_location(m_canvas_web->GetCurrentURL()))return;
        const auto script=std::string("window.snorcaDirectResult(")+(ok?"true,":"false,")+Json(message).dump()+");";
        WebView::RunScript(m_canvas_web,wxString::FromUTF8(script));
    }

    void publish_canvas()
    {
        if(!m_canvas_web||!m_canvas_loaded||m_last_read==Clock::time_point{}||!canvas_location(m_canvas_web->GetCurrentURL()))return;
        Json data=canvas_public_state(m_last_state);
        const bool offline_managed=DeviceCanvasData::verified_offline_managed(m_last_state,m_serial,std::string(m_lan_host.ToUTF8()));
        data["offline_managed"]=offline_managed;
        if(data.contains("toolheads")&&!offline_managed){
            data["direct_materials"]=m_direct.materials;
            for(auto& head:data["toolheads"]) for(const auto& target:m_direct.heads)
                if(target["tool"]==head["idx"]){
                    head["direct_edit"]=target;
                    head["direct_defaults"]=DirectFilament::field(m_direct.defaults,std::to_string(DeviceCanvasData::index(head,"idx")));
                    for(const auto k:{"material","color","brand","subtype"})head[k]=target[k];
                }
        }
        const auto registry=SnorcaProfileIdentity::parse_registry(wxGetApp().app_config->get(SnorcaProfileIdentity::registry_key));
        if(data.contains("aces")&&data["aces"].is_array())for(auto& unit:data["aces"])if(unit.contains("slots")&&unit["slots"].is_array())for(auto& slot:unit["slots"]){
            const auto binding=SnorcaProfileIdentity::explicit_binding(registry,m_last_state,m_serial,std::string(m_lan_host.ToUTF8()),DeviceCanvasData::index(unit,"idx"),DeviceCanvasData::index(slot,"idx"));
            if(!binding.is_null())slot["assigned_profile"]=SnorcaProfileIdentity::field(binding,"profile_name");
            if(SnorcaProfileIdentity::binding_present(registry,m_serial,std::string(m_lan_host.ToUTF8()),DeviceCanvasData::index(unit,"idx"),DeviceCanvasData::index(slot,"idx")))slot["local_assignment_exists"]=true;
        }
        Json telemetry=canvas_public_telemetry(m_telemetry);
        const auto remaining=m_canvas_sample_start+std::chrono::seconds(8)-Clock::now();
        telemetry["motion_fresh_ms"]=std::max<std::int64_t>(0,std::chrono::duration_cast<std::chrono::milliseconds>(remaining).count());
        if(!m_thumb_url.empty()&&!m_thumb_file.empty())telemetry["print_thumbnail"]={{"file",m_thumb_file},{"data",m_thumb_url}};
        // JSON is ASCII-escaped by the serializer. The page never receives credentials or a native request URL.
        // Use the application's platform-specific async WebKit/Edge dispatch; wx synchronous RunScript failed native GTK fixture updates.
        const int native_theme=wxGetApp().dark_mode()?1:0;
        const std::string theme=native_theme==m_native_theme?"":native_theme?"window.snorcaSetTheme(true);":"window.snorcaSetTheme(false);";
        m_native_theme=native_theme;
        const std::string script=theme+"window.snorcaUpdate("+data.dump(-1,' ',true,Json::error_handler_t::replace)+","+telemetry.dump(-1,' ',true,Json::error_handler_t::replace)+");";
        WebView::RunScript(m_canvas_web, wxString::FromUTF8(script));
    }
    // This is a native control in our panel, not script injection into the printer-hosted WebView.
    void choose_hosted_profile(){
        using namespace DeviceCanvasData;
        if(m_selected!=View::MultiACE||m_profile_edit_pending||Clock::now()-m_last_read>std::chrono::seconds(8)){show_status(_L("Wait for fresh printer state before assigning a profile."));return;}
        const auto gen=m_generation->load();
        wxArrayString names;std::vector<Json> slots;
        const auto registry=SnorcaProfileIdentity::parse_registry(wxGetApp().app_config->get(SnorcaProfileIdentity::registry_key));
        const auto host=std::string(m_lan_host.ToUTF8());
        for(int a=0;a<4;++a)for(int sl=0;sl<4;++sl){
            auto identity=SnorcaProfileIdentity::slot_identity(m_last_state,a,sl);
            const bool eligible=!identity.is_null()&&SnorcaProfileIdentity::supported_registry(m_last_state,identity)&&profile_idle(m_last_state,a,sl);
            const bool existing=SnorcaProfileIdentity::binding_present(registry,m_serial,host,a,sl);
            if(!eligible&&!existing)continue;
            if(identity.is_null())identity={{"ace",a},{"slot",sl},{"label","Local assignment (unverified)"}};
            identity["eligible"]=eligible;identity["existing"]=existing;slots.push_back(identity);
            names.Add(wxString::Format(_L("ACE %d / S%d — %s · %s / %s"),a+1,sl+1,wxString::FromUTF8(string(identity,"label")),wxString::FromUTF8(string(identity,"brand")),wxString::FromUTF8(string(identity,"material"))));
        }
        if(names.IsEmpty()){show_status(_L("No verified registered spools. In MultiACE open the slot editor, use + to register a local spool, or select an external inventory spool."));return;}
        wxSingleChoiceDialog choose_slot(this,_L("Select the physical ACE slot and registered spool."),_L("Assign filament profile"),names);
        if(choose_slot.ShowModal()!=wxID_OK||gen!=m_generation->load()||m_selected!=View::MultiACE)return;
        const auto at=choose_slot.GetSelection();if(at<0||static_cast<size_t>(at)>=slots.size())return;
        const auto& slot=slots[at];wxArrayString actions;std::vector<std::string> keys;
        if(yes(slot,"eligible")){actions.Add(_L("Choose existing profile"));keys.push_back("choose-profile");actions.Add(_L("Import profile (.json)"));keys.push_back("import-profile");}
        if(yes(slot,"existing")){actions.Add(_L("Clear local profile assignment"));keys.push_back("clear-profile");}
        if(actions.IsEmpty())return;
        wxSingleChoiceDialog choose_action(this,_L("Choose the profile action for this physical slot."),_L("Assign filament profile"),actions);
        if(choose_action.ShowModal()!=wxID_OK||gen!=m_generation->load()||m_selected!=View::MultiACE)return;
        const auto action=choose_action.GetSelection();if(action<0||static_cast<size_t>(action)>=keys.size())return;
        handle_canvas_message(Json{{"action",keys[action]},{"ace",slot["ace"]},{"slot",slot["slot"]},{"spool_id",string(slot,"spool_id")}}.dump(),true);
    }
    void handle_canvas_message(const std::string& msg,bool native_profile=false)
    {
        using namespace DeviceCanvasData;
        const auto req=Json::parse(msg,nullptr,false);if(!req.is_object())return;
        const auto action=string(req,"action");
        if(native_profile){if(m_selected!=View::MultiACE||(action!="import-profile"&&action!="choose-profile"&&action!="clear-profile"))return;}
        else if(m_selected!=View::Canvas)return;
        if(action=="ready"){m_canvas_loaded=true;publish_canvas();return;}
        if(action=="presented"){if(m_canvas_loaded&&m_last_read!=Clock::time_point{}&&!m_canvas_presented){m_canvas_presented=true;choose_view(View::Canvas);}return;}
        if(action=="refresh"){m_next_poll={};return;}
        if(action=="manage"){select_view(View::MultiACE);return;}
        if(action=="start-monitoring"){
            if(!m_monitoring && monitoring_visible()) {
                m_monitoring=true;
                publish_monitoring();
                tick_monitoring();
            } else {
                publish_monitoring();
            }
            return;
        }
        if(action=="stop-monitoring"){stop_monitoring();return;}
        if(!native_profile && (m_serial.empty() || wxGetApp().gateway_serial_number()!=m_serial ||
           connected_selected_preset_address()!=std::string(m_lan_host.ToUTF8()) ||
           verified_offline_managed(m_last_state,m_serial,std::string(m_lan_host.ToUTF8())))) {
            show_status(_L("Device Canvas is read-only until the selected printer and ACE state are verified."));
            return;
        }
        if(action=="dryer"){
            const auto payload=dryer_payload(req,m_last_state);
            if(payload.is_null()||!m_requested_edit.is_null()||Clock::now()-m_last_read>std::chrono::seconds(8)){
                WebView::RunScript(m_canvas_web,"window.snorcaDryerResult('Dryer state changed or command unavailable. Refresh first.');");return;
            }
            const auto gen=m_generation->load();const bool start=string(payload,"dryer_action")=="start";
            if(start){
                const auto message=wxString::Format(_L("Start ACE %d dryer at %d °C for %d minutes? This selects the ACE using the existing MultiACE dryer command. Printer must be idle."),index(payload,"ace")+1,payload["temp"].get<int>(),payload["duration"].get<int>());
                if(wxMessageBox(message,_L("Confirm dryer start"),wxYES_NO|wxNO_DEFAULT|wxICON_QUESTION,this)!=wxYES||gen!=m_generation->load()){WebView::RunScript(m_canvas_web,"window.snorcaDryerResult('Dryer start cancelled.');");return;}
            }
            m_requested_edit=payload;m_next_poll={};return;
        }
        if(action=="clear-profile"){
            const auto a=index(req,"ace"),sl=index(req,"slot");if(a<0||sl<0||m_profile_edit_pending)return;
            const auto old=wxGetApp().app_config->get(SnorcaProfileIdentity::registry_key);
            const auto registry=SnorcaProfileIdentity::parse_registry(old);const auto host=std::string(m_lan_host.ToUTF8());
            if(!SnorcaProfileIdentity::binding_present(registry,m_serial,host,a,sl))return;
            const auto gen=m_generation->load();
            if(wxMessageBox(wxString::Format(_L("Clear the local profile assignment for ACE %d / S%d? The printer spool name and loaded filament will not change."),a+1,sl+1),_L("Clear filament profile"),wxYES_NO|wxNO_DEFAULT|wxICON_QUESTION,this)!=wxYES||gen!=m_generation->load())return;
            const auto next=SnorcaProfileIdentity::clear_binding(registry,m_serial,host,a,sl);
            if(next.is_null())return;
            if(persist_profile_registry(next,old)){publish_canvas();if(native_profile)show_status(_L("Local profile assignment cleared. Printer spool unchanged."));}
            else show_status(_L("Local profile assignment could not be cleared."));
            return;
        }
        if(action=="import-profile"||action=="choose-profile"){
            const auto a=index(req,"ace"),sl=index(req,"slot");
            const auto expected=SnorcaProfileIdentity::slot_identity(m_last_state,a,sl);
            const auto fail=[&](const char* message){if(native_profile)show_status(wxString::FromUTF8(message));else if(m_canvas_web){const auto script="window.snorcaProfileResult(false,"+Json(message).dump()+");";WebView::RunScript(m_canvas_web,wxString::FromUTF8(script));}};
            if(m_profile_edit_pending||expected.is_null()||string(req,"spool_id")!=string(expected,"spool_id")||!SnorcaProfileIdentity::supported_registry(m_last_state,expected)||!profile_idle(m_last_state,a,sl)||!m_requested_edit.is_null()||Clock::now()-m_last_read>std::chrono::seconds(8)){fail("Select a verified registered spool while idle. In MultiACE slot editor, use + to register a local spool, or select an external inventory spool.");return;}
            const auto registry=SnorcaProfileIdentity::parse_registry(wxGetApp().app_config->get(SnorcaProfileIdentity::registry_key));
            if(registry.is_null()||registry.size()>=256){fail("Local profile assignment registry is invalid or full. No spool name was changed.");return;}
            const auto gen=m_generation->load();
            // Exact installed compatible preset is the identity authority. Never choose by product/filament ID.
            const auto* bundle=wxGetApp().preset_bundle;
            const auto head=SnorcaProfileIdentity::destination(m_last_state,a,sl);
            if(!bundle||head<0){fail("Physical destination or selected printer is unconfirmed.");return;}
            const auto& machine=bundle->printers.get_edited_preset().config;
            const auto* diameters=machine.option<ConfigOptionFloats>("nozzle_diameter");
            if(!diameters||head>=int(diameters->values.size())){fail("No matching nozzle configuration was verified.");return;}
            const auto model=machine.opt_string("printer_model");
            const auto target=model+" ("+float_to_string_decimal_point(diameters->values[head],1)+" nozzle)";
            const auto eligible=[&](const auto& preset){
                if(!preset.is_compatible||!preset.is_visible||preset.is_project_embedded)return false;
                const auto* printers=preset.config.template option<ConfigOptionStrings>("compatible_printers");
                if(printers&&!printers->values.empty()&&std::find(printers->values.begin(),printers->values.end(),target)==printers->values.end())return false;
                const auto* material=preset.config.template option<ConfigOptionStrings>("filament_type");
                const auto* vendor=preset.config.template option<ConfigOptionStrings>("filament_vendor");
                return material&&material->values.size()==1&&vendor&&vendor->values.size()==1&&
                    SnorcaProfileIdentity::folded(material->values.front())==string(expected,"material")&&
                    SnorcaProfileIdentity::folded(vendor->values.front())==SnorcaProfileIdentity::folded(string(expected,"brand"))&&SnorcaProfileIdentity::safe_label(preset.name);
            };
            Json raw;
            if(action=="choose-profile"){
                wxArrayString names;
                for(const auto& preset:bundle->filaments.get_presets())if(eligible(preset))names.Add(wxString::FromUTF8(preset.name));
                if(names.IsEmpty()){fail("No compatible installed profile matches this spool. Import it in Filament Management first.");return;}
                wxSingleChoiceDialog picker(this,_L("Select the exact name/nozzle variant for this physical spool. Its real filament color is preserved."),_L("Choose existing filament profile"),names);
                if(picker.ShowModal()!=wxID_OK){fail("Profile import cancelled.");return;}
                raw={{"type","filament"},{"name",std::string(picker.GetStringSelection().ToUTF8())}};
            }else{
                wxFileDialog picker(this,_L("Import filament profile"),wxEmptyString,wxEmptyString,_L("Filament profile JSON (*.json)|*.json"),wxFD_OPEN|wxFD_FILE_MUST_EXIST);
                if(picker.ShowModal()!=wxID_OK){fail("Profile import cancelled.");return;}
                wxFile file(picker.GetPath());if(!file.IsOpened()){fail("Unable to read profile file.");return;}
                const auto len=file.Length();if(len<=0||len>512*1024){fail("Profile JSON must be smaller than 512 KiB.");return;}
                std::string data(static_cast<size_t>(len),'\0');if(file.Read(data.data(),data.size())!=data.size()){fail("Unable to read profile file.");return;}
                raw=Json::parse(data,nullptr,false);
            }
            const auto name=string(raw,"name");
            const auto* installed=bundle->filaments.find_preset(name,false);
            if(!raw.is_object()||string(raw,"type")!="filament"||!installed||installed->name!=name||!eligible(*installed)){fail("Import this exact matching filament profile into Filament Management first, then select the compatible printer/nozzle variant.");return;}
            const auto* material=installed->config.option<ConfigOptionStrings>("filament_type");
            const auto* vendor=installed->config.option<ConfigOptionStrings>("filament_vendor");
            // Use exact already-resolved installed preset; reject explicit contradictory file identity.
            const auto profile=SnorcaProfileIdentity::resolve_profile(raw,installed->name,material->values.front(),vendor->values.front());
            const auto match=SnorcaProfileIdentity::match_profile(profile,expected);
            if(match.is_null()){fail("Profile must contain a single explicit filament name, material and manufacturer matching this spool. Import inherited profiles into Filament Management first, or export a complete profile. A supplied color must match.");return;}
            auto change=expected;change["profile_name"]=match["name"];change["nozzle"]=head;
            if(gen!=m_generation->load()||!m_requested_edit.is_null()||profile_payload(change,m_last_state).is_null()){fail("Printer or spool changed. Refresh and choose the profile again.");return;}
            const auto message=wxString::Format(SnorcaProfileIdentity::external_identity(expected)?_L("Assign a Snorca-only profile to ACE %d, slot %d?\n\n%s\n%s / %s / %s\n\nExternal spool name and inventory stay unchanged. Only this Snorca installation stores the assignment. Use Prepare Sync to apply the exact profile."):_L("Use profile name on ACE %d, slot %d?\n\n%s\n%s / %s / %s\n\nYour exact Snorca profile assignment and the registered spool name will be saved. Use Prepare Sync to apply this exact profile. Existing slicer settings, weight, calibration, binding and loaded filament are unchanged."),a+1,sl+1,wxString::FromUTF8(string(match,"name")),wxString::FromUTF8(string(match,"brand")),wxString::FromUTF8(string(match,"material")),wxString::FromUTF8(string(match,"color")));
            if(wxMessageBox(message,_L("Confirm filament profile"),wxYES_NO|wxNO_DEFAULT|wxICON_QUESTION,this)!=wxYES){fail("Profile import cancelled.");return;}
            if(gen!=m_generation->load()||!m_requested_edit.is_null()||profile_payload(change,m_last_state).is_null()){fail("Printer or spool changed. No profile name was sent.");return;}
            m_requested_edit=change;m_profile_edit_pending=true;m_next_poll={};if(native_profile)show_status(_L("Saving profile assignment…"));return;
        }
        if(action=="edit-direct"){
            if(m_direct_pending || !m_requested_edit.is_null() || Clock::now()-m_last_read>std::chrono::seconds(8) ||
               DirectFilament::command(m_direct,req).is_null()){
                direct_result(false,"Filament selection expired or unchanged. Refresh and reopen the editor.");
                return;
            }
            m_direct_pending=true;
            m_direct_deadline=Clock::now()+std::chrono::seconds(8);
            m_requested_edit=req;
            m_next_poll={};
            return;
        }
        if(action!="edit-label"&&action!="edit-weight")return;
        const bool weight_edit=action=="edit-weight";
        const auto payload=weight_edit?weight_payload(req,m_last_state):label_payload(req);
        if(payload.is_null()||!m_requested_edit.is_null()||Clock::now()-m_last_read>std::chrono::seconds(8)||!can_edit(m_last_state,index(payload,"ace"),index(payload,"slot"))){WebView::RunScript(m_canvas_web, "window.snorcaActionResult(false,'Not safe to edit this slot; refresh and check printer state.');");return;}
        const auto gen=m_generation->load();
        const wxString message=weight_edit?wxString::Format(_L("Update remaining weight to %.1f g for the registered spool on ACE %d, slot %d? This does not move filament."),payload["weight_g"].get<double>(),index(payload,"ace")+1,index(payload,"slot")+1):wxString::Format(_L("Save filament label on ACE %d, slot %d? This does not move filament."),index(payload,"ace")+1,index(payload,"slot")+1);
        if(wxMessageBox(message,_L("Confirm spool label"),wxYES_NO|wxNO_DEFAULT|wxICON_QUESTION,this)!=wxYES||gen!=m_generation->load()){WebView::RunScript(m_canvas_web, "window.snorcaActionResult(false,'Label edit cancelled.');");return;}
        m_requested_edit=payload;m_next_poll={};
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
        if (view != View::Canvas) stop_monitoring();
        m_selected = view;
        m_canvas_button->Show(m_is_u1&&(m_canvas_capable||view==View::Canvas));
        m_canvas_button->Enable(m_canvas_capable&&!m_serial.empty());
        m_canvas_button->SetLabel(view == View::Canvas ? L"\u25CF Device Canvas" : L"Device Canvas");
        const bool canvas_visible=view==View::Canvas&&m_canvas_web&&m_canvas_presented;
        if (m_canvas_web) m_canvas_web->Show(canvas_visible);
        if(m_waiting){
            m_waiting->SetBackgroundColour(wxGetApp().dark_mode()?wxColour(40,42,41):wxColour(200,202,199));
            m_wait_label->SetForegroundColour(wxGetApp().dark_mode()?wxColour(241,240,235):wxColour(37,39,36));
            m_wait_label->SetLabel(m_serial.empty()?_L("Connecting to the selected printer…"):_L("Opening Device Canvas…"));
            m_waiting->Show(view==View::Canvas&&!canvas_visible);
            m_waiting->Layout();
        }
        m_vendor->SetLabel(view == View::Snapmaker ? L"\u25CF Snapmaker" : L"Snapmaker");
        m_fluidd->SetLabel(view == View::Fluidd ? L"\u25CF Fluidd" : L"Fluidd");
        m_status->Hide();
        m_assign_profile->Show(view==View::MultiACE);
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
    wxButton* m_canvas_button;
    wxButton* m_vendor;
    wxButton* m_fluidd;
    wxButton* m_assign_profile;
    wxStaticText* m_status;
    wxPanel* m_waiting=nullptr;wxStaticText* m_wait_label=nullptr;
    std::string m_serial;
    wxString m_lan_host;
    View m_selected = View::Snapmaker;
    bool m_is_u1 = false;
    bool m_multi_preset = false, m_canvas_capable = false, m_user_selected = false, m_canvas_loaded = false, m_canvas_presented=false;
    int m_native_theme = -1;
    wxWebView* m_canvas_web = nullptr;
    wxString m_canvas_url;
    std::future<CanvasReply> m_pending;
    std::shared_ptr<std::atomic<unsigned>> m_monitor_generation = std::make_shared<std::atomic<unsigned>>(0);
    std::future<MonitorReply> m_monitor_pending;
    MonitorReply m_monitor_data;
    Clock::time_point m_next_monitor{};
    bool m_monitoring = false;
    std::shared_ptr<std::atomic<unsigned>> m_generation = std::make_shared<std::atomic<unsigned>>(0);
    Clock::time_point m_canvas_sample_start{}, m_last_read{}, m_next_poll{},m_probe_wait{};
    DirectFilament::Snapshot m_direct;
    bool m_direct_pending=false;
    Clock::time_point m_direct_deadline{};
    Json m_last_state, m_telemetry, m_requested_edit;bool m_profile_edit_pending=false;
    std::string m_thumb_file,m_thumb_url;Clock::time_point m_thumb_checked{};
};

} // namespace
} // namespace Slic3r::GUI

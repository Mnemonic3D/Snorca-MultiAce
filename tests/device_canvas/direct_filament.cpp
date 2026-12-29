#include "slic3r/GUI/SnorcaDirectFilament.hpp"
#include <cassert>
#include <iostream>
using namespace Slic3r::GUI::DirectFilament;

int main()
{
    Json state = {{"mode", "normal"},
                  {"printer_state", "idle"},
                  {"ace_heads", Json::array()},
                  {"aces", Json::array()},
                  {"toolheads", Json::array()},
                  {"swap_in_progress", false},
                  {"tag_op", {{"busy", false}, {"seq", 3}}},
                  {"unload_all_active", false},
                  {"calibration", {{"state", "idle"}}}};
    for (int i = 0; i < 4; ++i)
        state["toolheads"].push_back(
            {{"idx", i}, {"ace", nullptr}, {"slot", nullptr}, {"head_source_known", false}, {"module_exist", true}, {"load_failed", false}});
    Json       config;
    const Json fields = {{"filament_edit", true},
                         {"filament_official", false},
                         {"filament_exist", true},
                         {"filament_sku", 0},
                         {"filament_spool_id", 0},
                         {"filament_type", "PLA"},
                         {"filament_vendor", "Snapmaker"},
                         {"filament_sub_type", "Basic"},
                         {"filament_color_rgba", "000000FF"},
                         {"filament_color_multi", {{"nums", 1}, {"alpha", 255}, {"mode", 0}, {"colors", {"000000"}}}}};
    for (auto f = fields.begin(); f != fields.end(); ++f)
        config[f.key()] = Json(4, f.value());
    Json        status  = {{"print_task_config", config},
                           {"print_stats", {{"state", "standby"}}},
                           {"webhooks", {{"state", "ready"}}},
                           {"virtual_sdcard", {{"is_active", false}}},
                           {"idle_timeout", {{"state", "Idle"}}}};
    Json        version = {{"web", "2.01+8f956c2d"}}, product = {{"machine_type", "Snapmaker U1"}, {"serial_number", "fixture"}};
    int         pid            = 123;
    double      eventtime      = 1000;
    std::string firmware_build = "rolling-1721d0f";
    const auto  get            = [&](const std::string& url) -> Json {
        if (url == "/multiace/api/state")
            return state;
        if (url == "/multiace/api/version")
            return version;
        if (url == "/machine/system_info")
            return {{"result", {{"system_info", {{"product_info", product}}}}}};
        if (url == "/printer/info")
            return {{"result", {{"state", "ready"}, {"process_id", pid}, {"software_version", firmware_build}}}};
        if (url == "/multiace/api/materials")
            return {{"materials", {"PLA", "PETG", "ASA"}},
                    {"db", {{"PETG", {{"Snapmaker", Json::array()}}}, {"ASA", {{"Generic", Json::array()}}}}}};
        assert(url.find("/printer/objects/query?") == 0);
        return {{"result", {{"eventtime", eventtime}, {"status", status}}}};
    };
    const auto original = read(get, state, "fixture", 7, {});
    assert(original.heads.size() == 4);
    Json       request = {{"resolved", {{"brand", "Snapmaker"}, {"subtype", "Basic"}}},
                          {"expected", original.heads[2]},
                          {"material", "PETG"},
                          {"color", "#aa2222"}};
    const auto check   = [&]() { return command(read(get, state, "fixture", 7, original, true), request); };
    const auto sent    = check();
    assert(sent["name"] == "SET_PRINT_FILAMENT_CONFIG");
    const Json args = {{"CONFIG_EXTRUDER", 2},
                       {"FILAMENT_TYPE", "\"PETG\""},
                       {"VENDOR", "\"Snapmaker\""},
                       {"FILAMENT_SUBTYPE", "\"Basic\""},
                       {"FILAMENT_COLOR_RGBA", "AA2222FF"}};
    assert(sent["args"] == args);
    auto cascade        = request;
    cascade["material"] = "ASA";
    assert(command(original, cascade).is_null());
    cascade["resolved"]["brand"] = "Generic";
    assert(command(original, cascade)["args"]["VENDOR"] == "\"Generic\"");
    assert(command(original, Json::object()).is_null());
    auto noop        = request;
    noop["material"] = "PLA";
    noop["color"]    = "#000000";
    assert(command(original, noop).is_null());
    assert(command(read(get, state, "other", 7, original), request).is_null());
    assert(command(read(get, state, "fixture", 8, original), request).is_null());
    assert(!verified(original, request));
    for (const auto& key :
         {"filament_edit", "filament_exist", "filament_official", "filament_sku", "filament_spool_id", "filament_color_multi"}) {
        auto& f   = status["print_task_config"][key][2];
        auto  old = f;
        f         = old.is_boolean() ? Json(!old.get<bool>()) : Json(1);
        assert(check().is_null());
        f = old;
    }
    for (const auto& phase : {"printing", "paused", "error", "unknown"}) {
        status["print_stats"]["state"] = phase;
        assert(check().is_null());
        status["print_stats"]["state"] = "standby";
        state["printer_state"]         = phase;
        assert(check().is_null());
        state["printer_state"] = "idle";
    }
    for (const auto& key : {"swap_in_progress", "unload_all_active", "locate_busy"}) {
        state[key] = true;
        assert(check().is_null());
        state[key] = false;
    }
    state["spool_binding"]["h2"] = "21";
    assert(check().is_null());
    state.erase("spool_binding");
    state["toolheads"][2]["slot"] = 1;
    assert(check().is_null());
    state["toolheads"][2]["slot"] = nullptr;
    state["toolheads"][3]["idx"]  = 2;
    assert(check().is_null());
    state["toolheads"][3]["idx"] = 3;
    state["tag_op"]["busy"]      = true;
    assert(check().is_null());
    state["tag_op"]["busy"] = false;
    const auto late         = [&](const std::string& url) {
        auto result = get(url);
        if (url == "/multiace/api/state")
            result["toolheads"][2]["head_source_known"] = true;
        return result;
    };
    assert(command(read(late, state, "fixture", 7, original, true), request).is_null());
    state["expanded_topology"] = true;
    assert(check().is_null());
    state.erase("expanded_topology");
    auto equivalent       = original.heads[2];
    equivalent["brand"]   = "generic";
    equivalent["subtype"] = "";
    auto canonical        = material_choices(equivalent, Json::array(), Json::object(), state)["PLA"];
    assert(canonical["brand"] == "Generic" && canonical["subtype"] == "Basic");
    ++pid;
    assert(check().is_null());
    --pid;
    eventtime = 2;
    assert(check().is_null());
    eventtime      = 1000;
    version["web"] = "2.00";
    assert(check().is_null());
    version["web"] = "2.01+6f11b089";
    assert(read(get, state, "fixture", 7, original).heads.empty());
    version["printer"] = {{"firmware_version", "2.2.0"}};
    firmware_build     = "unsupported";
    assert(read(get, state, "fixture", 7, original).heads.empty());
    firmware_build    = "rolling-1721d0f";
    const auto paired = read(get, state, "fixture", 7, original);
    assert(paired.heads.size() == 4);
    assert(command(paired, request).is_null()); // Dialog opened on the other build.
    auto paired_request        = request;
    paired_request["expected"] = paired.heads[2];
    assert(command(paired, paired_request) == sent);
    auto physical         = state;
    physical["mode"]      = "head";
    physical["ace_heads"] = {3};
    for (int i = 0; i < 4; i++) {
        physical["head_feeder"][std::to_string(i)] = i < 3;
        physical["toolheads"][i]["feeder"]         = i < 3;
    }
    physical["spool_binding"]["h2"] = "21";
    const auto physical_layout      = read(get, physical, "fixture", 7, paired);
    assert(physical_layout.heads.size() == 2 && physical_layout.heads[0]["tool"] == 0 && physical_layout.heads[1]["tool"] == 1);
    for (const auto& unverified : {"2.01", "2.01+6f11b088", "2.01+6f11b089-test"}) {
        version["web"] = unverified;
        assert(read(get, state, "fixture", 7, original).heads.empty());
    }
    version["web"]          = "2.01+8f956c2d";
    auto& cfg               = status["print_task_config"];
    cfg["filament_type"][2] = "PETG";
    assert(!verified(read(get, state, "fixture", 7, original), request));
    cfg["filament_color_rgba"][2]               = "AA2222FF";
    cfg["filament_color_multi"][2]["colors"][0] = "AA2222";
    assert(verified(read(get, state, "fixture", 7, original), request));
    assert(check().is_null());
    std::cout << "PASS exact edit envelope, no-op, stale selection, locks, version, busy guards and readback\n";
}

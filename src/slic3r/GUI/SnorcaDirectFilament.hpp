#pragma once

#include "SnorcaDeviceCanvasData.hpp"
#include <chrono>

namespace Slic3r::GUI::DirectFilament {
using DeviceCanvasData::Json;
using DeviceCanvasData::string;
using DeviceCanvasData::yes;
using DeviceCanvasData::index;

inline const Json& field(const Json& parent, std::string name)
{
    static const Json absent;
    const auto        it = parent.find(name);
    return it == parent.end() ? absent : *it;
}

inline const Json& channel(const Json& config, const char* name, int tool)
{
    static const Json absent;
    const auto&       values = field(config, name);
    return values.is_array() && values.size() == 4 && tool >= 0 && tool < 4 ? values[tool] : absent;
}

inline bool idle(const Json& phase)
{
    return phase == "idle" || phase == "ready" || phase == "standby" || phase == "complete" || phase == "cancelled";
}

inline bool vacant(const Json& value) { return value.is_null() || value == 0 || value == "" || value == "0"; }

// Only literal firmware material names can become quoted macro arguments.
inline bool name_ok(const std::string& text)
{
    return text.size() <= 64 && std::all_of(text.begin(), text.end(), [](unsigned char c) {
               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_' ||
                      c == '+' || c == '.' || c == '/';
           });
}

inline std::string upper(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return value;
}

inline bool direct_route(const Json& state, const Json& head, int tool)
{
    if (!DeviceCanvasData::valid_state(state) || tool < 0 || tool >= 4 || !yes(head, "module_exist") || !head.contains("ace") ||
        !field(head, "ace").is_null() || !head.contains("slot") || !field(head, "slot").is_null() ||
        field(head, "head_source_known") != false || field(head, "load_failed") != false)
        return false;
    if (yes(state, "expanded_topology"))
        return false;
    for (const auto& unit : state["aces"])
        if (yes(unit, "connected") && index(unit, "idx") < 0)
            return false;
    bool seen[4] = {};
    if (state["toolheads"].size() != 4)
        return false;
    for (const auto& row : state["toolheads"]) {
        const int idx = index(row, "idx");
        if (idx < 0 || seen[idx])
            return false;
        seen[idx] = true;
    }
    if (DeviceCanvasData::verified_normal_direct(state))
        return true;
    const auto& mode = field(state, "mode");
    if (mode == "head") {
        const auto& assigned = field(state, "ace_heads");
        if (!assigned.is_array() || std::find(assigned.begin(), assigned.end(), tool) != assigned.end())
            return false;
        const auto& configured = field(field(state, "head_feeder"), std::to_string(tool));
        return configured == true && (yes(head, "feeder") || yes(head, "manual"));
    }
    return (mode == "multi" || mode == "single" || mode == "normal") && yes(head, "manual");
}

inline Json describe(const Json& state, const Json& head, const Json& status, unsigned generation, const Json& boot)
{
    const int tool = index(head, "idx");
    if (!direct_route(state, head, tool) || !idle(field(state, "printer_state")) || !idle(field(field(status, "print_stats"), "state")) ||
        field(field(status, "virtual_sdcard"), "is_active") != false ||
        !(field(field(status, "idle_timeout"), "state") == "Idle" || field(field(status, "idle_timeout"), "state") == "Ready") ||
        field(field(status, "webhooks"), "state") != "ready" || field(state, "swap_in_progress") != false ||
        field(state, "unload_all_active") != false || yes(state, "locate_busy") || field(field(state, "calibration"), "state") != "idle" ||
        !field(field(state, "bg_swap"), "busy").empty() || yes(field(state, "tag_op"), "busy"))
        return {};
    const auto key = std::to_string(tool);
    if (!vacant(field(field(state, "spool_binding"), "h" + key)) || !vacant(field(field(state, "head_tag_seen"), key)) ||
        !vacant(field(field(state, "head_tag_uid"), key)) || !vacant(field(head, "reader_spool_id")) || !vacant(field(head, "sku")) ||
        !vacant(field(head, "source")))
        return {};
    const auto& config = field(status, "print_task_config");
    const auto  val    = [&](const char* name) -> const Json& { return channel(config, name, tool); };
    if (val("filament_exist") != true || val("filament_edit") != true || val("filament_official") != false || val("filament_sku") != 0 ||
        val("filament_spool_id") != 0)
        return {};
    const auto& multi  = val("filament_color_multi");
    const auto& colors = field(multi, "colors");
    if (field(multi, "nums") != 1 || field(multi, "mode") != 0 || field(multi, "alpha") != 255 || !colors.is_array() ||
        colors.size() != 1 || !colors.front().is_string() || !val("filament_color_rgba").is_string())
        return {};
    const auto rgb = upper(colors.front().get<std::string>());
    if (!DeviceCanvasData::hex_colour("#" + rgb) || upper(val("filament_color_rgba").get<std::string>()) != rgb + "FF")
        return {};
    for (const auto key : {"filament_type", "filament_vendor", "filament_sub_type"})
        if (!val(key).is_string() || !name_ok(val(key).get<std::string>()))
            return {};
    if (val("filament_type") == "" || val("filament_type") == "NONE")
        return {};
    return {{"tool", tool},
            {"generation", generation},
            {"boot", boot},
            {"mode", state["mode"]},
            {"manual", yes(head, "manual")},
            {"feeder", yes(head, "feeder")},
            {"material", val("filament_type")},
            {"brand", val("filament_vendor")},
            {"subtype", val("filament_sub_type")},
            {"color", "#" + rgb}};
}

// Stock picker keeps supported identity fields when switching material.
inline Json material_choices(const Json& target, const Json& materials, const Json& db, const Json& state)
{
    Json       choices = Json::object();
    const auto current = string(target, "material"), brand = string(target, "brand"), subtype = string(target, "subtype");
    const auto folded = [](const std::string& text) {
        const auto first = text.find_first_not_of(' '), last = text.find_last_not_of(' ');
        return first == std::string::npos ? std::string{} : upper(text.substr(first, last - first + 1));
    };
    const auto vendor_key = folded(brand), sub_key = folded(subtype);
    const auto canon_brand = vendor_key.empty() || vendor_key == "GENERIC" ? "Generic" : brand;
    const auto canon_sub   = sub_key.empty() || sub_key == "BASIC" || sub_key == "GENERIC" ? "Basic" : subtype;
    choices[current]       = {{"brand", canon_brand}, {"subtype", canon_sub}};
    for (const auto& value : materials) {
        const auto material = value.get<std::string>();
        if (material.find_first_not_of(' ') == std::string::npos || upper(material) == "NONE" || material == current)
            continue;
        const auto& vendors = field(db, material);
        if (!vendors.is_object())
            continue;
        std::string key = upper(brand + "_" + material);
        std::replace(key.begin(), key.end(), ' ', '_');
        bool        tipform_vendor = false;
        const auto& tables         = field(field(state, "tipform"), "tables");
        if (tables.is_array())
            for (const auto& t : tables)
                if (t.is_string()) {
                    const auto table = upper(t.get<std::string>());
                    if (table.substr(0, table.find('@')) == key)
                        tipform_vendor = true;
                }
        auto next_brand = canon_brand;
        if (!vendors.contains(canon_brand) && !tipform_vendor) {
            if (!vendors.contains("Generic"))
                continue;
            next_brand = "Generic";
        }
        const auto& subtypes = field(vendors, next_brand);
        const bool  known    = subtypes.is_array() && std::find(subtypes.begin(), subtypes.end(), canon_sub) != subtypes.end();
        choices[material]    = {{"brand", next_brand}, {"subtype", known ? canon_sub : "Basic"}};
    }
    return choices;
}

struct Snapshot
{
    Json   heads = Json::array(), materials = Json::array(), defaults = Json::object(), boot;
    double clock_offset = 0;
    int    pid          = 0;
};

template<class Read>
Snapshot read(Read&& get, const Json& state, const std::string& serial, unsigned gen, const Snapshot& previous, bool fresh_route = false)
{
    Snapshot out;
    if (!DeviceCanvasData::valid_state(state) || !idle(field(state, "printer_state")) || serial.empty())
        return out;
    if (std::none_of(state["toolheads"].begin(), state["toolheads"].end(),
                     [&](const Json& h) { return direct_route(state, h, index(h, "idx")); }))
        return out;
    const Json version = get("/multiace/api/version");
    const auto release = string(version, "web");
    const bool paired  = release == "2.01+6f11b089";
    if (yes(version, "mock") || (!paired && release != "2.01+8f956c2d"))
        return out;
    if (paired && string(field(version, "printer"), "firmware_version") != "2.2.0")
        return out;
    const Json  machine = get("/machine/system_info");
    const auto& product = field(field(field(machine, "result"), "system_info"), "product_info");
    if (string(product, "machine_type") != "Snapmaker U1" || string(product, "serial_number") != serial)
        return out;
    const Json  info    = get("/printer/info");
    const auto& process = field(info, "result");
    if (field(process, "state") != "ready" || !field(process, "process_id").is_number_integer())
        return out;
    if (paired && string(process, "software_version") != "rolling-1721d0f")
        return out;
    out.pid = process["process_id"].get<int>();
    if (out.pid <= 0)
        return out;
    const Json  db   = get("/multiace/api/materials");
    const auto& list = field(db, "materials");
    if (!list.is_array() || list.size() > 256)
        return out;
    for (const auto& m : list)
        if (m.is_string() && !m.get<std::string>().empty() && name_ok(m.get<std::string>()))
            out.materials.push_back(m);
    if (out.materials.empty())
        return out;

    const auto started = std::chrono::steady_clock::now();
    const Json latest  = fresh_route ? get("/multiace/api/state") : state;
    if (!DeviceCanvasData::valid_state(latest))
        return out;
    const Json  q      = get("/printer/objects/query?print_task_config&print_stats&virtual_sdcard&idle_timeout&webhooks");
    const auto& result = field(q, "result");
    if (std::chrono::steady_clock::now() - started > std::chrono::seconds(3) || !field(result, "eventtime").is_number())
        return out;
    const auto now   = std::chrono::steady_clock::now().time_since_epoch();
    out.clock_offset = std::chrono::duration<double>(now).count() - result["eventtime"].get<double>();
    // Klipper's eventtime is seconds since boot. Preserve the opaque token across polls
    // while the firmware process and measured clock origin agree.
    if (out.pid == previous.pid && !previous.boot.is_null() && std::abs(out.clock_offset - previous.clock_offset) < 2.0) {
        out.boot         = previous.boot;
        out.clock_offset = previous.clock_offset;
    } else
        out.boot = std::chrono::duration_cast<std::chrono::microseconds>(now).count();
    for (const auto& head : latest["toolheads"]) {
        auto target = describe(latest, head, field(result, "status"), gen, out.boot);
        if (!target.is_null()) {
            target["release"] = release;
            out.heads.push_back(target);
            out.defaults[std::to_string(index(head, "idx"))] = material_choices(target, out.materials, field(db, "db"), latest);
        }
    }
    return out;
}

inline Json command(const Snapshot& snapshot, const Json& request)
{
    const auto& expected = field(request, "expected");
    if (!expected.is_object() || std::count(snapshot.heads.begin(), snapshot.heads.end(), expected) != 1)
        return {};
    const auto  material = string(request, "material"), color = upper(string(request, "color"));
    const auto& resolved = field(field(snapshot.defaults, std::to_string(index(expected, "tool"))), material);
    if (!resolved.is_object() || field(request, "resolved") != resolved || !DeviceCanvasData::hex_colour(color) ||
        (material == expected["material"] && color == expected["color"]))
        return {};
    const auto quoted = [](const std::string& s) { return "\"" + s + "\""; };
    return {{"name", "SET_PRINT_FILAMENT_CONFIG"},
            {"args",
             {{"CONFIG_EXTRUDER", expected["tool"]},
              {"FILAMENT_TYPE", quoted(material)},
              {"VENDOR", quoted(string(resolved, "brand"))},
              {"FILAMENT_SUBTYPE", quoted(string(resolved, "subtype"))},
              {"FILAMENT_COLOR_RGBA", color.substr(1) + "FF"}}}};
}

inline bool verified(const Snapshot& snapshot, const Json& request)
{
    auto wanted = field(request, "expected");
    if (!wanted.is_object())
        return false;
    wanted["brand"]    = string(field(request, "resolved"), "brand");
    wanted["subtype"]  = string(field(request, "resolved"), "subtype");
    wanted["material"] = string(request, "material");
    wanted["color"]    = upper(string(request, "color"));
    return std::count(snapshot.heads.begin(), snapshot.heads.end(), wanted) == 1;
}
} // namespace Slic3r::GUI::DirectFilament

#ifndef slic3r_SnorcaReviewInventory_hpp_
#define slic3r_SnorcaReviewInventory_hpp_

#include "SnorcaFilamentSync.hpp"

namespace Slic3r {
namespace SnorcaReviewDetail {
using nlohmann::json;
using SnorcaFilamentSync::detail::index;
using SnorcaFilamentSync::detail::indexed;
using SnorcaFilamentSync::detail::text;

inline std::string material(const json &row)
{
    auto s = text(row, "material");
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    s = SnorcaFilamentSync::detail::upper(s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1));
    return s == "NONE" ? std::string() : s;
}

inline std::string color(const json &row)
{
    return SnorcaFilamentSync::detail::color_text(text(row, "color"));
}

inline bool same_spool(const json &live, const json &state)
{
    return !material(live).empty() && material(live) == material(state) &&
           !color(live).empty() && color(live) == color(state);
}

// The caller supplies the result.status object from a fresh Moonraker query.
// It may supply an explicit empty ACE inventory after /objects/list proves
// Klipper has no ACE object. Missing telemetry is never proof of zero units.
inline bool zero_units(const json &status)
{
    if (!status.is_object() || !status.contains("ace")) return false;
    const auto &ace = status.at("ace");
    if (!ace.is_object() || !ace.contains("aces") || !ace.at("aces").is_array()) return false;
    const auto &units = ace.at("aces");
    if (units.empty())
        return ace.contains("device_count") && ace.at("device_count").is_number_integer() && ace.at("device_count") == 0;
    return std::all_of(units.begin(), units.end(), [](const json &unit) {
        return unit.is_object() && ((unit.contains("connected") && unit.at("connected") == false) ||
                                    (unit.contains("unit_present") && unit.at("unit_present") == false));
    });
}

inline json direct_targets(const json &status)
{
    json targets = json::array();
    if (!zero_units(status) || !status.contains("print_task_config")) return targets;
    const auto &cfg = status.at("print_task_config");
    if (!cfg.is_object() || !cfg.contains("filament_type") || !cfg.at("filament_type").is_array() ||
        !cfg.contains("filament_color_rgba") || !cfg.at("filament_color_rgba").is_array()) return targets;
    const auto &types = cfg.at("filament_type"), &colors = cfg.at("filament_color_rgba");
    for (size_t h = 0; h < 4 && h < types.size() && h < colors.size(); ++h) {
        const std::string name = "filament_motion_sensor e" + std::to_string(h) + "_filament";
        if (!status.contains(name) || !status.at(name).is_object()) continue;
        const auto &sensor = status.at(name);
        if (!sensor.contains("enabled") || sensor.at("enabled") != true ||
            !sensor.contains("filament_detected") || sensor.at("filament_detected") != true ||
            !types[h].is_string() || !colors[h].is_string()) continue;
        const auto rgba = colors[h].get<std::string>();
        if ((rgba.size() != 6 && rgba.size() != 8) || rgba == "00000000" ||
            rgba.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) continue;
        json row = {{"kind","pin"},{"head",h},{"id","feeder-" + std::to_string(h)},
                    {"material",types[h]},{"color","#" + rgba.substr(0,6)}};
        row["color"] = color(row);
        row["material"] = material(row);
        if (!row.at("material").get_ref<const std::string&>().empty()) targets.push_back(std::move(row));
    }
    return targets;
}
} // namespace SnorcaReviewDetail

// Read-only display inventory. IDs describe physical feeds, independent of which
// assignment representation the firmware subsequently returns for the sliced job.
inline nlohmann::json snorca_review_inventory(const nlohmann::json &state, const nlohmann::json &livedata,
                                             const nlohmann::json &direct_status)
{
    using namespace SnorcaReviewDetail;
    const auto &ctx = livedata.at("head_ctx"), &live_slots = livedata.at("live_slots");
    if (!ctx.is_object() || !live_slots.is_array())
        throw std::invalid_argument("Cannot read the current multiACE filament inventory.");
    const auto units = indexed(state.at("aces"), "ACE units");
    std::set<int> online;
    for (const auto &unit : units) {
        const auto &u = *unit.second;
        if (u.contains("connected") && u.at("connected") == true &&
            (!u.contains("unit_present") || u.at("unit_present") == true))
            online.insert(unit.first);
    }
    if (ctx.contains("connected_aces") && !ctx.at("connected_aces").is_null()) {
        const auto &reported = ctx.at("connected_aces");
        if (!reported.is_array()) throw std::invalid_argument("Invalid connected ACE inventory.");
        std::set<int> live;
        for (const auto &v : reported) {
            if (!live.insert(index(v, "connected ACE")).second)
                throw std::invalid_argument("Duplicate connected ACE.");
        }
        if (live != online) throw std::invalid_argument("Connected ACE units changed. Refresh the filament selection.");
    }
    if (online.empty()) return live_slots.empty() ? direct_targets(direct_status) : json::array();

    const auto mode = text(ctx, "mode");
    const bool multi = mode == "multi" || mode == "single";
    if (mode != "head" && !multi) throw std::invalid_argument("Unsupported multiACE supply mode.");
    const auto state_mode = text(state, "mode");
    if (mode != state_mode && !(multi && (state_mode == "multi" || state_mode == "single")))
        throw std::invalid_argument("Supply mode changed. Refresh the filament selection.");

    std::map<int,int> wired;
    std::set<int> ace_heads;
    if (!multi) {
        auto heads = ctx.value("ace_heads", json::array());
        if (!heads.is_array()) throw std::invalid_argument("Invalid ACE toolhead list.");
        // Older head-mode firmware reports a single wired ACE head.
        if (heads.empty() && ctx.contains("ace_head")) heads.push_back(ctx.at("ace_head"));
        for (const auto &head : heads) {
            const int h = index(head, "ACE toolhead");
            const auto key = std::to_string(h);
            const int a = index(ctx.at("head_ace").at(key), "wired ACE");
            if (state.contains("head_ace") && state.at("head_ace").contains(key) && state.at("head_ace").at(key) != a)
                throw std::invalid_argument("ACE wiring changed. Refresh the filament selection.");
            if (!ace_heads.insert(h).second || !wired.emplace(a, h).second)
                throw std::invalid_argument("Ambiguous ACE to toolhead wiring.");
        }
    }
    json targets = json::array();
    std::set<int> feeder_heads;
    const auto &feeders = ctx.at(multi ? "manual_heads" : "feeders");
    const auto tools = indexed(state.at("toolheads"), "toolheads");
    if (!feeders.is_array()) throw std::invalid_argument("Invalid feeder list.");
    for (const auto &f : feeders) {
        const int h = index(f.at("head"), "feeder head");
        if (!feeder_heads.insert(h).second || ace_heads.count(h))
            throw std::invalid_argument("Ambiguous feeder wiring.");
        if (!tools.count(h)) continue;
        const auto &tool = *tools.at(h);
        const char *role = multi ? "manual" : "feeder";
        const char *sensor = multi ? "filament_at_extruder" : "filament_detected";
        if (tool.contains(role) && tool.at(role) == true && tool.contains(sensor) &&
            tool.at(sensor) == true && same_spool(f, tool))
            targets.push_back({{"id","feeder-" + std::to_string(h)},{"kind","pin"},{"head",h},
                               {"material",material(f)},{"color",color(f)}});
    }

    std::set<std::pair<int,int>> seen;
    for (const auto &slot : live_slots) {
        const int a = index(slot.at("ace"), "ACE index"), s = index(slot.at("slot"), "slot");
        if (!seen.emplace(a,s).second) throw std::invalid_argument("Duplicate live ACE slot.");
        if (!online.count(a) || (!multi && !wired.count(a)) || (multi && feeder_heads.count(s))) continue;
        const auto &u = *units.at(a);
        if (u.contains("presence_sensor") && u.at("presence_sensor") != true) continue;
        const auto slots = indexed(u.at("slots"), "ACE slots");
        if (!slots.count(s)) continue;
        const auto &physical = *slots.at(s);
        const auto source = text(physical, "source"), slot_state = text(physical, "state");
        if ((source != "rfid" && source != "override") ||
            (slot_state != "ready" && slot_state != "feeding" && slot_state != "assist") ||
            !same_spool(slot, physical)) continue;
        targets.push_back({{"id","slot-" + std::to_string(a) + "-" + std::to_string(s)},{"kind","ace"},
                           {"head",multi ? s : wired.at(a)},{"ace",a},{"slot",s},
                           {"material",material(slot)},{"color",color(slot)}});
    }
    return targets;
}
} // namespace Slic3r
#endif

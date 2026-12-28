#pragma once
// SNORCA (2026-12-05, user report: a 3rd ACE 2 Pro showed 12 loaded / 12 slots but the sidebar
// nozzle panel drew only two ACE columns): how many slot cells the sidebar draws for one nozzle.
//
// Cause: the cell count came only from the PRINTER PROFILE (fos_mms_unit_count in multi mode,
// fos_mms_head_ace in head mode). Filament sync deliberately never rewrites those profile
// settings, so a profile set up with two units kept drawing two columns after a third unit was
// connected and synced, and the third unit's four filaments had no cell.
//
// Rule now: the profile value is a floor, raised by
//  1. every ACE unit that a synced printer filament row comes from. A synced row's identity is
//     the "key" in its fos_filament_sync ownership JSON, "<printer id>|ACE:<unit>:<slot>"
//     (SnorcaFilamentSync.hpp);
//  2. every slot a filament is actually mapped to (fos_filament_mms_slot), synced or not. A
//     filament placed by hand in the nozzle map, or a synced row moved by hand, can sit beyond
//     the profile's unit count (the map keeps such over-capacity pins); it gets its cell too,
//     so no mapped filament is left without one.
// Pure: no wx and no config types, so tests/slic3rutils/FosSlotColumns_standalone.cpp runs it.
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace Slic3r { namespace GUI {

struct FosSlotLayoutInput
{
    int                        mms_system = 0; // 0 = no supply system
    int                        topology   = 0; // MultiMaterialTopology: 0 normal, 1 multi, 2 head
    int                        unit_count = 0; // fos_mms_unit_count (0 = unknown)
    std::vector<unsigned char> head_ace;       // fos_mms_head_ace
    std::vector<int>           filament_nozzle; // fos_filament_nozzle (-1 = not mapped)
    std::vector<int>           filament_slot;   // fos_filament_mms_slot (0-based slot on that nozzle)
    std::vector<std::string>   filament_sync;   // fos_filament_sync ownership JSON, "" = hand-made row
    // Live display-only status, scoped to a verified selected printer. Missing status is unknown.
    std::vector<int>           online_units;
    std::vector<int>           offline_units;
    std::vector<int>           direct_heads; // explicit live multi-mode manual/external toolheads
};

// Highest 0-based slot a filament is mapped to on nozzle `nozzle` (any nozzle when `nozzle` is
// npos), or -1. Slots outside 0..max_slots-1 are ignored: the panel draws those on slot 1.
inline int fos_highest_mapped_slot(const FosSlotLayoutInput &in, size_t nozzle, int max_slots)
{
    int top = -1;
    const size_t n = std::min(in.filament_nozzle.size(), in.filament_slot.size());
    for (size_t f = 0; f < n; ++f) {
        const int nz = in.filament_nozzle[f], sl = in.filament_slot[f];
        if (nz < 0 || sl < 0 || sl >= max_slots)
            continue;
        if (nozzle == size_t(-1) || size_t(nz) == nozzle)
            top = std::max(top, sl);
    }
    return top;
}

// ACE unit of a synced row, or -1 when the row is not a synced ACE slot.
inline int fos_synced_ace_unit(const std::string &ownership)
{
    if (ownership.empty())
        return -1;
    std::string key;
    try {
        const auto j = nlohmann::json::parse(ownership);
        if (!j.is_object() || !j.contains("key") || !j["key"].is_string())
            return -1;
        key = j["key"].get<std::string>();
    } catch (...) {
        return -1;
    }
    const size_t at = key.rfind("|ACE:");
    if (at == std::string::npos)
        return -1;
    const std::string rest = key.substr(at + 5); // "<unit>:<slot>"
    const size_t colon = rest.find(':');
    if (colon == 0 || colon == std::string::npos || colon > 2)
        return -1;
    for (size_t k = 0; k < colon; ++k)
        if (rest[k] < '0' || rest[k] > '9')
            return -1;
    return std::stoi(rest.substr(0, colon));
}

// A preserved project filament is not proof that its physical ACE lane contains a spool.
inline bool fos_synced_ace_unavailable(const std::string &ownership)
{
    const auto data = nlohmann::json::parse(ownership, nullptr, false);
    return data.is_object() && data.contains("available") && data["available"] == false &&
           fos_synced_ace_unit(ownership) >= 0;
}

// Number of slot cells for nozzle `nozzle`, at most `max_slots`.
inline int fos_slot_columns(const FosSlotLayoutInput &in, size_t nozzle, int max_slots)
{
    if (in.mms_system == 0 || max_slots < 1)
        return 1;
    if (in.topology == 1) {
        // multi: every unit feeds every nozzle, one cell per unit, same count on every row.
        int n = std::max(1, in.unit_count);
        for (int unit : in.online_units)
            if (unit >= 0 && unit < max_slots) n = std::max(n, unit + 1);
        for (const auto &own : in.filament_sync) {
            const int unit = fos_synced_ace_unit(own);
            if (unit >= 0)
                n = std::max(n, unit + 1);
        }
        // A filament mapped to slot s on any nozzle means unit s+1 exists, and in multi mode
        // that unit feeds every nozzle.
        n = std::max(n, fos_highest_mapped_slot(in, size_t(-1), max_slots) + 1);
        return std::min(n, max_slots);
    }
    if (in.topology == 2) {
        // head: a unit-driven nozzle has the unit's four slots, a side-fed nozzle one.
        bool driven = nozzle < in.head_ace.size() && in.head_ace[nozzle];
        for (size_t f = 0; !driven && f < in.filament_sync.size(); ++f)
            driven = f < in.filament_nozzle.size() && in.filament_nozzle[f] == int(nozzle) &&
                     fos_synced_ace_unit(in.filament_sync[f]) >= 0;
        // A filament mapped beyond slot 1 of this nozzle means a unit drives it.
        if (!driven)
            driven = fos_highest_mapped_slot(in, nozzle, max_slots) >= 1;
        return driven ? max_slots : 1;
    }
    return 1;
}

// The direct feed exception comes only from the current scoped snapshot.
// An EXTERNAL ownership row retained from another printer/project is not
// evidence of a current manual route. Unknown status keeps the profile floor.
inline bool fos_external_slot_zero(const FosSlotLayoutInput &in, size_t nozzle)
{
    return std::find(in.direct_heads.begin(), in.direct_heads.end(), int(nozzle)) != in.direct_heads.end();
}

// Physical slot IDs for the Prepare strip. Keep normal/head behavior and the
// configured floor when status is unknown. Only an explicitly confirmed offline
// unit is hidden in multi topology, even if its retained project row is mapped.
// Connected empty lanes still get their cell, and physical IDs never shift.
inline std::vector<int> fos_visible_slot_ids(const FosSlotLayoutInput &in, size_t nozzle, int max_slots)
{
    std::vector<int> ids;
    const int columns = fos_slot_columns(in, nozzle, max_slots);
    for (int slot = 0; slot < columns; ++slot) {
        const bool offline = in.mms_system != 0 && in.topology == 1 &&
            std::find(in.offline_units.begin(), in.offline_units.end(), slot) != in.offline_units.end() &&
            std::find(in.online_units.begin(), in.online_units.end(), slot) == in.online_units.end();
        // A multi-mode manual/direct head still receives its own physical
        // side-feed at slot 0 even while ACE1 is offline. Never hide that feed.
        if (!offline || (slot == 0 && fos_external_slot_zero(in, nozzle))) ids.push_back(slot);
    }
    return ids;
}

inline bool fos_same_slot_ids(const std::vector<int> &built, const std::vector<int> &wanted)
{
    return built == wanted;
}

}} // namespace Slic3r::GUI

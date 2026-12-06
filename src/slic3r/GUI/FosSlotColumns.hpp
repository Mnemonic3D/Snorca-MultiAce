#pragma once
// SNORCA (2026-12-05, user report: a 3rd ACE 2 Pro showed 12 loaded / 12 slots but the sidebar
// nozzle panel drew only two ACE columns): how many slot cells the sidebar draws for one nozzle.
//
// Cause: the cell count came only from the PRINTER PROFILE (fos_mms_unit_count in multi mode,
// fos_mms_head_ace in head mode). Filament sync deliberately never rewrites those profile
// settings, so a profile set up with two units kept drawing two columns after a third unit was
// connected and synced, and the third unit's four filaments had no cell.
//
// Rule now: the profile value is a floor; every ACE unit that a synced printer filament row
// comes from also gets its cells. A synced row's identity is the "key" in its fos_filament_sync
// ownership JSON, "<printer id>|ACE:<unit>:<slot>" (SnorcaFilamentSync.hpp). Hand-mapped rows
// (no ownership) never add cells, so a stale or over-capacity manual map looks as before.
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
    std::vector<int>           filament_nozzle; // fos_filament_nozzle
    std::vector<std::string>   filament_sync;   // fos_filament_sync ownership JSON, "" = hand-made row
};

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

// Number of slot cells for nozzle `nozzle`, at most `max_slots`.
inline int fos_slot_columns(const FosSlotLayoutInput &in, size_t nozzle, int max_slots)
{
    if (in.mms_system == 0 || max_slots < 1)
        return 1;
    if (in.topology == 1) {
        // multi: every unit feeds every nozzle, one cell per unit, same count on every row.
        int n = std::max(1, in.unit_count);
        for (const auto &own : in.filament_sync) {
            const int unit = fos_synced_ace_unit(own);
            if (unit >= 0)
                n = std::max(n, unit + 1);
        }
        return std::min(n, max_slots);
    }
    if (in.topology == 2) {
        // head: a unit-driven nozzle has the unit's four slots, a side-fed nozzle one.
        bool driven = nozzle < in.head_ace.size() && in.head_ace[nozzle];
        for (size_t f = 0; !driven && f < in.filament_sync.size(); ++f)
            driven = f < in.filament_nozzle.size() && in.filament_nozzle[f] == int(nozzle) &&
                     fos_synced_ace_unit(in.filament_sync[f]) >= 0;
        return driven ? max_slots : 1;
    }
    return 1;
}

}} // namespace Slic3r::GUI

// SNORCA (2026-12-05): standalone proof for the sidebar nozzle panel's slot cells (FosSlotColumns.hpp).
// User report: with a 3rd ACE 2 Pro the banner said 12 loaded / 12 slots, but the panel under the
// nozzle diameters drew only two ACE columns. The printer inventory goes through the real
// SnorcaFilamentSync::normalize() and plan_exact(), as the sync does, and the project rows are
// built the way SnorcaFilamentSyncGui.inc writes fos_filament_nozzle / fos_filament_mms_slot /
// fos_filament_sync. Build: c++ -std=c++17 -I src -I deps_src <this file>.
#include "slic3r/Utils/SnorcaFilamentPlan.hpp"
#include "slic3r/GUI/FosSlotColumns.hpp"
#include <cassert>
#include <iostream>
using nlohmann::json;
using namespace Slic3r::GUI;
using Slic3r::SnorcaFilamentSync::normalize;
using Slic3r::SnorcaFilamentSync::plan_exact;

static const int SLOTS = 4; // FOS_MMS_SLOTS

// The rule before this fix (Plater.cpp update_nozzle_settings_now at 7d22268), kept for the
// before/after comparison.
static int legacy_columns(const FosSlotLayoutInput& in, size_t i)
{
    if (in.mms_system == 0)
        return 1;
    if (in.topology == 1)
        return std::max(1, in.unit_count);
    if (in.topology == 2)
        return (i < in.head_ace.size() && in.head_ace[i]) ? SLOTS : 1;
    return 1;
}

static json multi_state(int units)
{
    json st = {{"mode", "multi"}, {"aces", json::array()}, {"toolheads", json::array()}};
    for (int h = 0; h < 4; ++h)
        st["toolheads"].push_back({{"idx", h}, {"ace", 0}, {"slot", h}, {"manual", false}});
    const char* colors[] = {"#000000", "#FFFFFF", "#FF0000", "#00FF00"};
    for (int a = 0; a < units; ++a) {
        json slots = json::array();
        for (int s = 0; s < 4; ++s)
            slots.push_back({{"idx", s}, {"state", "ready"}, {"material", "PLA"}, {"color", colors[s]}, {"source", "rfid"}});
        st["aces"].push_back({{"idx", a}, {"connected", true}, {"slots", slots}});
    }
    return st;
}

// The project after a sync: what SnorcaFilamentSyncGui.inc stores for each planned row.
struct Project { std::vector<int> nozzle, slot; std::vector<std::string> sync; };
static Project synced(const json& state)
{
    const json inv = normalize(state, "TEST", "192.168.4.30");
    const json compatible = json::array({{{"name", "Generic PLA"}, {"material", "PLA"}, {"generic", true}}});
    const json current = {{"rows", json::array()}, {"used", json::array()}};
    const json planned = plan_exact(current, inv, compatible, true, 32);
    Project p;
    for (const auto& row : planned.at("rows")) {
        p.nozzle.push_back(row.at("nozzle").get<int>());
        p.slot.push_back(row.at("mms_slot").get<int>());
        p.sync.push_back(row.at("ownership").empty() ? std::string() : row.at("ownership").dump());
    }
    return p;
}

static FosSlotLayoutInput input(int topology, int unit_count, std::vector<unsigned char> head_ace, const Project& p)
{
    FosSlotLayoutInput in;
    in.mms_system = 1;
    in.topology = topology;
    in.unit_count = unit_count;
    in.head_ace = std::move(head_ace);
    in.filament_nozzle = p.nozzle;
    in.filament_slot = p.slot;
    in.filament_sync = p.sync;
    return in;
}

// Every synced filament must have a drawn cell: slot index < cells on its nozzle.
static int missing_cells(const FosSlotLayoutInput& in, const Project& p, int (*columns)(const FosSlotLayoutInput&, size_t))
{
    int missing = 0;
    for (size_t f = 0; f < p.nozzle.size(); ++f)
        if (p.nozzle[f] >= 0 && p.slot[f] >= columns(in, size_t(p.nozzle[f])))
            ++missing;
    return missing;
}
static int fixed_columns(const FosSlotLayoutInput& in, size_t i) { return fos_slot_columns(in, i, SLOTS); }
// The first version of this fix counted synced units only, not mapped slots. Same rule with the
// mapped slots withheld, kept for the before/after comparison of the hand-placed case.
static int synced_only_columns(const FosSlotLayoutInput& in, size_t i)
{
    FosSlotLayoutInput copy = in;
    copy.filament_slot.clear();
    return fos_slot_columns(copy, i, SLOTS);
}

int main()
{
    // --- multi mode, one to four units, profile "Supply units" left at each older value.
    for (int units = 1; units <= 4; ++units) {
        const Project p = synced(multi_state(units));
        assert(int(p.nozzle.size()) == 4 * units);
        for (int profile = 0; profile <= 4; ++profile) {
            const auto in = input(1, profile, {}, p);
            const int want = std::max(units, std::max(profile, 1));
            for (size_t n = 0; n < 4; ++n)
                assert(fixed_columns(in, n) == std::min(want, SLOTS));
            assert(missing_cells(in, p, fixed_columns) == 0);
        }
    }
    std::cout << "PASS: multi mode, 1-4 units x profile count 0-4: one column per synced unit, no filament without a cell\n";

    // --- the reported case: profile says 2 units, printer now has 3 ACE 2 Pro (12 slots).
    {
        const Project p = synced(multi_state(3));
        const auto in = input(1, 2, {}, p);
        const int before = legacy_columns(in, 0), after = fixed_columns(in, 0);
        const int lost_before = missing_cells(in, p, legacy_columns), lost_after = missing_cells(in, p, fixed_columns);
        std::cout << "3 ACE units, profile count 2: columns before fix " << before << ", after fix " << after
                  << "; filaments without a cell before " << lost_before << ", after " << lost_after << "\n";
        assert(before == 2 && lost_before == 4);
        assert(after == 3 && lost_after == 0);
        // One and two units with a matching profile: unchanged from before.
        for (int units = 1; units <= 2; ++units) {
            const Project q = synced(multi_state(units));
            const auto same = input(1, units, {}, q);
            for (size_t n = 0; n < 4; ++n)
                assert(fixed_columns(same, n) == legacy_columns(same, n) && fixed_columns(same, n) == units);
        }
    }
    std::cout << "PASS: reported case fixed (3 columns); 1 and 2 units unchanged\n";

    // --- hand-placed filaments: a filament put in the nozzle map by hand (no ownership) or a
    // synced row moved by hand can sit in a slot beyond the profile's unit count. It gets its cell.
    {
        // Multi mode, 2 units synced, profile 2; a hand row in slot 4 of nozzle 1 and a row with
        // unreadable ownership in slot 3 of nozzle 2.
        Project p = synced(multi_state(2));
        p.nozzle.push_back(0); p.slot.push_back(3); p.sync.push_back("");
        p.nozzle.push_back(1); p.slot.push_back(2); p.sync.push_back("not json");
        const auto in = input(1, 2, {}, p);
        const int lost_before = missing_cells(in, p, synced_only_columns), lost_after = missing_cells(in, p, fixed_columns);
        std::cout << "multi, profile 2, hand rows in slots 3 and 4: columns synced-only " << synced_only_columns(in, 0)
                  << ", now " << fixed_columns(in, 0) << "; filaments without a cell synced-only " << lost_before
                  << ", now " << lost_after << "\n";
        assert(synced_only_columns(in, 0) == 2 && lost_before == 2);
        for (size_t n = 0; n < 4; ++n)
            assert(fixed_columns(in, n) == 4);
        assert(lost_after == 0);
    }
    {
        // A synced row from unit 1 moved by hand to slot 3: unit 3 now has a filament.
        Project p = synced(multi_state(1));
        p.slot[0] = 2;
        const auto in = input(1, 1, {}, p);
        assert(synced_only_columns(in, 0) == 1 && missing_cells(in, p, synced_only_columns) == 1);
        assert(fixed_columns(in, 0) == 3 && missing_cells(in, p, fixed_columns) == 0);
    }
    {
        // Hand rows only, no sync at all (profile 1 unit, filaments in slots 1 and 2 of nozzle 1).
        Project p;
        p.nozzle = {0, 0}; p.slot = {0, 1}; p.sync = {"", ""};
        const auto in = input(1, 1, {}, p);
        assert(synced_only_columns(in, 0) == 1);
        assert(fixed_columns(in, 0) == 2 && missing_cells(in, p, fixed_columns) == 0);
        // Unmapped rows and slots outside 1-4 add nothing (the panel draws those on slot 1).
        p.nozzle = {-1, 0, 0}; p.slot = {3, 7, -2}; p.sync = {"", "", ""};
        const auto odd = input(1, 1, {}, p);
        for (size_t n = 0; n < 4; ++n)
            assert(fixed_columns(odd, n) == 1);
    }
    {
        // Head mode, profile ticks no head; a hand row in slot 2 of nozzle 3 makes that head
        // unit-driven (four cells); a hand row in slot 1 of nozzle 4 is a direct feed (one cell).
        Project p;
        p.nozzle = {2, 3}; p.slot = {1, 0}; p.sync = {"", ""};
        const auto in = input(2, 0, {0, 0, 0, 0}, p);
        assert(synced_only_columns(in, 2) == 1 && missing_cells(in, p, synced_only_columns) == 1);
        assert(fixed_columns(in, 0) == 1 && fixed_columns(in, 1) == 1 && fixed_columns(in, 2) == 4 && fixed_columns(in, 3) == 1);
        assert(missing_cells(in, p, fixed_columns) == 0);
    }
    std::cout << "PASS: hand-placed and hand-moved filaments get their cells (multi and head mode)\n";
    // No supply system / normal topology: always one cell, whatever the rows say.
    {
        const Project p = synced(multi_state(3));
        auto in = input(0, 3, {}, p);
        for (size_t n = 0; n < 4; ++n) assert(fixed_columns(in, n) == 1);
        in.topology = 1; in.mms_system = 0;
        for (size_t n = 0; n < 4; ++n) assert(fixed_columns(in, n) == 1);
    }
    // Identity parsing.
    assert(fos_synced_ace_unit("") == -1);
    assert(fos_synced_ace_unit("{\"key\":\"TEST|ACE:2:3\"}") == 2);
    assert(fos_synced_ace_unit("{\"key\":\"TEST|EXTERNAL:2\"}") == -1);
    assert(fos_synced_ace_unit("{\"key\":\"TEST|ACE::3\"}") == -1);
    assert(fos_synced_ace_unit("{\"key\":\"TEST|ACE:x:3\"}") == -1);
    assert(fos_synced_ace_unit("{\"key\":5}") == -1);
    std::cout << "PASS: no supply system and identity parsing\n";

    // --- head mode: three units on heads 1-3, head 4 side-fed; profile ticks only heads 1 and 2.
    {
        json st = multi_state(3);
        st["mode"] = "head";
        st["ace_heads"] = {0, 1, 2};
        st["head_feeder"] = {{"0", false}, {"1", false}, {"2", false}, {"3", true}};
        st["head_ace"] = {{"0", 0}, {"1", 1}, {"2", 2}, {"3", 0}};
        for (int h = 0; h < 4; ++h)
            st["toolheads"][h] = {{"idx", h}, {"ace", nullptr}, {"slot", nullptr}};
        st["toolheads"][3]["module_exist"] = true;
        st["toolheads"][3]["filament_detected"] = true;
        st["toolheads"][3]["material"] = "PLA";
        st["toolheads"][3]["color"] = "#0000FF";
        const Project p = synced(st);
        assert(p.nozzle.size() == 13);
        const auto in = input(2, 2, {1, 1, 0, 0}, p);
        std::cout << "head mode, 3 units, profile ticks heads 1-2: cells before " << legacy_columns(in, 0) << legacy_columns(in, 1)
                  << legacy_columns(in, 2) << legacy_columns(in, 3) << ", after " << fixed_columns(in, 0) << fixed_columns(in, 1)
                  << fixed_columns(in, 2) << fixed_columns(in, 3) << "\n";
        assert(missing_cells(in, p, legacy_columns) == 3);
        assert(fixed_columns(in, 0) == 4 && fixed_columns(in, 1) == 4 && fixed_columns(in, 2) == 4 && fixed_columns(in, 3) == 1);
        assert(missing_cells(in, p, fixed_columns) == 0);
        // Profile ticks that match the printer: unchanged.
        const auto same = input(2, 3, {1, 1, 1, 0}, p);
        for (size_t n = 0; n < 4; ++n)
            assert(fixed_columns(same, n) == legacy_columns(same, n));
    }
    std::cout << "PASS: head mode, every ACE-driven head gets its four cells\n";
    return 0;
}

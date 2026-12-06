// SNORCA (2026-12-05): standalone proof for the send-to-printer filament -> spool assignment
// (MultiACE::snorca_assign_head_targets). User report: ACE 2 Pro with
//   slot 1 Polymaker HT-PLA Pro Black, slot 2 Polymaker HT-PLA Pro White,
//   slot 3 eSUN PLA+ Tough Black,     slot 4 Bambu Support for PLA/PETG Natural;
// model on slicer filament 3 (eSUN, synced from slot 3), support interface on filament 4.
// On send, filament 3 always went to slot 1: both black PLA spools report the same colour, so
// the closest-colour match tied and took the first spool.
// matcher.inc is cut from src/slic3r/Utils/MultiACE.cpp by scripts/test_slot_identity.py.
// SNORCA_HAS_IDENTITIES is defined when that source has the identity-aware assignment; without
// it this file runs the same job against the old code, which is how the failure is shown.
#include <nlohmann/json.hpp>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <locale>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>
using nlohmann::json;
#include "matcher.inc"

static const char* HOST = "192.168.4.30";

// The four spools as the multiACE preflight lists them. Head mode: one ACE on head 1 (index 0).
static json head_report(const std::string& support_material)
{
    json targets = json::array();
    const char* material[] = {"PLA", "PLA", "PLA", support_material.c_str()};
    const char* color[]    = {"#000000", "#ffffff", "#000000", "#f5f0e1"};
    for (int s = 0; s < 4; ++s)
        targets.push_back({{"id", "slot-0-" + std::to_string(s)}, {"kind", "ace"}, {"head", 0}, {"ace", 0}, {"slot", s},
                           {"material", material[s]}, {"color", color[s]}});
    return {{"head_mode", true}, {"token", "t"}, {"targets", targets},
            {"slicer_colors", json::array({{{"t", 0}, {"hex", "#000000"}, {"material", "PLA"}},
                                           {{"t", 1}, {"hex", "#FFFFFF"}, {"material", "PLA"}},
                                           {{"t", 2}, {"hex", "#000000"}, {"material", "PLA"}},
                                           {{"t", 3}, {"hex", "#F5F0E1"}, {"material", support_material}}})}};
}
// Classic multi mode: one ACE, slot N feeds nozzle N; synthetic tool id = unit * 4 + slot.
static json multi_report(const std::string& support_material)
{
    json r = head_report(support_material);
    r["head_mode"] = false;
    r["plans"] = {{"slicer", json::object()}};
    r["live_slots"] = json::array();
    for (int s = 0; s < 4; ++s)
        r["live_slots"].push_back({{"ace", 0}, {"slot", s}, {"material", r["targets"][s]["material"]}, {"color", r["targets"][s]["color"]}});
    r.erase("targets");
    return r;
}

// The G-code's "; fos_filament_sync = ..." value, written by the sync (four rows, slots 1-4).
static std::string sync_line(const std::string& host)
{
    std::vector<std::string> rows;
    for (int s = 0; s < 4; ++s)
        rows.push_back(json({{"key", "SERIAL1|ACE:0:" + std::to_string(s)}, {"host", host}, {"mms_slot", 0}, {"nozzle", s}}).dump());
    std::string out;
    for (size_t i = 0; i < rows.size(); ++i) {
        std::string q = "\"";
        for (char c : rows[i]) { if (c == '"' || c == '\\') q += '\\'; q += c; }
        out += (i ? ";" : "") + q + "\"";
    }
    return out;
}

static std::map<std::string, std::string> run(const json& report, const std::string& sync_host, std::string& reason)
{
    std::map<std::string, std::string> asn;
    std::string summary;
    const std::set<int> used{2, 3}; // model on filament 3, support interface on filament 4
#ifdef SNORCA_HAS_IDENTITIES
    const auto ids = snorca_feed_identities(sync_line(sync_host), HOST);
    const bool ok = assign(report.dump(), 1, asn, reason, summary, nullptr, used, ids);
#else
    (void) sync_host;
    const bool ok = assign(report.dump(), 1, asn, reason, summary, nullptr, used);
#endif
    if (!ok) asn.clear();
    std::cout << "    " << (ok ? summary : "not started: " + reason) << "\n";
    return asn;
}

int main()
{
    int failed = 0;
    auto check = [&](bool good, const std::string& what) { std::cout << (good ? "PASS: " : "FAIL: ") << what << "\n"; failed += !good; };
    std::string reason;
    for (const std::string support : {"PLA-S", "PLA"}) {
        std::cout << "Support spool reported as " << support << ":\n";
        auto h = run(head_report(support), HOST, reason);
        check(h.count("2") && h["2"] == "slot-0-2" && h.count("3") && h["3"] == "slot-0-3",
              "head mode: filament 3 -> ACE 1 slot 3 and filament 4 -> slot 4 (support " + support + ")");
        auto m = run(multi_report(support), HOST, reason);
        check(m.count("2") && m["2"] == "2" && m.count("3") && m["3"] == "3",
              "multi mode: filament 3 -> ACE 1 slot 3 and filament 4 -> slot 4 (support " + support + ")");
    }
#ifdef SNORCA_HAS_IDENTITIES
    // Fallbacks: identity from another printer, a spool changed to another colour, and no identity at all.
    {
        auto other = run(head_report("PLA-S"), "192.168.4.99", reason);
        check(other["2"] == "slot-0-0", "identity synced on another printer is ignored (closest colour, as before)");
        json changed = head_report("PLA-S");
        changed["targets"][2]["color"] = "#ff0000";
        auto c = run(changed, HOST, reason);
        check(c["2"] == "slot-0-0", "slot 3 now holds a red spool: falls back to the closest colour (black slot 1)");
        std::map<std::string, std::string> asn; std::string summary;
        const bool ok = assign(head_report("PLA-S").dump(), 1, asn, reason, summary, nullptr, std::set<int>{2, 3}, {});
        check(ok && asn["2"] == "slot-0-0", "no identity in the file: closest colour as before");
        // Two synced filaments on the two black spools: each keeps its own spool.
        std::map<std::string, std::string> two; summary.clear();
        const auto ids = snorca_feed_identities(sync_line(HOST), HOST);
        assert(assign(head_report("PLA-S").dump(), 1, two, reason, summary, nullptr, std::set<int>{0, 2}, ids));
        check(two["0"] == "slot-0-0" && two["2"] == "slot-0-2", "filaments 1 and 3 (both black) keep slots 1 and 3");
        // Parsing of the stored string list and hosts.
        check(snorca_config_strings("a;\"b\\\";c\";;d") == std::vector<std::string>({"a", "b\";c", "", "d"}), "config string list parsing");
        check(snorca_feed_identities(sync_line(HOST), "http://192.168.4.30:80/").size() == 4, "host given as URL still matches");
        check(snorca_feed_identities("\"{\\\"key\\\":\\\"S|EXTERNAL:2\\\",\\\"host\\\":\\\"192.168.4.30\\\"}\";", HOST).at(0) == "EXTERNAL:2",
              "side feeder identity");
    }
#endif
    std::cout << (failed ? "RESULT: FAILED " + std::to_string(failed) : std::string("RESULT: all passed")) << "\n";
    return failed ? 1 : 0;
}

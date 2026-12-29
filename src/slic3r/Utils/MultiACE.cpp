#include "MultiACE.hpp"
#include "SnorcaGzip.hpp"
#include "SnorcaPairedProvider.hpp"
#include <wx/file.h>
#include <wx/filename.h>
#include "SnorcaReviewInventory.hpp"
#include "SnorcaApprovedFeeds.hpp"
#include "slic3r/GUI/SnorcaFilamentReview.hpp"

#include <algorithm>
#include <sstream>
#include <locale>
#include <exception>
#include "SnorcaAsyncResult.hpp"
#include <memory>
#include <boost/format.hpp>
#include <boost/log/trivial.hpp>
#include <boost/filesystem/path.hpp>

#include <wx/progdlg.h>
#include <wx/app.h>
#include <wx/dialog.h>
#include <wx/display.h>
#include <wx/radiobox.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/timer.h>

#include "slic3r/GUI/GUI.hpp"
#include "slic3r/GUI/I18N.hpp"
#include "slic3r/GUI/format.hpp"
#include "Http.hpp"
#include <set>
#include "nlohmann/json.hpp"
#include <map>      // SNORCA
#include <cmath>    // SNORCA
#include <cctype>   // SNORCA
#include <chrono>   // SNORCA
#include <thread>   // SNORCA
#include <regex>    // SNORCA
#include <fstream>  // SNORCA
#include <cstdio>   // SNORCA (2026-11-13)
#include <boost/algorithm/string.hpp> // SNORCA
#include <boost/filesystem/operations.hpp> // SNORCA

namespace fs = boost::filesystem;

namespace Slic3r {

MultiACE::MultiACE(DynamicPrintConfig *config) : OctoPrint(config) {}

const char* MultiACE::get_name() const { return "multiACE"; }

wxString MultiACE::get_test_ok_msg() const
{
    return _(L("Connection to multiACE is working correctly."));
}

wxString MultiACE::get_test_failed_msg(wxString &msg) const
{
    return GUI::format_wxstr("%s: %s\n\n%s"
        , _L("Could not connect to multiACE")
        , msg
        , _L("Note: the address must be the printer's LAN IP, and multiACE must be installed on it."));
}

bool MultiACE::test(wxString &msg) const
{
    const char *name = get_name();
    bool res = true;
    auto url = make_url(health_path());

    BOOST_LOG_TRIVIAL(info) << boost::format("%1%: Checking health at: %2%") % name % url;

    auto http = Http::get(std::move(url));
    set_auth(http);
    http.on_error([&](std::string body, std::string error, unsigned status) {
            BOOST_LOG_TRIVIAL(error) << boost::format("%1%: Error getting health: %2%, HTTP %3%, body: `%4%`") % name % error % status % body;
            res = false;
            msg = format_error(body, error, status);
        })
        .on_complete([&](std::string body, unsigned) {
            BOOST_LOG_TRIVIAL(debug) << boost::format("%1%: Health answer: %2%") % name % body;
            // multiACE answers {"status":"ok","version":...}. Anything else on
            // this path means we reached some other service on that address.
            if (body.find("\"status\"") == std::string::npos) {
                res = false;
                msg = _L("The address answered, but not with multiACE. Check that multiACE is installed on this printer.");
            }
        })
#ifdef WIN32
        .ssl_revoke_best_effort(m_ssl_revoke_best_effort)
#endif
        .perform_sync();

    return res;
}

// SNORCA: automatic plan + start (user request 2026-11-12: "It should just automatically send it to multi-ace and print").
namespace {                                                                                                   // SNORCA
enum PaChoice { PaCancel = -1, PaSkip = 0, PaAllUsed = 1, PaRetry = 2 };
enum PaPrompt { PaLegacyPrinter = -2, PaRuntimeUnavailable = -4 };

std::string snorca_low(std::string s)                                                                           // SNORCA
{                                                                                                             // SNORCA
    while (!s.empty() && std::isspace((unsigned char) s.back())) s.pop_back();                               // SNORCA
    size_t i = 0; while (i < s.size() && std::isspace((unsigned char) s[i])) ++i;                            // SNORCA
    s.erase(0, i);                                                                                            // SNORCA
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char) std::tolower(c); });   // SNORCA
    return s;                                                                                                 // SNORCA
}                                                                                                             // SNORCA
bool snorca_rgb(std::string h, int rgb[3])                                                                      // SNORCA
{                                                                                                             // SNORCA
    h = snorca_low(h); if (!h.empty() && h[0] == '#') h.erase(0, 1);                                            // SNORCA
    if (h.size() < 6 || h.find_first_not_of("0123456789abcdef") < 6) return false;                           // SNORCA
    for (int k = 0; k < 3; ++k) rgb[k] = std::stoi(h.substr(2 * k, 2), nullptr, 16);                         // SNORCA
    return true;                                                                                              // SNORCA
}                                                                                                             // SNORCA
std::string snorca_hex(const std::string &h)                                                                    // SNORCA
{                                                                                                             // SNORCA
    int c[3]; if (!snorca_rgb(h, c)) return "(no colour)";                                                      // SNORCA
    char b[8]; snprintf(b, sizeof(b), "#%02X%02X%02X", c[0], c[1], c[2]); return b;                           // SNORCA
}                                                                                                             // SNORCA
std::string snorca_upper(std::string s) { std::transform(s.begin(), s.end(), s.begin(), ::toupper); return s; } // SNORCA
// Minimum total cost, one column per row, rows <= cols (Hungarian method). Returns the column of each row.  // SNORCA
std::vector<int> snorca_min_cost(const std::vector<std::vector<double>> &a)                                     // SNORCA
{                                                                                                             // SNORCA
    const int n = (int) a.size(), m = n ? (int) a[0].size() : 0; const double INF = 1e18;                    // SNORCA
    std::vector<double> u(n + 1, 0), v(m + 1, 0); std::vector<int> p(m + 1, 0), way(m + 1, 0);               // SNORCA
    for (int i = 1; i <= n; ++i) {                                                                            // SNORCA
        p[0] = i; int j0 = 0; std::vector<double> minv(m + 1, INF); std::vector<char> used(m + 1, 0);        // SNORCA
        do {                                                                                                  // SNORCA
            used[j0] = 1; int i0 = p[j0], j1 = 0; double delta = INF;                                         // SNORCA
            for (int j = 1; j <= m; ++j) if (!used[j]) {                                                      // SNORCA
                double cur = a[i0 - 1][j - 1] - u[i0] - v[j];                                                 // SNORCA
                if (cur < minv[j]) { minv[j] = cur; way[j] = j0; }                                            // SNORCA
                if (minv[j] < delta) { delta = minv[j]; j1 = j; }                                             // SNORCA
            }                                                                                                 // SNORCA
            for (int j = 0; j <= m; ++j) if (used[j]) { u[p[j]] += delta; v[j] -= delta; } else minv[j] -= delta; // SNORCA
            j0 = j1;                                                                                          // SNORCA
        } while (p[j0] != 0);                                                                                 // SNORCA
        do { int j1 = way[j0]; p[j0] = p[j1]; j0 = j1; } while (j0);                                          // SNORCA
    }                                                                                                         // SNORCA
    std::vector<int> col(n, -1);                                                                              // SNORCA
    for (int j = 1; j <= m; ++j) if (p[j] > 0) col[p[j] - 1] = j - 1;                                         // SNORCA
    return col;                                                                                               // SNORCA
}                                                                                                             // SNORCA
// The slicer footer is indexed by filament slot, including zeroes for gaps.
std::set<int> snorca_used_filaments(const std::string& usage)
{
    std::set<int>      used;
    std::istringstream fields(usage);
    std::string        field;
    for (int slot = 0; std::getline(fields, field, ','); ++slot) {
        std::istringstream number(field);
        number.imbue(std::locale::classic());
        double length = 0;
        if (!(number >> length) || !std::isfinite(length) || length < 0 || !(number >> std::ws).eof())
            return {};
        if (length > 0)
            used.insert(slot);
    }
    return used;
}

// SNORCA (2026-12-05, user report: filament 3 synced from ACE slot 3 printed from slot 1, which held a spool of the
// same type and colour): which printer feed each slicer filament was synced from, so the assignment below can send
// it back to that spool. Read from the G-code's "; fos_filament_sync = ..." config line (one ownership JSON per
// filament, written by the filament sync; empty for hand-made rows).
// A config string list as escape_strings_cstyle() writes it: items separated by ';', quoted when needed.
std::vector<std::string> snorca_config_strings(const std::string& value)
{
    std::vector<std::string> out;
    size_t i = 0;
    while (true) {
        std::string item;
        if (i < value.size() && value[i] == '"') {
            for (++i; i < value.size() && value[i] != '"'; ++i) {
                if (value[i] == '\\' && i + 1 < value.size()) {
                    const char c = value[++i];
                    item += c == 'n' ? '\n' : c == 'r' ? '\r' : c;
                } else
                    item += value[i];
            }
            if (i < value.size()) ++i; // closing quote
            while (i < value.size() && value[i] != ';') ++i;
        } else {
            const size_t semi = value.find(';', i);
            item = value.substr(i, semi == std::string::npos ? std::string::npos : semi - i);
            i = semi == std::string::npos ? value.size() : semi;
        }
        out.push_back(item);
        if (i >= value.size()) break;
        ++i; // ';'
    }
    return out;
}
// "192.168.4.30" from "http://192.168.4.30:80/path" or "192.168.4.30".
std::string snorca_bare_host(std::string h)
{
    h = snorca_low(h);
    const size_t scheme = h.find("://");
    if (scheme != std::string::npos) h.erase(0, scheme + 3);
    const size_t cut = h.find_first_of(":/");
    if (cut != std::string::npos) h.erase(cut);
    return h;
}
// Filament index -> feed address ("ACE:<unit>:<slot>" or "EXTERNAL:<head>"). Only rows synced from the printer
// at `host` count: an identity from another printer says nothing about this one.
std::map<int, std::string> snorca_feed_identities(const std::string& sync_value, const std::string& host)
{
    std::map<int, std::string> ids;
    const std::string want = snorca_bare_host(host);
    const std::vector<std::string> rows = snorca_config_strings(sync_value);
    for (size_t t = 0; t < rows.size(); ++t) {
        if (rows[t].empty()) continue;
        try {
            const auto own = nlohmann::json::parse(rows[t]);
            if (!own.is_object() || !own.contains("key") || !own["key"].is_string() || !own.contains("host") || !own["host"].is_string())
                continue;
            if (want.empty() || snorca_bare_host(own["host"].get<std::string>()) != want) continue;
            const std::string key = own["key"].get<std::string>();
            const size_t bar = key.rfind('|');
            if (bar != std::string::npos) ids[int(t)] = key.substr(bar + 1);
        } catch (...) {}
    }
    return ids;
}
// Is preflight target `g` the feed at `address`?
bool snorca_target_is_feed(const nlohmann::json& g, const std::string& address)
{
    int a = -1, b = -1;
    auto num = [&](const char* k) { return g.contains(k) && g[k].is_number_integer() ? g[k].get<int>() : -1; };
    if (std::sscanf(address.c_str(), "ACE:%d:%d", &a, &b) == 2)
        return g.value("kind", "") == "ace" && num("ace") == a && num("slot") == b;
    if (std::sscanf(address.c_str(), "EXTERNAL:%d", &a) == 1)
        return g.value("kind", "") == "pin" && num("head") == a;
    return false;
}

std::string snorca_err(const std::string& body, const std::string& error, unsigned status)                    // SNORCA
{                                                                                                             // SNORCA
    std::string d;                                                                                            // SNORCA
    try { auto j = nlohmann::json::parse(body); if (j.contains("detail")) d = j["detail"].is_string() ? j["detail"].get<std::string>() : j["detail"].dump(); } catch (...) {} // SNORCA
    std::string s = status ? "HTTP " + std::to_string(status) : error;                                        // SNORCA
    if (!d.empty()) s += ": " + d.substr(0, 200);                                                             // SNORCA
    else if (status && !error.empty()) s += ", " + error;                                                     // SNORCA
    return s;                                                                                                 // SNORCA
}                                                                                                             // SNORCA
} // namespace                                                                                                // SNORCA

bool MultiACE::snorca_assign_head_targets(const std::string &report_json, int base,                             // SNORCA
                                        std::map<std::string, std::string> &asn, std::string &reason, std::string &summary, // SNORCA
                                        std::vector<std::vector<std::string>> *plan, const std::set<int>& used_filaments, // SNORCA
                                        const std::map<int, std::string>& feed_identities,
                                        const std::map<std::string, std::string>& approved, bool *clear_match)
{                                                                                                             // SNORCA
    using nlohmann::json;                                                                                     // SNORCA
    json r;                                                                                                   // SNORCA
    try { r = json::parse(report_json); } catch (...) { reason = "multiACE sent a plan the slicer cannot read."; return false; } // SNORCA
    if (!r.is_object()) {
        reason = "multiACE sent an invalid print plan.";
        return false;
    }
    if (!r.value("head_mode", false)) {
        // Classic multi reports live_slots, not head-mode targets. Each unit's
        // slot N feeds nozzle N; its synthetic tool number is unit * 4 + N.
        if (!r.contains("plans") || !r["plans"].is_object() || !r["plans"].contains("slicer") || !r.contains("live_slots") ||
            !r["live_slots"].is_array()) {
            reason = "multiACE did not provide a multi-mode loadout plan; check its preflight page.";
            return false;
        }
        json          targets = json::array();
        std::set<int> seen;
        for (const auto& slot : r["live_slots"]) {
            if (!slot.is_object() || !slot.contains("ace") || !slot["ace"].is_number_integer() || !slot.contains("slot") ||
                !slot["slot"].is_number_integer() || slot["ace"] < 0 || slot["ace"] > 3 || slot["slot"] < 0 || slot["slot"] > 3) {
                reason = "multiACE sent an invalid multi-mode spool address.";
                return false;
            }
            const int unit = slot["ace"].get<int>(), lane = slot["slot"].get<int>();
            const int tool = unit * 4 + lane;
            if (!seen.insert(tool).second) {
                reason = "multiACE sent a duplicate spool address.";
                return false;
            }
            json target    = slot;
            target["id"]   = std::to_string(tool);
            target["kind"] = "ace";
            target["head"] = lane;
            targets.push_back(std::move(target));
        }
        r["targets"] = std::move(targets);
    }
    json cols = r.value("slicer_colors", json::array());
    const json tgts            = r.value("targets", json::array());
    bool       filtered_unused = false;
    if (!used_filaments.empty() && cols.is_array()) {
        json          active = json::array();
        std::set<int> reported;
        for (const auto& col : cols) {
            if (!col.is_object() || !col.contains("t") || !col["t"].is_number_integer()) {
                reason = "multiACE sent an invalid filament index.";
                return false;
            }
            const int slot = col["t"].get<int>();
            if (used_filaments.count(slot) && reported.insert(slot).second)
                active.push_back(col);
        }
        if (reported != used_filaments) {
            reason = "multiACE did not report every filament used in the sliced job.";
            return false;
        }
        filtered_unused = active.size() < cols.size();
        cols            = std::move(active);
    }
    if (!cols.is_array() || cols.empty()) {
        reason = "multiACE found no filament colours in the file.";
        return false;
    } // SNORCA
    if (!tgts.is_array()) {
        reason = "multiACE sent no spool list.";
        return false;
    } // SNORCA
    // Mixed nozzle sizes: a filament may only go to a head carrying the diameter it was sliced for (as the page). // SNORCA
    const bool mixed = r.value("forca", false) && r.value("nozzles_mixed", false);                           // SNORCA
    json hn = r.value("head_nozzles", json::object()); if (!hn.is_object() || hn.empty()) hn = r.value("nozzles", json::object()); // SNORCA
    const json fn = r.value("nozzles", json::object());                                                       // SNORCA
    auto allowed = [&](int t, int head) {                                                                     // SNORCA
        if (!mixed || !fn.is_object() || !fn.contains(std::to_string(t)) || !fn[std::to_string(t)].is_number()) return true; // SNORCA
        const double want = fn[std::to_string(t)].get<double>();                                              // SNORCA
        const std::string k = std::to_string(head);                                                           // SNORCA
        return hn.is_object() && hn.contains(k) && hn[k].is_number() && std::abs(hn[k].get<double>() - want) < 0.001; // SNORCA
    };                                                                                                        // SNORCA
    std::set<std::string> loaded;                                                                             // SNORCA
    for (const auto &g : tgts) { std::string m = snorca_low(g.value("material", "")); if (!m.empty()) loaded.insert(snorca_upper(m)); } // SNORCA
    std::string loaded_s; for (const auto &m : loaded) loaded_s += (loaded_s.empty() ? "" : ", ") + m;       // SNORCA
    if (loaded_s.empty()) loaded_s = "none";                                                                  // SNORCA
    std::map<std::string, std::vector<json>> by_mat;                                                          // SNORCA
    for (const auto &c : cols) {                                                                              // SNORCA
        const std::string m = snorca_low(c.value("material", ""));                                              // SNORCA
        if (m.empty()) { reason = "The file does not name the filament type of filament " + std::to_string(c.value("t", 0) + 1) + ", so the spool type cannot be checked."; return false; } // SNORCA
        by_mat[m].push_back(c);                                                                               // SNORCA
    }                                                                                                         // SNORCA
    if (clear_match) *clear_match = true;
    std::map<int, json> chosen;                                                                               // SNORCA
    for (const auto &kv : by_mat) {                                                                           // SNORCA
        const std::string M = snorca_upper(kv.first);                                                           // SNORCA
        std::vector<json> cand;                                                                               // SNORCA
        for (const auto &g : tgts) if (snorca_low(g.value("material", "")) == kv.first && g.contains("id")) cand.push_back(g); // SNORCA
        std::string fil; for (const auto &c : kv.second) fil += (fil.empty() ? "" : ", ") + std::to_string(c.value("t", 0) + 1); // SNORCA
        if (cand.empty()) { reason = "No " + M + " spool is loaded for filament " + fil + " (loaded: " + loaded_s + ")."; return false; } // SNORCA
        if (kv.second.size() > cand.size()) {                                                                 // SNORCA
            reason = "The job needs " + std::to_string(kv.second.size()) + " " + M + " colours (filaments " + fil + ") but only " // SNORCA
                   + std::to_string(cand.size()) + " " + M + " spool" + (cand.size() == 1 ? " is" : "s are") + " loaded."; return false; } // SNORCA
        std::vector<std::vector<double>> cost(kv.second.size(), std::vector<double>(cand.size(), 0.));        // SNORCA
        // SNORCA (2026-12-05): a filament synced from a spool goes back to that spool when the spool still holds
        // this type in a close colour (two spools of one type and colour used to tie, and the first one won).
        // Only without such a spool does the closest colour decide, as before.
        constexpr double same_feed_colour = 60.; // RGB distance: other shades of one colour, not another colour
        constexpr double not_own_feed     = 2000.; // above any colour distance, below the 1e9 "not allowed"
        for (size_t i = 0; i < kv.second.size(); ++i) {
            const int t = kv.second[i].value("t", 0);
            const auto id = feed_identities.find(t);
            std::vector<bool> own(cand.size(), false);
            bool has_own = false;
            for (size_t j = 0; j < cand.size(); ++j) {                                                        // SNORCA
                int a[3], b[3];                                                                               // SNORCA
                const bool ok = snorca_rgb(kv.second[i].value("hex", ""), a) && snorca_rgb(cand[j].value("color", ""), b); // SNORCA
                cost[i][j] = ok ? std::sqrt(double((a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]) + (a[2]-b[2])*(a[2]-b[2]))) : 1000.; // SNORCA
                own[j] = id != feed_identities.end() && snorca_target_is_feed(cand[j], id->second) &&
                         (!ok || cost[i][j] <= same_feed_colour) && allowed(t, cand[j].value("head", -1));
                has_own = has_own || own[j];
            }
            for (size_t j = 0; j < cand.size(); ++j) {
                if (has_own) cost[i][j] = own[j] ? 0. : not_own_feed + cost[i][j];
                if (!approved.empty()) {
                    const auto selected = approved.find(std::to_string(t));
                    if (selected == approved.end() || selected->second != cand[j].at("id"))
                        cost[i][j] = 1e9;
                }
                if (!allowed(t, cand[j].value("head", -1))) cost[i][j] = 1e9;                                 // SNORCA
            }
        }                                                                                                     // SNORCA
        const std::vector<int> col = snorca_min_cost(cost);                                                     // SNORCA
        for (size_t i = 0; i < kv.second.size(); ++i) {                                                       // SNORCA
            if (col[i] < 0 || cost[i][col[i]] >= 1e9) {                                                       // SNORCA
                reason = "No " + M + " spool sits on a head with the nozzle size filament " + std::to_string(kv.second[i].value("t", 0) + 1) + " was sliced for."; return false; } // SNORCA
            // Direct start requires a unique best compatible feed for each row.
            // Ask the user when colours tie or two project filaments compete for one feed.
            if (clear_match) {
                for (size_t j = 0; j < cand.size(); ++j)
                    if (int(j) != col[i] && cost[i][j] <= cost[i][col[i]])
                        *clear_match = false;
            }
            chosen[kv.second[i].value("t", 0)] = cand[col[i]];                                                // SNORCA
        }                                                                                                     // SNORCA
    }                                                                                                         // SNORCA
    summary.clear();                                                                                          // SNORCA
    if (plan) plan->clear();                                                                                  // SNORCA
    for (const auto &c : cols) {                                                                              // SNORCA
        const int t = c.value("t", 0); const json &g = chosen[t];                                             // SNORCA
        asn[std::to_string(t)] = g["id"].is_string() ? g["id"].get<std::string>() : g["id"].dump();          // SNORCA
        std::string where = g.value("kind", "") == "pin" ? "head " + std::to_string(g.value("head", 0) + base) + " feeder" // SNORCA
            : "ACE " + std::to_string(g.value("ace", 0) + base) + ", slot " + std::to_string(g.value("slot", 0) + base); // SNORCA
        summary += (summary.empty() ? "" : "; ") + std::string("filament ") + std::to_string(t + 1) + " " + snorca_hex(c.value("hex", "")) // SNORCA
                 + " -> " + where + " " + snorca_hex(g.value("color", ""));                                    // SNORCA
        if (plan) plan->push_back({"Filament " + std::to_string(t + 1), snorca_upper(c.value("material", "")), snorca_hex(c.value("hex", "")), // SNORCA
                                   where, snorca_upper(g.value("material", "")), snorca_hex(g.value("color", ""))}); // SNORCA
    }                                                                                                         // SNORCA
    const json miss = r.value("missing_materials", json::array());                                           // SNORCA
    if (!filtered_unused && miss.is_array() && !miss.empty()) { reason = "multiACE reports a missing material: " + miss.dump() + "."; return false; } // SNORCA
    return true;                                                                                              // SNORCA
}                                                                                                             // SNORCA

// SNORCA: multiACE puts its initial ACE load + a forced pre-extrude at the section boundary just before the first
// extruding move. The U1 start G-code heats to print temperature only AFTER that boundary (";===== 画起始线"  SNORCA
// then "M109 S<print temp>"), so the pre-extrude ran at the 170 C probing temperature and Klipper cancelled the  SNORCA
// print ("extruder3 below minimum temp", 2026-11-12). Copy that M109 to just before the boundary, so whatever  SNORCA
// multiACE inserts there runs at print temperature. The original M109 stays (then a no-op). Rewrites the temp  SNORCA
// export in place; returns the inserted line or "" when the pattern is not found (file left unchanged).  SNORCA
static std::string snorca_heat_before_initial_load(const boost::filesystem::path &path)                         // SNORCA
{                                                                                                             // SNORCA
    std::ifstream in(path.string(), std::ios::binary); if (!in) return "";                                    // SNORCA
    std::vector<std::string> head; std::string l; int ext = -1;                                               // SNORCA
    static const std::regex e_re("\\bE(-?[0-9]*\\.?[0-9]+)"), m109_re("^M109\\s+S([0-9]+(\\.[0-9]+)?)\\s*(;.*)?$"); // SNORCA
    while (ext < 0 && head.size() < 20000 && std::getline(in, l)) {                                          // SNORCA
        head.push_back(l);                                                                                    // SNORCA
        std::string t = l; if (!t.empty() && t.back() == '\r') t.pop_back();                                 // SNORCA
        size_t a = t.find_first_not_of(" \t"); if (a == std::string::npos) continue; t = t.substr(a);         // SNORCA
        std::smatch m;                                                                                        // SNORCA
        if ((t.rfind("G1", 0) == 0 || t.rfind("G0", 0) == 0) && std::regex_search(t, m, e_re) && std::stod(m[1]) > 0) // SNORCA
            ext = (int) head.size() - 1;                                                                      // SNORCA
    }                                                                                                         // SNORCA
    if (ext < 0) return "";                                                                                   // SNORCA
    int bnd = -1;                                                                                             // SNORCA
    for (int j = ext - 1; j >= 0 && j > ext - 200; --j) {                                                     // SNORCA
        std::string t = boost::algorithm::trim_copy(head[j]);                                                 // SNORCA
        if (t.empty() || (t[0] == ';' && t.find("=====") != std::string::npos)) { bnd = j; break; }           // SNORCA
    }                                                                                                         // SNORCA
    if (bnd < 0) return "";                                                                                   // SNORCA
    std::string heat;                                                                                         // SNORCA
    for (int j = bnd + 1; j < ext && heat.empty(); ++j) {                                                     // SNORCA
        std::string t = boost::algorithm::trim_copy(head[j]); std::smatch m;                                  // SNORCA
        if (std::regex_match(t, m, m109_re)) heat = "M109 S" + m[1].str();                                    // SNORCA
    }                                                                                                         // SNORCA
    if (heat.empty()) return "";                                                                              // SNORCA
    const boost::filesystem::path tmp = path.string() + ".snorca-heat";                                         // SNORCA
    {                                                                                                         // SNORCA
        std::ofstream out(tmp.string(), std::ios::binary); if (!out) return "";                              // SNORCA
        for (int j = 0; j < (int) head.size(); ++j) {                                                         // SNORCA
            if (j == bnd) out << heat << " ; SNORCA: print temperature before multiACE's initial load and pre-extrude\n"; // SNORCA
            out << head[j] << '\n';                                                                          // SNORCA
        }                                                                                                     // SNORCA
        out << in.rdbuf();                                                                                    // SNORCA
        if (!out) return "";                                                                                  // SNORCA
    }                                                                                                         // SNORCA
    in.close();                                                                                               // SNORCA
    boost::system::error_code ec; boost::filesystem::rename(tmp, path, ec);                                   // SNORCA
    return ec ? std::string() : heat;                                                                         // SNORCA
}                                                                                                             // SNORCA

// SNORCA (2026-11-13): the print options window (Plater.cpp snorca_ask_print_options) puts the user's choice in the  SNORCA
// upload's extended_info. Missing keys (a send that did not pass that window) keep the earlier behaviour:      SNORCA
// bed mesh off, flow calibration off, file unchanged.                                                          SNORCA
static std::string snorca_choice(const PrintHostUpload &up, const char *key)                                    // SNORCA
{                                                                                                             // SNORCA
    const auto it = up.extended_info.find(key);                                                               // SNORCA
    return it == up.extended_info.end() ? std::string() : it->second;                                         // SNORCA
}                                                                                                             // SNORCA

// SNORCA (2026-11-13): "Print area only" vs "Full bed". multiACE only switches the bed mesh on or off            SNORCA
// (SET_PRINT_PREFERENCES BED_LEVEL=..). The mesh itself is the start G-code's BED_MESH_CALIBRATE line; the    SNORCA
// printer's Klipper (bed_mesh.py set_adaptive_mesh) probes only the area of the defined objects when the line  SNORCA
// carries ADAPTIVE=1, and the whole bed with ADAPTIVE=0 or no parameter. So, before upload:                    SNORCA
//   full: every BED_MESH_CALIBRATE before the first layer gets ADAPTIVE=0 (explicit, so a printer-side          SNORCA
//         "force adaptive" tweak, which respects an explicit ADAPTIVE, cannot turn it into a partial mesh);     SNORCA
//   area: those lines get ADAPTIVE=1. Klipper needs object outlines for that. When the file has no            SNORCA
//         EXCLUDE_OBJECT_DEFINE of its own (the U1 process default exclude_object = 0), one outline of        SNORCA
//         everything this print extrudes (all layers, start/end G-code excluded, arcs as full circles) is     SNORCA
//         defined just before the mesh line and removed again right after it (EXCLUDE_OBJECT_DEFINE RESET=1), SNORCA
//         so the printer's object list is empty again for the print itself;                                    SNORCA
//   none: unchanged (BED_LEVEL=0 makes the printer skip the mesh line while printing).                         SNORCA
// Returns a one-line note for the log. On any problem the file is left unchanged.                             SNORCA
static std::string snorca_apply_bed_choice(const boost::filesystem::path &path, const std::string &bed)         // SNORCA
{                                                                                                             // SNORCA
    if (bed != "area" && bed != "full") return "bed '" + bed + "': file unchanged";                           // SNORCA
    auto strip = [](std::string t) { const size_t c = t.find(';'); if (c != std::string::npos) t.erase(c);   // SNORCA
        if (!t.empty() && t.back() == '\r') t.pop_back(); boost::algorithm::trim(t); return t; };              // SNORCA
    auto upper = [](std::string t) { for (auto &ch : t) ch = char(std::toupper((unsigned char) ch)); return t; }; // SNORCA
    auto word = [&](const std::string &code) { const size_t s = code.find_first_of(" \t"); return upper(code.substr(0, s)); }; // SNORCA
    std::vector<long> mesh; long first_layer = -1; bool has_define = false;                                  // SNORCA
    double minx = 1e18, miny = 1e18, maxx = -1e18, maxy = -1e18;                                              // SNORCA
    {                                                                                                         // SNORCA
        std::ifstream in(path.string(), std::ios::binary); if (!in) return "could not read the file: unchanged"; // SNORCA
        std::string l, type; long n = -1; bool abs_xy = true, abs_e = false; double x = 0, y = 0, e = 0;     // SNORCA
        auto add = [&](double px, double py) { minx = std::min(minx, px); miny = std::min(miny, py); maxx = std::max(maxx, px); maxy = std::max(maxy, py); }; // SNORCA
        while (std::getline(in, l)) {                                                                         // SNORCA
            ++n;                                                                                              // SNORCA
            if (!l.empty() && l[0] == ';') {                                                                  // SNORCA
                if (first_layer < 0 && l.rfind(";LAYER_CHANGE", 0) == 0) first_layer = n;                     // SNORCA
                else if (l.rfind(";TYPE:", 0) == 0) { type = l.substr(6); boost::algorithm::trim(type); }      // SNORCA
                continue;                                                                                     // SNORCA
            }                                                                                                 // SNORCA
            const std::string code = strip(l); if (code.empty()) continue;                                    // SNORCA
            const std::string w = word(code);                                                                 // SNORCA
            if (w == "BED_MESH_CALIBRATE") { if (first_layer < 0) mesh.push_back(n); continue; }              // SNORCA
            if (w == "EXCLUDE_OBJECT_DEFINE") { has_define = true; continue; }                                // SNORCA
            if (w == "G90") { abs_xy = true; continue; } if (w == "G91") { abs_xy = false; continue; }        // SNORCA
            if (w == "M82") { abs_e = true; continue; }  if (w == "M83") { abs_e = false; continue; }         // SNORCA
            const bool g01 = w == "G0" || w == "G1", arc = w == "G2" || w == "G3";                            // SNORCA
            if (!g01 && !arc && w != "G92") continue;                                                         // SNORCA
            std::map<char, double> p; std::stringstream ss(code.substr(w.size())); std::string tok;          // SNORCA
            while (ss >> tok) if (tok.size() > 1 && std::isalpha((unsigned char) tok[0]))                     // SNORCA
                try { p[char(std::toupper((unsigned char) tok[0]))] = std::stod(tok.substr(1)); } catch (...) {} // SNORCA
            if (w == "G92") { if (p.count('E')) e = p['E']; if (p.count('X')) x = p['X']; if (p.count('Y')) y = p['Y']; continue; } // SNORCA
            const double nx = p.count('X') ? (abs_xy ? p['X'] : x + p['X']) : x;                              // SNORCA
            const double ny = p.count('Y') ? (abs_xy ? p['Y'] : y + p['Y']) : y;                              // SNORCA
            bool extrude = false;                                                                             // SNORCA
            if (p.count('E')) { extrude = abs_e ? p['E'] > e + 1e-9 : p['E'] > 0; if (abs_e) e = p['E']; }    // SNORCA
            if (extrude && first_layer >= 0 && type != "Custom" && (nx != x || ny != y)) {                    // SNORCA
                add(x, y); add(nx, ny);                                                                       // SNORCA
                if (arc && (p.count('I') || p.count('J'))) {                                                  // SNORCA
                    const double cx = x + p['I'], cy = y + p['J'], r = std::hypot(p['I'], p['J']);           // SNORCA
                    add(cx - r, cy - r); add(cx + r, cy + r);                                                 // SNORCA
                }                                                                                             // SNORCA
            }                                                                                                 // SNORCA
            x = nx; y = ny;                                                                                   // SNORCA
        }                                                                                                     // SNORCA
    }                                                                                                         // SNORCA
    if (mesh.empty()) return "no BED_MESH_CALIBRATE before the first layer: file unchanged";                  // SNORCA
    const bool area = bed == "area";                                                                          // SNORCA
    const bool define = area && !has_define && maxx >= minx && maxy >= miny;                                  // SNORCA
    if (area && !has_define && !define) return "no extrusion found: file unchanged";                          // SNORCA
    char poly[512] = "";                                                                                      // SNORCA
    if (define)                                                                                               // SNORCA
        std::snprintf(poly, sizeof(poly), "EXCLUDE_OBJECT_DEFINE NAME=SNORCA_PRINT_AREA CENTER=%.3f,%.3f POLYGON=[[%.3f,%.3f],[%.3f,%.3f],[%.3f,%.3f],[%.3f,%.3f]]", // SNORCA
                      (minx + maxx) / 2, (miny + maxy) / 2, minx, miny, maxx, miny, maxx, maxy, minx, maxy); // SNORCA
    const boost::filesystem::path tmp = path.string() + ".snorca-bed";                                          // SNORCA
    {                                                                                                         // SNORCA
        std::ifstream in(path.string(), std::ios::binary); std::ofstream out(tmp.string(), std::ios::binary); // SNORCA
        if (!in || !out) return "could not rewrite the file: unchanged";                                      // SNORCA
        std::string l; long n = -1; size_t k = 0;                                                             // SNORCA
        while (std::getline(in, l)) {                                                                         // SNORCA
            ++n;                                                                                              // SNORCA
            if (k < mesh.size() && n == mesh[k]) {                                                            // SNORCA
                ++k;                                                                                          // SNORCA
                std::string code = strip(l);                                                                  // SNORCA
                static const std::regex adaptive_re("\\s+ADAPTIVE=\\S*", std::regex::icase);                  // SNORCA
                code = std::regex_replace(code, adaptive_re, "");                                             // SNORCA
                out << "; SNORCA print options: bed calibration = " << (area ? "print area only" : "full bed") << "\n"; // SNORCA
                if (define) out << poly << "\n";                                                              // SNORCA
                out << code << (area ? " ADAPTIVE=1" : " ADAPTIVE=0") << "\n";                                // SNORCA
                if (define) out << "EXCLUDE_OBJECT_DEFINE RESET=1\n";                                         // SNORCA
                continue;                                                                                     // SNORCA
            }                                                                                                 // SNORCA
            out << l << '\n';                                                                                 // SNORCA
        }                                                                                                     // SNORCA
        if (!out) { out.close(); boost::system::error_code ec2; boost::filesystem::remove(tmp, ec2); return "could not rewrite the file: unchanged"; } // SNORCA
    }                                                                                                         // SNORCA
    boost::system::error_code ec; boost::filesystem::rename(tmp, path, ec);                                   // SNORCA
    if (ec) return "could not replace the file: unchanged";                                                   // SNORCA
    return std::string(area ? "print area only: ADAPTIVE=1" : "full bed: ADAPTIVE=0") + " on " + std::to_string(mesh.size()) + " line(s)" // SNORCA
         + (define ? std::string("; outline ") + poly : std::string(has_define && area ? "; the file's own object outlines are used" : "")); // SNORCA
}                                                                                                             // SNORCA

// SNORCA (2026-11-13, chamber options): writes the chamber choice of the print options window into the exported   SNORCA
// G-code before upload (same technique as snorca_apply_bed_choice). Only when the window reported a device; on any  SNORCA
// problem the file is left unchanged. Commands, all read from the stored U1 firmware image:                       SNORCA
//  Heater (Panda Breath / DragonBreath; both firmwares give M141/M191 macros):                                     SNORCA
//    start  M141 S<t> (heating starts at once); "print after": M191 S<t> at the wait point (where the U1 start   SNORCA
//           G-code waits for the chamber, after the bed is hot, before homing Z and the bed mesh);               SNORCA
//    end    M141 S0. M141/M191 lines the slicer itself wrote (filament chamber settings) are commented out, so   SNORCA
//           there is one owner of the chamber heater.                                                             SNORCA
//  Top cover (Klipper purifier.py; inner = circulation fan = the filter fan, exhaust = exhaust fan):              SNORCA
//    the U1 start G-code's own SET_PURIFIER_MODE block and WAIT_CHAMBER_TEMP are commented out (one owner);      SNORCA
//    filter  start SET_FAN_SPEED FAN=circulation_fan SPEED=0.6 (routed into the purifier, saves nothing, never   SNORCA
//            stops a print when the cover is missing); end, after PRINT_END (whose SET_PURIFIER_MODE MODE=0 starts  SNORCA
//            the printer's stored off-delay): the same line again, then SET_PURIFIER_MODE MODE=0                  SNORCA
//            INNER_FAN_DELAY_OFF=60 (a one-off delay: _setup_idle_mode reads it as a parameter, not saved);      SNORCA
//    exhaust start SET_FAN_SPEED FAN=exhaust_fan SPEED=0.6 (idle mode: no automatic pause on chamber alarm);       SNORCA
//    warm    SET_PURIFIER_MODE MODE=2 (wait) or 3 (no wait) DESIRE_TEMP=<t> FAN_SPEED=0.6 at the start, and for   SNORCA
//            "print after" WAIT_CHAMBER_TEMP TIMEOUT=180 at the wait point. Those modes set the stored exhaust    SNORCA
//            off-delay to 0 in the printer's purifier.json (purifier.py); the value the printer reported is      SNORCA
//            written back at the end (SET_PURIFIER FAN=exhaust DELAY_OFF=<d>) when it was not 0.                  SNORCA
//  DragonBreath filter (no top cover; also with heat, 2026-11-13): SET_PIN PIN=dragonbreath_filter VALUE=1 at the  SNORCA
//    start, BEFORE the M141 heat line (filter-on before heating is accepted and stays on through heating; it is   SNORCA
//    refused once heating); at the end M141 S0, G4 P60000, then VALUE=0 (the print stays "printing" that minute). SNORCA
//  Panda Breath: no filter command (panda_breath.py has none).                                                   SNORCA
static std::string snorca_apply_chamber_choice(const boost::filesystem::path &path, const PrintHostUpload &up)   // SNORCA
{                                                                                                             // SNORCA
    const std::string heater = snorca_choice(up, "snorca_chamber_heater");                                      // SNORCA
    const bool cover = snorca_choice(up, "snorca_chamber_cover") == "1";                                        // SNORCA
    if (heater != "panda_breath" && heater != "dragonbreath" && !cover) return "no chamber device: file unchanged"; // SNORCA
    const bool dragon = heater == "dragonbreath";                                                             // SNORCA
    auto on  = [&](const char *k) { return snorca_choice(up, k) == "1"; };                                      // SNORCA
    auto num = [&](const char *k, int def, int lo, int hi) { int v = def; try { v = std::stoi(snorca_choice(up, k)); } catch (...) {} return std::max(lo, std::min(hi, v)); }; // SNORCA
    const bool heat      = !heater.empty() && on("snorca_print_chamber_heat");                                // SNORCA
    const int  heat_t    = num("snorca_print_chamber_heat_temperature", 45, dragon ? 1 : 15, dragon ? 70 : 80); // SNORCA
    const bool heat_wait = on("snorca_print_chamber_heat_wait");                                              // SNORCA
    const bool exhaust   = cover && on("snorca_print_chamber_exhaust") && !heat;                              // SNORCA: never with the heater heating
    const bool warm      = cover && heater.empty() && on("snorca_print_chamber_warm") && !exhaust;            // SNORCA
    const int  warm_t    = num("snorca_print_chamber_warm_temperature", 42, 1, 45);                           // SNORCA
    const bool warm_wait = on("snorca_print_chamber_warm_wait");                                              // SNORCA
    const bool cover_filter  = cover && (on("snorca_print_chamber_filter") || warm);                          // SNORCA
    const bool dragon_filter = !cover && dragon && on("snorca_print_chamber_filter");                         // SNORCA (2026-11-13): also with heat
    int delay = -1; try { delay = std::stoi(snorca_choice(up, "snorca_chamber_cover_exhaust_delay")); } catch (...) {} // SNORCA
    std::vector<std::string> L;                                                                               // SNORCA
    {                                                                                                         // SNORCA
        std::ifstream in(path.string(), std::ios::binary); if (!in) return "could not read the file: unchanged"; // SNORCA
        std::string l; while (std::getline(in, l)) L.push_back(l);                                            // SNORCA
    }                                                                                                         // SNORCA
    auto strip = [](std::string t) { const size_t c = t.find(';'); if (c != std::string::npos) t.erase(c);   // SNORCA
        if (!t.empty() && t.back() == '\r') t.pop_back(); boost::algorithm::trim(t); return t; };              // SNORCA
    auto word = [](const std::string &code) { std::string w = code.substr(0, code.find_first_of(" \t")); for (auto &c : w) c = char(std::toupper((unsigned char) c)); return w; }; // SNORCA
    long first_layer = -1, print_start = -1, first_mesh = -1, block_end = -1, last_print_end = -1;           // SNORCA
    std::vector<long> purifier, waits, slicer_chamber;                                                        // SNORCA
    for (long i = 0; i < (long) L.size(); ++i) {                                                              // SNORCA
        const std::string &l = L[i];                                                                          // SNORCA
        if (!l.empty() && l[0] == ';') {                                                                      // SNORCA
            if (first_layer < 0 && l.rfind(";LAYER_CHANGE", 0) == 0) first_layer = i;                         // SNORCA
            if (boost::algorithm::trim_copy(l) == "; EXECUTABLE_BLOCK_END") block_end = i;                    // SNORCA
            continue;                                                                                         // SNORCA
        }                                                                                                     // SNORCA
        const std::string code = strip(l); if (code.empty()) continue;                                        // SNORCA
        const std::string w = word(code); const bool start = first_layer < 0;                                 // SNORCA
        if (start && w == "PRINT_START" && print_start < 0) print_start = i;                                  // SNORCA
        if (start && w == "BED_MESH_CALIBRATE" && first_mesh < 0) first_mesh = i;                             // SNORCA
        // The U1 start G-code's purifier block, including its stray "DELAY_OFF=0" line.                       SNORCA
        if (start && cover && (w == "SET_PURIFIER_MODE" || (w.rfind("DELAY_OFF=", 0) == 0 && code.find_first_of(" \t") == std::string::npos))) purifier.push_back(i); // SNORCA
        if (start && w == "WAIT_CHAMBER_TEMP") waits.push_back(i);                                            // SNORCA
        if (heat && (w == "M141" || w == "M191")) slicer_chamber.push_back(i);                                // SNORCA
        if (w == "PRINT_END") last_print_end = i;                                                             // SNORCA
    }                                                                                                         // SNORCA
    const long start_at = cover && !purifier.empty() ? purifier.front() : (print_start >= 0 ? print_start + 1 : -1); // SNORCA
    if (start_at < 0) return "no PRINT_START and no purifier block in the start G-code: file unchanged";      // SNORCA
    const bool need_wait = (heat && heat_wait) || (warm && warm_wait);                                        // SNORCA
    const long wait_at = !waits.empty() ? waits.front() : (first_mesh >= 0 ? first_mesh : first_layer);       // SNORCA
    if (need_wait && (wait_at < 0 || wait_at < start_at)) return "no place to wait for the chamber: file unchanged"; // SNORCA
    const bool need_end = heat || cover_filter || dragon_filter || (warm && delay > 0);                       // SNORCA
    const long end_at = block_end >= 0 ? block_end : (last_print_end >= 0 ? last_print_end + 1 : -1);         // SNORCA
    if (need_end && end_at < 0) return "no end of the print found: file unchanged";                           // SNORCA
    std::map<long, std::vector<std::string>> before;                                                          // SNORCA
    std::set<long> comment;                                                                                   // SNORCA
    if (cover) { comment.insert(purifier.begin(), purifier.end()); comment.insert(waits.begin(), waits.end()); } // SNORCA
    if (heat) comment.insert(slicer_chamber.begin(), slicer_chamber.end());                                   // SNORCA
    const std::string T = std::to_string(heat_t), W = std::to_string(warm_t);                                 // SNORCA
    auto &s = before[start_at];                                                                               // SNORCA
    s.push_back("; SNORCA print options: chamber at print start");                                              // SNORCA
    if (dragon_filter) s.push_back("SET_PIN PIN=dragonbreath_filter VALUE=1");                                // SNORCA (2026-11-13): before M141
    if (heat) s.push_back("M141 S" + T);                                                                      // SNORCA
    if (warm) s.push_back(std::string("SET_PURIFIER_MODE MODE=") + (warm_wait ? "2" : "3") + " DESIRE_TEMP=" + W + " FAN_SPEED=0.6"); // SNORCA
    else if (cover_filter) s.push_back("SET_FAN_SPEED FAN=circulation_fan SPEED=0.6");                        // SNORCA
    if (exhaust) s.push_back("SET_FAN_SPEED FAN=exhaust_fan SPEED=0.6");                                      // SNORCA
    if (need_wait) {                                                                                          // SNORCA
        auto &w = before[wait_at];                                                                            // SNORCA
        w.push_back("; SNORCA print options: wait for the chamber");                                            // SNORCA
        if (heat && heat_wait) w.push_back("M191 S" + T);                                                     // SNORCA
        if (warm && warm_wait) w.push_back("WAIT_CHAMBER_TEMP TIMEOUT=180");                                  // SNORCA
    }                                                                                                         // SNORCA
    if (need_end) {                                                                                           // SNORCA
        auto &e = before[end_at];                                                                             // SNORCA
        e.push_back("; SNORCA print options: chamber at print end");                                            // SNORCA
        if (heat) e.push_back("M141 S0");                                                                     // SNORCA
        if (cover_filter) { e.push_back("SET_FAN_SPEED FAN=circulation_fan SPEED=0.6"); e.push_back("SET_PURIFIER_MODE MODE=0 INNER_FAN_DELAY_OFF=60"); } // SNORCA
        if (warm && delay > 0) e.push_back("SET_PURIFIER FAN=exhaust DELAY_OFF=" + std::to_string(delay));    // SNORCA
        if (dragon_filter) { e.push_back("G4 P60000"); e.push_back("SET_PIN PIN=dragonbreath_filter VALUE=0"); } // SNORCA
    }                                                                                                         // SNORCA
    const boost::filesystem::path tmp = path.string() + ".snorca-chamber";                                      // SNORCA
    {                                                                                                         // SNORCA
        std::ofstream out(tmp.string(), std::ios::binary); if (!out) return "could not rewrite the file: unchanged"; // SNORCA
        for (long i = 0; i < (long) L.size(); ++i) {                                                          // SNORCA
            const auto it = before.find(i);                                                                   // SNORCA
            if (it != before.end()) for (const auto &x : it->second) out << x << '\n';                        // SNORCA
            if (comment.count(i)) out << "; SNORCA print options: replaced: " << strip(L[i]) << '\n';           // SNORCA
            else out << L[i] << '\n';                                                                         // SNORCA
        }                                                                                                     // SNORCA
        if (!out) { out.close(); boost::system::error_code ec2; boost::filesystem::remove(tmp, ec2); return "could not rewrite the file: unchanged"; } // SNORCA
    }                                                                                                         // SNORCA
    boost::system::error_code ec; boost::filesystem::rename(tmp, path, ec);                                   // SNORCA
    if (ec) return "could not replace the file: unchanged";                                                   // SNORCA
    std::string note = "heater=" + (heater.empty() ? std::string("none") : heater) + " cover=" + (cover ? "yes" : "no") // SNORCA
        + " heat=" + (heat ? T + (heat_wait ? " wait" : " no-wait") : "off") + " filter=" + (cover_filter ? "cover" : dragon_filter ? "dragonbreath" : "off") // SNORCA
        + " exhaust=" + (exhaust ? "on" : "off") + " warm=" + (warm ? W + (warm_wait ? " wait" : " no-wait") : "off") // SNORCA
        + "; lines replaced " + std::to_string(comment.size());                                               // SNORCA
    return note;                                                                                              // SNORCA
}                                                                                                             // SNORCA

// Marshal a selection onto the GUI thread. The worker polls its queue for
// cancellation; the GUI thread must never wait for that worker to accept a result.
template <class T, class Prompt>
static T snorca_ask_on_gui(T cancel_value, const PrintHost::ProgressFn &progress_fn, Prompt prompt)
{
    bool cancel = false;
    progress_fn(Http::Progress(0, 0, 0, 0, ""), cancel);
    if (cancel) return cancel_value;
    using Reply = SnorcaAsyncResult<T>;
    auto reply = std::make_shared<Reply>();
    wxTheApp->CallAfter([weak = std::weak_ptr<Reply>(reply), prompt = std::move(prompt)] {
        auto active = weak.lock();
        if (active && !active->abandoned)
            active->run([&] { return prompt(active->abandoned); });
    });
    for (;;) {
        progress_fn(Http::Progress(0, 0, 0, 0, ""), cancel);
        if (cancel) {
            reply->abandoned.store(true);
            return cancel_value;
        }
        if (reply->ready()) return reply->take();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

static nlohmann::json snorca_request_filaments(const std::string &destination, const nlohmann::json &filaments,
    const nlohmann::json &targets, const std::map<std::string, std::string> &suggested,
    int base, const PrintHost::ProgressFn &progress_fn)
{
    return snorca_ask_on_gui(nlohmann::json{}, progress_fn, [=](const std::atomic<bool> &abandoned) {
        return GUI::review_filaments(destination, filaments, targets, suggested, base, abandoned);
    });
}

static int snorca_choose_legacy_pa(const std::string &filename, bool runtime_unavailable,
                                   const PrintHost::ProgressFn &progress_fn)
{
    return snorca_ask_on_gui(int(PaCancel), progress_fn, [filename, runtime_unavailable](const std::atomic<bool> &abandoned) {
        wxArrayString choices;
        choices.Add(_L("Cancel this print"));
        choices.Add(_L("Retry print with selected calibration"));
        choices.Add(_L("Print without Pressure Advance calibration"));
        if (!runtime_unavailable)
            choices.Add(_L("Calibrate all toolheads used by this print"));
        wxDialog dialog(wxTheApp->GetTopWindow(), wxID_ANY, _L("Pressure Advance"));
        auto *layout = new wxBoxSizer(wxVERTICAL);
        const int margin = dialog.FromDIP(12);
        const int width = std::min(dialog.FromDIP(440), wxDisplay(&dialog).GetClientArea().GetWidth() - 4 * margin);

        const wxString file = GUI::from_u8(filename);
        auto *job = new wxStaticText(&dialog, wxID_ANY, wxEmptyString, wxDefaultPosition,
                                     wxSize(width, -1), wxST_ELLIPSIZE_MIDDLE | wxST_NO_AUTORESIZE);
        job->SetLabelText(file);
        job->SetToolTip(file);
        layout->Add(job, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
        const wxString message = runtime_unavailable
            ? _L("The printer could not confirm that Pressure Advance is ready. Check its Pressure Advance status in the U1 add-on installer. Retry when multiACE and Klipper are ready.")
            : _L("The printer did not report support for individual toolhead calibration. Check the U1 add-on status to use your selection, or choose how to print.");
        auto *description = new wxStaticText(&dialog, wxID_ANY, message);
        description->Wrap(width);
        layout->Add(description, 0, wxEXPAND | wxALL, margin);
        // Radio choices size themselves to their text, including at large system font sizes.
        auto *options = new wxRadioBox(&dialog, wxID_ANY, wxEmptyString, wxDefaultPosition,
                                       wxDefaultSize, choices, 1, wxRA_SPECIFY_COLS);
        options->SetSelection(0);
        layout->Add(options, 0, wxEXPAND | wxLEFT | wxRIGHT, margin);
        layout->Add(dialog.CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, margin);
        dialog.SetSizerAndFit(layout);
        dialog.CentreOnParent();
        options->SetFocus();
        wxTimer timer(&dialog);
        dialog.Bind(wxEVT_TIMER, [&](wxTimerEvent &) {
            if (abandoned && dialog.IsModal()) dialog.EndModal(wxID_CANCEL);
        }, timer.GetId());
        timer.Start(200);
        if (abandoned || dialog.ShowModal() != wxID_OK)
            return PaCancel;
        switch (options->GetSelection()) {
        case 1: return PaRetry;
        case 2: return PaSkip;
        case 3: return PaAllUsed;
        default: return PaCancel;
        }
    });
}

MultiACE::PrintStatus MultiACE::read_print_status() const
{
    PrintStatus status;
    auto request = Http::get(make_url("printer/objects/query?print_stats"));
    set_auth(request);
    request.timeout_connect(2).timeout_max(3).on_complete([&](std::string body, unsigned) {
        try {
            const auto result = nlohmann::json::parse(body).at("result");
            const auto &stats = result.at("status").at("print_stats");
            status.state = stats.at("state").get<std::string>();
            status.filename = stats.at("filename").get<std::string>();
            // Older Companion builds do not issue a job identity. They can still start
            // prints, but cancellation must never fall back to a printer-wide request.
            const auto job_id = stats.find("snorca_job_id");
            if (job_id != stats.end() && job_id->is_string()) {
                const auto &id = job_id->get_ref<const std::string &>();
                if (id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos)
                    status.job_id = id;
            }
            status.event_time = result.at("eventtime").get<double>();
            status.duration = stats.at("total_duration").get<double>();
            if (!std::isfinite(status.event_time) || !std::isfinite(status.duration) ||
                status.duration < 0.0 || status.event_time < status.duration) {
                status = {};
                return;
            }
            // Klipper measures total_duration, including pauses, from this run's start.
            if (status.active())
                status.start_time = status.event_time - status.duration;
        } catch (const nlohmann::json::exception &) {
            status = {};
        }
    }).perform_sync();
    return status;
}

std::string MultiACE::cancel_started_print() const
{
    if (m_started_job_id.empty())
        return "This printer did not provide a job ID. Install the Snorca compatibility patch with Patch Installer 19 to cancel from the slicer. To stop this print now, use the printer controls.";

    // Klipper checks the captured identity under the G-code mutex before invoking
    // native CANCEL_PRINT. A delayed or retried request cannot stop another job.
    std::string error;
    auto request = Http::post(make_url("printer/snorca/guarded_cancel"));
    set_auth(request);
    const nlohmann::json command = {{"job", m_started_job_id}};
    request.header("Content-Type", "application/json").set_post_body(command.dump());
    request.timeout_connect(2).timeout_max(5).on_error([&](std::string body, std::string detail, unsigned code) {
        error = snorca_err(body, detail, code);
    }).perform_sync();

    // A response or timeout only describes the request. Check the printer after either.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    do {
        const PrintStatus status = read_print_status();
        if (status.job_id == m_started_job_id) {
            if (status.state == "cancelled")
                return "The printer confirmed this print was cancelled.";
            if (status.state == "complete" || status.state == "error")
                return "The printer reports this job is " + status.state + ". Cancellation is unconfirmed.";
        } else if (!status.job_id.empty()) {
            return "The printer is reporting a different print. Cancellation of this job is unconfirmed.";
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    } while (std::chrono::steady_clock::now() < deadline);
    return error.empty() ? "The printer has not confirmed cancellation. Check the printer."
                         : "Cancellation is unconfirmed. Check the printer. " + error;
}

// 1 = started, 0 = validation failed, -1 = start unconfirmed, -2 = PA choice required, -3 = user cancelled.       // SNORCA
int MultiACE::snorca_auto_start(const PrintHostUpload &up, ProgressFn progress_fn, const InfoFn &info_fn, int legacy_pa) const                       // SNORCA
{                                                                                                             // SNORCA
    using nlohmann::json;                                                                                     // SNORCA
    if (info_fn) info_fn(snorca_print_wait_phase_tag, "sending");
    std::string &reason = m_snorca_outcome.reason;                                                              // SNORCA
    auto get = [&](const std::string &path, json &out, std::string &err) {                                    // SNORCA
        bool ok = false; auto h = Http::get(make_url(path)); set_auth(h);                                     // SNORCA
        h.direct_no_redirects().size_limit(16 * 1024 * 1024).timeout_connect(5).timeout_max(20)               // SNORCA
            .on_complete([&](std::string b, unsigned) { try { out = json::parse(b); ok = true; } catch (...) { err = "unreadable answer"; } }) // SNORCA
            .on_error([&](std::string b, std::string e, unsigned s) { err = snorca_err(b, e, s); }).perform_sync(); // SNORCA
        return ok; };                                                                                         // SNORCA
    auto printer_state = [&](std::string &err) { json st; return get("multiace/api/state", st, err) ? st.value("printer_state", std::string("?")) : std::string(); }; // SNORCA
    std::string err;                                                                                          // SNORCA
    json filaments = json::array(), nozzle_sizes = json::object(), head_nozzles = json::object();
    std::set<int> used_filaments;
    std::map<int, std::string> feed_identities; // SNORCA (2026-12-05)
    {   // What the job needs, read from the G-code itself (used tools + header colour/type lists).          // SNORCA
        std::ifstream in(up.source_path.string()); std::string l; std::set<int> used;                       // SNORCA
        std::vector<std::string> colours, types;                                                              // SNORCA
        auto split = [](const std::string &v) { std::vector<std::string> o; std::stringstream ss(v); std::string x;  // SNORCA
            while (std::getline(ss, x, ';')) o.push_back(snorca_low(x)); return o; };                           // SNORCA
        static const std::regex t_re("^T([0-9]+)\\s*$"), c_re("^;\\s*filament_colour\\s*=\\s*(.*)$"), y_re("^;\\s*filament_type\\s*=\\s*(.*)$"); // SNORCA
        std::smatch m;                                                                                        // SNORCA
        while (std::getline(in, l)) {                                                                         // SNORCA
            if (!l.empty() && l.back() == '\r') l.pop_back();                                                // SNORCA
            if (l.empty() || (l[0] != 'T' && l[0] != ';')) continue;                                          // SNORCA
            if (l[0] == 'T') { if (std::regex_match(l, m, t_re)) used.insert(std::stoi(m[1])); continue; }   // SNORCA
            const std::string usage_prefix = "; filament used [mm] = ";
            if (l.compare(0, usage_prefix.size(), usage_prefix) == 0)
                used_filaments = snorca_used_filaments(l.substr(usage_prefix.size()));
            const std::string sync_prefix = "; fos_filament_sync = "; // SNORCA (2026-12-05): spool each filament was synced from
            if (l.compare(0, sync_prefix.size(), sync_prefix) == 0)
                feed_identities = snorca_feed_identities(l.substr(sync_prefix.size()), get_host());
            const std::string nozzle_prefix = "; nozzle_diameter = ";
            if (l.compare(0, nozzle_prefix.size(), nozzle_prefix) == 0) {
                std::string values = l.substr(nozzle_prefix.size());
                std::replace(values.begin(), values.end(), ';', ',');
                std::stringstream sizes(values);
                std::string field;
                for (int i = 0; std::getline(sizes, field, ','); ++i) {
                    std::istringstream number(field);
                    number.imbue(std::locale::classic());
                    double diameter;
                    if (number >> diameter && std::isfinite(diameter) && diameter > 0)
                        nozzle_sizes[std::to_string(i)] = diameter;
                }
            }
            if (l.compare(0, 11, "; filament_") != 0) continue;                                               // SNORCA
            if (std::regex_match(l, m, c_re)) colours = split(m[1]);                                          // SNORCA
            else if (std::regex_match(l, m, y_re)) types = split(m[1]);                                       // SNORCA
        }                                                                                                     // SNORCA
        if (used_filaments.empty()) used_filaments = std::move(used);
        for (int t : used_filaments) {
            auto material = t < int(types.size()) ? snorca_upper(types[t]) : std::string();
            auto color = t < int(colours.size()) ? snorca_hex(colours[t]) : std::string();
            filaments.push_back({{"t", t}, {"material", material}, {"hex", color}});
            m_snorca_outcome.needs.push_back({"Filament " + std::to_string(t + 1), material, color});
        }
    }
    json health;
    bool paired = false;
    if (!get(health_path(), health, err) || !SnorcaPairedProvider::identify(health, paired)) {
        reason = "Could not verify a live MultiACE service. No start request was sent.";
        return 0;
    }
    json st;                                                                                                  // SNORCA
    if (!get("multiace/api/state", st, err)) { reason = "Could not read the printer state from multiACE (" + err + "); nothing was started."; return 0; } // SNORCA
    {   // What is loaded, from the state feed (replaced below by the preflight's own spool list).           // SNORCA
        const int b0 = st.contains("display_index_base") && st["display_index_base"].is_number_integer() ? st["display_index_base"].get<int>() : 1; // SNORCA
        for (const auto &th : st.value("toolheads", json::array()))                                           // SNORCA
            if (th.is_object() && th.value("feeder", false) && th.contains("material") && th["material"].is_string() && !th["material"].get<std::string>().empty()) // SNORCA
                m_snorca_outcome.loaded.push_back({"Head " + std::to_string(th.value("idx", 0) + b0) + " feeder", snorca_upper(th["material"].get<std::string>()), // SNORCA
                                                 snorca_hex(th.contains("color") && th["color"].is_string() ? th["color"].get<std::string>() : "")}); // SNORCA
        for (const auto &a : st.value("aces", json::array())) if (a.is_object())                              // SNORCA
            for (const auto &sl : a.value("slots", json::array()))                                            // SNORCA
                if (sl.is_object() && sl.contains("material") && sl["material"].is_string() && !sl["material"].get<std::string>().empty()) // SNORCA
                    m_snorca_outcome.loaded.push_back({"ACE " + std::to_string(a.value("idx", 0) + b0) + ", slot " + std::to_string(sl.value("idx", 0) + b0), // SNORCA
                        snorca_upper(sl["material"].get<std::string>()), snorca_hex(sl.contains("color") && sl["color"].is_string() ? sl["color"].get<std::string>() : "")}); // SNORCA
    }                                                                                                         // SNORCA
    const std::string ps = st.value("printer_state", std::string("?"));                                       // SNORCA
    if (ps != "idle" && ps != "ready" && ps != "standby" && ps != "complete" && ps != "cancelled") {   // the page's own "can start" test // SNORCA
        reason = "The printer is " + (ps == "?" ? std::string("in an unknown state") : ps) + ", so nothing was started."; return 0; } // SNORCA
    const int base = st.contains("display_index_base") && st["display_index_base"].is_number_integer() ? st["display_index_base"].get<int>() : 1; // SNORCA
    auto inventory = [&](json &targets) {
        json live, direct;
        if (!get(livedata_path(), live, err)) {
            reason = "Could not read the loaded filaments (" + err + "). No file was sent.";
            return false;
        }
        // In normal mode a U1 can run without the ACE Klipper object. Verify its
        // absence from the object list before accepting hand-loaded identities.
        if (live.value("live_slots", json::array()).empty()) {
            json objects, response;
            if (get("printer/objects/list", objects, err)) {
                const auto list = objects.at("result").at("objects");
                if (!list.is_array()) { reason = "The printer object inventory is unavailable."; return false; }
                const bool ace = std::find(list.begin(), list.end(), "ace") != list.end();
                std::string query = "printer/objects/query?print_task_config";
                if (ace) query += "&ace";
                for (int h = 0; h < 4; ++h) {
                    std::string sensor = "filament_motion_sensor e" + std::to_string(h) + "_filament";
                    if (std::find(list.begin(), list.end(), sensor) != list.end())
                        query += "&" + Http::url_encode(sensor);
                }
                if (get(query, response, err)) {
                    direct = response.at("result").at("status");
                    if (!ace) direct["ace"] = {{"aces", json::array()}, {"device_count", 0}};
                }
            }
        }
        targets = snorca_review_inventory(st, live, direct);
        head_nozzles = live.at("head_ctx").value("head_nozzles", json::object());
        return true;
    };
    const std::string reviewed_mode = st.at("mode").get<std::string>();
    json targets;
    if (!inventory(targets)) return 0;
    json preview = {{"head_mode", true}, {"slicer_colors", filaments}, {"targets", targets}};
    std::set<double> sizes;
    for (const auto &d : head_nozzles) if (d.is_number()) sizes.insert(d.get<double>());
    for (const auto &d : nozzle_sizes) if (d.is_number()) sizes.insert(d.get<double>());
    if (sizes.size() > 1 && !nozzle_sizes.empty() && head_nozzles.is_object() && !head_nozzles.empty()) {
        preview["forca"] = true;
        preview["nozzles_mixed"] = true;
        preview["head_nozzles"] = head_nozzles;
        preview["nozzles"] = nozzle_sizes;
        for (auto &f : filaments) {
            const auto i = nozzle_sizes.find(std::to_string(f.at("t").get<int>()));
            if (i != nozzle_sizes.end()) f["nozzle"] = *i;
        }
        for (auto &t : targets) {
            const auto i = head_nozzles.find(std::to_string(t.at("head").get<int>()));
            if (i != head_nozzles.end() && i->is_number()) t["nozzle"] = *i;
        }
    }
    std::map<std::string, std::string> suggested;
    std::string summary;
    bool clear_match = false;
    if (!snorca_assign_head_targets(preview.dump(), base, suggested, reason, summary, nullptr, used_filaments, feed_identities, {}, &clear_match))
        return 0;
    // Older firmware may ask for a PA choice after the first review. Suggest
    // the same physical feeds on return only if all of them are still valid.
    json chosen;
    const bool direct = snorca_choice(up, "snorca_direct_print") == "1";
    if (legacy_pa >= 0 && !m_review_before_pa_choice.empty()) {
        std::map<std::string, std::string> prior_ids, retained;
        std::string unused_reason;
        if (snorca_approved_ids(preview, json::parse(m_review_before_pa_choice), prior_ids) &&
            snorca_assign_head_targets(preview.dump(), base, retained, unused_reason, summary, nullptr,
                                       used_filaments, feed_identities, prior_ids) && retained == prior_ids)
        {
            suggested = std::move(retained);
            chosen = json::parse(m_review_before_pa_choice);
        }
    } else if (direct && clear_match) {
        chosen = json::object();
        for (const auto &entry : suggested) {
            const auto feed = std::find_if(targets.begin(), targets.end(), [&](const json &target) {
                return target.at("id") == entry.second;
            });
            if (feed == targets.end()) { chosen.clear(); break; }
            chosen[entry.first] = *feed;
        }
    }
    if (chosen.empty())
        chosen = snorca_request_filaments(get_host() + " - " + up.upload_path.filename().string(),
                                                  filaments, targets, suggested, base, progress_fn);
    if (chosen.empty()) return -3;
    if (!get("multiace/api/state", st, err) || st.value("printer_state", std::string()) != ps ||
        st.value("mode", std::string()) != reviewed_mode) {
        reason = "Printer state changed during filament selection. No file was sent.";
        return 0;
    }
    // A connected ACE does not matter unless this job selected a spool from it.
    const bool uses_ace = std::any_of(chosen.begin(), chosen.end(), [](const json &target) {
        return target.value("kind", "") == "ace";
    });
    if (uses_ace && info_fn) info_fn(snorca_print_wait_phase_tag, "ace");
    // multiACE's own server-side preflight of the raw slicer export (the page's in-printer path).            // SNORCA
    std::string rep_body; bool rep_ok = false, preflight_cancelled = false;                                                                // SNORCA
    {
        struct TempGzip {
            wxString name;
            ~TempGzip() { if (!name.empty()) wxRemoveFile(name); }
        } tmp;
        const std::string endpoint = "multiace/api/preflight/gzip-v1";
#ifdef _WIN32
        const auto filename = wxString(up.upload_path.filename().wstring()).ToStdString(wxConvUTF8);
#else
        const auto filename = up.upload_path.filename().string();
#endif
        const auto original_size = fs::file_size(up.source_path);
        uint64_t limit = 0;
        if (original_size >= 256 * 1024) {
            auto capability = Http::get(make_url(endpoint));
            set_auth(capability);
            capability.direct_no_redirects().size_limit(4096).timeout_connect(2).timeout_max(3)
                .on_complete([&](std::string body, unsigned status) {
                    auto caps = json::parse(body, nullptr, false);
                    if (status == 200 && caps.is_object() && caps.contains("protocol") &&
                        caps["protocol"] == "snorca-gzip-v1" && caps.contains("max_size") &&
                        caps["max_size"].is_number_unsigned())
                        limit = std::min<uint64_t>(caps["max_size"].get<uint64_t>(), 256ULL << 20);
                }).perform_sync();
        }
        auto transport_path = up.source_path;
        snorca::GzipResult packed;
        if (original_size && original_size <= limit) {
            wxFile output;
            tmp.name = wxFileName::CreateTempFileName("snorca-gcode-", &output);
            if (!tmp.name.empty()) {
                fs::ifstream source(up.source_path, std::ios::binary);
                const std::string empty;
                packed = snorca::compress_gcode(source, limit,
                    [&](const unsigned char *data, size_t size) { return output.Write(data, size) == size; },
                    [&]() {
                        bool cancel = false;
                        progress_fn(Http::Progress(0, 0, 0, 0, empty), cancel);
                        return cancel;
                    });
                if (packed.cancelled) return -3;
                if (packed.original_size != original_size || !output.Close()) {
                    reason = "The print file changed or could not be stored during compression.";
                    return 0;
                }
                if (packed.gzip_size < packed.original_size) {
#ifdef _WIN32
                    transport_path = fs::path(tmp.name.ToStdWstring());
#else
                    transport_path = fs::path(tmp.name.ToStdString(wxConvUTF8));
#endif
                }
            }
        }
        const bool compressed = transport_path != up.source_path;
        const std::string relative = compressed ? endpoint + "?filename=" + Http::url_encode(filename) : "multiace/api/preflight";
        auto pf = Http::post(make_url(relative));
        set_auth(pf);
        if (compressed) {
            pf.direct_no_redirects().size_limit(16 * 1024 * 1024).header("Content-Type", "application/gzip")
                .header("X-Snorca-Size", std::to_string(packed.original_size))
                .header("X-Snorca-Sha256", packed.sha256).set_streamed_post_file(transport_path);
        } else {
            pf.form_add_file("file", up.source_path, filename);
        }
        pf.timeout_connect(5).timeout_max(900)
            .on_complete([&](std::string b, unsigned) { rep_body = std::move(b); rep_ok = true; })               // SNORCA
            .on_error([&](std::string b, std::string e, unsigned s) { err = snorca_err(b, e, s); })                 // SNORCA
            .on_progress([&](Http::Progress p, bool &cancel) { progress_fn(std::move(p), cancel); preflight_cancelled = cancel; })             // SNORCA
            .perform_sync();                                                                                      // SNORCA
    }
    if (preflight_cancelled) return -3;
    if (!rep_ok) { reason = "multiACE could not plan the job (" + err + "), so nothing was started."; return 0; } // SNORCA
    try {                                                                                                     // SNORCA
        const json rr = json::parse(rep_body); const json tg = rr.value("targets", json::array());           // SNORCA
        if (tg.is_array() && !tg.empty()) {                                                                   // SNORCA
            m_snorca_outcome.loaded.clear();                                                                    // SNORCA
            for (const auto &g : tg) m_snorca_outcome.loaded.push_back({g.value("kind", "") == "pin"           // SNORCA
                ? "Head " + std::to_string(g.value("head", 0) + base) + " feeder"                             // SNORCA
                : "ACE " + std::to_string(g.value("ace", 0) + base) + ", slot " + std::to_string(g.value("slot", 0) + base), // SNORCA
                snorca_upper(g.value("material", std::string("?"))), snorca_hex(g.value("color", std::string()))}); // SNORCA
        }                                                                                                     // SNORCA
    } catch (...) {}                                                                                          // SNORCA
    std::map<std::string, std::string> asn;                                                                   // SNORCA
    json rep = json::parse(rep_body, nullptr, false);
    if (!rep.is_object()) {
        reason = "MultiACE returned an unreadable preflight report. No start request was sent.";
        return 0;
    }
    std::map<std::string, std::string> approved;
    if (!snorca_approved_ids(rep, chosen, approved)) {
        reason = "The selected spool or toolhead changed. Review filament selection again before printing.";
        return 0;
    }
    if (!snorca_assign_head_targets(rep_body, base, asn, reason, m_snorca_outcome.summary, &m_snorca_outcome.plan,
                                    used_filaments, feed_identities, approved) || asn != approved) {
        reason = "The printer could not validate the selected mapping. " + reason;
        return 0;
    }
    const std::string token = rep.contains("token") && rep["token"].is_string() ? rep["token"].get<std::string>() : std::string(); // SNORCA
    if (token.empty()) { reason = "multiACE sent no job token, so nothing was started."; return 0; }
    if (!uses_ace && info_fn) info_fn(snorca_print_wait_phase_tag, "direct");          // SNORCA
    // Same body the page sends for its loadout plan with an edited colour->target table; no colour copies,  // SNORCA
    // camera off. Bed mesh and flow calibration come from the print options window (2026-11-13); without   // SNORCA
    // that choice they stay off, as before.                                                                  // SNORCA
    const std::string bed_choice = snorca_choice(up, "snorca_print_bed_calibration");                           // SNORCA
    const bool bed_mesh = bed_choice == "area" || bed_choice == "full";                                       // SNORCA
    const bool flow_cal = snorca_choice(up, "snorca_print_flow_calibration") == "1";                            // SNORCA
    json body = {{"token", token}, {"mode", "head"}, {"head_plan", "loadout"}, {"head_assignment", asn}, // SNORCA
                       {"head_copies", json::object()}, {"bed_mesh", bed_mesh}, {"camera", false}, {"flow_cal", flow_cal}}; // SNORCA
    const auto capability = rep.find("flow_cal_heads_supported");
    const bool supported = capability != rep.end() && *capability == true;
    const bool unavailable = capability != rep.end() && !supported;
    const auto pa_choice = up.extended_info.find("snorca_print_pa_tools");
    json selected_heads = json::array();
    if (pa_choice != up.extended_info.end()) {
        for (int head = 0; head < 4; ++head)
            if (pa_choice->second.find(char('0' + head)) != std::string::npos)
                selected_heads.push_back(head);
    }
    const bool subset = !selected_heads.empty() && selected_heads.size() < 4;
    if (legacy_pa == PaSkip || !flow_cal) {
        body["flow_cal"] = false;
        if (supported && pa_choice != up.extended_info.end()) body["flow_cal_heads"] = json::array();
    } else if (unavailable) {
        // RC2 rejects even an all-used calibration while its Klipper probe is false.
        m_review_before_pa_choice = chosen.dump();
        return PaRuntimeUnavailable;
    } else if (legacy_pa == PaAllUsed) {
        body["flow_cal"] = true;
    } else if (pa_choice != up.extended_info.end() && supported && selected_heads.size() < 4) {
        body["flow_cal_heads"] = selected_heads;
    } else if (subset && !supported) {
        m_review_before_pa_choice = chosen.dump();
        return PaLegacyPrinter;
    }
    if (!rep.value("head_mode", false)) {
        const std::string printer_mode = st.value("mode", std::string());
        if (printer_mode != "multi" && printer_mode != "single") {
            reason = "Printer mode and multiACE print plan disagree; sync the printer and try again.";
            return 0;
        }
        json remap = json::object();
        for (const auto& entry : asn)
            remap[entry.first] = std::stoi(entry.second); // Validated synthetic tool 0..15 above.
        body.erase("head_plan");
        body.erase("head_assignment");
        body.erase("head_copies");
        body["mode"]  = "slicer";
        body["remap"] = std::move(remap);
    }
    BOOST_LOG_TRIVIAL(warning) << "multiACE: print options bed=" << (bed_choice.empty() ? "(not asked)" : bed_choice)
                               << " bed_mesh=" << bed_mesh << " flow_cal=" << body.at("flow_cal").get<bool>();                       // SNORCA
    // The user may have waited before approving, and preflight itself may take
    // time. Confirm the live routing and identities again just before dispatch.
    if (!get("multiace/api/state", st, err) || st.value("printer_state", std::string()) != ps ||
        st.value("display_index_base", base) != base || st.value("mode", std::string()) != reviewed_mode || !inventory(targets)) {
        reason = "The printer changed or is unavailable. Review filament selection again.";
        return 0;
    }
    std::map<std::string, std::string> live_ids;
    if (!snorca_approved_ids(json{{"head_mode", true}, {"targets", targets}}, chosen, live_ids)) {
        reason = "The selected spool or toolhead changed after preflight. Review filament selection again.";
        return 0;
    }
    bool cancelled = false;
    progress_fn(Http::Progress(0, 0, 0, 0, ""), cancelled);
    if (cancelled) return -3;
    const PrintStatus before_start = read_print_status();
    const bool was_idle = before_start.state == "standby" || before_start.state == "complete" ||
                          before_start.state == "cancelled" || before_start.state == "error";
    if (!was_idle) {
        reason = "Could not verify that the printer is idle. No start request was sent.";
        return 0;
    }
    progress_fn(Http::Progress(0, 0, 0, 0, ""), cancelled);
    if (cancelled) return -3;
    if (paired) {
        json stats, current_health;
        bool still_paired = false;
        if (!get(health_path(), current_health, err) || !SnorcaPairedProvider::identify(current_health, still_paired) ||
            !still_paired || !get("printer/objects/query?print_stats=snorca_job_guard_epoch", stats, err)) {
            reason = "MultiACE 2.01 could not confirm the running Snorca compatibility patch. Check its status in Patch Installer 19 before printing.";
            return 0;
        }
        const auto epoch = SnorcaPairedProvider::required_epoch(current_health, rep, stats);
        if (epoch.empty()) {
            reason = "Update the Snorca compatibility patch in Patch Installer 19 before printing from RC2.";
            return 0;
        }
        body["snorca_required_job_guard_epoch"] = epoch;
        progress_fn(Http::Progress(0, 0, 0, 0, ""), cancelled);
        if (cancelled) return -3;
    }
    body["snorca_job_guard"] = true;
    std::string job_id;
    bool start_ok = false, guarded = false;
    auto sp = Http::post(make_url("multiace/api/preflight/print"));
    set_auth(sp);
    sp.direct_no_redirects().size_limit(65536).header("Content-Type", "application/json").set_post_body(body.dump()).timeout_connect(5).timeout_max(120)
        .on_complete([&](std::string response, unsigned) {
            try {
                const auto accepted = json::parse(response);
                job_id = accepted.at("job_id").get<std::string>();
                guarded = accepted.value("snorca_job_guard", false);
                start_ok = !job_id.empty() && (!paired || guarded) && (!guarded || SnorcaPairedProvider::job_token(job_id));
                if (!start_ok) err = "invalid job ID";
            } catch (const json::exception &) { err = "invalid start acknowledgement"; }
        })
        .on_error([&](std::string b, std::string e, unsigned s) { err = snorca_err(b, e, s); }).perform_sync(); // SNORCA
    if (!start_ok) { reason = "Could not confirm that multiACE accepted the start request (" + err + "). Check the printer before sending again."; return -1; } // SNORCA
    BOOST_LOG_TRIVIAL(warning) << "multiACE: automatic start requested: " << m_snorca_outcome.summary;          // SNORCA
    // multiACE now rewrites the file and hands it to the printer; follow its status like the page does.     // SNORCA
    std::string started_filename;
    bool done = false;                                                                                        // SNORCA
    for (int i = 0; i < 1200 && !done; ++i) {                                                                 // SNORCA
        std::this_thread::sleep_for(std::chrono::milliseconds(i == 0 ? 250 : 1000));                          // SNORCA
        json s; std::string e2; unsigned code = 0;                                                            // SNORCA
        auto h = Http::get(make_url("multiace/api/preflight/print/status?job_id=" + Http::url_encode(job_id))); set_auth(h); // SNORCA
        h.direct_no_redirects().size_limit(16 * 1024 * 1024).timeout_connect(5).timeout_max(20)               // SNORCA
            .on_complete([&](std::string b, unsigned) { try { s = json::parse(b); } catch (...) {} })         // SNORCA
            .on_error([&](std::string b, std::string e, unsigned c) { e2 = snorca_err(b, e, c); code = c; }).perform_sync(); // SNORCA
        if (code >= 400) { reason = "Lost the status of the submitted job (" + e2 + "). Check the printer before sending again."; return -1; } // SNORCA
        if (!s.is_object()) continue;
        if (!s.value("done", false)) {
            const auto stage = s.find("stage");
            const auto percent = s.find("percent");
            if (info_fn && stage != s.end() && stage->is_string()) {
                const double value = percent != s.end() && percent->is_number() ? percent->get<double>() : -1.;
                const int reported = value >= 0. && value <= 100. ? int(value) : -1;
                const std::string name = stage->get<std::string>();
                const bool known = name == "analyze" || name == "rewrite" || name == "apply_remap" ||
                                   name == "inject_auto_load" || name == "print_prefs" || name == "upload";
                info_fn("snorca-print-stage/" + (known ? name : std::string("preparing")), std::to_string(reported));
            }
            continue;
        }
        if (s.contains("error") && !s["error"].is_null() && s["error"] != false && s["error"] != "") {        // SNORCA
            reason = "multiACE reported an error after the start request (" + (s["error"].is_string() ? s["error"].get<std::string>() : s["error"].dump()) + "). Check the printer before sending again."; return -1; } // SNORCA
        if (s.contains("filename") && s["filename"].is_string())
            started_filename = s["filename"].get<std::string>();
        done = true;                                                                                          // SNORCA
    }                                                                                                         // SNORCA
    if (!done) { reason = "multiACE did not finish preparing the job within 20 minutes. Check the printer before sending again."; return -1; } // SNORCA
    if (info_fn) info_fn("snorca-print-stage/confirm", "-1");
    for (int i = 0; i < 60; ++i) {                                                                            // SNORCA
        std::string e3; const std::string now = printer_state(e3);                                            // SNORCA
        if (now == "printing" || now == "paused") {
            const PrintStatus status = read_print_status();
            if (status.active() && status.filename != started_filename && !started_filename.empty()) {
                reason = "The printer is running a different file. Check the printer before sending again.";
                return -1;
            }
            if (status.active() && !started_filename.empty() &&
                status.filename == started_filename && status.start_time >= before_start.event_time) {
                if (guarded && status.job_id != job_id) {
                    reason = "The printer could not confirm the ID of this submitted print. Check the printer before sending again.";
                    return -1;
                }
                // Only the submission acknowledgement owns this identity. Never acquire
                // a cancellation token from whichever file happens to be active later.
                if (guarded) m_started_job_id = job_id;
                return 1;
            }
            reason = "The printer reports an active print, but this job's identity could not be verified. Check the printer before sending again.";
            return -1;
        }                                                                      // SNORCA
        std::this_thread::sleep_for(std::chrono::seconds(2));                                                 // SNORCA
    }                                                                                                         // SNORCA
    reason = "multiACE handed the job to the printer, but the printer has not reported printing after 2 minutes. Check the printer before sending again."; // SNORCA
    return -1;                                                                                                // SNORCA
}                                                                                                             // SNORCA

bool MultiACE::upload(PrintHostUpload upload_data, ProgressFn progress_fn, ErrorFn error_fn, InfoFn info_fn) const try
{
    m_started_job_id.clear();
    m_review_before_pa_choice.clear();
    // A file leaves the slicer only after the user approves the selected physical feeds.
    m_snorca_outcome = SnorcaOutcome();                                                                           // SNORCA
    const std::string snorca_heat = snorca_heat_before_initial_load(upload_data.source_path);                     // SNORCA
    BOOST_LOG_TRIVIAL(warning) << "multiACE: heat before initial load: " << (snorca_heat.empty() ? "pattern not found, file unchanged" : snorca_heat); // SNORCA
    const std::string snorca_bed = snorca_choice(upload_data, "snorca_print_bed_calibration");                    // SNORCA (2026-11-13)
    BOOST_LOG_TRIVIAL(warning) << "multiACE: bed calibration: " << snorca_apply_bed_choice(upload_data.source_path, snorca_bed); // SNORCA
    BOOST_LOG_TRIVIAL(warning) << "multiACE: chamber: " << snorca_apply_chamber_choice(upload_data.source_path, upload_data); // SNORCA (2026-11-13)
    int snorca = snorca_auto_start(upload_data, progress_fn, info_fn, -1);
    while (snorca == PaLegacyPrinter || snorca == PaRuntimeUnavailable) {
        const int choice = snorca_choose_legacy_pa(upload_data.upload_path.filename().string(), snorca == PaRuntimeUnavailable, progress_fn);
        if (choice < 0) {
            bool cancelled = true;
            progress_fn(Http::Progress(0, 0, 0, 0, ""), cancelled);
            return false;
        }
        // The user may have left the dialog open. Recheck the state, spools and token before starting.
        m_snorca_outcome = SnorcaOutcome();
        snorca = snorca_auto_start(upload_data, progress_fn, info_fn, choice);
    }                                               // SNORCA
    BOOST_LOG_TRIVIAL(warning) << "multiACE: automatic start result " << snorca << ": " << m_snorca_outcome.reason; // SNORCA
    if (snorca == 1) { m_snorca_outcome.started = true; return true; }
    if (snorca == -3) {
        bool cancelled = true;
        progress_fn(Http::Progress(0, 0, 0, 0, ""), cancelled);
    } else {
        error_fn(GUI::from_u8(m_snorca_outcome.reason));
    }
    return false;
} catch (const std::exception &e) {
    error_fn(GUI::from_u8(std::string("Could not verify the print request: ") + e.what() +
                          ". Check the printer before sending again."));
    return false;
}

MultiACE::TopologyReport MultiACE::fetch_topology(std::string host)
{
    TopologyReport r;

    // mms_host was per-extruder up to v2.3.2-fos.8.5.7-beta.2 and a stored vector value
    // arrives verbatim as "a,a,a,a" - the same truncation fos_send_to_mms applies.
    const size_t comma = host.find(',');
    if (comma != std::string::npos)
        host.erase(comma);
    while (!host.empty() && (host.front() == ' ' || host.front() == '\t')) host.erase(host.begin());
    while (!host.empty() && (host.back()  == ' ' || host.back()  == '\t')) host.pop_back();
    if (host.empty()) {
        r.error = "no printer LAN IP set";
        return r;
    }

    std::string url;
    if (host.rfind("http://", 0) == 0 || host.rfind("https://", 0) == 0)
        url = host + (host.back() == '/' ? "" : "/") + livedata_path();
    else
        url = "http://" + host + "/" + livedata_path();

    BOOST_LOG_TRIVIAL(info) << boost::format("MultiACE: fetching topology from %1%") % url;

    std::string body;
    long        status = 0;
    bool        done   = false;
    auto http = Http::get(std::move(url));
    http.timeout_connect(3)
        .timeout_max(6)
        .on_complete([&](std::string b, unsigned s) { body = std::move(b); status = s; done = true; })
        .on_error([&](std::string b, std::string e, unsigned s) { body = std::move(b); r.error = std::move(e); status = s; })
        .perform_sync();

    if (status == 409) {
        // "preflight is disabled while a head is set to manual" - by design, not an error.
        r.manual_hold = true;
        return r;
    }
    if (!done) {
        if (r.error.empty())
            r.error = "no response";
        if (status != 0)
            r.error += " (HTTP " + std::to_string(status) + ")";
        return r;
    }

    try {
        const nlohmann::json j = nlohmann::json::parse(body);
        const nlohmann::json &ctx = j.at("head_ctx");

        r.mode = ctx.value("mode", "normal");
        if (r.mode == "single")
            r.mode = "multi";   // ace.py rewrites single to multi; mirror it
        if (r.mode != "normal" && r.mode != "multi" && r.mode != "head") {
            r.error = "unknown supply mode \"" + r.mode + "\"";
            r.mode.clear();
            return r;
        }

        // Which heads a unit drives. ace_heads is the list; the legacy single-ACE field
        // ace_head is the same fallback head_maps() itself applies. head_ace is identity-
        // padded outside head mode and deliberately never read here.
        r.ace_driven_heads.assign(4, false);
        if (r.mode == "head") {
            auto mark_head = [&](const nlohmann::json& value) {
                if (!value.is_number_integer() || value < 0 || value > 3)
                    throw std::invalid_argument("invalid ACE-driven head");
                r.ace_driven_heads[value.get<int>()] = true;
            };
            if (ctx.contains("ace_heads")) {
                const auto& heads = ctx.at("ace_heads");
                if (!heads.is_array() || heads.size() > 4)
                    throw std::invalid_argument("invalid ACE-driven head list");
                for (const auto& head : heads)
                    mark_head(head);
            } else if (ctx.contains("ace_head")) {
                mark_head(ctx.at("ace_head"));
            }
        }

        // Supply, head-indexed, read off Klipper's extruder objects. String keys.
        if (ctx.contains("head_nozzles") && ctx["head_nozzles"].is_object())
            for (const auto &el : ctx["head_nozzles"].items()) {
                const int idx = std::atoi(el.key().c_str());
                if (idx < 0 || idx > 15)
                    continue;
                if (int(r.head_nozzles.size()) <= idx)
                    r.head_nozzles.resize(size_t(idx) + 1, 0.);
                r.head_nozzles[size_t(idx)] = el.value().get<double>();
            }

        // Unlike live_slots, connected_aces includes empty and unlabelled units.
        if (ctx.contains("connected_aces") && !ctx.at("connected_aces").is_null()) {
            const auto& connected = ctx.at("connected_aces");
            if (!connected.is_array() || connected.size() > 4)
                throw std::invalid_argument("invalid connected unit list");
            std::set<int> units;
            for (const auto& unit : connected) {
                if (!unit.is_number_integer() || unit < 0 || unit > 3 || !units.insert(unit.get<int>()).second)
                    throw std::invalid_argument("invalid connected unit index");
            }
            r.units_seen = int(units.size());
        }

        r.ok = true;
    } catch (const std::exception &e) {
        r.error = std::string("unexpected reply: ") + e.what();
    }
    return r;
}

} // namespace Slic3r

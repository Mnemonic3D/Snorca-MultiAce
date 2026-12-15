#ifndef slic3r_MultiACE_hpp_
#define slic3r_MultiACE_hpp_

// FOS: print host for multiACE (github.com/decay71/multiACE), a Klipper add-on
// for the Snapmaker U1 that drives multiple Anycubic ACE units.
//
// OctoPrint supplies connection and authentication settings. The multiACE
// workflow reads inventory, lets the user choose and review physical feeds,
// then uploads the raw export for server preflight and requests a start.

#include <set>
#include <string>
#include <map>   // SNORCA
#include <vector> // SNORCA

#include <wx/string.h>

#include "OctoPrint.hpp"

namespace Slic3r {

class DynamicPrintConfig;
class Http;

class MultiACE : public OctoPrint
{
public:
    MultiACE(DynamicPrintConfig *config);
    ~MultiACE() override = default;

    const char* get_name() const override;

    bool     test(wxString &curl_msg) const override;
    wxString get_test_ok_msg() const override;
    wxString get_test_failed_msg(wxString &msg) const override;

    // The multiACE review dialog owns the start decision.
    PrintHostPostUploadActions get_post_upload_actions() const override { return {}; }
    bool has_auto_discovery() const override { return false; }
    bool can_test() const override { return true; }

    bool upload(PrintHostUpload upload_data, ProgressFn progress_fn, ErrorFn error_fn, InfoFn info_fn) const override;

    // Paths are relative to the printer root; nginx maps /multiace/ onto the
    // multiACE backend on 127.0.0.1:7126, stripping the prefix.
    static std::string inbox_path()    { return "multiace/api/preflight/inbox"; }
    static std::string health_path()   { return "multiace/api/health"; }
    static std::string livedata_path() { return "multiace/api/preflight/livedata"; }

    // FOS: one synchronous fetch of the supply topology from the preflight livedata
    // endpoint. Its shape is dictated by preflight_core.build_report and consumed by
    // multiACE's own in-browser preflight, so it cannot drift without breaking them
    // first. Never build on /api/state - that is the dashboard payload and churns.
    struct TopologyReport
    {
        bool        ok          = false;  // a usable head_ctx was parsed
        bool        manual_hold = false;  // 409: a head is set to manual. Fall back to
                                          // manual entry, never treat as an error.
        std::string error;                // network / HTTP / parse detail for the dialog
        std::string mode;                 // "normal" | "multi" | "head" ("single" is
                                          // mapped to multi, matching ace.py's rewrite)
        int         units_seen = -1;      // connected MMUs, or unknown on older firmware
        std::vector<bool>   ace_driven_heads; // head-indexed; head mode only
        std::vector<double> head_nozzles;     // head-indexed supply diameters; may be empty
    };
    static TopologyReport fetch_topology(std::string host);

    // Result retained for the GUI after a confirmed start.
    struct SnorcaOutcome                                                                    // SNORCA
    {                                                                                     // SNORCA
        bool        started = false;   // the printer reported "printing" after the start // SNORCA
        bool        stored  = false;   // the file was put in the inbox instead           // SNORCA
        std::string reason;            // one line: why it did not start                  // SNORCA
        std::string summary;           // one line: filament -> spool table               // SNORCA
        // {what, type, colour} rows for the "did not start" window: what the job needs   // SNORCA
        // (from the G-code) and what the printer has loaded (from multiACE).              // SNORCA
        std::vector<std::vector<std::string>> needs, loaded;                              // SNORCA
        // Started job, one row per filament: {filament, type, job colour, where, spool type, spool colour}. // SNORCA
        std::vector<std::vector<std::string>> plan;                                       // SNORCA
    };                                                                                    // SNORCA
    // Runs on a worker thread, using this upload's original host and credentials.
    std::string cancel_started_print() const;
    SnorcaOutcome snorca_outcome() const { return m_snorca_outcome; }                           // SNORCA
    // Rule (2026-11-12): exact filament type, closest colour, one spool per filament.  // SNORCA
    // 2026-12-05: a filament synced from a spool (feed_identities: filament index -> "ACE:<unit>:<slot>" or
    // "EXTERNAL:<head>") goes to that spool first when it still holds that type in a close colour.
    // Fills {t: target_id}; returns false with a one-line reason when it cannot.         // SNORCA
    static bool snorca_assign_head_targets(const std::string &report_json, int index_base,   // SNORCA
                                         std::map<std::string, std::string> &assignment,   // SNORCA
                                         std::string &reason, std::string &summary,        // SNORCA
                                         std::vector<std::vector<std::string>> *plan = nullptr,
                                         const std::set<int>& used_filaments = {}, // SNORCA
                                         const std::map<int, std::string>& feed_identities = {},
                                         const std::map<std::string, std::string>& approved = {},
                                         bool *clear_match = nullptr);
private:                                                                                  // SNORCA
    int snorca_auto_start(const PrintHostUpload &upload_data, ProgressFn progress_fn, const InfoFn &info_fn, int legacy_pa) const; // SNORCA
    struct PrintStatus {
        std::string filename, state, job_id;
        double event_time = -1.0, duration = -1.0, start_time = -1.0;
        bool active() const { return state == "printing" || state == "paused"; }
    };
    PrintStatus read_print_status() const;
    mutable std::string m_started_job_id;
    mutable std::string m_review_before_pa_choice;
    mutable SnorcaOutcome m_snorca_outcome;                                                   // SNORCA
};

} // namespace Slic3r

#endif // slic3r_MultiACE_hpp_

// Offline transport driving the production send routine, including its G-code
// reader, inventory, matcher, HTTP request order and confirmation handling.
#include "slic3r/Utils/SnorcaReviewInventory.hpp"
#include "slic3r/Utils/SnorcaApprovedFeeds.hpp"
#include "slic3r/Utils/SnorcaGzip.hpp"
#include "slic3r/Utils/SnorcaPairedProvider.hpp"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <regex>
#include <set>
#include <sstream>
#include <thread>
using nlohmann::json;
using namespace Slic3r;
#include "matcher.inc"

namespace {
namespace fs {
using namespace std::filesystem;
using std::ifstream;
}

// These scenarios use plain transport, including a large file whose printer
// does not advertise compression. Exercise the encoded transport separately.
constexpr int wxConvUTF8 = 0;
struct wxString : std::string {
    const std::string& ToStdString(int) const { return *this; }
};
bool wxRemoveFile(const wxString&) { return false; }
struct wxFile {
    size_t Write(const unsigned char*, size_t) { assert(false); return 0; }
    bool Close() { assert(false); return false; }
};
struct wxFileName {
    static wxString CreateTempFileName(const char*, wxFile*) { assert(false); return {}; }
};

struct Response { unsigned code; json body; };
struct PrintHostUpload {
    std::filesystem::path source_path, upload_path;
    std::map<std::string, std::string> extended_info;
};
struct Http {
    struct Progress { Progress(int,int,int,int,const std::string&) {} };
    using ProgressFn = std::function<void(Progress,bool&)>;
    using Complete = std::function<void(std::string,unsigned)>;
    using Error = std::function<void(std::string,std::string,unsigned)>;
    static std::function<Response(const Http&)> transport;
    std::string method, path, body; Complete complete; Error error;
    static Http get(std::string path) { return {"GET",std::move(path)}; }
    static Http post(std::string path) { return {"POST",std::move(path)}; }
    static std::string url_encode(const std::string &value) { return value; }
    Http& timeout_connect(int) { return *this; } Http& timeout_max(int) { return *this; }
    Http& header(const std::string&,const std::string&) { return *this; }
    Http& form_add_file(const char*,const fs::path&,const std::string&) { return *this; }
    Http& direct_no_redirects() { return *this; }
    Http& size_limit(size_t) { return *this; }
    Http& set_streamed_post_file(const fs::path&) { assert(false); return *this; }
    Http& set_post_body(std::string payload) { body=std::move(payload); return *this; }
    Http& on_progress(ProgressFn) { return *this; }
    Http& on_complete(Complete cb) { complete=std::move(cb); return *this; }
    Http& on_error(Error cb) { error=std::move(cb); return *this; }
    void perform_sync() { auto r=transport(*this); if(r.code==200) complete(r.body.dump(),r.code); else if (error) error(r.body.dump(),"fixture failure",r.code); }
};
std::function<Response(const Http&)> Http::transport;
std::function<json(const json&,const json&)> review;
json snorca_request_filaments(const std::string&,const json &filaments,const json &targets,
    const std::map<std::string,std::string>&,int,const Http::ProgressFn&) {return review(filaments,targets);}
std::string snorca_choice(const PrintHostUpload &up,const char *key) {
    const auto it = up.extended_info.find(key);
    return it == up.extended_info.end() ? "" : it->second;
}
constexpr char snorca_print_wait_phase_tag[] = "snorca-print-wait-phase";
struct Client {
    using ProgressFn = Http::ProgressFn;
    using InfoFn = std::function<void(const std::string&,const std::string&)>;
    struct Outcome {std::string reason,summary; std::vector<std::vector<std::string>> needs,loaded,plan;} mutable m_snorca_outcome;
    struct PrintStatus {
        std::string state,filename; double start_time{},event_time{};
        bool active() const {return state=="printing" || state=="paused";}
        std::string job_id;
    };
    mutable std::string m_started_job_id;
    std::string observed_job_id, filename="done.gcode", host="fixture";
    mutable std::string m_review_before_pa_choice;
    bool started = false, status_known = true;
    mutable bool status_checked = false;
    PrintStatus read_print_status() const { status_checked=true; if (!status_known) return {}; return started ? PrintStatus{"printing",filename,11,14,observed_job_id} : PrintStatus{"standby","",0,10}; }
    std::string get_host() const {return host;}
    std::string make_url(std::string p) const {return p;}
    void set_auth(Http&) const {}
    std::string health_path() const {return "multiace/api/health";}
    std::string livedata_path() const {return "multiace/api/preflight/livedata";}
    int snorca_auto_start(const PrintHostUpload&,ProgressFn,const InfoFn&,int) const;
};
#define BOOST_LOG_TRIVIAL(level) std::clog
#include "review_dispatch.inc"
}

// Connect the production client to the Python fixture running the extracted
// provider handlers. Each line carries one request or response over a pipe.
int replay_provider(const fs::path &source, const std::string &host, bool pa_retry) {
    Client client;
    client.host = host;
    int reviews = 0;
    review = [&](const json&, const json &targets) -> json {
        if (!pa_retry) throw std::runtime_error("Ambiguous physical feeds in the two-slot fixture");
        assert(++reviews == 1 && targets.size() == 10);
        json chosen;
        for (const auto &target : targets) {
            if (target.at("id") == "slot-2-1") chosen["3"] = target;
            if (target.at("id") == "slot-0-1") chosen["4"] = target;
        }
        assert(chosen.size() == 2);
        return chosen;
    };
    Http::transport = [&](const Http &r) -> Response {
        std::cout << json{{"method",r.method},{"path",r.path},{"body",r.body}}.dump() << std::endl;
        std::string line;
        if (!std::getline(std::cin,line)) throw std::runtime_error("Provider pipe closed");
        auto reply = json::parse(line);
        auto body = reply.at("body");
        if (r.path=="multiace/api/preflight/print") client.observed_job_id = body.at("job_id");
        if (body.is_object() && body.value("done",false)) {
            client.filename = body.at("filename");
            client.started = true;
        }
        return {reply.at("status").get<unsigned>(),body};
    };
    PrintHostUpload up{source,source.filename(),{{"snorca_direct_print","1"}}};
    if (pa_retry) up.extended_info = {{"snorca_print_flow_calibration","1"},{"snorca_print_pa_tools","13"}};
    auto send = [&](int choice) { return client.snorca_auto_start(up, [](Http::Progress,bool&) {}, {}, choice); };
    int result = send(-1);
    if (pa_retry) {
        assert(result == PaRuntimeUnavailable && !client.started && reviews == 1);
        // Even a stale all-used action must stay blocked while the probe is false.
        assert(send(PaAllUsed) == PaRuntimeUnavailable && !client.started && reviews == 1);
        result = send(PaRetry);
        assert(reviews == 1);
    }
    std::cout << json{{"result",result},{"job",client.m_started_job_id},{"reason",client.m_snorca_outcome.reason}}.dump() << std::endl;
    return result == 1 ? 0 : 1;
}

int main(int argc, char **argv) {
    if ((argc==4 || argc==5) && std::string(argv[1])=="--provider-pipe")
        return replay_provider(argv[2],argv[3],argc==5 && std::string(argv[4])=="--pa-retry");
    assert(argc==2);
    std::filesystem::path file=std::filesystem::path(argv[1])/"sample.gcode";
    for (const auto &scenario : {"back-cancel","plain-fallback","start","unused-head4","head","spool-changed","late-change","nozzle-block","busy","ambiguous","queue-cancel","last-cancel","unknown-printer","mode-change","late-mode-change","direct-loaded","direct-empty","auto-unique","auto-tie","auto-drift","guarded","guarded-replaced","guarded-bad-ack","ungated-id","paired-ok","paired-stock","paired-no-epoch","paired-old-backend","paired-epoch-changed","paired-unguarded-ack"}) {
        const std::string test=scenario;
        const std::string own_id(32, '1'), other_id(32, '2');
        const bool paired = test.rfind("paired-", 0) == 0;
        const bool guarded = test.rfind("guarded", 0) == 0 || test=="paired-ok";
        Client client;
        client.observed_job_id = (test == "guarded" || test=="paired-ok") ? own_id : other_id; client.status_known=test!="unknown-printer";
        {
            std::ofstream out(file);
            out << "; filament_colour = #0000FF\n; filament_type = PLA\n; filament used [mm] = 17.2\nT0\n";
            if (test=="plain-fallback")
                for (int line = 0; line < 35000; ++line) out << "; offline fixture padding\n";
        }
        const bool automatic = test.find("auto-") == 0;
        const bool skip_review = automatic && test != "auto-tie";
        int reviews=0, preflights=0, starts=0, inventories=0, state_reads=0, capabilities=0;
        bool asked=false;
        json slots=json::array(), physical=json::array();
        for(int s=0;s<2;++s) {
            slots.push_back({{"ace",0},{"slot",s},{"material","PLA"},{"color","#0000ff"}});
            physical.push_back({{"idx",s},{"source","rfid"},{"state","ready"},{"material","PLA"},{"color","#0000ff"}});
        }
        if (skip_review) {
            slots[0]["color"] = "#ff0000";
            physical[0]["color"] = "#ff0000";
        }
        // Slot 4 feeds head 4 in multi mode. A matching, ready spool there
        // must not become part of a job that explicitly picked slot 2.
        if (test=="unused-head4") {
            slots.push_back({{"ace",0},{"slot",3},{"material","PLA"},{"color","#0000ff"}});
            physical.push_back({{"idx",3},{"source","rfid"},{"state","ready"},{"material","PLA"},{"color","#0000ff"}});
        }
        const bool direct=test=="direct-loaded" || test=="direct-empty";
        const bool head=test=="head" || direct;
        json context={{"mode",head?"head":"multi"},{"connected_aces",{0}},{"ace_heads",{2}},
                      {"head_ace",{{"2",0}}},{"feeders",json::array()},{"manual_heads",json::array()}};
        json state={{"mode",head?"head":"multi"},{"printer_state","idle"},{"display_index_base",1},
                    {"aces",json::array({{{"idx",0},{"connected",true},{"slots",physical}}})},
                    {"toolheads",json::array()}};
        if (direct) {
            state["mode"]="normal"; state["aces"]=json::array();
            context["mode"]="normal"; context["connected_aces"]=json::array(); slots=json::array();
        }
        review=[&](const json& f,const json& targets) {
            ++reviews;
            assert(preflights==0 && starts==0 && f.size()==1 && targets.size()==(direct?1:(test=="unused-head4"?3:2)));
            if(test=="back-cancel") return json::object(); // Back/close tested through native GUI separately.
            asked=true;
            return json{{"0",targets[direct?0:1]}}; // Same-colour spool two is an explicit edit from default spool one.
        };
        Http::transport=[&](const Http &r)->Response {
            if(r.path=="multiace/api/health")
                return {200,{{"status","ok"},{"version",paired?"2.01+6f11b089":"2.00+fc2142e0"},{"mock_mode",false},{"snorca_required_job_guard",test=="paired-old-backend"?0:1}}};
            if(r.path=="printer/objects/query?print_stats=snorca_job_guard_epoch") {
                json result;
                result["result"]["status"]["print_stats"]["snorca_job_guard_epoch"] = test=="paired-no-epoch" ? json(nullptr) : json(own_id);
                return {200,result};
            }
            if(r.path=="printer/objects/list")
                return {200,{{"result",{{"objects",{"print_task_config","filament_motion_sensor e0_filament"}}}}}};
            if(r.path.find("printer/objects/query?")==0) {
                json status;
                status["print_task_config"] = {{"filament_type",{"PLA"}},{"filament_color_rgba",{"0000FFFF"}}};
                status["filament_motion_sensor e0_filament"] = {{"enabled",true},{"filament_detected",test=="direct-loaded"}};
                return {200, {{"result", {{"status", status}}}}};
            }
            if(r.path=="multiace/api/state") {
                ++state_reads; auto s=state;
                if(client.started) s["printer_state"]="printing";
                if(test=="busy" && state_reads>1) s["printer_state"]="busy";
                if ((test=="mode-change" && state_reads>1) || (test=="late-mode-change" && state_reads>2)) s["mode"]="head";
                return {200,s};
            }
            if(r.path=="multiace/api/preflight/livedata") {
                ++inventories; auto feeds=slots;
                if(test=="late-change" && inventories==2) feeds[1]["color"]="#ffffff";
                return {200,{{"head_ctx",context},{"live_slots",feeds}}};
            }
            if(r.path=="multiace/api/preflight/gzip-v1") {
                assert(test=="plain-fallback" && r.method=="GET" && ++capabilities==1);
                return {404,{}};
            }
            if(r.path=="multiace/api/preflight") {
                ++preflights; assert((asked || skip_review) && r.method=="POST"); auto live=slots;
                if(test=="spool-changed" || test=="auto-drift") live[1]["color"]="#ff0000";
                json report={{"head_mode",head},{"plans",{{"slicer",json::object()}}},{"live_slots",live},
                    {"slicer_colors",json::array({{{"t",0},{"material","PLA"},{"hex","#0000ff"}}})},{"token","abc"}};
                if(paired && test!="paired-stock") report["flow_cal_heads_supported"]=true;
                if(head) {
                    for(auto t:live) { t["kind"]="ace"; t["id"]="slot-0-"+std::to_string(t.at("slot").get<int>());
                        t["head"]=2; report["targets"].push_back(t);}
                }
                if(test=="nozzle-block") {
                    report["forca"]=true; report["nozzles_mixed"]=true;
                    report["nozzles"]={{"0",0.4}};report["head_nozzles"]={{"0",0.4},{"1",0.6}};
                }
                if(direct) report["targets"]=json::array({{{"id","feeder-0"},{"kind","pin"},{"head",0},{"material","PLA"},{"color","#0000ff"}}});
                return {200,report};
            }
            if(r.path=="multiace/api/preflight/print") {
                assert((asked || skip_review) && ++starts==1);
                auto body=json::parse(r.body);
                assert(body.at("snorca_job_guard") == true);
                if(paired) assert(body.at("snorca_required_job_guard_epoch")==own_id);
                else assert(!body.contains("snorca_required_job_guard_epoch"));
                if(test=="paired-epoch-changed") return {409,{{"detail","The required Snorca job guard changed or is unavailable"}}};
                if(head) assert(body.at("head_assignment").at("0")==(direct?"feeder-0":"slot-0-1"));
                else { assert(body.at("remap").at("0")==1); assert(body.at("remap").size()==1); }
                if(test=="ambiguous") return {503,{}};
                client.started=true;
                if (guarded)
                    return {200,{{"job_id",test=="guarded-bad-ack"?"invalid":own_id},{"snorca_job_guard",true}}};
                return {200,{{"job_id","abc"}}};
            }
            assert(r.path=="multiace/api/preflight/print/status?job_id="+(guarded?own_id:"abc"));
            return {200,{{"done",true},{"filename","done.gcode"}}};
        };
        PrintHostUpload upload{file,file,{}};
        if (automatic) upload.extended_info["snorca_direct_print"] = "1";
        std::vector<std::string> progress_phases;
        bool confirming = false;
        const int result=client.snorca_auto_start(upload,[&](Http::Progress,bool &cancel){
            if((test=="queue-cancel" && preflights) || (test=="last-cancel" && client.status_checked)) cancel=true;
        },[&](const std::string &tag,const std::string &phase){
            if(tag=="snorca-print-stage/confirm") {
                assert(phase=="-1");
                confirming=true;
                return;
            }
            assert(tag==snorca_print_wait_phase_tag);
            progress_phases.push_back(phase);
        },-1);
        if(result==1) assert(confirming);
        if(result==1) assert((progress_phases==std::vector<std::string>{"sending",direct?"direct":"ace"}));
        if (paired) {
            assert(preflights==1);
            if (test=="paired-ok") assert(result==1 && starts==1 && client.m_started_job_id==own_id);
            else if (test=="paired-unguarded-ack" || test=="paired-epoch-changed") assert(result==-1 && starts==1 && client.m_started_job_id.empty());
            else assert(result==0 && starts==0);
        } else if(guarded || test=="ungated-id") {
            assert(starts == 1 && result == ((test=="guarded" || test=="ungated-id") ? 1 : -1));
            assert(client.m_started_job_id == (test=="guarded" ? own_id : ""));
        } else if(test=="direct-empty") assert(result==0 && starts==0 && preflights==0);
        else if(test=="start" || test=="plain-fallback" || test=="unused-head4" || head || test=="auto-unique" || test=="auto-tie") assert(result==1 && starts==1 && preflights==1);
        else if(test=="ambiguous") assert(result==-1 && starts==1 && preflights==1);
        else assert(result<=0 && starts==0 && preflights==(test=="back-cancel" || test=="busy" || test=="mode-change" ? 0 : 1));
        assert(capabilities==(test=="plain-fallback"?1:0));
        assert(reviews==(test=="direct-empty" || skip_review ? 0 : 1));
        std::cout<<"PASS "<<test<<"  file preflights="<<preflights<<" start requests="<<starts<<"\n";
    }
}

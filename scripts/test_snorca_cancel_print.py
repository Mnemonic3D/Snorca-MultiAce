"""Run Snorca's production cancel/status methods with a scripted Moonraker transport."""
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
UTILS = ROOT / "src/slic3r/Utils"


def between(source, start, end):
    return source[source.index(start):source.index(end, source.index(start))]


header = (UTILS / "MultiACE.hpp").read_text()
methods = (UTILS / "MultiACE.cpp").read_text()
source = r'''
#include <cassert>
#include <chrono>
#include <cmath>
#include <functional>
#include <stdexcept>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include "nlohmann/json.hpp"
using std::string;
using json = nlohmann::json;

struct Http {
    static inline std::vector<string> reads;
    static inline size_t offset;
    static inline unsigned posts;
    static inline bool reject;
    bool posting;
    string content_type, body;
    std::function<void(string,unsigned)> complete;
    std::function<void(string,string,unsigned)> error;
    static Http get(const string &path) { assert(path == "printer/objects/query?print_stats"); return {false}; }
    static Http post(const string &path) { assert(path == "printer/print/cancel"); return {true}; }
    Http &header(const string &key, const string &value) {
        if (key == "Content-Type") content_type=value;
        return *this;
    }
    Http &set_post_body(const string &value) { body=value; return *this; }
    Http &timeout_connect(int) { return *this; }
    Http &timeout_max(int) { return *this; }
    template<class F> Http &on_complete(F f) { complete=f; return *this; }
    template<class F> Http &on_error(F f) { error=f; return *this; }
    void perform_sync() {
        if (posting) {
            if (content_type != "application/json" || body != "{}")
                throw std::runtime_error("cancel must send an explicit JSON object");
            ++posts;
            if (reject) error("", "fixture rejection", 400);
        }
        else { complete(reads.at(std::min(offset++,reads.size()-1)),200); }
    }
};
string snorca_err(const string &,const string &error,unsigned) { return error; }
struct MultiACE {
    string make_url(const string &s) const { return s; }
    void set_auth(Http &) const {}
''' + between(header, "    struct PrintStatus {", "    mutable SnorcaOutcome") + '''
    string cancel_started_print() const;
    int capture_started(const string &now, const string &started_filename, const PrintStatus &before_start) {
        string reason;
''' + between(methods, '        if (now == "printing" || now == "paused") {', '        std::this_thread::sleep_for(std::chrono::seconds(2));') + r'''
        return 0;
    }
};
''' + between(methods, 'MultiACE::PrintStatus MultiACE::read_print_status()', 'int MultiACE::snorca_auto_start') + r'''
string stats(string file, string state, double event, double duration) {
    return json{{"result",{{"eventtime",event},{"status",{{"print_stats",{
        {"filename",file},{"state",state},{"total_duration",duration}}}}}}}}.dump();
}
void check(const string &name,const std::vector<string> &reads,bool reject,unsigned posts,const string &expected) {
    MultiACE ma;
    Http::reads=reads; Http::reject=reject; Http::posts=0; Http::offset=0;
    ma.m_started_print=ma.read_print_status();
    const string answer=ma.cancel_started_print();
    if (Http::posts != posts || answer.find(expected) == string::npos)
        throw std::runtime_error(name + ": " + answer);
    std::cout << "PASS " << name << " (" << posts << " cancel requests)\n";
}
void check_start(const string &name,const string &file,const std::vector<string>& reads,int result,unsigned posts) {
    MultiACE ma;
    Http::reads=reads; Http::reject=false; Http::posts=0; Http::offset=0;
    const auto before=ma.read_print_status();
    if (ma.capture_started("printing",file,before) != result) throw std::runtime_error(name + ": wrong start result");
    const auto answer=ma.cancel_started_print();
    const bool confirmed = answer.find("confirmed this print was cancelled") != string::npos;
    if (Http::posts != posts || confirmed != (posts != 0)) throw std::runtime_error(name + ": " + answer);
    std::cout << "PASS " << name << " (" << posts << " cancel requests)\n";
}
int main() {
    const auto start=stats("a.gcode","printing",1010,10);
    const auto active=stats("a.gcode","printing",1030,30);
    const auto paused=stats("a.gcode","paused",1030,30);
    const auto stopped=stats("a.gcode","cancelled",1032,31);
    const auto complete=stats("a.gcode","complete",1032,31);
    const auto different=stats("b.gcode","printing",1032,1);
    const auto restarted=stats("a.gcode","printing",1032,1);
    const auto standby=stats("previous.gcode","standby",999,0);
    check_start("capture new job then cancel",{ "a.gcode" },{standby,start,active,stopped},1,1);
    check_start("different file at startup","a.gcode",{standby,different},-1,0);
    check_start("missing dispatched filename","",{standby,start},1,0);
    check_start("started before request","a.gcode",{stats("","standby",1001,0),start},1,0);
    check_start("missing startup clock","a.gcode",{"{}",start},1,0);
    check("confirmed", {start,active,stopped}, false,1,"confirmed this print was cancelled");
    check("paused", {start,paused,stopped}, false,1,"confirmed this print was cancelled");
    check("late response", {start,active,active,stopped}, true,1,"confirmed this print was cancelled");
    check("inactive", {start,complete},false,0,"No cancel request");
    check("same filename restarted", {start,restarted},false,0,"No cancel request");
    check("wrong filename", {start,different},false,0,"No cancel request");
    check("malformed status", {start,"invalid JSON"},false,0,"No cancel request");
    check("negative duration", {start,stats("a.gcode","printing",1032,-1)},false,0,"No cancel request");
    check("job switched", {start,active,different},false,1,"different print");
    check("finished concurrently", {start,active,complete},false,1,"complete");
    check("old terminal duration ignored", {start,active,stats("a.gcode","cancelled",1032,2),complete},
          false,1,"complete");
    check("idle is not confirmation", {start,active,stats("","standby",1032,0),complete},
          false,1,"complete");
    check("no trusted startup status", {"{}"},false,0,"did not identify this print");
    check("accepted, status unavailable", {start,active,"{}"},false,1,"has not confirmed cancellation");
    check("HTTP rejection, printer still active", {start,active},true,1,"fixture rejection");
}
'''

if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        cpp = Path(tmp) / "test.cpp"
        binary = Path(tmp) / "cancel-test"
        cpp.write_text(source)
        subprocess.run(["c++", "-std=c++17", "-pthread", "-I", str(ROOT / "deps_src"),
                        str(cpp), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)

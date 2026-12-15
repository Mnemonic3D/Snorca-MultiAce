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
    static inline string current_id, live_state;
    static inline int native_cancels;
    static inline bool timeout_after_commit;
    bool posting;
    string content_type, body;
    std::function<void(string,unsigned)> complete;
    std::function<void(string,string,unsigned)> error;
    static Http get(const string &path) { assert(path == "printer/objects/query?print_stats"); return {false}; }
    static Http post(const string &path) { assert(path == "printer/gcode/script"); return {true}; }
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
            assert(content_type == "application/json");
            ++posts;
            const auto command = json::parse(body).at("script").get<string>();
            const string prefix = "SNORCA_CANCEL_JOB_IF_CURRENT JOB=";
            assert(command.rfind(prefix,0)==0 && command.size()==prefix.size()+32);
            if (command.substr(prefix.size()) != current_id || (live_state!="printing" && live_state!="paused")) {
                error("", "Job is no longer active", 400);
                return;
            }
            ++native_cancels;
            live_state="cancelled";
            if (timeout_after_commit) error("", "timeout", 0);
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
};
''' + between(methods, 'MultiACE::PrintStatus MultiACE::read_print_status()', '// 1 = started') + r'''
string stats(string file, string state, const json &id, double event=1031, double duration=31) {
    return json{{"result",{{"eventtime",event},{"status",{{"print_stats",{
        {"filename",file},{"state",state},{"total_duration",duration},{"snorca_job_id",id}}}}}}}}.dump();
}
int main() {
    const string job(32, '1'), other(32, 'a');
    for (auto initial : {"printing","paused"}) {
        MultiACE ma;
        ma.m_started_job_id=job;
        Http::reads={stats("one.gcode","cancelled",job)}; Http::offset=0;
        Http::current_id=job; Http::live_state=initial; Http::native_cancels=0; Http::posts=0;
        Http::timeout_after_commit=true;
        assert(ma.cancel_started_print().find("confirmed this print was cancelled")!=string::npos);
        assert(ma.cancel_started_print().find("confirmed this print was cancelled")!=string::npos);
        assert(Http::native_cancels==1 && Http::posts==2);
    }
    for (auto filename : {"one.gcode","replacement.gcode"}) {
        MultiACE ma;
        ma.m_started_job_id=job;
        Http::reads={stats(filename,"printing",other)}; Http::offset=0;
        Http::current_id=other; Http::live_state="printing"; Http::native_cancels=0;
        assert(ma.cancel_started_print().find("different print")!=string::npos);
        assert(Http::native_cancels==0 && Http::live_state=="printing");
    }
    MultiACE legacy;
    Http::posts=0;
    assert(legacy.cancel_started_print().find("Companion")!=string::npos && Http::posts==0);
    for (const json id : {json(nullptr), json(12), json("bad"), json(string(31, '1') + ";")}) {
        Http::reads={stats("one.gcode","printing",id)}; Http::offset=0;
        assert(legacy.read_print_status().job_id.empty());
    }
    std::cout << "PASS guarded native cancel, paused print, retried timeout, replacements, unsupported and malformed IDs\n";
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

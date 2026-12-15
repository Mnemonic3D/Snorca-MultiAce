"""Exercise post-start job identity and the confirmation dialog's action on a replacement print."""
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
    static inline string reply;
    std::function<void(string,unsigned)> complete;
    static Http get(const string &path) { assert(path == "printer/objects/query?print_stats"); return {}; }
    Http &timeout_connect(int) { return *this; }
    Http &timeout_max(int) { return *this; }
    template<class F> Http &on_complete(F f) { complete=f; return *this; }
    void perform_sync() { complete(reply,200); }
};
struct MultiACE {
    string make_url(const string &s) const { return s; }
    void set_auth(Http &) const {}
''' + between(header, "    struct PrintStatus {", "    mutable SnorcaOutcome") + '''
};
''' + between(methods, 'MultiACE::PrintStatus MultiACE::read_print_status()', '// 1 = started') + r'''
string stats(string file, string state, double event, double duration) {
    return json{{"result",{{"eventtime",event},{"status",{{"print_stats",{
        {"filename",file},{"state",state},{"total_duration",duration}}}}}}}}.dump();
}
constexpr int wxID_OPEN = 1, wxID_OK = 2;
struct Dialog { int action; int ShowModal() const { return action; } };
std::string destination;
int s_printer_controls_page = 0;
void show_printer_page(void *, int &, const string &host, const string &path, const string &, const string &) { destination = host + path; }
#define _L(x) x
string format_wxstr(const string &fmt,const string &) { return fmt; }
struct Confirmation { void after_start(Dialog dlg, const string &host) {
    const string printer=host;
''' + between((ROOT / 'src/slic3r/GUI/Plater.cpp').read_text().split('void Plater::snorca_show_multiace_started(', 1)[1], '    if (dlg.ShowModal()', '\n}') + r'''
}
};
int main() {
    Confirmation dialog;
    MultiACE ma;
    Http::reply=stats("a.gcode","printing",1010,10);
    auto active=ma.read_print_status();
    assert(active.active() && active.filename=="a.gcode" && active.start_time==1000);
    for (const auto &file : {"a.gcode","b.gcode"}) {
        Http::reply=stats(file,"printing",1050,1);
        active=ma.read_print_status();
        assert(active.active() && active.start_time==1049);
        destination.clear();
        dialog.after_start({wxID_OK},"sending-printer");
        assert(destination.empty());
        dialog.after_start({wxID_OPEN},"sending-printer");
        assert(destination=="sending-printer/");
    }
    Http::reply="{}";
    assert(!ma.read_print_status().active());
    std::cout << "PASS same-name and different-name replacement, OK and original-host controls, invalid status\n";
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

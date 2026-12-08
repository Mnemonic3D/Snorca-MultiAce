"""Compile the production GUI handoff against a controlled GUI event queue."""
import argparse
from pathlib import Path
import subprocess

opts = argparse.ArgumentParser()
opts.add_argument("output", type=Path)
opts.add_argument("--compiler", default="c++")
opts.add_argument("--windows", action="store_true", help="Cross-build a static Windows test binary")
args = opts.parse_args()
root = Path(__file__).resolve().parents[1]
args.output.mkdir(parents=True, exist_ok=True)
source = (root / "src/slic3r/Utils/MultiACE.cpp").read_text()
start = source.index("template <class T, class Prompt>")
end = source.index("static nlohmann::json snorca_request_filaments", start)
test = r"""
#include "slic3r/Utils/SnorcaAsyncResult.hpp"
#include <cassert>
#include <chrono>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
using namespace Slic3r;
struct Http { struct Progress { Progress(int,int,int,int,const char*){} }; };
struct PrintHost { using ProgressFn=std::function<void(Http::Progress,bool&)>; };
struct Queue {
    std::function<void()> handler;
    std::atomic<bool> queued{false};
    void CallAfter(std::function<void()> f) { handler=std::move(f); queued.store(true); }
};
Queue *wxTheApp;
""" + source[start:end] + r"""
int main() {
    for (const std::string mode : {"accept","dialog-cancel","early-cancel","abandon-queued","abandon-visible","exception"}) {
        Queue queue; wxTheApp=&queue;
        std::atomic<bool> cancel{mode=="early-cancel"};
        std::string answer;
        int shown=0;
        std::thread worker([&] {
            try {
                answer=snorca_ask_on_gui(std::string("cancelled"),
                    [&](Http::Progress,bool &stop){ stop=cancel.load(); },
                    [&](const std::atomic<bool> &abandoned) -> std::string {
                        ++shown;
                        if (mode=="exception") throw std::runtime_error("test exception");
                        if (mode=="abandon-visible") {
                            cancel=true;
                            while (!abandoned.load()) std::this_thread::yield();
                        }
                        return mode=="dialog-cancel" ? "cancelled" : "approved";
                    });
            } catch (const std::exception &e) { answer=e.what(); }
        });
        if (mode!="early-cancel") {
            while (!queue.queued.load()) std::this_thread::yield();
            if (mode=="abandon-queued") { cancel=true; worker.join(); }
            queue.handler();
        }
        if(worker.joinable()) worker.join();
        assert(shown==(mode=="early-cancel" || mode=="abandon-queued" ? 0 : 1));
        assert(answer==(mode=="accept" ? "approved" : mode=="exception" ? "test exception" : "cancelled"));
        std::cout << "PASS " << mode << "\n";
    }
    SnorcaAsyncResult<std::string> cancel_reply;
    std::thread sender([&]{ cancel_reply.run([] {return std::string("confirmed");}); });
    while (!cancel_reply.ready()) std::this_thread::yield();
    assert(cancel_reply.take()=="confirmed");
    sender.join();
    std::cout << "PASS post-start worker result\n";
}
"""
cpp = args.output / "handoff.cpp"
cpp.write_text(test)
exe = args.output / ("handoff.exe" if args.windows else "handoff")
flags = ["-static"] if args.windows else []
subprocess.run([args.compiler, "-std=c++17", "-pthread", *flags, "-I", str(root/"src"),
                str(cpp), "-o", str(exe)], check=True)
if not args.windows:
    subprocess.run([str(exe.resolve())], timeout=20, check=True)

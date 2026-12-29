#include <cassert>
#include <iostream>
#include "slic3r/Utils/SnorcaPairedProvider.hpp"

using namespace Slic3r::SnorcaPairedProvider;
using json = nlohmann::json;

int main()
{
    bool paired = false;
    json health = {{"status","ok"}, {"version","2.01+6f11b089"}, {"mock_mode",false}};
    assert(identify(health, paired) && paired);
    health["mock_mode"] = true;
    assert(!identify(health, paired));
    health.erase("mock_mode");
    assert(!identify(health, paired));
    for (const char *unknown : {"2.01", "2.01+unknown", "2.01.1", "2.01-rc1"}) {
        health["version"] = unknown;
        health["mock_mode"] = false;
        assert(!identify(health, paired));
    }
    health["version"] = "2.00+fc2142e0";
    assert(identify(health, paired) && !paired);
    for (auto value : {json(nullptr), json::array(), json::object()})
        assert(!identify(value, paired));

    json report = {{"flow_cal_heads_supported", true}};
    json stats;
    auto &epoch = stats["result"]["status"]["print_stats"]["snorca_job_guard_epoch"];
    epoch = "c270a2e112e04a90871891ae16a7cb4a";
    assert(required_epoch(health, report, stats).empty());
    health["snorca_required_job_guard"] = 1;
    assert(required_epoch(health, report, stats) == epoch);
    assert(required_epoch(health, json::object(), stats).empty());
    assert(required_epoch(health, report, json::object()).empty());
    epoch = nullptr;
    assert(required_epoch(health, report, stats).empty());
    epoch = std::string(32, 'G');
    assert(required_epoch(health, report, stats).empty());
    assert(job_token(std::string(32, 'a')) && !job_token("1234"));
    std::cout << "PASS standalone 2.01+6f11b089 paired and stock response checks\n";
}

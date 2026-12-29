#pragma once

#include <string>
#include "nlohmann/json.hpp"

namespace Slic3r {
namespace SnorcaPairedProvider {

inline bool job_token(const std::string &value)
{
    return value.size() == 32 && value.find_first_not_of("0123456789abcdef") == std::string::npos;
}

inline bool identify(const nlohmann::json &health, bool &paired)
{
    paired = false;
    if (!health.is_object() || health.value("status", nlohmann::json()) != "ok")
        return false;
    auto version = health.find("version");
    if (version == health.end() || !version->is_string() || version->get_ref<const std::string &>().empty())
        return false;
    const auto &build = version->get_ref<const std::string &>();
    paired = build == "2.01+6f11b089";
    // A different build of the paired 2.01 release has no qualified contract.
    if (!paired && build.compare(0, 4, "2.01") == 0)
        return false;
    auto mock = health.find("mock_mode");
    if (mock == health.end())
        return !paired;
    return mock->is_boolean() && !mock->get<bool>();
}

inline std::string required_epoch(const nlohmann::json &health, const nlohmann::json &report, const nlohmann::json &stats)
{
    auto capability = health.find("snorca_required_job_guard");
    if (capability == health.end() || !capability->is_number_integer() || *capability != 1)
        return {};
    auto calibration = report.find("flow_cal_heads_supported");
    if (calibration == report.end() || !calibration->is_boolean())
        return {};
    // Stock firmware has no guarded-start epoch. Installer 19 exposes it only
    // while the running Klipper and Moonraker have negotiated job ownership.
    try {
        auto epoch = stats.at("result").at("status").at("print_stats")
                          .at("snorca_job_guard_epoch").get<std::string>();
        return job_token(epoch) ? epoch : std::string();
    } catch (const nlohmann::json::exception &) {
        return {};
    }
}

} // namespace SnorcaPairedProvider
} // namespace Slic3r

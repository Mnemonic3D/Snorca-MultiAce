#pragma once

#include <string>
#include <functional>
#include <nlohmann/json_fwd.hpp>

namespace Slic3r {
class AppConfig;
// Apply an optional startup overlay to the actual parsed document before its settings are loaded.
std::string load_app_config_with_overlay(AppConfig &config, const std::function<void(nlohmann::json &)> &apply);
// Add the native checksum trailer when writing a Windows config file.
std::string format_app_config_json(const std::string &body);
}

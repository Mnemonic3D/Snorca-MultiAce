#ifndef slic3r_SnorcaApprovedFeeds_hpp_
#define slic3r_SnorcaApprovedFeeds_hpp_

#include "SnorcaFilamentSync.hpp"
#include <algorithm>
#include <cctype>
#include <map>

namespace Slic3r {
// Resolve the user's physical choices to IDs from this server preflight. Never
// substitute another spool, even when its reported colour/material are identical.
inline bool snorca_approved_ids(const nlohmann::json &report, const nlohmann::json &chosen,
                                std::map<std::string, std::string> &ids)
{
    using nlohmann::json;
    ids.clear();
    const bool head_mode = report.value("head_mode", false);
    const auto &targets = report.value(head_mode ? "targets" : "live_slots", json::array());
    auto lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return char(std::tolower(c)); });
        return s;
    };
    for (const auto &item : chosen.items()) {
        const auto &pick = item.value();
        for (const auto &target : targets) {
            const bool pin = head_mode && target.value("kind", "") == "pin";
            if ((pick.at("kind") == "pin") != pin) continue;
            if (!pin && (target.at("ace") != pick.at("ace") || target.at("slot") != pick.at("slot"))) continue;
            if ((head_mode ? target.at("head") : target.at("slot")) != pick.at("head")) continue;
            if (lower(target.value("material", "")) != lower(pick.at("material")) ||
                SnorcaFilamentSync::detail::color_text(target.value("color", "")) != pick.at("color")) continue;
            if (ids.count(item.key())) return false;
            ids[item.key()] = head_mode ? target.at("id").get<std::string>()
                : std::to_string(target.at("ace").get<int>() * 4 + target.at("slot").get<int>());
        }
        if (!ids.count(item.key())) return false;
    }
    return !ids.empty();
}
}
#endif

#ifndef SLIC3R_GUI_SNORCAPRINTERMIGRATIONCONFIG_HPP
#define SLIC3R_GUI_SNORCAPRINTERMIGRATIONCONFIG_HPP

#include <algorithm>
#include <cmath>
#include <locale>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace Slic3r::GUI::PrinterMigration {
namespace config_detail {

using Json = nlohmann::json;

inline std::string text(const Json &object, const char *key)
{
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
}

inline bool placeholder(const std::string &machine)
{
    return machine.empty() || machine == "Default Printer";
}

inline bool numeric_list(const std::string &value, char separator, bool positive)
{
    if (value.empty() || value.back() == separator)
        return false;
    std::istringstream parts(value);
    std::string item;
    while (std::getline(parts, item, separator)) {
        std::istringstream number(item);
        number.imbue(std::locale::classic());
        double n;
        if (!(number >> std::noskipws >> n) || !number.eof() || !std::isfinite(n) ||
            (positive ? n <= 0 : n < 0))
            return false;
    }
    return true;
}

inline void merge_models(Json &dst, const Json &src, std::set<std::string> &known_system)
{
    const auto models = src.find("models");
    if (models == src.end() || !models->is_array())
        return;
    for (const auto &row : *models) {
        const std::string vendor = text(row, "vendor"), model = text(row, "model");
        const std::string sizes = text(row, "nozzle_diameter");
        if (vendor.empty() || model.empty() || !numeric_list(sizes, ';', true))
            continue;
        auto &target = dst["models"];
        if (!target.is_null() && !target.is_array())
            continue;
        auto found = std::find_if(target.begin(), target.end(), [&](const Json &entry) {
            return text(entry, "vendor") == vendor && text(entry, "model") == model;
        });
        if (found == target.end()) {
            target.push_back({{"vendor",vendor},{"model",model},{"nozzle_diameter",sizes}});
            found = target.end() - 1;
        }
        std::string joined = text(*found, "nozzle_diameter");
        if (!numeric_list(joined, ';', true))
            continue;
        known_system.insert(model);
        std::istringstream parts(sizes);
        std::string size;
        while (std::getline(parts, size, ';')) {
            known_system.insert(model + " (" + size + " nozzle)");
            known_system.insert(model + " " + size + " nozzle");
            if ((";" + joined + ";").find(";" + size + ";") == std::string::npos)
                joined += ";" + size;
        }
        (*found)["nozzle_diameter"] = joined;
    }
}

inline bool filament_slot_key(const std::string &key)
{
    return key.size() >= 11 && key.size() <= 12 && key.compare(0, 9, "filament_") == 0 &&
           key.find_first_not_of("0123456789", 9) == std::string::npos;
}

inline Json printer_row(const Json &src, const std::string &name)
{
    Json row = {{"machine", name}};
    for (auto it = src.begin(); it != src.end(); ++it) {
        const std::string &key = it.key();
        if (!it.value().is_string())
            continue;
        if (key == "process" || key == "filament" || key == "curr_bed_type" ||
            key == "filament_colors" || key == "filament_multi_colors" ||
            key == "filament_colour_mode" || key == "snorca_filament_palette_v1" ||
            filament_slot_key(key))
            row[key] = it.value();
        if ((key == "flush_volumes_matrix" || key == "flush_volumes_vector") &&
            numeric_list(it.value().get<std::string>(), '|', false))
            row[key] = it.value();
    }
    return row;
}

} // namespace config_detail

// Names supplied by the file importer are restricted to successfully copied or identical
// user machine presets. Existing selections and per-printer settings take precedence.
inline bool merge_printer_config(nlohmann::json &dst, const nlohmann::json &src,
                                 const std::set<std::string> &available_source_machines,
                                 bool fresh, bool allow_selection)
{
    using namespace config_detail;
    if (!src.is_object() || (!dst.is_object() && !(fresh && dst.is_null())))
        return false;
    Json result = dst.is_object() ? dst : Json::object();
    std::set<std::string> known_system;
    merge_models(result, src, known_system);
    if (known_system.empty() && available_source_machines.empty())
        return false;

    const auto usable = [&](const std::string &name) {
        return !placeholder(name) && (available_source_machines.count(name) || known_system.count(name));
    };
    auto filaments = src.find("filaments");
    if (filaments != src.end() && filaments->is_array()) {
        for (const auto &name : *filaments) {
            if (!name.is_string() || name.get_ref<const std::string&>().empty())
                continue;
            auto &list = result["filaments"];
            if ((list.is_null() || list.is_array()) && std::find(list.begin(), list.end(), name) == list.end())
                list.push_back(name);
        }
    }
    auto rows = src.find("orca_presets");
    if (rows != src.end() && rows->is_array()) {
        for (const auto &row : *rows) {
            const auto name = text(row, "machine");
            if (!usable(name))
                continue;
            auto &list = result["orca_presets"];
            if ((!list.is_null() && !list.is_array()) ||
                std::any_of(list.begin(), list.end(), [&](const Json &r) { return text(r, "machine") == name; }))
                continue;
            list.push_back(printer_row(row, name));
        }
    }
    auto target = result.find("presets");
    if (allow_selection && (target == result.end() || target->is_null() || target->is_object()) &&
        (target == result.end() || !target->contains("machine") || (*target)["machine"].is_string()) &&
        (target == result.end() || placeholder(text(*target, "machine")))) {
        const auto prior = src.find("presets");
        const bool prior_valid = prior == src.end() || prior->is_null() ||
            (prior->is_object() && (!prior->contains("machine") || (*prior)["machine"].is_string()));
        if (prior_valid) {
            auto selected = prior == src.end() ? std::string() : text(*prior, "machine");
            if (placeholder(selected) && available_source_machines.size() == 1)
                selected = *available_source_machines.begin();
            if (usable(selected))
                result["presets"]["machine"] = selected;
        }
    }
    if (result == dst || (dst.is_null() && result.empty()))
        return false;
    dst = std::move(result);
    return true;
}

} // namespace Slic3r::GUI::PrinterMigration
#endif

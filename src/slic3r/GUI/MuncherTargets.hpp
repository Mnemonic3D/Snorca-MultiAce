#ifndef slic3r_GUI_MuncherTargets_hpp_
#define slic3r_GUI_MuncherTargets_hpp_

#include "libslic3r/PresetBundle.hpp"
#include "libslic3r/Utils.hpp"
#include <boost/filesystem.hpp>
#include <boost/nowide/fstream.hpp>
#include <nlohmann/json.hpp>
#include <map>
#include <set>
#include <stdexcept>

namespace Slic3r { namespace GUI {

struct MuncherTarget {
    std::string vendor;
    std::string name;
};

inline std::vector<MuncherTarget> muncher_targets(const PresetBundle &live)
{
    // The installed model/nozzle profiles are the catalog. Parent profiles are
    // implementation details, and must never be offered as destination printers.
    static const auto shipped = [] {
        std::map<std::string, std::string> targets;
        const auto root = boost::filesystem::path(resources_dir()) / "profiles";
        boost::system::error_code ec;
        for (boost::filesystem::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
            const auto path = it->path();
            if (path.extension() != ".json") continue;
            boost::nowide::ifstream manifest(path.string());
            auto index = nlohmann::json::parse(manifest, nullptr, false);
            if (!index.is_object() || !index.contains("machine_list")) continue;
            const auto vendor = path.stem().string();
            const auto read_profile = [&](const nlohmann::json &record) {
                boost::nowide::ifstream stream((root / vendor / record.at("sub_path").get<std::string>()).string());
                return nlohmann::json::parse(stream, nullptr, false);
            };
            // When every process explicitly lists its supported machines,
            // profiles absent from that union have no usable vendor process.
            std::set<std::string> supported;
            bool all_explicit = true;
            for (const auto &record : index["process_list"]) {
                const auto process = read_profile(record);
                if (!process.is_object() || process.value("instantiation", "") != "true") continue;
                if (!process.contains("compatible_printers") || process["compatible_printers"].empty()) {
                    all_explicit = false;
                    break;
                }
                for (const auto &name : process["compatible_printers"]) supported.insert(name.get<std::string>());
            }
            for (const auto &record : index["machine_list"]) {
                if (all_explicit && !supported.count(record.at("name").get<std::string>())) continue;
                auto machine = read_profile(record);
                if (machine.is_object() && machine.value("instantiation", "") == "true" &&
                    machine.value("printer_technology", "FFF") != "SLA")
                    targets.emplace(record.at("name").get<std::string>(), vendor);
            }
        }
        return targets;
    }();
    auto targets = shipped;
    for (const auto &preset : live.printers.get_presets()) {
        if (!preset.is_default && (!preset.is_system || preset.name == live.printers.get_edited_preset().name) &&
            preset.printer_technology() == ptFFF)
            targets.emplace(preset.name, preset.vendor ? preset.vendor->id : std::string());
    }
    std::vector<MuncherTarget> result;
    result.reserve(targets.size());
    for (const auto &target : targets)
        result.push_back({target.second, target.first});
    return result;
}

inline DynamicPrintConfig muncher_target_config(const PresetBundle &live, const MuncherTarget &target)
{
    const auto secure_settings = [](const PresetBundle &bundle) {
        auto settings = bundle.full_config_secure(false);
        settings.erase("mms_host");
        settings.erase("fos_filament_sync");
        return settings;
    };
    if (live.printers.get_edited_preset().name == target.name)
        return secure_settings(live);

    PresetBundle bundle;
    if (live.printers.find_preset(target.name)) {
        bundle = live;
        // A saved printer is usable without changing the selection on Prepare.
        // Its starting plate and filament choices must belong to this printer.
        PresetBundle defaults;
        bundle.project_config = defaults.project_config;
        bundle.filament_presets.clear();
    } else {
        const auto root = (boost::filesystem::path(resources_dir()) / "profiles").string();
        const auto rule = ForwardCompatibilitySubstitutionRule::EnableSilent;
        PresetBundle base;
        base.load_vendor_configs_from_json(root, PresetBundle::ORCA_FILAMENT_LIBRARY, PresetBundle::LoadSystem, rule);
        bundle.load_vendor_configs_from_json(root, target.vendor, PresetBundle::LoadSystem, rule, &base);
        // Some vendors use a generic library filament directly as their default.
        if (const auto *printer = bundle.printers.find_preset(target.name)) {
            auto names = printer->config.option<ConfigOptionStrings>("default_filament_profile")->values;
            names.emplace_back("Generic PLA @System");
            for (const auto &name : names)
                if (!bundle.filaments.find_preset(name))
                    if (const auto *material = base.filaments.find_preset(name))
                        bundle.filaments.load_preset(material->file, name, material->config, false);
        }
    }

    auto *target_preset = bundle.printers.find_preset(target.name, false, true);
    if (!target_preset || target_preset->printer_technology() != ptFFF)
        throw std::runtime_error("Printer preset unavailable: " + target.name);
    target_preset->is_visible = true;
    bundle.printers.select_preset_by_name(target.name, true);
    bundle.set_default_suppressed(true);
    auto &printer = bundle.printers.get_edited_preset();
    auto &config = printer.config;
    const auto &materials = config.option<ConfigOptionStrings>("default_filament_profile")->values;
    const auto &process = config.opt_string("default_print_profile");

    // Make compatible bundled profiles available even when they are hidden from
    // Prepare by the installation wizard. Changes are confined to this bundle.
    for (auto *collection : {&bundle.prints, &bundle.filaments})
        for (size_t i = 0; i < collection->size(); ++i) {
            Preset &p = collection->preset(i, true);
            if (!p.is_default) p.is_visible = true;
        }
    // Some machine manifests omit their defaults or retain an older name.
    // Select among profiles the native compatibility engine accepts.
    bundle.update_compatible(PresetSelectCompatibleType::Never);
    const auto &preferred_process = bundle.prints.first_compatible([&](const Preset &p) {
        if (p.name == process) return 100;
        int score = p.name.find("Standard") != std::string::npos ? 2 : 0;
        if (std::abs(p.config.opt_float("layer_height") - 0.2) < 0.0001) score += 4;
        return score;
    });
    bundle.prints.select_preset_by_name(preferred_process.name, true);
    bundle.update_compatible(PresetSelectCompatibleType::Never);
    const auto &preferred_material = bundle.filaments.first_compatible([&](const Preset &p) {
        if (!materials.empty() && p.name == materials.front()) return 100;
        int score = p.config.opt_string("filament_type", 0u) == "PLA" ? 4 : 0;
        if (p.name != "Generic PLA @System") ++score;
        return score;
    });
    bundle.filaments.select_preset_by_name(preferred_material.name, true);
    bundle.filament_presets = {bundle.filaments.get_selected_preset_name()};
    if (bundle.prints.get_edited_preset().is_default || bundle.filaments.get_edited_preset().is_default)
        throw std::runtime_error("No compatible process or material profile for " + target.name);
    const auto &nozzles = config.option<ConfigOptionFloats>("nozzle_diameter")->values;
    const auto count = std::max<size_t>(1, nozzles.size());
    // Brand-new projects have no first color for the slicer's vector resize
    // operation to duplicate. Seed each offline slot before initializing maps.
    bundle.project_config.option<ConfigOptionStrings>("filament_colour", true)->values.assign(count, "#808080");
    bundle.project_config.option<ConfigOptionStrings>("filament_multi_colors", true)->values.assign(count, "#808080");
    bundle.set_num_filaments(count);
    for (size_t i = 0; i < count; ++i) {
        const Preset *material = i < materials.size() ? bundle.filaments.find_preset(materials[i]) : nullptr;
        if (material && material->is_compatible)
            bundle.filament_presets[i] = material->name;
    }
    bundle.project_config.set_key_value("curr_bed_type", new ConfigOptionEnum<BedType>(printer.get_default_bed_type(&bundle)));
    return secure_settings(bundle);
}

}} // namespace Slic3r::GUI
#endif

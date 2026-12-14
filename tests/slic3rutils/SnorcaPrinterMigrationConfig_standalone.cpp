#include "slic3r/GUI/SnorcaPrinterMigrationConfig.hpp"
#include <cassert>
#include <iostream>

using nlohmann::json;
using Slic3r::GUI::PrinterMigration::merge_printer_config;

int main()
{
    const std::set<std::string> machines{"Printer 30", "Printer 33"};
    const json src = {
        {"presets", {{"machine", "Printer 33"}}},
        {"models", {{{"vendor", "Snapmaker"}, {"model", "Snapmaker U1"}, {"nozzle_diameter", "0.4;0.8"}}}},
        {"filaments", {"PLA", "ASA", "PLA", 33}},
        {"orca_presets", {
            {{"machine", "Printer 33"}, {"process", "Fine"}, {"curr_bed_type", "1"},
             {"filament", "PLA"}, {"filament_01", "ASA"}, {"filament_colors", "#123456,#ffffff"},
             {"flush_volumes_matrix", "0|42.7|34|0"}, {"flush_volumes_vector","bad|0"},
             {"snorca_filament_palette_v1","stored palette"}, {"access_token", "dummy"}},
            {{"machine", "Printer 30"}, {"process", "Other process"}},
            {{"machine", "Conflicting printer"}, {"process", "Must not transfer"}}
        }},
        {"app", {{"token", "dummy"}, {"language", "legacy"}}}, {"devices", {{"dummy","device"}}}
    };
    json fresh;
    assert(merge_printer_config(fresh, src, machines, true, true));
    assert(fresh["presets"]["machine"]=="Printer 33");
    assert(fresh["models"]==src["models"]);
    assert((fresh["filaments"]==json::array({"PLA","ASA"})));
    assert(fresh["orca_presets"].size()==2);
    const json &row=fresh["orca_presets"][0];
    assert(row["process"]=="Fine" && row["filament_01"]=="ASA");
    assert(row["flush_volumes_matrix"]=="0|42.7|34|0" && !row.contains("flush_volumes_vector"));
    assert(row["snorca_filament_palette_v1"]=="stored palette" && !row.contains("access_token"));
    assert(!fresh.contains("app") && !fresh.contains("devices"));
    assert(!merge_printer_config(fresh,src,machines,false,true));

    json upgrade={
        {"presets",{{"machine","My current printer"}}},
        {"models", {{{"vendor","Snapmaker"},{"model","Snapmaker U1"},{"nozzle_diameter","0.2;0.4"}}}},
        {"orca_presets", {{{"machine","Printer 30"},{"process","Keep this process"}}}},
        {"app",{{"language","current"}}}
    };
    assert(merge_printer_config(upgrade,src,machines,false,true));
    assert(upgrade["presets"]["machine"]=="My current printer" && upgrade["app"]["language"]=="current");
    assert(upgrade["orca_presets"][0]["process"]=="Keep this process");
    assert(upgrade["models"][0]["nozzle_diameter"]=="0.2;0.4;0.8");
    assert(!merge_printer_config(upgrade,src,machines,false,true));

    json defaulted={{"presets",{{"machine","Default Printer"}}}};
    assert(merge_printer_config(defaulted,src,machines,false,true));
    assert(defaulted["presets"]["machine"]=="Printer 33");
    json ambiguous=json::object();
    assert(merge_printer_config(ambiguous,src,machines,true,false) && !ambiguous.contains("presets"));

    json config=json::object(), only=json::object();
    assert(merge_printer_config(config,only,{"Only printer"},true,true));
    assert(config["presets"]["machine"]=="Only printer");
    json multiple=json::object();
    assert(!merge_printer_config(multiple,only,machines,true,true));
    json blocked={{"presets",{{"machine","Conflicting printer"}}}};
    assert(!merge_printer_config(multiple,blocked,{"Only printer"},true,true));

    json sys=src, selected=json::object();
    sys["presets"]["machine"]="Snapmaker U1 (0.4 nozzle)";
    assert(merge_printer_config(selected,sys,{},true,true));
    assert(selected["presets"]["machine"]=="Snapmaker U1 (0.4 nozzle)");
    selected=json::object(); sys["presets"]["machine"]="Snapmaker U1 (1.0 nozzle)";
    assert(merge_printer_config(selected,sys,{},true,true) && !selected.contains("presets"));
    json ignored={{"app",{{"language","keep"}}}};
    assert(!merge_printer_config(ignored,json{{"models",{false}},{"presets",nullptr}}, {},false,true));
    json invalid_dst="damaged";
    assert(!merge_printer_config(invalid_dst,src,machines,true,true));
    std::cout << "Passed printer config migration, collision, selection, privacy and retry checks\n";
}

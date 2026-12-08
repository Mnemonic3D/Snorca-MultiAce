#include "slic3r/Utils/SnorcaReviewInventory.hpp"
#include <cassert>
#include <iostream>

using nlohmann::json;
using Slic3r::snorca_review_inventory;

int main()
{
    const json slot = {{"idx",1},{"source","rfid"},{"state","ready"},{"material","pla"},{"color","#AABBCC"}};
    const json live_slot = {{"ace",0},{"slot",1},{"material","PLA"},{"color","#aabbcc"}};
    json unit = {{"idx",0},{"connected",true},{"unit_present",true},{"slots",json::array({slot})}};
    json state = {{"mode","multi"},{"aces",json::array({unit})},{"toolheads",json::array()}};
    json ctx = {{"mode","multi"},{"manual_heads",json::array()},{"connected_aces",json::array({0})}};
    json live = {{"head_ctx",ctx},{"live_slots",json::array({live_slot})}};

    // Classic and assignment-shaped multi mode use the same physical ID in review.
    json expected = {{"id","slot-0-1"},{"kind","ace"},{"head",1},{"ace",0},{"slot",1},
                     {"material","PLA"},{"color","#AABBCC"}};
    assert(snorca_review_inventory(state,live,nullptr) == json::array({expected}));
    auto empty = [&](const json &s, const json &l) { assert(snorca_review_inventory(s,l,nullptr).empty()); };
    for (const auto &key : {"source","state","material","color"}) {
        auto stale = state; stale["aces"][0]["slots"][0][key] = "unknown"; empty(stale,live);
    }
    auto inactive = state; inactive["aces"][0]["presence_sensor"] = false; empty(inactive,live);
    auto dead = state; dead["aces"][0]["connected"] = false;
    bool refused = false;
    try { (void)snorca_review_inventory(dead,live,nullptr); } catch (const std::invalid_argument &) {refused = true;}
    assert(refused);

    auto multi4 = state, live4 = live;
    for (int a=1; a<4; ++a) {
        auto u=unit; u["idx"]=a; multi4["aces"].push_back(u);
        auto s=live_slot; s["ace"]=a; live4["live_slots"].push_back(s); live4["head_ctx"]["connected_aces"].push_back(a);
        const auto result=snorca_review_inventory(multi4,live4,nullptr);
        assert(result.size()==size_t(a+1) && result.back()["head"]==1 && result.back()["ace"]==a);
    }

    // A slot may feed any wired head in head mode; manual lane 1 in multi mode blocks that slot.
    json external = {{"head",1},{"material","PETG"},{"color","#102030"}};
    auto manual = state, manual_live = live;
    manual["toolheads"] = json::array({{{"idx",1},{"manual",true},{"filament_at_extruder",true},
                                         {"material","PETG"},{"color","#102030"}}});
    manual_live["head_ctx"]["manual_heads"].push_back(external);
    assert(snorca_review_inventory(manual,manual_live,nullptr).at(0).at("id")=="feeder-1");
    manual["toolheads"][0].erase("filament_at_extruder"); empty(manual,manual_live);
    state["mode"]="head"; live["head_ctx"]={{"mode","head"},{"feeders",json::array()},{"ace_heads",json::array({3})},
                                             {"head_ace",{{"3",0}}},{"connected_aces",json::array({0})}};
    assert(snorca_review_inventory(state,live,nullptr).at(0).at("head")==3);

    live["head_ctx"]["ace_heads"] = json::array();
    live["head_ctx"]["ace_head"] = 3;
    assert(snorca_review_inventory(state,live,nullptr).at(0).at("head")==3);
    auto rewired=state; rewired["head_ace"]={{"3",2}};
    refused = false;
    try { (void)snorca_review_inventory(rewired,live,nullptr); } catch (const std::invalid_argument &) {refused = true;}
    assert(refused);

    // An ACE driver can keep dead unit records after unplug. Require explicit unit absence and head presence.
    state["aces"]=json::array(); live["live_slots"]=json::array(); live["head_ctx"]["connected_aces"]=json::array();
    json direct = {{"ace",{{"device_count",0},{"aces",json::array()}}},
                   {"filament_motion_sensor e0_filament",{{"enabled",true},{"filament_detected",true}}},
                   {"print_task_config",{{"filament_type",json::array({"pla"})},
                                          {"filament_color_rgba",json::array({"aabbccFF"})}}}};
    json pin = {{"id","feeder-0"},{"kind","pin"},{"head",0},{"material","PLA"},{"color","#AABBCC"}};
    assert(snorca_review_inventory(state,live,direct)==json::array({pin}));
    auto offline=direct; offline["ace"]["aces"]=json::array({{{"connected",false}}});
    assert(snorca_review_inventory(state,live,offline)==json::array({pin}));
    for (const auto &field : {"enabled","filament_detected"}) {
        auto d=direct; d["filament_motion_sensor e0_filament"][field]=false;
        assert(snorca_review_inventory(state,live,d).empty());
    }
    for (const auto &value : {"00000000","AABBCCGG",""}) {
        auto d=direct; d["print_task_config"]["filament_color_rgba"][0]=value;
        assert(snorca_review_inventory(state,live,d).empty());
    }
    auto missing=direct; missing.erase("ace"); assert(snorca_review_inventory(state,live,missing).empty());
    auto unknown=direct; unknown["ace"]["aces"]=json::array({json::object()});
    assert(snorca_review_inventory(state,live,unknown).empty());
    std::cout << "PASS: physical review inventory (0-4 ACEs, topology, identity, sensors and stale states)\n";
}

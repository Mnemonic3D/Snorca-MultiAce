#include "slic3r/GUI/SnorcaDeviceCanvasData.hpp"
#include "slic3r/GUI/SnorcaDeviceMonitoring.hpp"
#include <cassert>
#include <iostream>
using namespace Slic3r::GUI::DeviceCanvasData;
static void verify_monitoring_contract()
{
    using namespace Slic3r::GUI::DeviceMonitoring;
    assert(availability({{"available",true},{"snapshot_path","/api/webcam/snapshot"}},true) == Availability::Available);
    assert(availability({{"available",true},{"snapshot_path","http://other-origin/"}},true) == Availability::Unavailable);
    assert(availability({{"available",true},{"snapshot_path","/api/webcam/snapshot?custom=true"}},true) == Availability::Unavailable);
    assert(availability({{"available",true}},true) == Availability::Unavailable);
    assert(availability({{"available",false}},false) == Availability::Unavailable);
    assert(availability({{"available",true}},false) == Availability::Available);
    assert(availability({{"available","true"}},false) == Availability::Unknown);
    assert(bounded_dimensions(1920,1080));
    assert(!bounded_dimensions(2048,2048));
    std::string svg="<svg xmlns='http://www.w3.org/2000/svg'></svg>";
    assert(raster(svg) == Raster::Invalid);
    std::string oversize(max_frame_bytes+1,'x');
    assert(raster(oversize) == Raster::Invalid);
    std::cout << "PASS native monitoring capability allowlist and frame bounds\n";
}
int main(){verify_monitoring_contract();Json s={{"printer_state","idle"},{"aces",Json::array({{{"idx",2},{"connected",true},{"slots",Json::array({{{"idx",0},{"state","ready"}}})}}})},{"toolheads",Json::array()}};assert(has_connected_ace(s));assert(can_edit(s,2,0));assert(!can_edit(s,1,0));auto p=label_payload({{"ace",2},{"slot",0},{"material","PLA"},{"color","#abff00"}});assert(!p.is_null());assert(label_payload({{"ace",2},{"slot",8},{"material","PLA"},{"color","#abff00"}}).is_null());s["toolheads"].push_back({{"idx",2},{"filament_detected",true},{"head_source_known",false}});assert(!can_edit(s,2,0));s["toolheads"]=Json::array({{{"idx",0},{"feeder",true},{"filament_detected",true}}});assert(can_edit(s,2,0));s["spool_binding"]={{"2_0","17"}};s["spools"]={{"17",{{"weight_g",550.5}}}};
assert(bound_spool(s,2,0)=="17");assert(spool_weight(s,"17")==550.5);
Json weight={{"ace",2},{"slot",0},{"spool_id","17"},{"weight_g",425.5}};
assert(!weight_payload(weight,s).is_null());
auto bad=weight;bad["spool_id"]="18";assert(weight_payload(bad,s).is_null());
bad=weight;bad["weight_g"]=-1;assert(weight_payload(bad,s).is_null());
bad=weight;bad["weight_g"]=10000.1;assert(weight_payload(bad,s).is_null());
bad=weight;bad["weight_g"]="425";assert(weight_payload(bad,s).is_null());
s["spool_binding"]["2_0"]="18";assert(weight_payload(weight,s).is_null());
s["spool_binding"]["2_0"]="17";s["printer_state"]="printing";assert(!can_edit(s,2,0));assert(safe_file_path("folder/a b.gcode"));assert(!safe_file_path("../a.gcode"));assert(!safe_file_path("a/%2e%2e/b.gcode"));assert(!safe_file_path("a//b.gcode"));assert(!safe_file_path("https://bad/a.gcode"));
Json metadata={{"filename","folder/a b.gcode"},{"thumbnails",Json::array({{{"relative_path",".thumbs/a.png"},{"width",300},{"height",300},{"size",30000}},{{"relative_path","../bad.png"},{"width",900},{"height",900},{"size",3000}}})}};
assert(thumbnail_path("folder/a b.gcode",metadata)=="folder/.thumbs/a.png");assert(thumbnail_path("other.gcode",metadata).empty());assert(!valid_preview_png("<svg>"));
s["printer_state"]="complete";auto& a=s["aces"][0];a["has_dryer"]=true;a["status"]="ready";a["unit_key"]="unit17";a["dryer"]={{"status","stop"}};a["auto_dry"]={{"temp",50}};
Json start={{"ace",2},{"dryer_action","start"},{"temp",50},{"duration",240}};
assert(!dryer_payload(start,s).is_null());
auto bad_dry=start;bad_dry["temp"]=80;assert(dryer_payload(bad_dry,s).is_null());
bad_dry=start;bad_dry["duration"]=601;assert(dryer_payload(bad_dry,s).is_null());
bad_dry=start;bad_dry["unit_key"]="different";assert(dryer_payload(bad_dry,s).is_null());
s["printer_state"]="printing";assert(dryer_payload(start,s).is_null());
a["dryer"]["status"]="keeping";assert(!dryer_payload({{"ace",2},{"dryer_action","stop"}},s).is_null());
a["connected"]=false;assert(dryer_payload({{"ace",2},{"dryer_action","stop"}},s).is_null());
Json normal={{"mode","normal"},{"ace_heads",Json::array()},{"aces",Json::array()},{"toolheads",Json::array()}};
for(int i=0;i<4;i++)normal["toolheads"].push_back({{"idx",i},{"ace",nullptr},{"slot",nullptr},{"head_source_known",false},{"manual",false},{"feeder",false}});
assert(verified_normal_direct(normal));assert(!has_connected_ace(normal));auto ambiguous=normal;ambiguous["ace_heads"].push_back(0);assert(!verified_normal_direct(ambiguous));ambiguous=normal;ambiguous.erase("ace_heads");assert(!verified_normal_direct(ambiguous));ambiguous=normal;ambiguous["aces"].push_back({{"idx",0},{"connected",false}});assert(verified_normal_direct(ambiguous));ambiguous["aces"][0]["connected"]=true;assert(!verified_normal_direct(ambiguous));ambiguous=normal;ambiguous["toolheads"][2]["idx"]=0;assert(!verified_normal_direct(ambiguous));ambiguous=normal;ambiguous["toolheads"][0]["ace"]=0;assert(!verified_normal_direct(ambiguous));assert(!verified_normal_direct(Json::object()));
// Synthetic RFC1918 address and fixture-only serial, no printer requests.
const std::string host="192.168.77.30", serial="QA-CANVAS";
Json offline={{"mode","head"},{"printer_state","idle"},{"ace_heads",Json::array({3})},
              {"head_feeder",{{"0",true},{"1",true},{"2",true},{"3",false}}},
              {"head_ace",{{"0",0},{"1",0},{"2",0},{"3",0}}},
              {"aces",Json::array({{{"idx",0},{"connected",false},{"unit_present",false},{"unit_removed",false},{"unit_key","fixture-only"},{"slots",Json::array()}}})},
              {"toolheads",Json::array()}};
for(int i=0;i<4;i++) {
    offline["aces"][0]["slots"].push_back({{"idx",i},{"state","ready"}});
    offline["toolheads"].push_back({{"idx",i},{"feeder",i!=3},{"manual",i!=3},
        {"ace",i==3?Json(0):Json()},{"slot",i==3?Json(3):Json()},{"head_source_known",i==3},
        {"module_exist",true},{"filament_detected",i<2}});
}
assert(verified_offline_managed(offline,serial,host));assert(!has_connected_ace(offline));assert(!can_edit(offline,0,0));
const auto rows=Slic3r::SnorcaFilamentSync::normalize(offline,serial,host).at("rows");
assert(rows.size()==7 && std::count_if(rows.begin(),rows.end(),[](const Json& row){return row.at("available")==true;})==2);
auto recovered=offline;recovered["aces"][0]["connected"]=true;recovered["aces"][0]["unit_present"]=true;
assert(has_connected_ace(recovered));assert(!verified_offline_managed(recovered,serial,host));
auto malformed=offline;malformed["toolheads"][1]["idx"]=0;assert(!verified_offline_managed(malformed,serial,host));
malformed=offline;malformed["aces"][0]["unit_removed"]=true;assert(!verified_offline_managed(malformed,serial,host));
malformed=offline;malformed["aces"][0].erase("unit_key");assert(!verified_offline_managed(malformed,serial,host));
malformed=offline;malformed["expanded_topology"]=true;assert(!verified_offline_managed(malformed,serial,host));
malformed=offline;malformed["klippy"]="disconnected";assert(!verified_offline_managed(malformed,serial,host));
assert(!verified_offline_managed(offline,"",host));assert(!verified_offline_managed(offline,serial,""));
assert(!verified_offline_managed(normal,serial,host));
std::cout<<"PASS ghost 2/7 offline topology, live recovery, malformed/removed/disconnected/identity guards\n";
std::cout<<"PASS native managed Normal zero ACE capability, stock fallback, state and label guards\n";}

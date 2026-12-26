#include "slic3r/GUI/SnorcaDeviceCanvasData.hpp"
#include <cassert>
#include <iostream>
using namespace Slic3r::GUI::DeviceCanvasData;
int main(){Json s={{"printer_state","idle"},{"aces",Json::array({{{"idx",2},{"connected",true},{"slots",Json::array({{{"idx",0},{"state","ready"}}})}}})},{"toolheads",Json::array()}};assert(has_connected_ace(s));assert(can_edit(s,2,0));assert(!can_edit(s,1,0));auto p=label_payload({{"ace",2},{"slot",0},{"material","PLA"},{"color","#abff00"}});assert(!p.is_null());assert(label_payload({{"ace",2},{"slot",8},{"material","PLA"},{"color","#abff00"}}).is_null());s["toolheads"].push_back({{"idx",2},{"filament_detected",true},{"head_source_known",false}});assert(!can_edit(s,2,0));s["toolheads"]=Json::array({{{"idx",0},{"feeder",true},{"filament_detected",true}}});assert(can_edit(s,2,0));s["spool_binding"]={{"2_0","17"}};s["spools"]={{"17",{{"weight_g",550.5}}}};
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
std::cout<<"PASS native state and label guards\n";}

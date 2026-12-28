#include "slic3r/GUI/SnorcaDeviceCanvasData.hpp"
#include "slic3r/Utils/SnorcaFilamentPlan.hpp"
#include "libslic3r/AppConfigChecksum.hpp"
#include <cassert>
#include <iostream>
#include <fstream>
using namespace Slic3r;
using J=nlohmann::json;
namespace P=SnorcaProfileIdentity;
namespace C=GUI::DeviceCanvasData;
namespace F=SnorcaFilamentSync;
static J fixture(){
 J s={{"mode","multi"},{"printer_state","idle"},{"swap_in_progress",false},{"spool_mode","local"},{"aces",J::array()},{"toolheads",J::array()},{"spool_binding",{{"0_0","11"},{"0_1","12"}}},{"spools",J::object()}};
 J slots=J::array();for(int i=0;i<4;++i){
 slots.push_back({{"idx",i},{"state","ready"},{"material","PLA"},{"brand","Fixture"},{"color","#f03040"},{"source","spool"}});
 s["toolheads"].push_back({{"idx",i},{"module_exist",true},{"manual",false},{"feeder",false},{"ace",i==0?J(0):J()},{"slot",i==0?J(0):J()},{"head_source_known",i==0},{"filament_detected",i==0},{"filament_at_extruder",i==0},{"channel_state",i==0?"load_finish":"wait_insert"},{"load_failed",false}});
 }
 s["aces"].push_back({{"idx",0},{"connected",true},{"unit_present",true},{"unit_key","fixture-ace-key"},{"slots",slots}});
 for(const auto id:{"11","12"})s["spools"][id]={{"label",std::string("Old ")+id},{"vendor","Fixture"},{"material","PLA"},{"color","F03040"},{"subtype","Basic"},{"spoolman_id",""},{"weight_g",812.4},{"sku",std::string("test-")+id},{"pa_matrix",{{"0.4_standard",0.03}}}};
 return s;
}
int main(){
 auto s=fixture();const auto original=s;
 J raw={{"type","filament"},{"name","Fixture PLA Custom @U1"},{"filament_vendor",J::array({"Fixture"})},{"filament_type",J::array({"PLA"})},{"default_filament_colour",J::array({"#F03040"})},{"nozzle_temperature",J::array({"230"})},{"start_gcode","never propagated"}};
 // Actual pinned system profile inherits both fields through its parent chain.
 std::ifstream child_file("resources/profiles/Snapmaker/filament/Snapmaker TPU 95A HF @U1 0.8 nozzle.json");
 J child;child_file>>child;assert(!child.contains("filament_type")&&!child.contains("filament_vendor"));
 assert(P::parse_profile(child).is_null());
 const auto inherited=P::resolve_profile(child,"Snapmaker TPU 95A HF @U1 0.8 nozzle","TPU","Snapmaker");
 assert(P::field(inherited,"material")=="TPU"&&P::field(inherited,"brand")=="Snapmaker");
 assert(P::resolve_profile(child,"Snapmaker TPU 95A HF @U1 0.4 nozzle","TPU","Snapmaker").is_null());
 auto contrad=child;contrad["filament_type"]=J::array({"PLA"});assert(P::resolve_profile(contrad,"Snapmaker TPU 95A HF @U1 0.8 nozzle","TPU","Snapmaker").is_null());
 auto profile=P::parse_profile(raw);assert(profile.size()==4&&!profile.contains("nozzle_temperature")&&!profile.contains("start_gcode"));
 auto id=P::slot_identity(s,0,0);assert(P::field(id,"spool_id")=="11");assert(P::field(P::slot_identity(s,0,1),"spool_id")=="12");assert(!P::match_profile(profile,id).is_null());
 auto req=id;req["profile_name"]=profile["name"];req["nozzle"]=0;assert(!C::profile_payload(req,s).is_null());assert(!C::can_edit(s,0,0)); // legacy material edit protected; name-only idle metadata can use exact known source.
 auto standby=P::slot_identity(s,0,1);standby["profile_name"]="Fixture PLA Other";standby["nozzle"]=1;assert(!C::profile_payload(standby,s).is_null());
 assert(s==original);
 auto bad=s;bad["printer_state"]="printing";assert(C::profile_payload(req,bad).is_null());
 bad=s;bad["swap_in_progress"]=true;assert(C::profile_payload(req,bad).is_null());
 bad=s;bad["toolheads"][0]["channel_state"]="load_running";assert(C::profile_payload(req,bad).is_null());
 bad=s;bad["toolheads"][0]["head_source_known"]=false;assert(C::profile_payload(req,bad).is_null());
 bad=s;bad["toolheads"][0]["slot"]=1;assert(C::profile_payload(req,bad).is_null());
 bad=s;bad["aces"][0]["unit_key"]="replacement";assert(C::profile_payload(req,bad).is_null());
 bad=s;bad["spool_binding"]["0_0"]="12";assert(C::profile_payload(req,bad).is_null());
 bad=s;bad["spools"]["11"]["label"]="another client changed";assert(C::profile_payload(req,bad).is_null());
 bad=s;bad["spool_mode"]="spoolman";assert(C::profile_payload(req,bad).is_null());
 bad=s;bad["spools"]["11"]["spoolman_id"]="99";assert(C::profile_payload(req,bad).is_null());
 bad=s;bad["aces"][0]["slots"][0]["color"]="#000000";assert(P::slot_identity(bad,0,0).is_null());
 for(const auto n:{"","bad; G28","bad#foo","bad\nname","bad=foo","bad\\name"}){auto q=raw;q["name"]=n;assert(P::parse_profile(q).is_null());}
 for(const auto t:{"process","printer","unknown"}){auto q=raw;q["type"]=t;assert(P::parse_profile(q).is_null());}
 auto q=raw;q["filament_type"]=J::array({"PLA","PETG"});assert(P::parse_profile(q).is_null());
 q=raw;q.erase("filament_vendor");assert(P::parse_profile(q).is_null());q=raw;q["filament_vendor"]=J::array({"Other"});assert(P::match_profile(P::parse_profile(q),id).is_null());
 q=raw;q["default_filament_colour"]=J::array({"#000000"});assert(P::match_profile(P::parse_profile(q),id).is_null());
 q=raw;q["default_filament_colour"]=J::array({""});assert(!P::match_profile(P::parse_profile(q),id).is_null());
 // Simulate exact provider's metadata-only command effect. Verify current binding and readback,
 // including an identical-colour neighbor. This is not a real printer transaction.
 s["spools"]["11"]["label"]=req["profile_name"];assert(P::verified_readback(req,s));assert(!P::verified_readback(req,original));auto expected=original;expected["spools"]["11"]["label"]=req["profile_name"];assert(s==expected);
 auto reloaded=J::parse(s.dump());assert(P::verified_readback(req,reloaded));
 auto unassigned=F::normalize(reloaded,"TEST","10.254.253.30");
 assert(!unassigned["rows"][0].contains("spool_profile")&&unassigned["rows"][0]["spool_label"]=="Fixture PLA Custom @U1");
 auto registry=P::binding_registry(J::array(),req,reloaded,"TEST","10.254.253.30");
 assert(registry.is_array()&&registry.size()==1);
 auto restored=P::parse_registry(registry.dump());assert(restored==registry);
 const J saved_config={{"app",{{P::registry_key,registry.dump()}}}};
 assert(P::persisted_registry_matches(saved_config.dump(),registry.dump()));
 assert(!P::persisted_registry_matches(saved_config.dump(),J::array().dump()));
 assert(!P::persisted_registry_matches("malformed",registry.dump()));
 // Actual Windows AppConfig persistence uses the shared writer checksum and a
 // terminal newline; wxFile observes CRLF on disk. Linux stays plain JSON.
 const std::string body=saved_config.dump(4);
 const auto framed=body+"\n"+AppConfigChecksum::line(body);
 std::string crlf;for(char c:framed){if(c=='\n')crlf+='\r';crlf+=c;}
 for(const auto& file:{framed,crlf}){
   const auto verified=AppConfigChecksum::verified_windows_json_body(file);
   assert(verified&&*verified==body&&P::persisted_registry_matches(*verified,registry.dump()));
   assert(!P::persisted_registry_matches(*verified,J::array().dump()));
 }
 for(const auto& malformed:{body,body+"\n",framed.substr(0,framed.size()-1),framed+"garbage",body+"\n# MD5 checksum invalid\n",body+"\n# SHA256 checksum invalid\n",body+"\r# MD5 checksum invalid\n"})
   assert(!AppConfigChecksum::verified_windows_json_body(malformed));
 auto wrong=framed;wrong[wrong.size()-2]=wrong[wrong.size()-2]=='0'?'1':'0';assert(!AppConfigChecksum::verified_windows_json_body(wrong));
 auto changed_body=framed;changed_body[0]='[';assert(!AppConfigChecksum::verified_windows_json_body(changed_body));
 const std::string malformed_body="{";auto verified_malformed=AppConfigChecksum::verified_windows_json_body(malformed_body+"\n"+AppConfigChecksum::line(malformed_body));assert(verified_malformed&&!P::persisted_registry_matches(*verified_malformed,registry.dump()));
 const auto native=AppConfigChecksum::saved_json_body(
#ifdef _WIN32
     crlf
#else
     body+"\n"
#endif
 );assert(native&&P::persisted_registry_matches(*native,registry.dump()));
#ifdef _WIN32
 assert(!AppConfigChecksum::saved_json_body(body));
#else
 assert(!P::persisted_registry_matches(*AppConfigChecksum::saved_json_body(framed),registry.dump()));
#endif
 std::cout<<"PASS actual AppConfig checksum framing LF/CRLF and corrupt/missing/truncated/trailing/mismatch rejection; native post-save profile binding\n";
 assert(P::explicit_binding(restored,reloaded,"OTHER","10.254.253.30",0,0).is_null());
 assert(P::explicit_binding(restored,reloaded,"TEST","10.254.253.31",0,0).is_null());
 assert(P::explicit_binding(restored,reloaded,"TEST","10.254.253.30",0,1).is_null());
 auto changed=reloaded;changed["spool_mode"]="spoolman";assert(!P::verified_readback(req,changed));assert(P::explicit_binding(restored,changed,"TEST","10.254.253.30",0,0).is_null());
 changed=reloaded;changed["spools"]["11"]["label"]="Some other name";assert(P::explicit_binding(restored,changed,"TEST","10.254.253.30",0,0).is_null());
 changed=reloaded;changed["aces"][0]["slots"][0]["uid"]="replacement-tag";assert(P::explicit_binding(restored,changed,"TEST","10.254.253.30",0,0).is_null());
 assert(P::binding_present(restored,"TEST","10.254.253.30",0,0));
 auto stale=F::normalize(changed,"TEST","10.254.253.30",J::object(),restored);assert(stale["rows"][0]["stale_profile_assignment"]==true);
 const auto cleared=P::clear_binding(restored,"TEST","10.254.253.30",0,0);assert(cleared.is_array()&&cleared.empty());
 assert(P::clear_binding(restored,"OTHER","10.254.253.30",0,0)==restored);
 auto unbound=F::normalize(changed,"TEST","10.254.253.30",J::object(),cleared);assert(!unbound["rows"][0].contains("stale_profile_assignment"));
 auto inv=F::normalize(reloaded,"TEST","10.254.253.30",J::object(),restored);
 assert(inv["rows"][0]["spool_profile"]=="Fixture PLA Custom @U1");
 assert(!inv["rows"][1].contains("spool_profile")&&inv["rows"][1]["spool_label"]=="Old 12");
 assert(P::verified_external_ping(J{{"ok",true},{"version","fixture"}}));
 for(const auto& ping:{J(),J::object(),J{{"ok",false},{"reason","offline"}},J{{"ok","true"},{"version","fixture"}},J{{"ok",true}},J{{"ok",true},{"version",42}}})
   assert(!P::verified_external_ping(ping));
 // External inventory is read-only. The exact local preset is independent of the
 // external authoritative name, and no identity inference or relabel is made.
 for(const auto mode:{"spoolman","spoollink"}){
   auto ext=original;ext["spool_mode"]=mode;ext["spoolman_url"]="http://inventory.example:7912/";
   ext["spoollink"]=std::string(mode)=="spoollink";ext["spoollink_agent"]=std::string(mode)=="spoollink";
   ext["spools"]["11"]["spoolman_id"]="991";ext["spools"]["12"]["spoolman_id"]="992";
   const auto before=ext;auto e=P::slot_identity(ext,0,0);assert(P::external_identity(e)&&P::supported_registry(ext,e));
   assert(!P::local_registry(ext,e));e["profile_name"]=req["profile_name"];e["nozzle"]=0;
   assert(!C::profile_payload(e,ext).is_null()&&P::verified_readback(e,ext));
   auto bindings=P::binding_registry(J::array(),e,ext,"TEST","10.254.253.30");
   assert(bindings.is_array()&&bindings[0]["label"]=="Old 11"&&bindings[0]["profile_name"]==req["profile_name"]&&ext==before);
   auto round=P::parse_registry(bindings.dump());assert(round==bindings);
   auto n=F::normalize(ext,"TEST","10.254.253.30",J::object(),round);
   assert(n["rows"][0]["spool_label"]=="Old 11"&&n["rows"][0]["spool_profile"]==req["profile_name"]&&!n["rows"][1].contains("spool_profile"));
   auto stale_ext=[&](const J& bad){assert(C::profile_payload(e,bad).is_null()&&!P::verified_readback(e,bad)&&P::explicit_binding(round,bad,"TEST","10.254.253.30",0,0).is_null());};
   auto x=ext;x["spoolman_url"]="https://elsewhere.example:7912";stale_ext(x);
   x=ext;x["spoolman_url"]="http://account:secret@inventory.example:7912";stale_ext(x);
   x=ext;x["spoolman_url"]="http://inventory.example:7912/a";stale_ext(x);
   x=ext;x["spools"]["11"]["spoolman_id"]="993";stale_ext(x);
   x=ext;x["spools"]["12"]["spoolman_id"]="991";stale_ext(x);
   x=ext;x["spools"]["11"]["label"]="Changed externally";stale_ext(x);
   x=ext;x["spools"]["11"]["sku"]="replaced";stale_ext(x);
   x=ext;x["spool_mode"]="local";stale_ext(x);
   if(std::string(mode)=="spoollink"){x=ext;x["spoollink_agent"]=false;stale_ext(x);}
   x=ext;x["spoolman_url"]="HTTP://INVENTORY.EXAMPLE:07912";assert(P::verified_readback(e,x));
   assert(P::clear_binding(round,"TEST","10.254.253.30",0,0).empty());
   assert(ext==before);
 }
 raw["filament_id"]="SAME_PRODUCT";
 J presets=J::array({{{"name","Generic PLA"},{"material","PLA"},{"vendor","GENERIC"},{"generic",true}},{{"name","Fixture PLA"},{"material","PLA"},{"vendor","FIXTURE"},{"visible",true}},{{"name","Fixture PLA Custom @U1"},{"material","PLA"},{"vendor","FIXTURE"},{"visible",true},{"nozzles",J::array({0})},{"filament_id","SAME_PRODUCT"}},{{"name","Fixture PLA Custom @U1 0.8"},{"material","PLA"},{"vendor","FIXTURE"},{"visible",true},{"nozzles",J::array({1})},{"filament_id","SAME_PRODUCT"}}});
 J current={{"rows",J::array()},{"used",J::array()}};
 bool stale_blocked=false;try{F::plan_exact(current,stale,presets,true,32);}catch(const std::invalid_argument&){stale_blocked=true;}assert(stale_blocked);
 auto result=F::plan_exact(current,inv,presets,true,32);
 assert(result["rows"][0]["preset"]=="Fixture PLA Custom @U1");
 assert(result["rows"][1]["preset"]!="Fixture PLA Custom @U1");
 auto sibling=inv;sibling["rows"][0]["spool_profile"]="Fixture PLA Custom @U1 0.8";bool refused=false;try{F::plan_exact(current,sibling,presets,true,32);}catch(const std::invalid_argument&){refused=true;}assert(refused);
 assert(result["rows"][0]["nozzle"]==0&&result["rows"][0]["mms_slot"]==0);
 auto saved=J::parse(result["rows"].dump());J reopened={{"rows",saved},{"used",J::array()}};auto again=F::plan_exact(reopened,inv,presets,false,32);assert(again["rows"][0]["preset"]=="Fixture PLA Custom @U1");
 // No local exact profile: the printer label is still truthful; never select another material.
 presets.erase(2);bool missing=false;try{F::plan_exact(current,inv,presets,true,32);}catch(const std::invalid_argument&){missing=true;}assert(missing);
 std::cout<<"PASS profile parse/identity, active idle name-only guard, stale/unknown/conflict rejection, readback, exact Prepare selection and re-open identity\n";
}

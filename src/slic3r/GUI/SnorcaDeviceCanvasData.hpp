#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <nlohmann/json.hpp>
#include "slic3r/Utils/SnorcaProfileIdentity.hpp"
#include "slic3r/Utils/SnorcaFilamentSync.hpp"

namespace Slic3r::GUI::DeviceCanvasData {
using Json = nlohmann::json;
inline int index(const Json& v, const char* key) {
    if (!v.is_object() || !v.contains(key) || !v[key].is_number_integer()) return -1;
    const auto n = v[key].get<long long>();
    return n >= 0 && n < 4 ? int(n) : -1;
}
inline bool yes(const Json& v, const char* key) { return v.is_object() && v.contains(key) && v[key].is_boolean() && v[key].get<bool>(); }
inline std::string string(const Json& v,const char* key) { return v.is_object() && v.contains(key) && v[key].is_string() ? v[key].get<std::string>() : std::string{}; }
inline bool valid_state(const Json& v) { return v.is_object() && !v.contains("error") && string(v,"klippy")!="disconnected" && v.contains("aces") && v["aces"].is_array() && v.contains("toolheads") && v["toolheads"].is_array(); }
inline bool connected(const Json& a) { return index(a,"idx")>=0 && yes(a,"connected") && !(a.contains("unit_present")&&a["unit_present"].is_boolean()&&!a["unit_present"].get<bool>()) && !yes(a,"unit_removed"); }
inline bool has_connected_ace(const Json& state) { if(!valid_state(state)) return false; for(const auto& a:state["aces"]) if(connected(a))return true; return false; }
// A managed Normal-mode response explicitly identifies four ordinary side feeders.
// Do not infer this from absent ACEs alone or from a stock/non-MultiACE page.
inline bool verified_normal_direct(const Json& state) {
    if(!valid_state(state)||yes(state,"expanded_topology")||string(state,"mode")!="normal"||!state.contains("ace_heads")||!state["ace_heads"].is_array()||!state["ace_heads"].empty()||state["toolheads"].size()!=4)return false;
    for(const auto& a:state["aces"])if(!a.is_object()||!a.contains("connected")||!a["connected"].is_boolean()||a["connected"].get<bool>())return false;
    bool seen[4]={false,false,false,false};
    for(const auto& h:state["toolheads"]){const int i=index(h,"idx");if(i<0||seen[i]||(h.contains("ace")&&!h["ace"].is_null())||(h.contains("slot")&&!h["slot"].is_null())||yes(h,"head_source_known"))return false;seen[i]=true;}
    return true;
}
// Prepare may legitimately have configured unavailable ACE rows even when
// there is no connected ACE. Require the same validated physical inventory
// and matched identity that Prepare uses; never invent a connected unit.
inline bool verified_offline_managed(const Json& state, const std::string& serial, const std::string& host)
{
    if (!valid_state(state) || has_connected_ace(state) || yes(state, "expanded_topology")) return false;
    try {
        const auto inventory = SnorcaFilamentSync::normalize(state, serial, host);
        const auto& rows = inventory.at("rows");
        return std::any_of(rows.begin(), rows.end(), [](const Json& row) {
            return row.at("ace_unit").is_number_integer() && row.at("available") == false;
        });
    } catch (const std::exception&) { return false; }
}
inline bool can_edit(const Json& state,int ace,int slot) {
    if(!valid_state(state)||ace<0||ace>3||slot<0||slot>3)return false;
    auto phase=string(state,"printer_state"); std::transform(phase.begin(),phase.end(),phase.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    if(phase!="idle"&&phase!="ready"&&phase!="complete"&&phase!="standby")return false;
    bool found=false;
    for(const auto& a:state["aces"]) if(connected(a)&&index(a,"idx")==ace&&a.contains("slots")&&a["slots"].is_array()) for(const auto& s:a["slots"]) if(index(s,"idx")==slot){const auto status=string(s,"state");found=!status.empty()&&status!="empty"&&status!="unknown"&&status!="nosensor";}
    if(!found)return false;
    for(const auto& h:state["toolheads"]){if(index(h,"idx")<0) continue;const bool known=yes(h,"head_source_known")&&index(h,"ace")>=0&&index(h,"slot")>=0;if(known&&index(h,"ace")==ace&&index(h,"slot")==slot)return false; if(!known&&!yes(h,"manual")&&!yes(h,"feeder")&&(yes(h,"filament_detected")||yes(h,"filament_at_extruder")))return false;}
    return true;
}
inline bool clean_text(const std::string& text,size_t limit){return text.size()<=limit&&std::none_of(text.begin(),text.end(),[](unsigned char c){return c<0x20||c==0x7f;});}
inline bool hex_colour(const std::string& color){return color.size()==7&&color[0]=='#'&&std::all_of(color.begin()+1,color.end(),[](unsigned char c){return std::isxdigit(c)!=0;});}
inline Json label_payload(const Json& request){const auto a=index(request,"ace"),s=index(request,"slot"); const auto mat=string(request,"material"),brand=string(request,"brand"),sub=string(request,"subtype"),col=string(request,"color");if(a<0||s<0||mat.empty()||!clean_text(mat,32)||!clean_text(brand,64)||!clean_text(sub,64)||!hex_colour(col))return Json(); return {{"ace",a},{"slot",s},{"material",mat},{"brand",brand},{"subtype",sub},{"color",col}};}
// Inventory weight belongs to a registered spool, not a slot label override.
inline std::string bound_spool(const Json& state,int ace,int slot) {
    if(!valid_state(state)||ace<0||ace>3||slot<0||slot>3||!state.contains("spool_binding")||!state["spool_binding"].is_object()||!state.contains("spools")||!state["spools"].is_object())return {};
    const auto key=std::to_string(ace)+"_"+std::to_string(slot);
    const auto id=string(state["spool_binding"],key.c_str());
    if(id.empty()||id.size()>9||id[0]=='0'||!std::all_of(id.begin(),id.end(),[](unsigned char c){return c>='0'&&c<='9';})||!state["spools"].contains(id)||!state["spools"][id].is_object())return {};
    return id;
}
// A profile import changes the name of one registered local spool only. It is
// distinct from changing material/color on an active toolhead.
inline bool profile_idle(const Json& state,int ace,int slot){
    using namespace SnorcaProfileIdentity;
    if(!valid_state(state)||slot_identity(state,ace,slot).is_null()||destination(state,ace,slot)<0)return false;
    if(!state.contains("swap_in_progress")||!state["swap_in_progress"].is_boolean()||on(state,"swap_in_progress"))return false;
    auto phase=folded(string(state,"printer_state"));if(phase!="IDLE"&&phase!="STANDBY"&&phase!="READY"&&phase!="COMPLETE")return false;
    if(state["toolheads"].size()!=4)return false;bool seen[4]={false,false,false,false};
    for(const auto& h:state["toolheads"]){
        const int i=DeviceCanvasData::index(h,"idx");if(i<0||seen[i]||on(h,"load_failed"))return false;seen[i]=true;
        const auto status=string(h,"channel_state");
        if(status.empty())return false;
        const auto ends=[&](const std::string& suffix){return status.size()>=suffix.size()&&status.compare(status.size()-suffix.size(),suffix.size(),suffix)==0;};
        if(!(ends("_finish")||status=="wait_insert"||status=="inited"||status=="test"))return false;
        const bool direct=on(h,"manual")||on(h,"feeder"),known=on(h,"head_source_known");
        const int a=DeviceCanvasData::index(h,"ace"),sl=DeviceCanvasData::index(h,"slot");
        if((direct&&(known||a>=0||sl>=0))||(known&&(a<0||sl<0||destination(state,a,sl)!=i)))return false;
        if(!direct&&!known&&(on(h,"filament_detected")||on(h,"filament_at_extruder")))return false;
        if(known&&a==ace&&sl==slot&&(!h.contains("filament_at_extruder")||!h["filament_at_extruder"].is_boolean()||!on(h,"filament_at_extruder")))return false;
    }
    return true;
}
inline Json profile_payload(const Json& req,const Json& state){
    const int a=index(req,"ace"),s=index(req,"slot");const auto id=SnorcaProfileIdentity::slot_identity(state,a,s);
    if(id.is_null()||!SnorcaProfileIdentity::supported_registry(state,id)||!SnorcaProfileIdentity::same_authority(req,id)||!profile_idle(state,a,s))return Json();
    // The physical unit, binding, identity and previous label must all still match the explicitly selected spool.
    for(const auto k:{"spool_id","unit_key","material","brand","color","label","source","uid","sku"})if(string(req,k)!=string(id,k))return Json();
    const auto name=string(req,"profile_name");const int nozzle=SnorcaProfileIdentity::destination(state,a,s);if(!SnorcaProfileIdentity::safe_label(name)||nozzle<0||index(req,"nozzle")!=nozzle)return Json();
    auto result=id;result["profile_name"]=name;result["nozzle"]=nozzle;return result;
}
inline Json spool_weight(const Json& state,const std::string& id) {
    if(id.empty()||!state.contains("spools")||!state["spools"].is_object()||!state["spools"].contains(id))return Json();
    const auto& spool=state["spools"][id];
    if(!spool.is_object()||!spool.contains("weight_g")||!spool["weight_g"].is_number())return Json();
    const double g=spool["weight_g"].get<double>();
    return std::isfinite(g)&&g>=0&&g<=10000?Json(g):Json();
}
inline Json weight_payload(const Json& request,const Json& state) {
    const auto a=index(request,"ace"),s=index(request,"slot");const auto id=bound_spool(state,a,s);
    if(id.empty()||string(request,"spool_id")!=id||!can_edit(state,a,s)||!request.contains("weight_g")||!request["weight_g"].is_number())return Json();
    const double g=request["weight_g"].get<double>();
    if(!std::isfinite(g)||g<0||g>10000||std::abs(g*10-std::round(g*10))>1e-6)return Json();
    return {{"ace",a},{"slot",s},{"spool_id",id},{"weight_g",g}};
}
inline bool safe_file_path(const std::string& path) {
    if(path.empty()||path.size()>512||path.front()=='/'||path.back()=='/'||!clean_text(path,512)||path.find_first_of("\\%?#:")!=std::string::npos)return false;
    size_t start=0;while(start<path.size()){const auto end=path.find('/',start);auto part=path.substr(start,end==std::string::npos?end:end-start);if(part.empty()||part=="."||part=="..")return false;if(end==std::string::npos)break;start=end+1;}return true;
}
inline bool ends_with(const std::string& name,const std::string& suffix) {
    return name.size()>=suffix.size()&&name.compare(name.size()-suffix.size(),suffix.size(),suffix)==0;
}
inline std::string thumbnail_path(const std::string& filename,const Json& metadata) {
    if(!safe_file_path(filename)||!ends_with(filename,".gcode")||!metadata.is_object()||!metadata.contains("thumbnails")||!metadata["thumbnails"].is_array())return {};
    if(metadata.contains("filename")&&string(metadata,"filename")!=filename)return {};
    int best=0;std::string chosen;
    for(const auto& t:metadata["thumbnails"]){
        const auto path=string(t,"relative_path");
        if(!safe_file_path(path)||!ends_with(path,".png")||!(path.rfind(".thumbs/",0)==0||path.rfind("thumbs/",0)==0)||path.find('/',path.find('/')+1)!=std::string::npos)continue;
        if(!t.contains("size")||!t["size"].is_number_integer()||!t.contains("width")||!t["width"].is_number_integer()||!t.contains("height")||!t["height"].is_number_integer())continue;
        const auto bytes=t["size"].get<long long>(),w=t["width"].get<long long>(),h=t["height"].get<long long>();
        if(bytes<=0||bytes>524288||w<=0||h<=0||w>1024||h>1024||w*h<=best)continue;
        best=int(w*h);chosen=path;
    }
    if(chosen.empty())return {};
    auto slash=filename.rfind('/');return slash==std::string::npos?chosen:filename.substr(0,slash+1)+chosen;
}
inline bool valid_preview_png(const std::string& s) {
    if(s.size()<33||s.size()>524288||s.compare(0,8,"\x89PNG\r\n\x1a\n",8)!=0||s.compare(12,4,"IHDR")!=0)return false;
    auto read=[&](size_t i){unsigned n=0;for(size_t j=i;j<i+4;++j)n=(n<<8)|static_cast<unsigned char>(s[j]);return n;};
    const auto w=read(16),h=read(20);return read(8)==13&&w>0&&h>0&&w<=1024&&h<=1024;
}
// Dryer actions use the printer's existing per-ACE macro, with a fresh
// identity/capability/status recheck. Start is idle-only because ACE_DRY
// selects the unit via the existing ACE_SWITCH path.
inline const Json* dryer_unit(const Json& state,int ace) {
    if(!valid_state(state)||ace<0||ace>3)return nullptr;
    for(const auto& a:state["aces"])if(index(a,"idx")==ace&&connected(a)&&yes(a,"has_dryer")&&a.contains("dryer")&&a["dryer"].is_object())return &a;
    return nullptr;
}
inline std::string dryer_status(const Json& a) {return a.contains("dryer")?string(a["dryer"],"status"):std::string{};}
inline bool dryer_running(const std::string& s){return s=="starting"||s=="keeping"||s=="drying";}
inline bool dryer_stoppable(const std::string& s){return dryer_running(s)||s=="ptc_error"||s=="ntc_error";}
inline int dryer_temperature(const Json& a) {
    if(!a.contains("auto_dry")||!a["auto_dry"].is_object()||!a["auto_dry"].contains("temp")||!a["auto_dry"]["temp"].is_number_integer())return -1;
    auto t=a["auto_dry"]["temp"].get<long long>();return t>=35&&t<=80?int(t):-1;
}
inline Json dryer_payload(const Json& req,const Json& state) {
    const auto ace=index(req,"ace");const auto* a=dryer_unit(state,ace);if(!a)return Json();
    const auto action=string(req,"dryer_action"),status=dryer_status(*a);
    const auto unit_key=string(*a,"unit_key");
    if(req.contains("unit_key")&&string(req,"unit_key")!=unit_key)return Json();
    if(action=="stop")return dryer_stoppable(status)?Json{{"ace",ace},{"dryer_action","stop"},{"unit_key",unit_key}}:Json();
    if(action!="start"||status!="stop"||string(*a,"status")!="ready"||!req.contains("temp")||!req["temp"].is_number_integer()||!req.contains("duration")||!req["duration"].is_number_integer())return Json();
    auto phase=string(state,"printer_state");std::transform(phase.begin(),phase.end(),phase.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    if(phase!="idle"&&phase!="ready"&&phase!="complete"&&phase!="standby")return Json();
    const auto t=dryer_temperature(*a);const auto minutes=req["duration"].get<long long>();
    if(t<0||req["temp"].get<long long>()!=t||minutes<1||minutes>600)return Json();
    return {{"ace",ace},{"dryer_action","start"},{"unit_key",unit_key},{"temp",t},{"duration",minutes}};
}
}

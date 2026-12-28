#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <string>

namespace Slic3r::SnorcaProfileIdentity {
using J = nlohmann::json;
inline std::string field(const J& x,const char* k){return x.is_object()&&x.contains(k)&&x[k].is_string()?x[k].get<std::string>():std::string{};}
inline bool on(const J& x,const char* k){return x.is_object()&&x.contains(k)&&x[k].is_boolean()&&x[k].get<bool>();}
inline int index(const J& x,const char* k){if(!x.is_object()||!x.contains(k)||!x[k].is_number_integer())return -1;const auto i=x[k].get<long long>();return i>=0&&i<4?int(i):-1;}
inline std::string folded(std::string s){for(char& c:s)if((unsigned char)c<128)c=char(std::toupper((unsigned char)c));return s;}
inline std::string colour(std::string x){if(x.size()==6)x="#"+x;if(x.size()!=7||x[0]!='#'||!std::all_of(x.begin()+1,x.end(),[](unsigned char c){return std::isxdigit(c)!=0;}))return {};return folded(x);}
inline bool safe_label(const std::string& x){return !x.empty()&&x.size()<=128&&x.front()!=' '&&x.back()!=' '&&std::none_of(x.begin(),x.end(),[](unsigned char c){return c<32||c==127||c=='#'||c=='*'||c==';'||c=='"'||c=='\''||c=='='||c=='\\';});}
inline std::string single(const J& x,const char* k){if(!x.is_object()||!x.contains(k))return {};const auto& v=x[k];return v.is_string()?v.get<std::string>():v.is_array()&&v.size()==1&&v[0].is_string()?v[0].get<std::string>():std::string{};}
inline J parse_profile(const J& x){
    if(!x.is_object()||field(x,"type")!="filament")return J();
    const auto n=field(x,"name"),m=folded(single(x,"filament_type")),b=single(x,"filament_vendor");
    if(!safe_label(n)||!safe_label(m)||m.size()>32||!safe_label(b)||b.size()>64)return J();
    std::string c;for(const auto key:{"default_filament_colour","filament_colour"})if(x.contains(key)){
        const auto& v=x[key];if(!(v.is_string()||(v.is_array()&&v.size()==1&&v[0].is_string())))return J();
        const auto raw=single(x,key);if(raw.empty())continue;const auto col=colour(raw);if(col.empty()||(!c.empty()&&c!=col))return J();c=col;
    }
    return {{"name",n},{"material",m},{"brand",b},{"color",c}};
}
// Material/vendor inherited by the pinned slicer are accepted only for this
// exact installed preset name. Explicit contradictory file values fail closed.
inline J resolve_profile(J raw,const std::string& installed_name,const std::string& material,const std::string& vendor){
    if(!raw.is_object()||field(raw,"type")!="filament"||field(raw,"name")!=installed_name||!safe_label(installed_name))return J();
    if(!raw.contains("filament_type"))raw["filament_type"]=J::array({material});
    if(!raw.contains("filament_vendor"))raw["filament_vendor"]=J::array({vendor});
    if(folded(single(raw,"filament_type"))!=folded(material)||folded(single(raw,"filament_vendor"))!=folded(vendor))return J();
    return parse_profile(raw);
}
inline std::string spool_id(const J& state,int ace,int slot){
    if(ace<0||ace>3||slot<0||slot>3||!state.is_object()||!state.contains("spool_binding")||!state["spool_binding"].is_object()||!state.contains("spools")||!state["spools"].is_object())return {};
    const auto id=field(state["spool_binding"],(std::to_string(ace)+"_"+std::to_string(slot)).c_str());
    if(id.empty()||id.size()>9||id[0]=='0'||!std::all_of(id.begin(),id.end(),[](unsigned char c){return c>='0'&&c<='9';})||!state["spools"].contains(id)||!state["spools"][id].is_object())return {};
    // A single physical binding is the only acceptable owner.
    unsigned n=0;for(const auto& v:state["spool_binding"])if(v.is_string()&&v.get<std::string>()==id)++n;
    return n==1?id:std::string{};
}
// Only a credential-free explicit origin; ambiguous registry addresses fail closed.
inline std::string external_origin(std::string u){
    if(u.empty()||u.size()>192)return {};
    if(u.back()=='/')u.pop_back();
    const auto split=u.find("://");if(split==std::string::npos)return {};
    const auto scheme=folded(u.substr(0,split));if(scheme!="HTTP"&&scheme!="HTTPS")return {};
    const auto host=u.substr(split+3),name=host.substr(0,host.find(':'));
    if(name.empty()||name.front()=='.'||name.back()=='.'||!std::all_of(name.begin(),name.end(),[](unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-';}))return {};
    std::string port=scheme=="HTTP"?"80":"443";
    const auto colon=host.find(':');if(colon!=std::string::npos){port=host.substr(colon+1);if(port.empty()||port.size()>5||!std::all_of(port.begin(),port.end(),[](unsigned char c){return c>='0'&&c<='9';}))return {};
        const unsigned n=std::stoul(port);if(!n||n>65535)return {};port=std::to_string(n);}
    return scheme+"://"+folded(name)+":"+port;
}
// Both audited provider versions use the same read-only ping response.
inline bool verified_external_ping(const J& response){
    return on(response,"ok")&&response.contains("version")&&response["version"].is_string();
}
inline bool external_identity(const J& id){return field(id,"authority")=="spoolman"||field(id,"authority")=="spoollink";}
inline bool same_authority(const J& a,const J& b){
    for(const auto k:{"authority","registry_origin","external_spool_id"})if(field(a,k)!=field(b,k))return false;
    return true;
}
inline J slot_identity(const J& state,int ace,int slot){
    const auto id=spool_id(state,ace,slot);if(id.empty()||!state.contains("aces")||!state["aces"].is_array())return J();
    const J* unit=nullptr;for(const auto& a:state["aces"])if(index(a,"idx")==ace){if(unit)return J();unit=&a;}
    if(!unit||!on(*unit,"connected")||on(*unit,"unit_removed")||!on(*unit,"unit_present")||!unit->contains("slots")||!(*unit)["slots"].is_array())return J();
    const auto unit_key=field(*unit,"unit_key");if(unit_key.empty()||unit_key.size()>128)return J();
    const J* sl=nullptr;for(const auto& s:(*unit)["slots"])if(index(s,"idx")==slot){if(sl)return J();sl=&s;}
    if(!sl||field(*sl,"state")!="ready")return J();
    const auto& sp=state["spools"][id];const auto mat=folded(field(*sl,"material")),brand=field(*sl,"brand"),col=colour(field(*sl,"color"));
    if(mat.empty()||brand.empty()||col.empty()||mat!=folded(field(sp,"material"))||folded(brand)!=folded(field(sp,"vendor"))||col!=colour(field(sp,"color")))return J();
    const auto label=field(sp,"label");
    J result={{"ace",ace},{"slot",slot},{"spool_id",id},{"unit_key",unit_key},{"label",label},{"material",mat},{"brand",brand},{"color",col},{"source",field(*sl,"source")},{"uid",field(*sl,"uid")},{"sku",field(sp,"sku")}};
    const auto mode=field(state,"spool_mode");
    if(mode=="spoolman"||mode=="spoollink"){
        result["authority"]=mode;
        const auto external=field(sp,"spoolman_id"),origin=external_origin(field(state,"spoolman_url"));
        if(origin.empty()||external.empty()||external.size()>18||external[0]=='0'||!std::all_of(external.begin(),external.end(),[](unsigned char c){return c>='0'&&c<='9';})||label.empty()||label.size()>256)return result;
        if(mode=="spoollink"&&(!on(state,"spoollink")||!on(state,"spoollink_agent")))return result;
        unsigned matches=0;for(const auto& x:state["spools"])if(field(x,"spoolman_id")==external)++matches;
        if(matches!=1||field(result,"source").empty()||(field(result,"uid").empty()&&field(result,"sku").empty()))return result;
        result["authority"]=mode;result["registry_origin"]=origin;result["external_spool_id"]=external;
    }
    return result;
}
inline bool local_registry(const J& state,const J& identity){
    const auto id=field(identity,"spool_id");if(id.empty()||field(state,"spool_mode")!="local"||!state.contains("spools")||!state["spools"].is_object()||!state["spools"].contains(id))return false;
    const auto& sp=state["spools"][id];return !sp.contains("spoolman_id")||sp["spoolman_id"].is_null()||(sp["spoolman_id"].is_string()&&field(sp,"spoolman_id").empty());
}
inline bool supported_registry(const J& state,const J& identity){
    if(identity.is_null())return false;
    if(!external_identity(identity))return local_registry(state,identity);
    const auto fresh=slot_identity(state,index(identity,"ace"),index(identity,"slot"));
    return !fresh.is_null()&&external_identity(fresh)&&!field(fresh,"registry_origin").empty()&&!field(fresh,"external_spool_id").empty()&&same_authority(identity,fresh);
}
inline int destination(const J& state,int ace,int slot){
    if(ace<0||ace>3||slot<0||slot>3||!state.contains("toolheads")||!state["toolheads"].is_array())return -1;
    const auto mode=field(state,"mode");int h=-1;
    if(mode=="multi"||mode=="single")h=slot;
    else if(mode=="head"){
        if(!state.contains("ace_heads")||!state["ace_heads"].is_array()||!state.contains("head_ace")||!state["head_ace"].is_object())return -1;
        for(const auto& v:state["ace_heads"]){if(!v.is_number_integer())return -1;const auto i=v.get<long long>();if(i<0||i>3)return -1;
            const auto k=std::to_string(i);const auto& map=state["head_ace"];if(!map.contains(k)||!map[k].is_number_integer())continue;
            if(map[k].get<long long>()==ace){if(h>=0)return -1;h=int(i);}
        }
    }
    if(h<0)return -1;const J* th=nullptr;for(const auto& t:state["toolheads"])if(index(t,"idx")==h){if(th)return -1;th=&t;}
    if(!th||on(*th,"manual")||on(*th,"feeder"))return -1;
    return h;
}
inline J match_profile(const J& profile,const J& identity){
    if(profile.is_null()||identity.is_null()||!safe_label(field(profile,"name"))||folded(field(profile,"material"))!=field(identity,"material")||folded(field(profile,"brand"))!=folded(field(identity,"brand")))return J();
    const auto c=field(profile,"color");if(!c.empty()&&colour(c)!=field(identity,"color"))return J();
    return {{"name",field(profile,"name")},{"material",field(identity,"material")},{"brand",field(identity,"brand")},{"color",field(identity,"color")}};
}
inline bool verified_readback(const J& expected,const J& state){
    const auto now=slot_identity(state,index(expected,"ace"),index(expected,"slot"));
    if(now.is_null()||!supported_registry(state,now)||!same_authority(now,expected))return false;
    for(const auto k:{"spool_id","unit_key","material","brand","color","source","uid","sku"})if(field(now,k)!=field(expected,k))return false;
    return field(now,"label")==field(expected,external_identity(expected)?"label":"profile_name")&&destination(state,index(expected,"ace"),index(expected,"slot"))==index(expected,"nozzle");
}
inline constexpr const char* registry_key="snorca_filament_profile_bindings_v1";
inline bool persisted_registry_matches(const std::string& data,const std::string& expected){
    const auto file=J::parse(data,nullptr,false);
    return file.is_object()&&file.contains("app")&&file["app"].is_object()&&field(file["app"],registry_key)==expected;
}
inline J parse_registry(const std::string& raw){
    if(raw.empty())return J::array();
    if(raw.size()>262144)return J();
    auto list=J::parse(raw,nullptr,false);
    if(!list.is_array()||list.size()>256)return J();
    for(const auto& x:list)if(!x.is_object()||!safe_label(field(x,"profile_name"))||field(x,"printer").empty()||field(x,"host").empty()||field(x,"spool_id").empty()||field(x,"unit_key").empty()||index(x,"ace")<0||index(x,"slot")<0||index(x,"nozzle")<0)return J();
    return list;
}
inline bool same_place(const J& x,const J& y){
    return field(x,"printer")==field(y,"printer")&&field(x,"host")==field(y,"host")&&index(x,"ace")==index(y,"ace")&&index(x,"slot")==index(y,"slot");
}
// Store only after an explicitly confirmed provider readback. No profile settings enter this registry.
inline J binding_registry(const J& before,const J& expected,const J& state,const std::string& printer,const std::string& host){
    if(!before.is_array()||before.size()>256||printer.empty()||printer.size()>128||host.empty()||host.size()>128||!verified_readback(expected,state))return J();
    auto row=expected;row["printer"]=printer;row["host"]=host;if(!external_identity(expected))row["label"]=expected["profile_name"];
    J result=J::array();for(const auto& x:before)if(!same_place(x,row))result.push_back(x);
    if(result.size()>=256)return J();
    result.push_back(row);return result;
}
inline bool binding_present(const J& registry,const std::string& printer,const std::string& host,int ace,int slot){
    if(!registry.is_array())return false;
    const J place={{"printer",printer},{"host",host},{"ace",ace},{"slot",slot}};
    return std::any_of(registry.begin(),registry.end(),[&](const J& row){return same_place(row,place);});
}
inline J clear_binding(const J& registry,const std::string& printer,const std::string& host,int ace,int slot){
    if(!registry.is_array())return J();
    const J place={{"printer",printer},{"host",host},{"ace",ace},{"slot",slot}};
    J result=J::array();for(const auto& row:registry)if(!same_place(row,place))result.push_back(row);
    return result;
}
inline J explicit_binding(const J& registry,const J& state,const std::string& printer,const std::string& host,int ace,int slot){
    if(!registry.is_array()||registry.size()>256)return J();
    const auto actual=slot_identity(state,ace,slot);if(actual.is_null()||!supported_registry(state,actual))return J();
    J match;unsigned places=0;
    const J place={{"printer",printer},{"host",host},{"ace",ace},{"slot",slot}};
    for(const auto& x:registry){
        if(!same_place(x,place))continue;
        if(++places>1)return J();
        if(!verified_readback(x,state)||(!external_identity(x)&&field(x,"label")!=field(x,"profile_name")))continue;
        match=x;
    }
    return match;
}

}

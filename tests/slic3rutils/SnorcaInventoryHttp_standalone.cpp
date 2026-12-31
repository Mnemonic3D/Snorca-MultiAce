#include "slic3r/Utils/SnorcaInventoryHttp.hpp"
#include <cassert>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <vector>

using Slic3r::SnorcaInventoryHttp::read;
struct FakeHttp {
    using Complete=std::function<void(std::string,unsigned)>;
    using Error=std::function<void(std::string,std::string,unsigned)>;
    static inline std::vector<unsigned> statuses;
    static inline std::vector<std::string> keys;
    static inline unsigned n=0;
    std::string key;Complete complete;Error error;
    static FakeHttp get(const std::string& url) {
        assert(url=="http://192.0.2.1/multiace/api/state");return {};
    }
    FakeHttp& direct_no_redirects(){return *this;}
    FakeHttp& timeout_connect(int n){assert(n==3);return *this;}
    FakeHttp& timeout_max(int n){assert(n==6);return *this;}
    FakeHttp& size_limit(unsigned n){assert(n==1024*1024);return *this;}
    FakeHttp& header(const std::string& name,const std::string& value){assert(name=="X-Api-Key");key=value;return *this;}
    FakeHttp& on_complete(Complete f){complete=f;return *this;}
    FakeHttp& on_error(Error f){error=f;return *this;}
    void perform_sync(){keys.push_back(key);const auto status=statuses.at(n++);
        if(status>=200&&status<300)complete(status==204?"":"{\"mode\":\"head\"}",status);
        else error("not trusted error body","",status);}
    static void reset(std::vector<unsigned> s){statuses=s;keys.clear();n=0;}
};
int main(){
    int checked=0;auto verify=[&]{++checked;};
    FakeHttp::reset({200});auto ok=read<FakeHttp>("192.0.2.1","fixture-key",verify);
    assert(ok.ok&&ok.status==200&&FakeHttp::keys==std::vector<std::string>{"fixture-key"}&&checked==2);
    FakeHttp::reset({200});assert(read<FakeHttp>("192.0.2.1","",verify).ok&&FakeHttp::keys[0].empty());
    for(auto status:{401u,403u,404u,302u,204u,0u}){
        FakeHttp::reset({status});auto fail=read<FakeHttp>("192.0.2.1","fixture-key",verify);
        assert(!fail.ok&&fail.status==status&&FakeHttp::n==1&&!fail.error.empty());
        assert(fail.error.find("fixture-key")==std::string::npos&&fail.error.find("not trusted")==std::string::npos);
        if(status)assert(fail.error.find(std::to_string(status))!=std::string::npos);
        assert(fail.transport_failed==(status==0));
    }
    FakeHttp::reset({503,200});assert(read<FakeHttp>("192.0.2.1","fixture-key",verify).ok&&FakeHttp::n==2);
    FakeHttp::reset({429,429});auto limited=read<FakeHttp>("192.0.2.1","",verify);assert(!limited.ok&&limited.status==429&&FakeHttp::n==2);
    FakeHttp::reset({200});try{read<FakeHttp>("192.0.2.1","fixture-key",[]{throw std::runtime_error("stale");});assert(false);}catch(const std::runtime_error&){}assert(FakeHttp::n==0);
    FakeHttp::reset({503,200});int count=0;try{read<FakeHttp>("192.0.2.1","fixture-key",[&]{if(++count==2)throw std::runtime_error("stale");});assert(false);}catch(const std::runtime_error&){}assert(FakeHttp::n==1);
    std::cout<<"12 inventory transport cases passed\n";
}

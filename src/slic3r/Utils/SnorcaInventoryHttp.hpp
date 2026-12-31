#pragma once

#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

namespace Slic3r::SnorcaInventoryHttp {
// Prepare and Device Canvas use the same printer state endpoint. Do not
// overlap those reads when switching tabs; never reuse an older inventory.
inline std::mutex& read_mutex()
{
    static std::mutex mutex;
    return mutex;
}

struct Result {
    std::string body;
    std::string error;
    unsigned status = 0;
    bool ok = false;
    bool transport_failed = false;
};

inline std::string status_message(unsigned status)
{
    const std::string code=std::to_string(status);
    if(status==401 || status==403)
        return "Printer inventory access denied (HTTP "+code+"). Check the selected printer's saved API key.";
    if(status==404)
        return "MultiACE inventory endpoint unavailable (HTTP 404). Check the printer's MultiACE service.";
    if(status>=300 && status<400)
        return "Printer inventory returned a redirect (HTTP "+code+"). Check the saved LAN address.";
    return "Printer inventory returned HTTP "+code+".";
}

inline bool transient(unsigned status)
{
    return status==429 || status==502 || status==503 || status==504;
}

// HttpT is the production Http client, or the deterministic offline test
// transport with its exact callback contract. The caller verifies identity
// before each attempt; never follow a redirect or expose the key/error body.
template<class HttpT, class Verify>
Result read(const std::string& address,const std::string& key,Verify verify)
{
    Result result;
    std::unique_lock<std::mutex> lock(read_mutex());
    for(int attempt=0;attempt<2;++attempt){
        verify();
        result=Result{};
        auto http=HttpT::get("http://"+address+"/multiace/api/state");
        http.direct_no_redirects().timeout_connect(3).timeout_max(6).size_limit(1024*1024);
        if(!key.empty())http.header("X-Api-Key",key);
        http.on_complete([&](std::string body,unsigned status){
            result.status=status;
            if(status==200 && !body.empty()){result.body=std::move(body);result.ok=true;}
            else if(status==200)result.error="Printer returned an empty MultiACE inventory (HTTP 200).";
            else result.error=status_message(status);
        }).on_error([&](std::string,std::string,unsigned status){
            result.status=status;
            result.transport_failed=status==0;
            result.error=status==0?"Could not reach the printer inventory endpoint.":status_message(status);
        }).perform_sync();
        if(result.ok || !transient(result.status) || attempt==1)break;
        std::this_thread::sleep_for(std::chrono::milliseconds(400));
    }
    verify();
    if(!result.ok && result.error.empty())result.error="Printer inventory request ended without a response.";
    return result;
}
} // namespace Slic3r::SnorcaInventoryHttp

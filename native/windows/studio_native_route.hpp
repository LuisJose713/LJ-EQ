#pragma once
#include "apo_control_worker.hpp"
#include <ljeq/advanced_profile.hpp>
#include <ljeq/deployment_gate.hpp>
// Studio-facing session adapter. No device mutation on start, and no
// authorization from registry presence or loopback meters alone.
// Lifecycle owner calls join only after the worker has stopped.
namespace ljeq::windows {
class StudioNativeRoute {
    std::wstring id;
    unsigned rate,channels;
    ApoControlWorker control;
    bool authorized=false;
    bool matches(std::wstring_view endpoint,unsigned hz,unsigned count) const noexcept {
        return endpoint==id&&hz==rate&&count==channels;
    }
public:
    StudioNativeRoute(std::wstring endpoint,unsigned hz,unsigned count):
        id(std::move(endpoint)),rate(hz),channels(count),control(id){}
    StudioNativeRoute(const StudioNativeRoute&)=delete;
    StudioNativeRoute& operator=(const StudioNativeRoute&)=delete;
    // The evidence must come from a verified deployment and actual playback
    // acceptance; never manufacture it from a successful COM registration.
    // The resolver must revalidate the authorized endpoint and mix format
    // on every call before returning a device. No production caller yet.
    bool start(const deployment::Inventory& inventory,const deployment::HandoffEvidence& evidence,
               bool consent,ApoControlWorker::Resolver resolver){
        if(authorized||id.empty()||id.size()>wire::endpoint_limit||
           rate<44100||rate>192000||(channels!=1&&channels!=2)||!consent||
           deployment::preferred_engine(inventory,evidence)!=deployment::Preference::ready_to_select_native)return false;
        authorized=control.start(std::move(resolver));
        return authorized;
    }
    bool observe(std::wstring_view endpoint,unsigned hz,unsigned count){
        if(!authorized)return false;
        if(matches(endpoint,hz,count)&&control.snapshot().running)return true;
        stop();return false;
    }
    // Studio's AdvancedProfile is the canonical L/R or M/S editor snapshot,
    // not the currently displayed channel alone. Preserve both channels.
    bool submit(std::wstring_view endpoint,unsigned hz,unsigned count,const ljeq::AdvancedProfile& profile){
        if(!observe(endpoint,hz,count))return false;
        return control.submit(rate,channels,profile.domain,profile.first,profile.second);
    }
    bool submit_advanced(std::wstring_view endpoint,unsigned hz,unsigned count,const AdvancedProfile& profile){
        if(!observe(endpoint,hz,count))return false;
        return control.submit_advanced(rate,channels,profile);
    }
    ApoControlWorker::Snapshot snapshot()const{return control.snapshot();}
    void stop(){authorized=false;control.request_stop();}
    // Call on lifecycle thread, not the GUI thread. Stopping cannot cancel
    // a COM write already in progress. A fresh authorization is required
    // after the worker ends; this object remains bound to its original mix.
    void join(){control.join();}
};
}

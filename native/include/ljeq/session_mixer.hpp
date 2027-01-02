#pragma once
#include <algorithm>
#include <ljeq/console_meter.hpp>
#include <string>
#include <vector>

namespace ljeq::mixer {
// Multiple browser processes can share an application. Keep outputs separate
// and address writes to the exact Windows session instances shown to the user.
struct Session {
    std::wstring device,output,app,name,instance;
    int percent=0;
    bool muted=false;
};
struct Row {
    std::wstring device,output,app,name;
    std::vector<std::wstring> instances;
    int percent=0;
    bool muted=false,mixed=false;
    bool contains(const Session& s) const {
        return s.device==device&&s.app==app&&
            std::find(instances.begin(),instances.end(),s.instance)!=instances.end();
    }
};
// A browser can have several simultaneous sessions. Show the largest
// measured peak on this endpoint only. An unavailable meter is not silence.
inline int merge_peak(int previous,float sample) noexcept {
    if(!std::isfinite(sample)||sample<0.f||sample>1.f)return previous;
    return std::max(previous,int(console_meter_linear(sample,true).lit));
}
inline std::size_t meter_row(const std::vector<Row>& rows,const Session& session){
    const auto match=std::find_if(rows.begin(),rows.end(),[&](const Row& r){return r.contains(session);});
    return static_cast<std::size_t>(match-rows.begin());
}
inline std::vector<Row> group(const std::vector<Session>& sessions){
    std::vector<Row> rows;
    for(const auto& s:sessions){
        if(s.app.empty()||s.device.empty()||s.instance.empty()||s.percent<0||s.percent>100)continue;
        auto it=std::find_if(rows.begin(),rows.end(),[&](const Row& r){return r.device==s.device&&r.app==s.app;});
        if(it==rows.end()){
            rows.push_back({s.device,s.output,s.app,s.name,{s.instance},s.percent,s.muted,false});
        }else if(!it->contains(s)){
            it->instances.push_back(s.instance);
            it->mixed|=s.percent!=it->percent||s.muted!=it->muted;
            it->percent=std::max(it->percent,s.percent);
            it->muted&=s.muted;
        }
    }
    std::sort(rows.begin(),rows.end(),[](const auto& x,const auto& y){
        if(x.name!=y.name)return x.name<y.name;
        if(x.device!=y.device)return x.device<y.device;
        return x.app<y.app;
    });
    return rows;
}
}

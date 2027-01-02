#pragma once
#include <ljeq/calibration_import.hpp>
#include <ljeq/band_layout.hpp>
#include <ljeq/headroom.hpp>

namespace ljeq {
inline constexpr std::size_t autoeq_max_bytes=16384;
struct AutoEqCurve {
    ljeq_settings_v1 settings{};
    unsigned source_count=0;
    bool graphic=false;
    double error_db=0,requested_preamp=0;
};

namespace autoeq_detail {
struct Point {double hz,db;};
inline std::string_view trim(std::string_view row){
    const auto start=row.find_first_not_of(" \t\r");
    return start==row.npos?std::string_view{}:row.substr(start,row.find_last_not_of(" \t\r")-start+1);
}
inline CalibrationResult read_points(std::string_view raw,std::vector<Point>& points,double& preamp){
    bool have_preamp=false;
    unsigned line=0;
    while(!raw.empty()){
        ++line;
        const auto end=raw.find('\n');
        auto row=trim(raw.substr(0,end));
        raw=end==raw.npos?std::string_view{}:raw.substr(end+1);
        if(row.empty()||row.starts_with('#'))continue;
        if(row.starts_with("Preamp:")){
            if(have_preamp)return {CalibrationError::duplicate,line};
            std::istringstream stream{std::string(row.substr(7))};
            stream.imbue(std::locale::classic());
            std::string unit,extra;
            if(!(stream>>preamp>>unit)||unit!="dB"||stream>>extra)return {CalibrationError::syntax,line};
            if(!std::isfinite(preamp)||preamp< -24||preamp>0)return {CalibrationError::range,line};
            have_preamp=true;continue;
        }
        if(!row.starts_with("GraphicEQ:")||!points.empty())return {CalibrationError::unsupported,line};
        row=trim(row.substr(10));
        while(!row.empty()){
            if(points.size()>=1024)return {CalibrationError::too_many,line};
            const auto sep=row.find(';');
            const auto pair=trim(row.substr(0,sep));
            const auto gap=pair.find_first_of(" \t");
            if(gap==pair.npos)return {CalibrationError::syntax,line};
            Point point{};std::string extra;
            std::istringstream in{std::string(pair)};
            in.imbue(std::locale::classic());
            if(!(in>>point.hz>>point.db)||in>>extra)return {CalibrationError::syntax,line};
            if(!std::isfinite(point.hz)||!std::isfinite(point.db)||point.hz<20||point.hz>20000||
               std::abs(point.db)>24||(!points.empty()&&point.hz<=points.back().hz))
                return {CalibrationError::range,line};
            points.push_back(point);
            row=sep==row.npos?std::string_view{}:trim(row.substr(sep+1));
        }
        if(points.size()<2)return {CalibrationError::empty,line};
    }
    return {points.empty()?CalibrationError::empty:CalibrationError::ok,line};
}
// Fit the requested dB values against the actual biquads on the active
// sample rate. Keep a negative common offset in the preamp for headroom.
inline bool fit_points(const std::vector<Point>& points,unsigned rate,AutoEqCurve& result){
    using namespace band_layout;
    const Grid grid(rate);
    Curve target{},actual{};
    const auto highest=std::max_element(points.begin(),points.end(),[](Point a,Point b){return a.db<b.db;});
    const double offset=std::max(-24.-result.requested_preamp,std::min(0.,highest->db));
    std::size_t j=0;
    for(std::size_t k=0;k<target.size();++k){
        const double hz=grid.hz[k];
        while(j+1<points.size()&&points[j+1].hz<=hz)++j;
        double db=points[j].db;
        if(j+1<points.size()&&hz>points[j].hz)
            db+=(points[j+1].db-db)*std::log(hz/points[j].hz)/std::log(points[j+1].hz/points[j].hz);
        target[k]=db-offset;
    }
    Slots slots(third_octave.size());
    for(unsigned i=0;i<slots.size();++i){
        // Overlap adjacent bells and compensate for the bilinear transform
        // narrowing the upper bands at 44.1/48 kHz.
        const double w=2*std::numbers::pi*third_octave[i]/rate;
        const double q=std::max(.25,1.5*std::sin(w)/w);
        slots[i].band={third_octave[i],0,q,.8,i==0?LJEQ_LOW:i+1==slots.size()?LJEQ_HIGH:LJEQ_BELL,1};
    }
    if(!fit(grid,slots,target,5,actual))return false;
    auto& s=result.settings;
    s.count=static_cast<unsigned>(slots.size());s.preamp_db=result.requested_preamp+offset;
    for(unsigned i=0;i<s.count;++i)s.bands[i]=slots[i].band;
    Prepared prepared{};
    if(!EditorModel::coefficients(s,rate,prepared))return false;
    // Also sample the exact imported points to catch narrow features between bins.
    const auto compare=[&](double hz,double db){
        const auto position=ResponsePoint::at(2*std::numbers::pi*hz/rate);
        double response=offset;
        for(unsigned i=0;i<prepared.count;++i){
            ResponseValue v{};
            if(!evaluate_biquad(prepared.stages[i],position,false,v))return false;
            response+=v.db;
        }
        result.error_db=std::max(result.error_db,std::abs(response-db));
        return std::isfinite(response)&&result.error_db<=3.;
    };
    for(const auto& point:points)if(!compare(point.hz,point.db))return false;
    for(std::size_t k=0;k<target.size();++k)if(!compare(grid.hz[k],target[k]+offset))return false;
    return true;
}
}

inline CalibrationResult import_autoeq_curve(std::string_view raw,unsigned rate,AutoEqCurve& out){
    if(raw.size()>autoeq_max_bytes)return {CalibrationError::size,0};
    if(raw.starts_with("\xef\xbb\xbf"))raw.remove_prefix(3);
    if(raw.find('\0')!=raw.npos)return {CalibrationError::syntax,0};
    if(rate<44100||rate>192000)return {CalibrationError::range,0};
    AutoEqCurve candidate{};
    auto& s=candidate.settings;
    s.struct_size=sizeof(s);s.abi_version=LJEQ_ABI_VERSION;s.width=100;
    CalibrationDraft exact{};
    const auto parsed=parse_calibration(raw,exact,true);
    if(parsed.error==CalibrationError::ok){
        candidate.source_count=exact.count;
        candidate.requested_preamp=s.preamp_db=exact.preamp_db;
        s.count=std::max(studio_min_bands,exact.count);
        band_layout::Slots slots(s.count);
        for(unsigned i=0;i<s.count;++i)slots[i].band={spread_hz(i,s.count),0,1,.85,LJEQ_BELL,1};
        for(unsigned i=0;i<exact.count;++i){
            const auto& b=exact.bands[i];
            if(!band_layout::anchor(slots,{b.hz,b.gain_db,b.q,b.slope,b.kind,b.enabled?1u:0u},true))
                return {CalibrationError::too_many,0};
        }
        std::stable_sort(slots.begin(),slots.end(),[](const auto& a,const auto& b){return a.band.hz<b.band.hz;});
        for(unsigned i=0;i<s.count;++i)s.bands[i]=slots[i].band;
    }else{
        if(raw.find("GraphicEQ:")==raw.npos)return parsed;
        std::vector<autoeq_detail::Point> points;
        const auto status=autoeq_detail::read_points(raw,points,candidate.requested_preamp);
        if(status.error!=CalibrationError::ok)return status;
        candidate.graphic=true;candidate.source_count=static_cast<unsigned>(points.size());
        if(!autoeq_detail::fit_points(points,rate,candidate))return {CalibrationError::fit,0};
    }
    Headroom room{};
    if(!estimate_headroom(s,rate,room)||room.limited)return {CalibrationError::headroom,0};
    s.preamp_db=room.preamp_db;
    out=candidate;return {CalibrationError::ok,0};
}
}

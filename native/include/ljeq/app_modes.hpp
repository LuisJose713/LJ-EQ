#pragma once
#include <ljeq/listening_mode.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ljeq {
// Opt-in, local to Studio. Store only a basename and a mode, never a path.
class AppModes {
public:
    struct Rule { std::string name; unsigned mode; };
    static constexpr unsigned limit=16;
    static constexpr int idle=-1,uncertain=-2;
    static constexpr std::string_view header="LJEQ-APP-MODES/1\n";
    std::vector<Rule> rules;
    static bool normalize(std::string& name){
        if(name.size()<=4||name.size()>255||name.front()==' ')return false;
        for(char& c:name){
            if(static_cast<unsigned char>(c)<32||std::string_view("\\/:*?\"<>|").find(c)!=std::string_view::npos)return false;
            if(c>='A'&&c<='Z')c=char(c-'A'+'a');
        }
        return name.ends_with(".exe");
    }
    int find(std::string name) const {
        if(normalize(name))for(const auto& r:rules)if(r.name==name)return int(r.mode);
        return idle;
    }
    bool assign(std::string name,unsigned mode){
        if(mode>=listening_modes.size()||!normalize(name))return false;
        for(auto& r:rules)if(r.name==name){r.mode=mode;return true;}
        if(rules.size()>=limit)return false;
        rules.push_back({std::move(name),mode});return true;
    }
    std::string encode() const {
        std::string text(header);
        for(const auto& r:rules)text+=std::to_string(r.mode)+"\t"+r.name+"\n";
        return text;
    }
    bool decode(std::string_view text){
        if(!text.starts_with(header))return false;
        text.remove_prefix(header.size());
        AppModes next;
        while(!text.empty()){
            const auto pos=text.find('\n');
            if(pos==text.npos||pos<7||pos>257||text[1]!='\t'||text[0]<'0'||text[0]>'9')return false;
            const auto size=next.rules.size();
            if(!next.assign(std::string(text.substr(2,pos-2)),unsigned(text[0]-'0'))||
               next.rules.size()==size)return false;
            text.remove_prefix(pos+1);
        }
        rules.swap(next.rules);return true;
    }
    static int merge(int previous,int found) noexcept {
        if(found==idle)return previous;
        return previous==idle||previous==found?found:uncertain;
    }
};

// Do not rewrite preferences as audio starts and stops. An explicit selection
// takes precedence until the current application leaves or another mode wins.
class AppModeGate {
    int pending=AppModes::uncertain,handled=AppModes::idle;
    int rejected=AppModes::uncertain;
    std::uint64_t since=0,last=0,retry_at=0;
public:
    void suspend() noexcept {pending=AppModes::uncertain;}
    // A failed store or an unsupported channel layout is not a mode change.
    // Allow one delayed retry, then wait for new activity or a format change.
    void rebind() noexcept {suspend();rejected=AppModes::uncertain;retry_at=0;}
    void manual(int active) noexcept {handled=active;rebind();}
    void complete(int active,bool accepted) noexcept {
        if(accepted){manual(active);return;}
        retry_at=active==rejected?0:last+10000;
        rejected=active;
    }
    std::optional<unsigned> observe(int mode,std::uint64_t stamp,unsigned manual_mode) noexcept {
        if(mode<AppModes::idle||mode>=int(listening_modes.size())){suspend();return {};}
        if(rejected!=AppModes::uncertain&&mode!=rejected)rebind();
        if(mode==handled||(mode==rejected&&(!retry_at||stamp<retry_at))){suspend();return {};}
        if(pending!=mode||stamp<last||stamp-last>1800){pending=mode;since=stamp;}
        last=stamp;
        if(stamp-since<(mode==AppModes::idle?3000u:2000u))return {};
        suspend();
        return mode==AppModes::idle?manual_mode:unsigned(mode);
    }
};
}

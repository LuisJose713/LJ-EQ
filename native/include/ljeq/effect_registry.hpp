#pragma once
#include <array>
#include <span>
#include <string_view>
namespace ljeq::effects {
// Read-only inventory of legacy and modern composite audio effect slots.
// No registration or policy mutation. Unknown data is not absence.
struct Slot { unsigned id; bool post_mix, composite; };
inline constexpr std::array<Slot,8> slots{{{1,false,false},{2,true,false},{5,false,false},{6,true,false},{7,true,false},{13,false,true},{14,true,true},{15,true,true}}};
inline bool guid_text(std::wstring_view s) noexcept {
    if(s.size()!=38||s.front()!=L'{'||s.back()!=L'}')return false;
    for(unsigned i=1;i<37;++i){
        const auto x=s[i];
        if(i==9||i==14||i==19||i==24){if(x!=L'-')return false;}
        else if(!((x>=L'0'&&x<=L'9')||(x>=L'a'&&x<=L'f')||(x>=L'A'&&x<=L'F')))return false;
    }return true;
}
// Registry strings are sized by bytes, never rely on an untrusted terminator.
// Validate the complete list before inspecting any CLSID.
inline bool valid_list(std::span<const wchar_t> data,bool composite) noexcept {
    if(data.empty()||data.back()!=0)return false;
    if(!composite)return guid_text({data.data(),data.size()-1});
    if(data.size()<2||data[data.size()-2]!=0)return false;
    if(data.size()==2)return data[0]==0;
    std::size_t start=0;
    while(start<data.size()-1){
        auto end=start;while(end<data.size()&&data[end])++end;
        if(end==data.size()||!guid_text({data.data()+start,end-start}))return false;
        start=end+1;
    }
    return start==data.size()-1;
}
template<class Visit> bool for_each(std::span<const wchar_t> data,bool composite,Visit&& visit){
    if(!valid_list(data,composite))return false;
    if(!composite){visit(std::wstring_view(data.data(),data.size()-1));return true;}
    for(std::size_t start=0;start<data.size()-1&&data[start];){
        auto end=start;while(data[end])++end;
        visit(std::wstring_view(data.data()+start,end-start));start=end+1;
    }
    return true;
}
}

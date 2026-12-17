#pragma once
#include <windows.h>
#include <algorithm>
#include <span>
#include <string_view>

namespace ljeq::windows {
// Bounded, exact case-insensitive symbolic-link comparison. Reject malformed
// MULTI_SZ, duplicates and substring/suffix guesses. Diagnostic only.
inline bool unique_interface_link(std::span<const wchar_t> links,std::wstring_view expected) noexcept {
    if(expected.empty()||expected.size()>65536||links.empty()||links.size()>65536||
       expected.find(L'\0')!=std::wstring_view::npos)return false;
    unsigned matches=0;
    std::size_t pos=0;
    while(pos<links.size()){
        const auto begin=links.begin()+pos;
        const auto end=std::find(begin,links.end(),L'\0');
        if(end==links.end())return false;
        const auto len=static_cast<std::size_t>(end-begin);
        if(!len)return matches==1&&std::all_of(begin,links.end(),[](wchar_t c){return c==L'\0';});
        if(len==expected.size()&&CompareStringOrdinal(links.data()+pos,static_cast<int>(len),
            expected.data(),static_cast<int>(expected.size()),TRUE)==CSTR_EQUAL)++matches;
        pos+=len+1;
    }
    return false;
}
}

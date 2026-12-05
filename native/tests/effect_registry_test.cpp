#include <ljeq/effect_registry.hpp>
#include <string>
#include <vector>
#include <stdexcept>
#include <iostream>
using namespace ljeq::effects;
void check(bool x){if(!x)throw std::runtime_error("effect registry parsing");}
int main(){
    const std::wstring a=L"{00000000-1111-2222-3333-444444444444}",b=L"{ABCDEF12-3456-7890-abcd-ef1234567890}";
    std::wstring single=a;single.push_back(0);
    std::wstring multi=single+b;multi.push_back(0);multi.push_back(0);
    std::vector<std::wstring> ids;
    auto visitor=[&](std::wstring_view v){ids.emplace_back(v);};
    check(for_each(single,false,visitor)&&ids.size()==1&&ids[0]==a);
    ids.clear();check(for_each(multi,true,visitor)&&ids.size()==2&&ids[0]==a&&ids[1]==b);
    ids.clear();check(!for_each(std::span<const wchar_t>(multi.data(),multi.size()-1),true,visitor)&&ids.empty());
    auto bad=multi;bad[single.size()+5]=L'x';
    check(!for_each(bad,true,visitor)&&ids.empty());
    bad=multi;bad.insert(bad.begin()+single.size(),0);
    check(!for_each(bad,true,visitor)&&ids.empty());
    check(!valid_list(multi,false)&&!valid_list(single,true));
    std::array<wchar_t,2> empty{};check(for_each(empty,true,visitor)&&ids.empty());
    check(slots[5].id==13&&!slots[5].post_mix&&slots[6].id==14&&slots[7].id==15&&slots[7].post_mix);
    std::cout<<"OK: single/composite effect GUID lists, malformed data and slot classification\n";
}

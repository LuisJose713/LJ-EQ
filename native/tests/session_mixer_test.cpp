#include <ljeq/session_mixer.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq::mixer;
void require(bool ok){if(!ok)throw std::runtime_error("session mixer regression");}
int main(){
    const Session a{L"cable",L"CABLE",L"browser",L"Browser",L"id1",82,false};
    auto b=a;b.instance=L"id2";b.percent=32;b.muted=true;
    auto c=a;c.device=L"usb";c.output=L"Headphones";c.muted=true;
    auto d=a;d.app=L"music";d.instance=L"id4";d.name=L"Music";
    auto invalid=a;invalid.instance.clear();
    auto invalid_level=d;invalid_level.percent=101;invalid_level.instance=L"id5";
    const auto rows=group({c,b,a,d,a,invalid,invalid_level});
    require(rows.size()==3);
    require(rows[0].contains(a)&&rows[0].contains(b)&&!rows[0].contains(c)&&!rows[0].contains(d));
    require(rows[0].instances.size()==2&&rows[0].mixed&&!rows[0].muted&&rows[0].percent==82);
    require(rows[1].contains(c)&&rows[1].muted&&!rows[1].mixed);
    require(rows[2].contains(d)&&rows[2].instances.size()==1);
    auto replacement=a;replacement.instance=L"new";
    require(!rows[0].contains(replacement));
    require(meter_row(rows,a)==0&&meter_row(rows,b)==0&&meter_row(rows,c)==1);
    require(meter_row(rows,replacement)==rows.size());
    require(merge_peak(-1,0.f)==0&&merge_peak(-1,1.f)==40);
    require(merge_peak(-1,NAN)==-1&&merge_peak(-1,-.5f)==-1&&merge_peak(-1,1.5f)==-1);
    const int peak=merge_peak(-1,.5f);
    require(peak==36&&merge_peak(peak,.01f)==peak&&merge_peak(peak,NAN)==peak);
    require(group({}).empty());
    std::vector<Session> many;
    for(int i=0;i<42;++i){
        auto t=d;t.app=t.name=t.instance=std::to_wstring(i);many.push_back(t);
    }
    require(group(many).size()==many.size());
    std::cout<<"Grouped per application and endpoint, session identity, mute, duplicates and churn OK\n";
}

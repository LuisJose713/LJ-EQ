#include <ljeq/output_detection.hpp>
#include <stdexcept>
#include <iostream>

using namespace ljeq::outputs;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main(){
    try{
        const Device speakers{L"speaker",L"Altavoces (Modelo A)",Kind::speakers,Connection::other,Activity::idle};
        const Device phones{L"usb",L"Altavoces (Model Headphones)",Kind::phones,Connection::usb,Activity::idle};
        const Device buds{L"buds",L"Modelo B",Kind::headset,Connection::bluetooth,Activity::idle};
        const Device screen{L"hdmi",L"Monitor",Kind::display,Connection::other,Activity::idle};
        check(describe_kind(Kind::speakers,L"altavoces (model headphones)",Connection::usb)==Kind::phones,"USB speaker alias");
        check(describe_kind(Kind::speakers,L"altavoces (model headphones)",Connection::other)==Kind::speakers,"trust analog driver form");
        check(describe_kind(Kind::unknown,L"parlantes",Connection::other)==Kind::speakers,"Spanish names");
        check(describe_kind(Kind::display,L"headphones",Connection::usb)==Kind::display,"HDMI reported by the driver");
        check(compact_name(phones)==L"Audífonos USB · Model Headphones","friendly model label");
        check(compact_name(speakers)==L"Altavoces · Modelo A","no duplicated speaker label");
        check(category(buds)==L"Diadema Bluetooth","Bluetooth transport");
        Inventory list;
        FollowPlayback follow;
        follow.update(list,0);
        check(list.selected.empty()&&!preferred(list),"startup without outputs");
        check(!list.isolates_input(L""),"no input attribution without an endpoint");
        list.devices={phones,speakers,buds,screen};
        follow.update(list,1);
        check(list.selected.empty(),"never guess between idle devices");
        list.primary=speakers.id;
        follow.update(list,10);
        check(list.selected==speakers.id,"default at rest");
        list.devices[0].activity=Activity::signal;
        follow.update(list,50);follow.update(list,249);
        check(list.selected==speakers.id,"ignore short notification");
        check(!list.isolates_input(speakers.id)&&!list.isolates_input(phones.id),
              "unrelated audio cannot feed IN during selection debounce");
        list.devices[0].activity=Activity::idle;
        follow.update(list,300);
        list.devices[0].activity=Activity::signal;
        follow.update(list,310);follow.update(list,709);
        check(list.selected==speakers.id,"a new signal must stabilize again");
        follow.update(list,710);
        check(list.selected==phones.id&&list.primary==speakers.id,"follow the per-app route without changing Windows");
        check(list.isolates_input(phones.id)&&!list.isolates_input(speakers.id),"one USB route is unambiguous");
        auto mixed=list;
        for(auto activity:{Activity::signal,Activity::session,Activity::unavailable,Activity::muted}){
            mixed.devices[1].activity=activity;
            check(!mixed.isolates_input(phones.id),"another possible stream blocks IN and verification");
        }
        mixed.devices[1].muted_idle=true;
        check(mixed.isolates_input(phones.id),"muted endpoint without a stream is harmless");
        mixed.partial=true;
        check(!mixed.isolates_input(phones.id),"incomplete discovery is never sufficient");
        mixed.partial=false;mixed.devices[1].activity=Activity::idle;
        check(mixed.isolates_input(phones.id),"isolated input recovers after competing playback stops");
        const auto status=summary(list,list.selected);
        check(status.find(L"Con señal · Monitor de Studio")!=status.npos&&status.find(L"Disponible · Predeterminada")!=status.npos,
              "differentiate the monitor and the default");
        list.devices[0].activity=Activity::idle;
        follow.update(list,800);follow.update(list,2400);
        check(list.selected==phones.id,"do not switch on a music pause");
        follow.update(list,2600);
        check(list.selected==speakers.id,"return to Windows on sustained silence");
        list.devices[3].activity=Activity::signal;list.devices[2].activity=Activity::session;
        follow.update(list,2700);follow.update(list,3200);
        check(list.selected==screen.id,"signal wins over a session with no meter");
        list.devices[0].activity=Activity::signal;
        std::reverse(list.devices.begin(),list.devices.end());
        follow.update(list,3500);follow.update(list,4100);
        check(list.selected==screen.id,"stable across enumeration order and multiple apps");
        list.devices[2].activity=Activity::signal;
        follow.update(list,4200);follow.update(list,4600);
        check(list.selected==speakers.id,"prefer the default among simultaneous signals");
        check(!list.isolates_input(speakers.id),"playback preference does not prove the input is isolated");
        list.devices[2].activity=Activity::muted;
        list.devices[0].activity=Activity::idle;
        follow.update(list,4800);
        check(list.selected==phones.id,"muted primary cannot mask another output");
        list.devices.pop_back();
        follow.update(list,4810);
        check(list.selected==buds.id,"unplugged monitor is discarded immediately");
        list.devices[1].activity=Activity::idle;
        list.primary=screen.id;
        follow.update(list,4820);
        check(list.selected==screen.id,"Windows default changed");
        list.devices.clear();list.primary.clear();follow.update(list,4830);
        check(list.selected.empty(),"no stale selection after disconnect");
        list.devices={phones,phones};list.devices[1].id=L"second";
        list.devices[1].activity=Activity::signal;
        follow.update(list,5000);
        check(list.selected==L"second"&&list.find(L"second")==&list.devices[1],"duplicate names do not collide");
        list.partial=true;
        check(summary(list).find(L"no respondió")!=std::wstring::npos,"show partial discovery");
        check(summary(list).find(L"second")==std::wstring::npos,"do not expose device IDs");
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}

#include <ljeq/update_channel.hpp>
#include <stdexcept>

namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
}
int main(){
    using namespace ljeq;
    constexpr std::string_view header="LJEQ-WINDOWS-1\n";
    const auto release=parse_channel("LJEQ-WINDOWS-1\r\n0.10.0\r\nAudio de Windows y perfiles.\r\n");
    check(release&&release->version=="0.10.0"&&release->notes=="Audio de Windows y perfiles.","decode channel");
    unsigned probes=0;
    const auto probe=[&](const auto& archive){
        ++probes;check(archive=="LJ-EQ-Studio-0.10.0-x64.zip","versioned archive path");return true;
    };
    check(check_release(*release,"0.9.9",probe)==UpdateStatus::available&&probes==1,"newer and ready");
    check(check_release(*release,"0.10.0",probe)==UpdateStatus::current&&probes==1,"already installed");
    check(check_release(*release,"1.0.0",probe)==UpdateStatus::current&&probes==1,"no downgrade");
    check(check_release(*release,"invalid",probe)==UpdateStatus::unavailable&&probes==1,"unknown installed version");
    auto malformed=*release;
    malformed.version="../unexpected";
    check(check_release(malformed,"0.9.9",probe)==UpdateStatus::unavailable&&probes==1,"invalid remote path never probed");
    malformed.version="0.9.9";
    check(check_release(malformed,"0.9.9",probe)==UpdateStatus::unavailable&&probes==1,"inconsistent remote version never probed");
    malformed=*release;
    malformed.number={0,9,0};
    check(check_release(malformed,"0.9.9",probe)==UpdateStatus::unavailable&&probes==1,"inconsistent numeric version rejected");
    check(check_release(*release,"0.6.0",[](const auto&){return false;})==UpdateStatus::unavailable,"missing archive");
    for(auto bad:{"0.06.0","-1.0.0","v1.0.0","1.0","1.0.0.1","1.0.100000","1.0.65536","https://example.org","1.0.0/elsewhere"})
        check(!parse_channel(std::string(header)+bad+"\nNotes\n"),"invalid version");
    for(auto content:{"other\n0.7.0\nNotes","LJEQ-WINDOWS-1\n0.7.0\n","LJEQ-WINDOWS-1\n0.7.0\nNotes\nextra","LJEQ-WINDOWS-1\n0.7.0\nBad\tnotes"})
        check(!parse_channel(content),"invalid channel");
    check(!parse_channel(std::string(header)+"0.7.0\n"+std::string(501,'x')),"bounded notes");
    check(!parse_channel(std::string(2049,'x')),"bounded response");
    const std::string hash(64,'a');
    const std::string v2="LJEQ-WINDOWS-2\n0.10.1\nInstaller release\n";
    const auto setup=parse_channel(v2+hash+"\n");
    check(setup&&setup->package==WindowsPackage::signed_installer&&setup->sha256==hash,"installer manifest");
    check(check_release(*setup,"0.10.0",[](const auto& name){return name=="LJ-EQ-Studio-0.10.1-x64-Setup.exe";})==UpdateStatus::available,"installer package path");
    check(!parse_channel(v2)&&!parse_channel(v2+std::string(64,'g'))&&!parse_channel(v2+hash+"\nextra"),"reject invalid digest or trailing data");
    auto tampered=*setup;tampered.sha256.clear();
    check(check_release(tampered,"0.10.0",[](const auto&){throw std::runtime_error("invalid installer probed");return true;})==UpdateStatus::unavailable,"revalidate installer digest");
}

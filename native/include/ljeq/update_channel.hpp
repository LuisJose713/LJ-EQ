#pragma once
#include <array>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>

namespace ljeq {
using ReleaseVersion=std::array<unsigned,3>;
inline std::optional<ReleaseVersion> release_version(std::string_view text) noexcept {
    ReleaseVersion version{};
    for(std::size_t i=0;i<version.size();++i){
        const auto end=text.find('.');
        if((end==text.npos)!=(i+1==version.size()))return {};
        const auto part=text.substr(0,end);
        if(part.empty()||part.size()>5||(part.size()>1&&part.front()=='0'))return {};
        const auto [p,ec]=std::from_chars(part.data(),part.data()+part.size(),version[i]);
        if(ec!=std::errc{}||p!=part.data()+part.size()||version[i]>65535)return {};
        if(end!=text.npos)text.remove_prefix(end+1);
    }
    return version;
}
enum class WindowsPackage { portable_zip, signed_installer };
struct WindowsRelease {ReleaseVersion number;std::string version,notes;WindowsPackage package=WindowsPackage::portable_zip;std::string sha256;};
inline bool valid_sha256(std::string_view s) noexcept {
    if(s.size()!=64)return false;
    for(char c:s)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    return true;
}
inline std::optional<WindowsRelease> parse_channel(std::string_view body){
    if(body.size()>2048||body.find('\0')!=body.npos)return {};
    const auto line=[&](){
        const auto end=body.find('\n');
        auto text=body.substr(0,end);body.remove_prefix(end==body.npos?body.size():end+1);
        if(text.ends_with('\r'))text.remove_suffix(1);
        return text;
    };
    const auto header=line();
    if(header!="LJEQ-WINDOWS-1"&&header!="LJEQ-WINDOWS-2")return {};
    const bool installer=header=="LJEQ-WINDOWS-2";
    const auto text=line();const auto version=release_version(text);const auto notes=line();
    const auto digest=installer?line():std::string_view{};
    if(!version||notes.empty()||notes.size()>500||!body.empty()||(installer&&!valid_sha256(digest)))return {};
    for(unsigned char c:notes)if(c<32||c==127)return {};
    return WindowsRelease{*version,std::string(text),std::string(notes),installer?WindowsPackage::signed_installer:WindowsPackage::portable_zip,std::string(digest)};
}
inline std::string windows_zip(const WindowsRelease& release){
    return "LJ-EQ-Studio-"+release.version+"-x64.zip";
}
inline std::string windows_package(const WindowsRelease& release){
    if(release.package==WindowsPackage::signed_installer)return "LJ-EQ-Studio-"+release.version+"-x64-Setup.exe";
    return windows_zip(release);
}
enum class UpdateStatus { current, available, unavailable };
template<class ArchiveExists>
UpdateStatus check_release(const WindowsRelease& release, std::string_view installed, ArchiveExists&& archive_exists){
    const auto local=release_version(installed);
    const auto remote=release_version(release.version);
    // Revalidate at the network boundary even if a caller constructs a
    // WindowsRelease directly. An inconsistent version must not produce
    // an archive path or trigger a network request.
    if(!local||!remote||*remote!=release.number)return UpdateStatus::unavailable;
    if(release.package==WindowsPackage::signed_installer&&!valid_sha256(release.sha256))return UpdateStatus::unavailable;
    if(release.package!=WindowsPackage::signed_installer&&release.package!=WindowsPackage::portable_zip)return UpdateStatus::unavailable;
    if(release.number<=*local)return UpdateStatus::current;
    return archive_exists(windows_package(release))?UpdateStatus::available:UpdateStatus::unavailable;
}
}

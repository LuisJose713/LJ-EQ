#pragma once
#include "build_version.hpp"
#include <windows.h>
#include <winhttp.h>
#include <atomic>
#include <memory>
#include <thread>
#include <ljeq/update_channel.hpp>

namespace studio_ui {
inline constexpr wchar_t channel_host[]=L"raw.githubusercontent.com";
inline constexpr wchar_t channel_dir[]=L"/LuisJose713/LJ-EQ/main/downloads/windows/";
inline std::wstring utf8_text(std::string_view text){
    if(text.empty())return {};
    const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),nullptr,0);
    if(n<=0)return {};
    std::wstring result(n,L'\0');
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),result.data(),n);
    return result;
}
inline std::wstring download_url(const ljeq::WindowsRelease& release){
    return std::wstring(L"https://")+channel_host+channel_dir+utf8_text(ljeq::windows_package(release));
}
struct InternetCloser {void operator()(void* h)const{WinHttpCloseHandle(h);}};
using Internet=std::unique_ptr<void,InternetCloser>;
inline bool request_update(HINTERNET connection,const wchar_t* method,const std::wstring& path,std::string* body){
    Internet req(WinHttpOpenRequest(connection,method,path.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
    DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if(!req||!WinHttpSetOption(req.get(),WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy))||
       !WinHttpSendRequest(req.get(),L"Cache-Control: no-cache\r\n",DWORD(-1),nullptr,0,0,0)||!WinHttpReceiveResponse(req.get(),nullptr))return false;
    DWORD status=0,size=sizeof(status);
    if(!WinHttpQueryHeaders(req.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX)||status!=200)return false;
    if(!body)return true;
    char chunk[512];
    for(;;){
        DWORD n=0;if(!WinHttpReadData(req.get(),chunk,sizeof(chunk),&n)||body->size()+n>2048)return false;
        if(!n)return true;
        body->append(chunk,n);
    }
}
class UpdateCheck {
public:
    enum class State { idle,checking,current,available,offline,channel_behind,invalid_channel,archive_missing };
private:
    struct Result {std::atomic<State> state{State::checking};ljeq::WindowsRelease release{};};
    std::shared_ptr<Result> result;
    static void check(Result& r){
        Internet session(WinHttpOpen(L"LJ-EQ Studio/" LJEQ_VERSION_W,WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
        if(!session||!WinHttpSetTimeouts(session.get(),3000,3000,3000,4000))return;
        Internet connection(WinHttpConnect(session.get(),channel_host,INTERNET_DEFAULT_HTTPS_PORT,0));
        std::string body;
        if(!connection||!request_update(connection.get(),L"GET",std::wstring(channel_dir)+L"channel.txt",&body))return;
        auto release=ljeq::parse_channel(body);
        if(!release||utf8_text(release->notes).empty()){r.state.store(State::invalid_channel,std::memory_order_release);return;}
        r.release=*release;
        const auto installed=ljeq::release_version(LJEQ_VERSION);
        if(!installed){r.state.store(State::invalid_channel,std::memory_order_release);return;}
        if(release->number<*installed){r.state.store(State::channel_behind,std::memory_order_release);return;}
        const auto decision=ljeq::check_release(*release,LJEQ_VERSION,[&](const std::string& archive){
            return request_update(connection.get(),L"HEAD",std::wstring(channel_dir)+utf8_text(archive),nullptr);
        });
        if(decision==ljeq::UpdateStatus::available){
            r.release=std::move(*release);
            r.state.store(State::available,std::memory_order_release);
        }else if(decision==ljeq::UpdateStatus::current)r.state.store(State::current,std::memory_order_release);
        else r.state.store(State::archive_missing,std::memory_order_release);
    }
public:
    State state()const{return result?result->state.load(std::memory_order_acquire):State::idle;}
    const ljeq::WindowsRelease* available()const{return state()==State::available?&result->release:nullptr;}
    std::string published_version()const{
        const auto s=state();
        return s==State::current||s==State::available||s==State::channel_behind||s==State::archive_missing?result->release.version:std::string{};
    }
    void start(){
        if(state()==State::checking)return;
        auto next=std::make_shared<Result>();result=next;
        // The worker owns its result. Closing Studio never waits on DNS or a proxy.
        try{std::thread([next]{
            try{check(*next);}catch(...){}
            auto checking=State::checking;
            next->state.compare_exchange_strong(checking,State::offline);
        }).detach();}catch(...){next->state.store(State::offline);}
    }
};
}

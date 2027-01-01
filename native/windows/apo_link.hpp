#pragma once
#include "profile_dialog.hpp"
#include "linear_phase_file.hpp"
#include <ljeq/system_profile.hpp>
#include <functional>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace studio_ui {
class ApoLink {
public:
    enum class WriteState { idle, pending, applied, failed };
    struct Publication {
        std::string profile,impulse;
        Publication(std::string text,std::string wav={}):profile(std::move(text)),impulse(std::move(wav)){}
    };
    // Session-only counters; snapshots are coherent under the existing writer mutex.
    // File publication/readback is not evidence of physical DSP processing.
    struct Diagnostics {
        unsigned long long submitted=0,coalesced=0,rewrites=0,verified_only=0,unsuccessful_cycles=0;
        unsigned long long quick_retries=0,notification_failures=0,last_rewrite_ms=0,max_rewrite_ms=0;
        unsigned long long notifications=0;
        // Subset of unsuccessful cycles: a newer pending edit superseded
        // an unsuccessful attempt during the bounded retry wait.
        unsigned long long superseded_retry_cycles=0;
        unsigned long long terminal_write_cycles() const noexcept {
            return unsuccessful_cycles-superseded_retry_cycles;
        }
    };
private:
    std::filesystem::path directory;
    bool linked_=false,pre_hook_=false,legacy_hook_=false,missing_profile_=false;
    mutable std::mutex mutex;
    std::condition_variable changed;
    std::thread writer;
    bool closing=false,urgent=false,writing=false;
    WriteState result=WriteState::idle;
    // Render the most recent edit on the writer. Recheck FX admission on
    // this thread immediately before each replace, including transient retries.
    using Render=std::function<Publication()>;
    using Guard=std::function<bool()>;
    Render pending;
    Guard pending_guard;
    std::string published;
    bool notify_again=false;
    std::chrono::steady_clock::time_point queued_at{};
    unsigned long long last_store_ms_=0;
    unsigned last_store_retries_=0;
    unsigned long long notifications_=0;
    Diagnostics diagnostics_{};
    // Bound config reloads while dragging; these are publication intervals,
    // not an audio-engine latency guarantee.
    static constexpr auto write_interval=std::chrono::milliseconds(40);
    static constexpr auto renotify_interval=std::chrono::milliseconds(100);
    static constexpr auto transient_retry_interval=std::chrono::milliseconds(25);
    static constexpr unsigned transient_retry_limit=3;
    static constexpr char filename[]="LJ-EQ-Studio.txt";
    static constexpr std::string_view legacy_hook="\r\n# LJ-EQ Studio output\r\nDevice: all\r\nStage: post-mix\r\nInclude: LJ-EQ-Studio.txt\r\n";
    static constexpr std::string_view hook="\r\n# LJ-EQ Studio output\r\nDevice: all\r\nStage: pre-mix post-mix\r\nInclude: LJ-EQ-Studio.txt\r\n";
    static constexpr std::string_view extra_pre_hook="\r\n# LJ-EQ Studio pre-mix compatibility\r\nDevice: all\r\nStage: pre-mix\r\nInclude: LJ-EQ-Studio.txt\r\n";
    static constexpr DWORD max_config=1024*1024;
    static std::filesystem::path config_directory(){
        wchar_t path[32768]{};DWORD bytes=sizeof(path);
        if(RegGetValueW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\EqualizerAPO",L"ConfigPath",RRF_RT_REG_SZ|RRF_SUBKEY_WOW6464KEY,nullptr,path,&bytes)==ERROR_SUCCESS&&*path)return path;
        PWSTR root=nullptr;
        if(FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFiles,0,nullptr,&root)))return {};
        auto result=std::filesystem::path(root)/L"EqualizerAPO"/L"config";CoTaskMemFree(root);
        return result;
    }
    static bool read_handle(HANDLE h,std::string& text){
        LARGE_INTEGER size{};if(!GetFileSizeEx(h,&size)||size.QuadPart<0||size.QuadPart>max_config)return false;
        text.resize(static_cast<std::size_t>(size.QuadPart));DWORD n=0;
        return ReadFile(h,text.data(),static_cast<DWORD>(text.size()),&n,nullptr)&&n==text.size()&&
            text.find('\0')==std::string::npos&&!text.starts_with("\xff\xfe")&&!text.starts_with("\xfe\xff");
    }
    static bool read_regular(const std::filesystem::path& path,std::string& text){
        const auto h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
            nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(h==INVALID_HANDLE_VALUE)return false;
        BY_HANDLE_FILE_INFORMATION info{};
        const bool ok=GetFileType(h)==FILE_TYPE_DISK&&GetFileInformationByHandle(h,&info)&&
            !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&read_handle(h,text);
        CloseHandle(h);return ok;
    }
    bool owned() const {
        std::string text;
        return read_regular(directory/filename,text)&&text.starts_with(ljeq::system_profile_header);
    }
    static unsigned includes_profile(const std::string& text){
        unsigned count=0;
        std::istringstream lines(text);std::string line;
        while(std::getline(lines,line)){
            std::transform(line.begin(),line.end(),line.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
            std::string_view value=line;
            if(value.starts_with("\xef\xbb\xbf"))value.remove_prefix(3);
            const auto colon=value.find(':');
            if(colon==value.npos)continue;
            const auto trim=[](std::string_view part){
                const auto first=part.find_first_not_of(" \t\r");
                return first==part.npos?std::string_view{}:part.substr(first,part.find_last_not_of(" \t\r")-first+1);
            };
            if(trim(value.substr(0,colon))!="include")continue;
            auto path=trim(value.substr(colon+1));
            if(path=="lj-eq-studio.txt")++count;
            else if(path.find("lj-eq-studio.txt")!=path.npos)return 3; // ambiguous custom path
        }
        return count;
    }
    // The only valid two-include configuration is Studio's older split
    // pre/post hook. Both includes then select disjoint processing stages.
    static bool unambiguous(const std::string& text){
        const auto count=includes_profile(text);
        return count<=1||(count==2&&text.find(legacy_hook)!=text.npos&&text.find(extra_pre_hook)!=text.npos);
    }
    bool verify_profile(const std::string& expected) const {
        std::string actual;
        return read_regular(directory/filename,actual)&&actual==expected;
    }
    bool notify_profile() const {
        const auto h=CreateFileW((directory/filename).c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(h==INVALID_HANDLE_VALUE)return false;
        FILETIME now{};GetSystemTimeAsFileTime(&now);
        const bool ok=SetFileTime(h,nullptr,nullptr,&now)!=FALSE;CloseHandle(h);return ok;
    }
    void write_changes(){
        using Clock=std::chrono::steady_clock;
        auto next_write=Clock::now(),notify_due=Clock::time_point::max();
        std::unique_lock lock(mutex);
        for(;;){
            changed.wait(lock,[&]{return closing||bool(pending)||notify_again;});
            // Drain the last edit on shutdown; ordinary notifications are
            // redundant once the application is closing.
            if(closing&&!pending)break;
            const auto now=Clock::now();
            // A config watcher may consume the temporary-file event before
            // the atomic rename. Do not postpone the fallback notification
            // indefinitely while a drag continuously supplies new edits.
            if(!closing&&notify_again&&now>=notify_due){
                notify_again=false;
                lock.unlock();bool notified=false;
                try{notified=notify_profile();}catch(...){}
                lock.lock();
                if(notified)++notifications_;
                else ++diagnostics_.notification_failures;
                continue;
            }
            if(!closing&&(!pending||(!urgent&&now<next_write))){
                const auto write_due=!pending?Clock::time_point::max():next_write;
                const auto wake=std::min(write_due,notify_again?notify_due:Clock::time_point::max());
                changed.wait_until(lock,wake);
                continue;
            }
            // Closing wakes the throttle early so the newest pending edit is written.
            Render render;render.swap(pending);
            Guard guard;guard.swap(pending_guard);
            std::string data;
            const auto submitted_at=queued_at;
            urgent=false;writing=true;
            lock.unlock();
            bool ok=false,rewritten=false,superseded_retry=false;
            unsigned retries=0;
            try{
                auto proposal=render();
                data=std::move(proposal.profile);
                const auto allowed=[&]{
                    if(!data.starts_with(ljeq::system_profile_header))return false;
                    if(!guard)return true;
                    std::string root;
                    return read_regular(directory/L"config.txt",root)&&includes_profile(root)&&
                        unambiguous(root)&&guard();
                };
                if(!proposal.impulse.empty()){
                    std::string previous;
                    if(!guard||!allowed()||!read_regular(directory/filename,previous)||
                       !previous.starts_with(ljeq::system_profile_header)||
                       !linear_file::stage(directory,previous,data,proposal.impulse))data.clear();
                }
                bool unchanged;
                {std::lock_guard check(mutex);unchanged=data==published;}
                ok=unchanged&&allowed()&&verify_profile(data);
                while(!ok){
                    // A temporary reader/antivirus can block the atomic rename.
                    // Never wait for the seconds-scale recovery budget for
                    // a brief contention; ownership is checked on each attempt.
                    if(!owned()||!allowed())break;
                    rewritten=true;
                    ok=save_profile(directory/filename,data)&&verify_profile(data);
                    if(ok||retries==transient_retry_limit)break;
                    lock.lock();
                    const bool superseded=changed.wait_for(lock,transient_retry_interval,
                        [&]{return closing||bool(pending);});
                    lock.unlock();
                    if(superseded){
                        // Only a newer edit is supersession. Closing by
                        // itself is still an unsuccessful publication.
                        lock.lock();superseded_retry=bool(pending);lock.unlock();
                        break;
                    }
                    ++retries;
                }
            }catch(...){ok=false;}
            lock.lock();
            last_store_retries_=retries;
            diagnostics_.quick_retries+=retries;
            if(ok){
                published=std::move(data);
                if(rewritten&&!notify_again){notify_again=true;notify_due=Clock::now()+renotify_interval;}
                last_store_ms_=static_cast<unsigned long long>(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-submitted_at).count());
                if(rewritten){
                    ++diagnostics_.rewrites;
                    diagnostics_.last_rewrite_ms=last_store_ms_;
                    diagnostics_.max_rewrite_ms=std::max(diagnostics_.max_rewrite_ms,last_store_ms_);
                }else ++diagnostics_.verified_only;
            }else{
                published.clear();++diagnostics_.unsuccessful_cycles;
                if(superseded_retry)++diagnostics_.superseded_retry_cycles;
            }
            writing=false;
            if(!pending)result=ok?WriteState::applied:WriteState::failed;
            next_write=Clock::now()+write_interval;
            changed.notify_all();
        }
    }
    void enqueue(Render render,bool priority,Guard guard={}){
        std::lock_guard lock(mutex);
        if(!writer.joinable()){
            try{writer=std::thread([this]{write_changes();});}
            catch(const std::system_error&){result=WriteState::failed;return;}
        }
        ++diagnostics_.submitted;
        if(pending)++diagnostics_.coalesced;
        pending=std::move(render);pending_guard=std::move(guard);queued_at=std::chrono::steady_clock::now();urgent=urgent||priority;result=WriteState::pending;
        changed.notify_one();
    }
public:
    ApoLink()=default;
    explicit ApoLink(std::filesystem::path path):directory(std::move(path)){}
    ~ApoLink(){
        {std::lock_guard lock(mutex);closing=true;}
        changed.notify_all();
        if(writer.joinable())writer.join();
    }
    // Distinguish an absent hook from an unreadable or conflicting one.
    bool discover(){
        linked_=false;pre_hook_=false;legacy_hook_=false;missing_profile_=false;
        if(directory.empty())directory=config_directory();
        if(directory.empty()||!directory.is_absolute())return false;
        const auto attr=GetFileAttributesW(directory.c_str());
        if(attr==INVALID_FILE_ATTRIBUTES)return GetLastError()==ERROR_PATH_NOT_FOUND||GetLastError()==ERROR_FILE_NOT_FOUND;
        if(!(attr&FILE_ATTRIBUTE_DIRECTORY)||(attr&FILE_ATTRIBUTE_REPARSE_POINT))return false;
        std::string text;
        const auto config=directory/L"config.txt";
        if(!read_regular(config,text)){
            if(GetFileAttributesW(config.c_str())!=INVALID_FILE_ATTRIBUTES)return false;
            const auto error=GetLastError();
            return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND;
        }
        if(!unambiguous(text))return false;
        const bool included=includes_profile(text)!=0;
        linked_=included&&owned();
        legacy_hook_=text.find(legacy_hook)!=text.npos;
        pre_hook_=text.find(hook)!=text.npos||text.find(extra_pre_hook)!=text.npos;
        missing_profile_=included&&!linked_&&(legacy_hook_||pre_hook_)&&
            GetFileAttributesW((directory/filename).c_str())==INVALID_FILE_ATTRIBUTES&&GetLastError()==ERROR_FILE_NOT_FOUND;
        return !included||linked_;
    }
    // A prior Studio include is sufficient to recreate its *missing* file.
    // Never replace an unknown profile, or restore an include the user removed.
    bool recover_previous_link(){
        if(discover())return true;
        return missing_profile_&&save_profile(directory/filename,ljeq::system_profile_header,false)&&discover();
    }
    // Never create a link during handoff. Drain queued edits and confirm only
    // our managed file. The endpoint scan separately enforces effect isolation.
    bool prepare_native_handoff(){
        if(!discover())return false;
        if(!linked_)return state()!=WriteState::pending;
        std::string profile;
        if(!read_regular(directory/filename,profile)||!profile.starts_with(ljeq::system_profile_header))return false;
        if(!neutral())return false;
        return read_regular(directory/filename,profile)&&profile==ljeq::system_profile_header;
    }
    // A comment in the managed file survives an abnormal exit. Its contents
    // are never executed or copied into the replacement profile.
    static constexpr std::string_view monitor_marker="# LJ-EQ Studio temporary listening v1\r\n";
    bool interrupted_monitoring()const {
        std::string previous;
        return linked_&&read_regular(directory/filename,previous)&&
            previous.starts_with(ljeq::system_profile_header)&&previous.ends_with(monitor_marker);
    }
    bool installed()const {std::error_code ec;return !directory.empty()&&std::filesystem::is_regular_file(directory/L"config.txt",ec);}
    const std::filesystem::path& config_path()const noexcept{return directory;}
    bool linked()const noexcept{return linked_;}
    bool needs_pre_mix_upgrade()const noexcept{return linked_&&legacy_hook_&&!pre_hook_;}
    bool supports_pre_mix()const noexcept{return linked_&&pre_hook_;}
    // Append once under an exclusive writer handle. No driver or endpoint changes.
    bool connect(){
        if(!discover()||!installed())return false;
        const auto profile=directory/filename;
        const std::string neutral(ljeq::system_profile_header);
        const auto created=CreateFileW(profile.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(created!=INVALID_HANDLE_VALUE){
            DWORD n=0;const bool ok=WriteFile(created,neutral.data(),static_cast<DWORD>(neutral.size()),&n,nullptr)&&n==neutral.size()&&FlushFileBuffers(created);
            CloseHandle(created);if(!ok){DeleteFileW(profile.c_str());return false;}
        }else if(!owned())return false;
        const auto file=CreateFileW((directory/L"config.txt").c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;
        BY_HANDLE_FILE_INFORMATION info{};
        std::string text;
        bool ok=GetFileInformationByHandle(file,&info)&&info.nNumberOfLinks==1&&
            !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&
            read_handle(file,text)&&unambiguous(text);
        const bool existing=ok&&includes_profile(text);
        const bool has_pre=ok&&(text.find(hook)!=text.npos||text.find(extra_pre_hook)!=text.npos);
        const bool legacy=ok&&text.find(legacy_hook)!=text.npos;
        const auto addition=!existing?hook:legacy&&!has_pre?extra_pre_hook:std::string_view{};
        if(ok&&text.size()+addition.size()>max_config)ok=false;
        if(ok&&!addition.empty()){
            // Do not overwrite another backup. Save the exact original
            // before appending, including when upgrading a legacy hook.
            if(!text.empty()){
                const auto backup=directory/(legacy?L"config.LJ-EQ-before-upgrade.bak":L"config.LJ-EQ-before-link.bak");
                std::string copy;
                if(!read_regular(backup,copy)){
                    if(!save_profile(backup,text,false)||!read_regular(backup,copy)){
                        CloseHandle(file);return false;
                    }
                }
                if(copy!=text){CloseHandle(file);return false;}
            }
            LARGE_INTEGER original{};original.QuadPart=text.size();DWORD n=0;
            ok=WriteFile(file,addition.data(),static_cast<DWORD>(addition.size()),&n,nullptr)&&n==addition.size()&&FlushFileBuffers(file);
            if(!ok&&SetFilePointerEx(file,original,nullptr,FILE_BEGIN))SetEndOfFile(file);
        }
        CloseHandle(file);linked_=ok||(existing&&owned());pre_hook_=has_pre||(ok&&!addition.empty());legacy_hook_=legacy;
        if(ok){std::lock_guard lock(mutex);published.clear();}
        return ok;
    }
    // Only after consent in the audio route dialog. Discovery never repairs
    // a hook removed by the user or upgrades a legacy configuration.
    bool connect_existing(){
        if(!recover_previous_link())return false;
        if(linked_&&!needs_pre_mix_upgrade())return true;
        if(installed()){connect();discover();}
        return linked_&&!needs_pre_mix_upgrade();
    }
    void publish(std::string data,bool priority=false){
        if(!linked_||data.empty())return;
        enqueue([data=std::move(data)]{return data;},priority);
    }
    void publish_guarded(Render render,Guard guard){
        if(linked_&&render&&guard)enqueue(std::move(render),false,std::move(guard));
    }
    WriteState state(){std::lock_guard lock(mutex);return result;}
    bool linear_active()const{
        std::lock_guard lock(mutex);
        return result==WriteState::applied&&published.find(linear_file::marker)!=published.npos;
    }
    unsigned long long last_store_ms(){std::lock_guard lock(mutex);return last_store_ms_;}
    unsigned last_store_retries(){std::lock_guard lock(mutex);return last_store_retries_;}
    unsigned long long notifications(){std::lock_guard lock(mutex);return notifications_;}
    Diagnostics diagnostics(){std::lock_guard lock(mutex);auto snapshot=diagnostics_;snapshot.notifications=notifications_;return snapshot;}
    bool wait_applied(std::chrono::milliseconds timeout){
        std::unique_lock lock(mutex);
        const bool finished=changed.wait_for(lock,timeout,[&]{return result!=WriteState::pending;});
        return finished&&result==WriteState::applied;
    }
    bool neutral(){
        if(!linked_)return true;
        publish(std::string(ljeq::system_profile_header),true);
        return wait_applied(std::chrono::seconds(3));
    }
};
}

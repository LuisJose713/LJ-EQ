#pragma once
#include "profile_dialog.hpp"
#include <ljeq/system_profile.hpp>
#include <ljeq/apo_factory_defaults.hpp>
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
    bool linked_=false,pre_hook_=false,legacy_hook_=false,factory_defaults_=false;
    std::mutex mutex;
    std::condition_variable changed;
    std::thread writer;
    bool closing=false,urgent=false,writing=false;
    WriteState result=WriteState::idle;
    std::string pending,published;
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
        std::ifstream file(directory/filename,std::ios::binary);
        std::string header(ljeq::system_profile_header.size(),'\0');
        return file.read(header.data(),static_cast<std::streamsize>(header.size()))&&header==ljeq::system_profile_header;
    }
    static bool includes_profile(const std::string& text){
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
            if(trim(value.substr(0,colon))=="include"&&trim(value.substr(colon+1))=="lj-eq-studio.txt")return true;
        }
        return false;
    }
    bool verify_profile(const std::string& expected) const {
        const auto h=CreateFileW((directory/filename).c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
        if(h==INVALID_HANDLE_VALUE)return false;
        std::string actual;const bool ok=read_handle(h,actual);CloseHandle(h);
        return ok&&actual==expected;
    }
    bool notify_profile() const {
        const auto h=CreateFileW((directory/filename).c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
        if(h==INVALID_HANDLE_VALUE)return false;
        FILETIME now{};GetSystemTimeAsFileTime(&now);
        const bool ok=SetFileTime(h,nullptr,nullptr,&now)!=FALSE;CloseHandle(h);return ok;
    }
    void write_changes(){
        using Clock=std::chrono::steady_clock;
        auto next_write=Clock::now(),notify_due=Clock::time_point::max();
        std::unique_lock lock(mutex);
        for(;;){
            changed.wait(lock,[&]{return closing||!pending.empty()||notify_again;});
            // Drain the last edit on shutdown; ordinary notifications are
            // redundant once the application is closing.
            if(closing&&pending.empty())break;
            const auto now=Clock::now();
            // A config watcher may consume the temporary-file event before
            // the atomic rename. Do not postpone the fallback notification
            // indefinitely while a drag continuously supplies new edits.
            if(!closing&&notify_again&&now>=notify_due){
                notify_again=false;
                lock.unlock();const bool notified=notify_profile();lock.lock();
                if(notified)++notifications_;
                else ++diagnostics_.notification_failures;
                continue;
            }
            if(!closing&&(pending.empty()||(!urgent&&now<next_write))){
                const auto write_due=pending.empty()?Clock::time_point::max():next_write;
                const auto wake=std::min(write_due,notify_again?notify_due:Clock::time_point::max());
                changed.wait_until(lock,wake);
                continue;
            }
            // Closing wakes the throttle early so the newest pending edit is written.
            std::string data;
            data.swap(pending);
            const auto submitted_at=queued_at;
            urgent=false;writing=true;
            const bool same=data==published;
            lock.unlock();
            bool ok=false,rewritten=false,superseded_retry=false;
            unsigned retries=0;
            try{
                ok=same&&verify_profile(data);
                while(!ok){
                    // A temporary reader/antivirus can block the atomic rename.
                    // Never wait for the seconds-scale recovery budget for
                    // a brief contention; ownership is checked on each attempt.
                    if(!owned())break;
                    rewritten=true;
                    ok=save_profile(directory/filename,data)&&verify_profile(data);
                    if(ok||retries==transient_retry_limit)break;
                    lock.lock();
                    const bool superseded=changed.wait_for(lock,transient_retry_interval,
                        [&]{return closing||!pending.empty();});
                    lock.unlock();
                    if(superseded){
                        // Only a newer edit is supersession. Closing by
                        // itself is still an unsuccessful publication.
                        lock.lock();superseded_retry=!pending.empty();lock.unlock();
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
            if(pending.empty())result=ok?WriteState::applied:WriteState::failed;
            next_write=Clock::now()+write_interval;
            changed.notify_all();
        }
    }
    void enqueue(std::string data,bool priority){
        std::lock_guard lock(mutex);
        if(!writer.joinable()){
            try{writer=std::thread([this]{write_changes();});}
            catch(const std::system_error&){result=WriteState::failed;return;}
        }
        ++diagnostics_.submitted;
        if(!pending.empty())++diagnostics_.coalesced;
        pending=std::move(data);queued_at=std::chrono::steady_clock::now();urgent=urgent||priority;result=WriteState::pending;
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
        linked_=false;pre_hook_=false;legacy_hook_=false;factory_defaults_=false;
        if(directory.empty())directory=config_directory();
        if(directory.empty())return false;
        const auto file=CreateFileW((directory/L"config.txt").c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
        if(file==INVALID_HANDLE_VALUE){
            const auto error=GetLastError();
            return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND;
        }
        std::string text;const bool ok=read_handle(file,text);CloseHandle(file);
        if(ok){
            const bool included=includes_profile(text);
            linked_=included&&owned();legacy_hook_=text.find(legacy_hook)!=text.npos;
            pre_hook_=text.find(hook)!=text.npos||text.find(extra_pre_hook)!=text.npos;
            std::string example;
            factory_defaults_=read_regular(directory/L"example.txt",example)&&ljeq::apo_factory::stock_configuration(text,example);
            return !included||linked_;
        }
        return false;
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
    bool installed()const {std::error_code ec;return !directory.empty()&&std::filesystem::is_regular_file(directory/L"config.txt",ec);}
    const std::filesystem::path& config_path()const noexcept{return directory;}
    bool linked()const noexcept{return linked_;}
    bool needs_pre_mix_upgrade()const noexcept{return linked_&&legacy_hook_&&!pre_hook_;}
    bool supports_pre_mix()const noexcept{return linked_&&pre_hook_;}
    bool factory_defaults()const noexcept{return factory_defaults_;}
    // Explicit consent only: removing stock attenuation can increase volume.
    // Lock both inputs against writers, retain a no-overwrite backup and
    // atomically replace only an exact stock root. Never edit example.txt.
    bool neutralize_factory(){
        if(directory.empty())return false;
        const auto root=directory/L"config.txt",example_path=directory/L"example.txt";
        const auto backup=directory/L"config.LJ-EQ-factory-original.txt";
        struct Handle{HANDLE h;~Handle(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}};
        Handle root_file{CreateFileW(root.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
            nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
        Handle example_file{CreateFileW(example_path.c_str(),GENERIC_READ,FILE_SHARE_READ,
            nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
        const auto regular=[](HANDLE h){
            BY_HANDLE_FILE_INFORMATION info{};
            return h!=INVALID_HANDLE_VALUE&&GetFileType(h)==FILE_TYPE_DISK&&GetFileInformationByHandle(h,&info)&&
                !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
        };
        std::string original,example;
        if(!regular(root_file.h)||!regular(example_file.h)||!read_handle(root_file.h,original)||
           !read_handle(example_file.h,example))return false;
        const auto replacement=ljeq::apo_factory::neutralized(original,example);
        if(!replacement)return false;
        std::string saved;
        if(!save_profile(backup,original,false)&&(!read_regular(backup,saved)||saved!=original))return false;
        // MoveFileExW with REPLACE_EXISTING can reject a destination with
        // an open handle even if that handle allows FILE_SHARE_DELETE.
        // Release our own root handle before the atomic replacement.
        // Keep the example locked and revalidate the root immediately before
        // saving. The pathname check is best-effort, not a filesystem CAS.
        if(!CloseHandle(root_file.h))return false;
        root_file.h=INVALID_HANDLE_VALUE;
        std::string current;
        if(!read_regular(root,current)||current!=original)return false;
        if(!save_profile(root,*replacement)||!read_regular(root,current)||current!=*replacement)return false;
        factory_defaults_=false;
        return true;
    }
    DWORD write_access(bool root)const {
        if(directory.empty())return ERROR_PATH_NOT_FOUND;
        const auto path=directory/(root?L"config.txt":L"LJ-EQ-Studio.txt");
        const auto h=CreateFileW(path.c_str(),FILE_WRITE_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
        if(h==INVALID_HANDLE_VALUE)return GetLastError();CloseHandle(h);return ERROR_SUCCESS;
    }
    // The official install location is separate from the editable config directory.
    std::filesystem::path selector_path()const {
        wchar_t path[32768]{};DWORD bytes=sizeof(path);
        std::filesystem::path root;
        if(RegGetValueW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\EqualizerAPO",L"InstallPath",RRF_RT_REG_SZ|RRF_SUBKEY_WOW6464KEY,nullptr,path,&bytes)==ERROR_SUCCESS&&*path)root=path;
        else {
            PWSTR program=nullptr;
            if(FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFiles,0,nullptr,&program)))return {};
            root=std::filesystem::path(program)/L"EqualizerAPO";CoTaskMemFree(program);
        }
        if(!root.is_absolute())return {};
        std::error_code ec;
        for(const auto* name:{L"DeviceSelector.exe",L"Configurator.exe"}){
            const auto exe=root/name;
            if(std::filesystem::is_regular_file(exe,ec)&&!ec)return exe;
            ec.clear();
        }
        return {};
    }
    // Append once under an exclusive writer handle. No driver or endpoint changes.
    bool connect(){
        if(!installed())return false;
        const auto profile=directory/filename;
        const std::string neutral(ljeq::system_profile_header);
        const auto created=CreateFileW(profile.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(created!=INVALID_HANDLE_VALUE){
            DWORD n=0;const bool ok=WriteFile(created,neutral.data(),static_cast<DWORD>(neutral.size()),&n,nullptr)&&n==neutral.size()&&FlushFileBuffers(created);
            CloseHandle(created);if(!ok){DeleteFileW(profile.c_str());return false;}
        }else if(!owned())return false;
        const auto file=CreateFileW((directory/L"config.txt").c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;
        std::string text;bool ok=read_handle(file,text);
        const bool existing=ok&&includes_profile(text);
        const bool has_pre=ok&&(text.find(hook)!=text.npos||text.find(extra_pre_hook)!=text.npos);
        const bool legacy=ok&&text.find(legacy_hook)!=text.npos;
        const auto addition=!existing?hook:legacy&&!has_pre?extra_pre_hook:std::string_view{};
        if(ok&&text.size()+addition.size()>max_config)ok=false;
        if(ok&&!addition.empty()){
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
        if(!discover())return false;
        if(linked_&&!needs_pre_mix_upgrade())return true;
        if(installed()){connect();discover();}
        return linked_&&!needs_pre_mix_upgrade();
    }
    void publish(std::string data,bool priority=false){
        if(!linked_||data.empty())return;
        enqueue(std::move(data),priority);
    }
    WriteState state(){std::lock_guard lock(mutex);return result;}
    unsigned long long last_store_ms(){std::lock_guard lock(mutex);return last_store_ms_;}
    unsigned last_store_retries(){std::lock_guard lock(mutex);return last_store_retries_;}
    unsigned long long notifications(){std::lock_guard lock(mutex);return notifications_;}
    Diagnostics diagnostics(){std::lock_guard lock(mutex);auto snapshot=diagnostics_;snapshot.notifications=notifications_;return snapshot;}
    bool neutral(){
        if(!linked_)return true;
        enqueue(std::string(ljeq::system_profile_header),true);
        std::unique_lock lock(mutex);
        const bool finished=changed.wait_for(lock,std::chrono::seconds(3),[&]{return result!=WriteState::pending;});
        return finished&&result==WriteState::applied;
    }
};
}

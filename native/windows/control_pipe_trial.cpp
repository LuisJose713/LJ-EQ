// Same-logon Windows control transport integration test. No system service, APO registration or network listener.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <sddl.h>
#include <bcrypt.h>
#include <ljeq/endpoint_control.hpp>
#include <ljeq/direct_effect.hpp>
#include <iostream>
#include <vector>
#include <string>
#include <cwchar>
#include <cstdlib>
#include <cerrno>
#include <cmath>
#include <numbers>
#include <array>
namespace {
struct Handle {
    HANDLE h=nullptr;
    explicit Handle(HANDLE v=nullptr):h(v){}
    ~Handle(){if(ok())CloseHandle(h);}
    Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;
    bool ok()const{return h&&h!=INVALID_HANDLE_VALUE;}
};
struct Local {
    void* p=nullptr;
    ~Local(){if(p)LocalFree(p);}
};
bool logon_sid(HANDLE token,std::vector<BYTE>& sid){
    DWORD n=0;
    GetTokenInformation(token,TokenLogonSid,nullptr,0,&n);
    if(!n||n>65536)return false;
    std::vector<BYTE> b(n);
    if(!GetTokenInformation(token,TokenLogonSid,b.data(),n,&n))return false;
    auto* groups=reinterpret_cast<TOKEN_GROUPS*>(b.data());
    if(groups->GroupCount!=1||!IsValidSid(groups->Groups[0].Sid))return false;
    auto s=groups->Groups[0].Sid;sid.resize(GetLengthSid(s));
    return CopySid(static_cast<DWORD>(sid.size()),sid.data(),s)!=FALSE;
}
bool current_sid(std::vector<BYTE>& sid){
    Handle token;
    return OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token.h)&&logon_sid(token.h,sid);
}
bool authorized_client(HANDLE pipe,std::vector<BYTE>& expected){
    // Call only after reading the client's message. No request is decoded/submitted until authorized.
    if(!ImpersonateNamedPipeClient(pipe))return false;
    Handle token;std::vector<BYTE> actual;
    bool ok=OpenThreadToken(GetCurrentThread(),TOKEN_QUERY,TRUE,&token.h)&&logon_sid(token.h,actual)&&EqualSid(expected.data(),actual.data());
    // Never continue executing with a client's token after a failed revert.
    if(!RevertToSelf())std::terminate();
    return ok;
}
struct Operation {
    Handle event{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
    OVERLAPPED ov{};
    Operation(){ov.hEvent=event.h;}
    bool complete(HANDLE pipe,BOOL immediate,DWORD error,DWORD timeout,DWORD& n){
        if(immediate)return true;
        if(error!=ERROR_IO_PENDING)return false;
        if(GetOverlappedResultEx(pipe,&ov,&n,timeout,FALSE))return true;
        CancelIoEx(pipe,&ov);
        // Keep OVERLAPPED and storage alive until cancellation/completion is observed.
        // The OS cancellation drain itself is not a guaranteed hard deadline.
        GetOverlappedResult(pipe,&ov,&n,TRUE);return false;
    }
};
bool connect(HANDLE pipe){
    Operation op;if(!op.event.ok())return false;
    BOOL ok=ConnectNamedPipe(pipe,&op.ov);DWORD error=ok?0:GetLastError(),n=0;
    return error==ERROR_PIPE_CONNECTED||op.complete(pipe,ok,error,30000,n);
}
bool transfer(HANDLE pipe,void* data,DWORD size,DWORD& n,bool writing){
    Operation op;if(!op.event.ok())return false;n=0;
    BOOL ok=writing?WriteFile(pipe,data,size,&n,&op.ov):ReadFile(pipe,data,size,&n,&op.ov);
    DWORD error=ok?0:GetLastError();
    return op.complete(pipe,ok,error,5000,n);
}
// Fixture only: never register or select an actual system endpoint.
constexpr std::u16string_view fixture_endpoint=u"{0.0.0.00000000}.{99887766-5544-3322-1100-AABBCCDDEEFF}";
const std::wstring prefix=L"\\\\.\\pipe\\LJEQ-control-trial-";
bool name_ok(const std::wstring& s){
    return s.size()==prefix.size()+32&&s.compare(0,prefix.size(),prefix)==0&&s.find_first_not_of(L"0123456789abcdef",prefix.size())==std::wstring::npos;
}
std::wstring random_name(){
    unsigned char nonce[16]{};
    if(BCryptGenRandom(nullptr,nonce,sizeof(nonce),BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)return {};
    std::wstring s=prefix;constexpr wchar_t hex[]=L"0123456789abcdef";
    for(auto b:nonce){s+=hex[b>>4];s+=hex[b&15];}return s;
}
struct Child {
    Handle process,thread;
    DWORD pid=0;
    bool start(const std::wstring& pipe){
        wchar_t exe[32768]{};
        const DWORD len=GetModuleFileNameW(nullptr,exe,static_cast<DWORD>(std::size(exe)));
        if(!len||len>=std::size(exe))return false;
        auto cmd=std::wstring(L"\"")+exe+L"\" client \""+pipe+L"\" "+std::to_wstring(GetCurrentProcessId());
        STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION info{};
        if(!CreateProcessW(exe,cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&info))return false;
        process.h=info.hProcess;thread.h=info.hThread;pid=info.dwProcessId;return true;
    }
    bool success(){
        DWORD exit_code=1;
        return process.ok()&&WaitForSingleObject(process.h,10000)==WAIT_OBJECT_0&&
            GetExitCodeProcess(process.h,&exit_code)&&exit_code==0;
    }
    ~Child(){
        // Only this test's own spawned process, never the audio service.
        if(process.ok()&&WaitForSingleObject(process.h,1000)==WAIT_TIMEOUT){
            TerminateProcess(process.h,1);WaitForSingleObject(process.h,1000);
        }
    }
};
int server(bool automated=false){
    std::vector<BYTE> sid;if(!current_sid(sid))return 1;
    LPWSTR sid_text=nullptr;if(!ConvertSidToStringSidW(sid.data(),&sid_text))return 1;
    Local sid_owner;sid_owner.p=sid_text;
    const auto sddl=std::wstring(L"D:P(A;;GA;;;")+sid_text+L")";
    PSECURITY_DESCRIPTOR sd=nullptr;
    if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(),SDDL_REVISION_1,&sd,nullptr))return 1;
    Local sd_owner;sd_owner.p=sd;SECURITY_ATTRIBUTES sa{sizeof(sa),sd,FALSE};
    const auto name=random_name();if(name.empty())return 1;
    Handle pipe(CreateNamedPipeW(name.c_str(),PIPE_ACCESS_DUPLEX|FILE_FLAG_OVERLAPPED|FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_WAIT|PIPE_REJECT_REMOTE_CLIENTS,1,static_cast<DWORD>(ljeq::wire::endpoint_bytes),static_cast<DWORD>(ljeq::wire::endpoint_bytes),0,&sa));
    if(!pipe.ok())return 1;
    ljeq_settings_v1 s{};if(ljeq_defaults(&s,sizeof(s))!=LJEQ_OK)return 1;
    ljeq::DirectEffect effect;if(effect.lock(48000,2,480,s)!=LJEQ_OK)return 1;
    Child child;
    if(automated){if(!child.start(name))return 1;}
    else std::wcout<<L"Client command (same logon, within 30 seconds):\nljeq_control_pipe_trial.exe client \""<<name<<L"\" "<<GetCurrentProcessId()<<std::endl;
    if(!connect(pipe.h))return 1;
    if(automated){ULONG peer=0;if(!GetNamedPipeClientProcessId(pipe.h,&peer)||peer!=child.pid)return 1;}
    ljeq::wire::EndpointBytes bytes{};DWORD n=0;
    ljeq::wire::EndpointControl control;ljeq::wire::ReplyBytes reply{};
    ljeq::wire::ProgressBytes progress{};
    unsigned submissions=0;
    std::array<float,960> input{},output{};
    for(unsigned i=0;i<480;++i)input[2*i]=input[2*i+1]=float(.1*std::sin(2*std::numbers::pi*i/48.));
    for(unsigned request=0;request<3;++request){
        if(!transfer(pipe.h,bytes.data(),static_cast<DWORD>(bytes.size()),n,false)||!authorized_client(pipe.h,sid))return 1;
        auto packet=std::span(bytes).first(n);
        if(!control.request(packet,fixture_endpoint,[&](const ljeq::wire::StereoMessage& v){
            ++submissions;
            return v.domain?effect.submit_split(v.domain,v.first,v.second,v.sequence):effect.submit(v.first,v.sequence);
        },reply))return 1;
        if(!transfer(pipe.h,reply.data(),static_cast<DWORD>(reply.size()),n,true)||n!=reply.size())return 1;
        uint64_t revision=0;
        const auto send_progress=[&](){
            return effect.processed_revision(revision)==LJEQ_OK&&control.progress(revision,progress)&&
                transfer(pipe.h,progress.data(),static_cast<DWORD>(progress.size()),n,true)&&n==progress.size();
        };
        if(!send_progress())return 1;
        for(unsigned i=0;i<60;++i)if(effect.process(input,output,480).status!=LJEQ_OK)return 1;
        if(!send_progress())return 1;
    }
    // The client confirms receipt before the server closes the pipe.
    BYTE receipt=0;if(!transfer(pipe.h,&receipt,1,n,false)||n!=1||receipt!=0xa5)return 1;
    uint64_t processed=0;
    double before=0,left=0,right=0;
    for(unsigned i=0;i<480;++i){before+=double(input[2*i])*input[2*i];left+=double(output[2*i])*output[2*i];right+=double(output[2*i+1])*output[2*i+1];}
    if(submissions!=2||effect.processed_revision(processed)!=LJEQ_OK||processed!=2||std::abs(10*std::log10(left/before)+9)>.02||std::abs(10*std::log10(right/before)-6)>.02)return 1;
    if(automated&&!child.success())return 1;
    std::wcout<<L"OK: authenticated endpoint-scoped local IPC, duplicate acknowledgement, processed revision and -9/+6 dB split PCM response.\n";return 0;
}
int client(const std::wstring& name,DWORD expected_pid){
    if(!name_ok(name)||!expected_pid)return 2;
    Handle pipe(CreateFileW(name.c_str(),FILE_READ_DATA|FILE_WRITE_DATA|FILE_READ_ATTRIBUTES|FILE_WRITE_ATTRIBUTES|SYNCHRONIZE,0,nullptr,
        OPEN_EXISTING,FILE_FLAG_OVERLAPPED|SECURITY_SQOS_PRESENT|SECURITY_IDENTIFICATION,nullptr));
    if(!pipe.ok())return 1;
    ULONG server_pid=0;if(!GetNamedPipeServerProcessId(pipe.h,&server_pid)||server_pid!=expected_pid)return 1;
    // Same-logon diagnostic; PID pinning is not a production service trust mechanism.
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,server_pid)),token;
    std::vector<BYTE> actual,expected;
    if(!process.ok()||!OpenProcessToken(process.h,TOKEN_QUERY,&token.h)||!logon_sid(token.h,actual)||!current_sid(expected)||!EqualSid(expected.data(),actual.data()))return 1;
    DWORD mode=PIPE_READMODE_MESSAGE;
    if(!SetNamedPipeHandleState(pipe.h,&mode,nullptr,nullptr))return 1;
    ljeq_settings_v1 s{};if(ljeq_defaults(&s,sizeof(s))!=LJEQ_OK)return 1;s.count=16;s.bands[3].hz=1000;
    ljeq::wire::EndpointBytes bytes{};ljeq::wire::StereoBytes payload{};DWORD n=0;
    ljeq::wire::ReplyBytes reply{};ljeq::wire::Reply r{};
    ljeq::wire::ProgressBytes progress{};ljeq::wire::Progress state{};
    for(unsigned request=0;request<3;++request){
        const uint64_t seq=request==2?2:1;s.bands[3].gain_db=-9;auto second=s;
        second.bands[3].gain_db=6;
        const auto body=ljeq::wire::encode_stereo(seq==1?0:LJEQ_EQ_LR,s,second,seq,payload);
        if(!body)return 1;
        const auto size=ljeq::wire::encode_endpoint(fixture_endpoint,std::span(payload).first(body),bytes);
        if(!size||!transfer(pipe.h,bytes.data(),static_cast<DWORD>(size),n,true)||n!=size)return 1;
        if(!transfer(pipe.h,reply.data(),static_cast<DWORD>(reply.size()),n,false)||!ljeq::wire::decode_reply(std::span(reply).first(n),seq,r)||r.status!=LJEQ_OK)return 1;
        const auto read_progress=[&](uint64_t processed){
            return transfer(pipe.h,progress.data(),static_cast<DWORD>(progress.size()),n,false)&&
                ljeq::wire::decode_progress(std::span(progress).first(n),state)&&state.status==LJEQ_OK&&state.accepted==seq&&state.processed==processed;
        };
        if(!read_progress(request==0?0:1)||!read_progress(seq))return 1;
    }
    BYTE receipt=0xa5;if(!transfer(pipe.h,&receipt,1,n,true)||n!=1)return 1;
    std::wcout<<L"Sequence "<<r.sequence<<L", queue status "<<r.status<<L"\n";return r.status==LJEQ_OK?0:1;
}
}
int wmain(int argc,wchar_t** argv){
    try{
        if(argc==2&&std::wstring(argv[1])==L"server")return server();
        if(argc==2&&std::wstring(argv[1])==L"selftest")return server(true);
        if(argc==4&&std::wstring(argv[1])==L"client"){
            wchar_t* end=nullptr;errno=0;auto pid=std::wcstoul(argv[3],&end,10);
            if(errno||!end||*end||end==argv[3]||argv[3][0]==L'-'||pid==0)return 2;
            return client(argv[2],static_cast<DWORD>(pid));
        }
        std::wcout<<L"Usage: ljeq_control_pipe_trial selftest | server | client <local-pipe-name> <server-pid>\n";return 2;
    }catch(...){std::wcerr<<L"Control diagnostic aborted.\n";return 1;}
}

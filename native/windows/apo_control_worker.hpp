#pragma once
#include "apo_edit_queue.hpp"
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>
// Lab-only editor control worker. Explicit start is NOT authorization;
// do not connect to a real route until deployment/rollback gates pass.
namespace ljeq::windows {
class ApoControlWorker {
    using Device=Microsoft::WRL::ComPtr<IMMDevice>;
public:
    // Resolver must resolve the current endpoint on each call, not reuse out.
    // A failed resolution invalidates the route; only a new authorized start may resume.
    using Resolver=std::function<HRESULT(Device&)>;
    struct Snapshot {
        uint64_t requested=0,stored=0,revision=0;
        HRESULT status=E_PENDING;
        bool running=false;
    };
private:
    struct Edit {
        uint64_t ticket;
        unsigned rate,channels;
        uint32_t domain;
        ljeq_settings_v1 first,second;
    };
    const std::wstring endpoint;
    mutable std::mutex mutex;
    std::condition_variable wake;
    std::optional<Edit> mailbox;
    Snapshot latest{};
    bool stopping=false;
    std::thread worker;
    void run(Resolver resolver) noexcept {
        HRESULT terminal=HRESULT_FROM_WIN32(ERROR_CANCELLED);
        const auto init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        if(SUCCEEDED(init)){
            try{
                ApoEditQueue queue(endpoint);
                Device device;
                uint64_t active_ticket=0;
                for(;;){
                    std::optional<Edit> edit;
                    {
                        std::unique_lock lock(mutex);
                        if(queue.has_pending())wake.wait_for(lock,std::chrono::milliseconds(10),[&]{return stopping||mailbox.has_value();});
                        else wake.wait(lock,[&]{return stopping||mailbox.has_value();});
                        if(stopping)break;
                        edit=std::exchange(mailbox,std::nullopt);
                    }
                    if(edit){
                        if(!queue.enqueue(edit->rate,edit->channels,edit->domain,edit->first,edit->second)){terminal=E_INVALIDARG;break;}
                        active_ticket=edit->ticket;
                    }
                    if(!queue.due(GetTickCount64()))continue;
                    // Resolve fresh on every actual attempt; never use a stale
                    // default endpoint or carry a COM pointer from the GUI.
                    device.Reset();
                    const auto resolved=resolver(device);
                    HRESULT result=resolved;
                    {
                        std::lock_guard lock(mutex);
                        if(stopping)break;
                    }
                    if(resolved==S_OK&&device)result=queue.pump(device.Get(),GetTickCount64());
                    else {queue.release_writer();if(SUCCEEDED(resolved))result=E_UNEXPECTED;}
                    // Close admission atomically with publication of terminal status.
                    // A newer UI ticket cannot hide a route failure or be accepted
                    // after that failure has been published. COM cleanup remains
                    // outside the mailbox mutex.
                    const bool fatal=FAILED(result)&&!queue.has_pending();
                    {
                        std::lock_guard lock(mutex);
                        if(result==S_OK){latest.stored=active_ticket;latest.revision=queue.stored_revision();}
                        if(fatal){
                            terminal=result;stopping=true;mailbox.reset();latest.status=result;
                        }else if(latest.requested==active_ticket&&result!=S_FALSE)latest.status=result;
                    }
                    // Never resume an old authorization simply because a device returns.
                    if(fatal)break;
                }
                queue.release_writer();
            }catch(...){terminal=E_FAIL;}
            // Resolver captures must release any COM objects before uninit.
            resolver={};
            CoUninitialize();
        }else terminal=init;
        {
            std::lock_guard lock(mutex);
            latest.running=false;
            if(latest.requested!=latest.stored||terminal!=HRESULT_FROM_WIN32(ERROR_CANCELLED))latest.status=terminal;
            mailbox.reset();stopping=true;
        }
        wake.notify_all();
    }
public:
    explicit ApoControlWorker(std::wstring id):endpoint(std::move(id)){}
    ~ApoControlWorker(){request_stop();join();}
    ApoControlWorker(const ApoControlWorker&)=delete;
    ApoControlWorker& operator=(const ApoControlWorker&)=delete;
    // Start/join are lifecycle-owner calls. Join is potentially blocking on
    // an outstanding COM call and must not run on the GUI or audio thread.
    bool start(Resolver resolver){
        if(!resolver||endpoint.empty()||endpoint.size()>wire::endpoint_limit||worker.joinable())return false;
        std::lock_guard lock(mutex);
        stopping=false;latest={};latest.running=true;mailbox.reset();
        try{worker=std::thread([this,r=std::move(resolver)]()mutable{run(std::move(r));});}
        catch(...){latest.running=false;latest.status=E_FAIL;stopping=true;return false;}
        return true;
    }
    bool submit(unsigned rate,unsigned channels,uint32_t domain,const ljeq_settings_v1& first,const ljeq_settings_v1& second){
        if(!ApoEditQueue::valid_edit(rate,channels,domain,first,second))return false;
        {
            std::lock_guard lock(mutex);
            if(stopping||!latest.running||latest.requested==std::numeric_limits<uint64_t>::max())return false;
            mailbox=Edit{++latest.requested,rate,channels,domain,first,second};latest.status=E_PENDING;
        }
        wake.notify_one();return true;
    }
    Snapshot snapshot()const{std::lock_guard lock(mutex);return latest;}
    // Nonblocking request. An already-started COM write may finish.
    void request_stop(){ {std::lock_guard lock(mutex);stopping=true;mailbox.reset();}wake.notify_all();}
    void join(){if(worker.joinable())worker.join();}
    static HRESULT resolve_default(Device& out){
        out.Reset();
        Microsoft::WRL::ComPtr<IMMDeviceEnumerator> enumerator;
        auto hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(enumerator.GetAddressOf()));
        if(FAILED(hr)||!enumerator)return FAILED(hr)?hr:E_UNEXPECTED;
        return enumerator->GetDefaultAudioEndpoint(eRender,eMultimedia,out.GetAddressOf());
    }
};
}

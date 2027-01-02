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
        uint64_t advanced_requested=0,advanced_stored=0;
        HRESULT advanced_status=E_PENDING,preview_status=E_PENDING;
        // Session-local control telemetry, never a claim of audible latency.
        uint64_t confirmed_writes=0,superseded_edits=0;
        uint64_t last_submit_to_store_us=0,max_submit_to_store_us=0;
        uint64_t last_resolve_us=0,last_commit_us=0;
    };
private:
    using Clock=std::chrono::steady_clock;
    static uint64_t elapsed_us(Clock::time_point start,Clock::time_point end) noexcept {
        return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(end-start).count());
    }
    struct Edit {
        uint64_t ticket;
        Clock::time_point submitted;
        unsigned rate,channels;
        uint32_t domain;
        ljeq_settings_v1 first,second;
        std::optional<wire::NativeBands> dynamic;
        RoomMix room;
        bool bypass_effects;
    };
    struct AdvancedEdit {
        uint64_t ticket;
        unsigned rate,channels;
        AdvancedProfile value;
    };
    const std::wstring endpoint;
    mutable std::mutex mutex;
    std::condition_variable wake;
    std::optional<Edit> mailbox;
    std::optional<AdvancedEdit> advanced_mailbox;
    std::optional<wire::PreviewRequest> preview_mailbox;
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
                Clock::time_point active_submitted{};
                for(;;){
                    std::optional<Edit> edit;
                    std::optional<AdvancedEdit> advanced;
                    std::optional<wire::PreviewRequest> preview_edit;
                    {
                        std::unique_lock lock(mutex);
                        if(queue.has_pending())wake.wait_for(lock,std::chrono::milliseconds(queue.wait_ms(GetTickCount64())),[&]{return stopping||mailbox.has_value()||advanced_mailbox.has_value();});
                        else wake.wait(lock,[&]{return stopping||mailbox||advanced_mailbox||preview_mailbox;});
                        if(stopping)break;
                        edit=std::exchange(mailbox,std::nullopt);
                        advanced=std::exchange(advanced_mailbox,std::nullopt);
                        if(!edit&&!advanced&&!queue.has_pending())preview_edit=std::exchange(preview_mailbox,std::nullopt);
                    }
                    if(edit){
                        if(!queue.enqueue(edit->rate,edit->channels,edit->domain,edit->first,edit->second,edit->dynamic,edit->room,edit->bypass_effects)){terminal=E_INVALIDARG;break;}
                        active_ticket=edit->ticket;active_submitted=edit->submitted;
                    }
                    if(!advanced&&!preview_edit&&!queue.due(GetTickCount64()))continue;
                    // Resolve fresh on every actual attempt; never use a stale
                    // default endpoint or carry a COM pointer from the GUI.
                    device.Reset();
                    const auto resolve_start=Clock::now();
                    const auto resolved=resolver(device);
                    const auto resolve_end=Clock::now();
                    HRESULT result=resolved;
                    // The endpoint/format check may take longer than an
                    // entire drag interval. Consume the newest static edit
                    // that arrived during that check, before committing.
                    // Advanced transactions remain separately serialized.
                    std::optional<Edit> newer;
                    {
                        std::lock_guard lock(mutex);
                        if(stopping)break;
                        if(preview_edit){
                            if(resolved==S_OK&&device&&(mailbox||advanced_mailbox))continue;
                            if(preview_mailbox)preview_edit=std::exchange(preview_mailbox,std::nullopt);
                        }else if(!advanced&&resolved==S_OK&&device)newer=std::exchange(mailbox,std::nullopt);
                    }
                    if(newer){
                        if(!queue.enqueue(newer->rate,newer->channels,newer->domain,newer->first,newer->second,newer->dynamic,newer->room,newer->bypass_effects)){terminal=E_INVALIDARG;break;}
                        active_ticket=newer->ticket;active_submitted=newer->submitted;
                    }
                    const auto commit_start=Clock::now();
                    if(preview_edit&&resolved==S_OK&&device){
                        const auto status=queue.preview(device.Get(),*preview_edit);
                        std::lock_guard lock(mutex);
                        if(!preview_mailbox)latest.preview_status=status;
                        continue; // Optional volatile access never poisons saved edits.
                    }
                    if(resolved==S_OK&&device)result=advanced?
                        queue.publish_advanced(device.Get(),advanced->rate,advanced->channels,advanced->value):
                        queue.pump(device.Get(),GetTickCount64());
                    else {queue.release_writer();if(SUCCEEDED(resolved))result=E_UNEXPECTED;}
                    // Close admission atomically with publication of terminal status.
                    // A newer UI ticket cannot hide a route failure or be accepted
                    // after that failure has been published. COM cleanup remains
                    // outside the mailbox mutex.
                    const auto commit_end=Clock::now();
                    const bool fatal=FAILED(result)&&(advanced.has_value()||!queue.has_pending());
                    {
                        std::lock_guard lock(mutex);
                        if(advanced){
                            latest.advanced_status=result;
                            if(result==S_OK||result==S_FALSE)latest.advanced_stored=advanced->ticket;
                        }else if(result==S_OK){
                            ++latest.confirmed_writes;
                            latest.superseded_edits+=active_ticket-latest.stored-1;
                            latest.stored=active_ticket;latest.revision=queue.stored_revision();
                            latest.last_submit_to_store_us=elapsed_us(active_submitted,commit_end);
                            if(latest.last_submit_to_store_us>latest.max_submit_to_store_us)
                                latest.max_submit_to_store_us=latest.last_submit_to_store_us;
                            latest.last_resolve_us=elapsed_us(resolve_start,resolve_end);
                            latest.last_commit_us=elapsed_us(commit_start,commit_end);
                        }
                        if(fatal){
                            terminal=result;stopping=true;mailbox.reset();advanced_mailbox.reset();latest.status=result;
                        }else if(!advanced&&latest.requested==active_ticket&&result!=S_FALSE)latest.status=result;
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
            if(latest.advanced_requested!=latest.advanced_stored)latest.advanced_status=terminal;
            mailbox.reset();advanced_mailbox.reset();stopping=true;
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
        stopping=false;latest={};latest.running=true;mailbox.reset();advanced_mailbox.reset();preview_mailbox.reset();
        try{worker=std::thread([this,r=std::move(resolver)]()mutable{run(std::move(r));});}
        catch(...){latest.running=false;latest.status=E_FAIL;stopping=true;return false;}
        return true;
    }
    bool submit(unsigned rate,unsigned channels,uint32_t domain,const ljeq_settings_v1& first,const ljeq_settings_v1& second,
                const std::optional<wire::NativeBands>& dynamic={},RoomMix room={},bool bypass_effects=false){
        if(!ApoEditQueue::valid_edit(rate,channels,domain,first,second,dynamic,room,bypass_effects))return false;
        {
            std::lock_guard lock(mutex);
            if(stopping||!latest.running||latest.requested==std::numeric_limits<uint64_t>::max()||
               latest.advanced_requested!=latest.advanced_stored)return false;
            preview_mailbox.reset();
            mailbox=Edit{++latest.requested,Clock::now(),rate,channels,domain,first,second,dynamic,room,bypass_effects};latest.status=E_PENDING;
        }
        wake.notify_one();return true;
    }
    bool preview(uint64_t base,unsigned rate,unsigned channels,const ljeq_settings_v1* curve,
                 unsigned slot=LJEQ_MAX_BANDS){
        wire::PreviewRequest temp{base,GetTickCount64(),rate,channels};
        if(slot!=LJEQ_MAX_BANDS){
            if(curve)return false;
            temp.action=wire::PreviewAction::solo;temp.slot=slot;
        }else if(curve){
            temp.action=wire::PreviewAction::tone;temp.curve=*curve;
        }
        return queue_preview(temp);
    }
    bool listen(uint64_t base,unsigned rate,unsigned channels,bool delta,unsigned hundredths){
        wire::PreviewRequest temp{base,GetTickCount64(),rate,channels};
        temp.action=delta?wire::PreviewAction::delta:hundredths?wire::PreviewAction::match:wire::PreviewAction::cancel;
        temp.slot=hundredths;
        return queue_preview(temp);
    }
private:
    bool queue_preview(const wire::PreviewRequest& temp){
        if(!temp.valid_at(temp.issued_ms))return false;
        {
            std::lock_guard lock(mutex);
            if(stopping||!latest.running||!temp.sequence||temp.sequence!=latest.revision||latest.requested!=latest.stored||
               latest.advanced_requested!=latest.advanced_stored)return false;
            preview_mailbox=temp;latest.preview_status=E_PENDING;
        }
        wake.notify_one();return true;
    }
public:
    // Admit advanced writes only after all static edits are confirmed. Block
    // new static submissions until this transaction ends. No UI COM calls,
    // no latency changes on a running stream. Stored does not mean applied.
    bool submit_advanced(unsigned rate,unsigned channels,const AdvancedProfile& value){
        if(!valid_advanced(value,rate)||(channels!=1&&channels!=2))return false;
        {
            std::lock_guard lock(mutex);
            if(stopping||!latest.running||!latest.revision||latest.requested!=latest.stored||
               latest.advanced_requested!=latest.advanced_stored||latest.advanced_requested==std::numeric_limits<uint64_t>::max())return false;
            advanced_mailbox=AdvancedEdit{++latest.advanced_requested,rate,channels,value};
            latest.advanced_status=E_PENDING;
        }
        wake.notify_one();return true;
    }
    Snapshot snapshot()const{std::lock_guard lock(mutex);return latest;}
    // Nonblocking request. An already-started COM write may finish.
    void request_stop(){ {std::lock_guard lock(mutex);stopping=true;mailbox.reset();advanced_mailbox.reset();}wake.notify_all();}
    void join(){if(worker.joinable())worker.join();}
    static HRESULT resolve_default(Device& out){
        out.Reset();
        Microsoft::WRL::ComPtr<IMMDeviceEnumerator> enumerator;
        auto hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(enumerator.GetAddressOf()));
        if(hr!=S_OK||!enumerator)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
        Device candidate;
        hr=enumerator->GetDefaultAudioEndpoint(eRender,eMultimedia,candidate.GetAddressOf());
        if(hr!=S_OK||!candidate)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
        out=std::move(candidate);
        return S_OK;
    }
};
}

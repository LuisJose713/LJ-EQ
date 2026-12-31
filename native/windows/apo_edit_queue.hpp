#pragma once
#include "apo_advanced_property.hpp"
#include <optional>
// Single-owner, non-RT control pump. Endpoint identity is immutable for the
// lifetime of a pump; discard the pump on endpoint/authorization changes.
// No UI or APOProcess call should perform a store write. The eventual worker
// owns this object and COM apartment; the publisher holds its writer lease.
namespace ljeq::windows {
class ApoEditQueue {
    struct Edit {
        uint64_t ticket;
        unsigned rate,channels;
        uint32_t domain;
        ljeq_settings_v1 first,second;
        std::optional<wire::NativeBands> dynamic;
        RoomMix room;
        bool bypass_effects;
    };
    EndpointProfilePublisher publisher;
    std::optional<Edit> pending;
    uint64_t requested=0,stored=0,last_attempt=0;
    unsigned attempts=0;
    bool attempted=false;
    HRESULT last=E_PENDING;
    // CAPX control budget for the native endpoint.
    static constexpr uint64_t interval_ms=30,retry_ms=250;
    static constexpr unsigned max_attempts=3;
    static bool transient(HRESULT hr) noexcept {
        return hr==HRESULT_FROM_WIN32(ERROR_BUSY)||hr==HRESULT_FROM_WIN32(ERROR_RETRY)||
               hr==HRESULT_FROM_WIN32(ERROR_WRITE_FAULT)||hr==RPC_E_SERVERCALL_RETRYLATER;
    }
public:
    explicit ApoEditQueue(std::wstring_view endpoint):publisher(endpoint){}
    uint64_t requested_ticket()const noexcept{return requested;}
    uint64_t stored_ticket()const noexcept{return stored;}
    uint64_t stored_revision()const noexcept{return publisher.confirmed_revision();}
    HRESULT last_status()const noexcept{return last;}
    bool has_pending()const noexcept{return pending.has_value();}
    static bool valid_edit(unsigned rate,unsigned channels,uint32_t domain,
                           const ljeq_settings_v1& first,const ljeq_settings_v1& second,
                           const std::optional<wire::NativeBands>& dynamic={},RoomMix room={},bool bypass_effects=false) noexcept {
        Prepared a{},b{};wire::StereoBytes bytes{};
        if(bypass_effects&&!dynamic)return false;
        if(room!=RoomMix{}&&(!dynamic||!room.valid()||!room_supported(channels,domain,first,second)))return false;
        return (!dynamic||wire::valid_native_bands(*dynamic,rate))&&(channels==1||channels==2)&&(!domain||channels==2)&&
           EditorModel::coefficients(first,rate,a)&&(!domain||EditorModel::coefficients(second,rate,b))&&
           wire::encode_stereo(domain,first,second,1,bytes)!=0;
    }
    // Validate before replacing the last valid pending profile.
    bool enqueue(unsigned rate,unsigned channels,uint32_t domain,
                 const ljeq_settings_v1& first,const ljeq_settings_v1& second,
                 const std::optional<wire::NativeBands>& dynamic={},RoomMix room={},bool bypass_effects=false) noexcept {
        if(requested==std::numeric_limits<uint64_t>::max()||!valid_edit(rate,channels,domain,first,second,dynamic,room,bypass_effects))return false;
        pending=Edit{++requested,rate,channels,domain,first,second,dynamic,room,bypass_effects};
        // A new slider position must not bypass the active retry backoff.
        // Preserve the attempt budget while replacing an in-flight edit.
        last=E_PENDING;return true;
    }
    // Monotonic tick from the caller. Returns S_FALSE when no attempt is due.
    // S_OK only means stored/readback verified, never audible processing.
    bool due(uint64_t now)const noexcept {
        return pending&&(!attempted||(now>=last_attempt&&now-last_attempt>=(attempts?retry_ms:interval_ms)));
    }
    // Sleep until the actual eligibility deadline, not a periodic poll.
    // Called only by the non-RT owner. Clock rollback cannot bypass backoff.
    uint64_t wait_ms(uint64_t now)const noexcept {
        if(!pending||!attempted)return 0;
        const auto interval=attempts?retry_ms:interval_ms;
        if(now<last_attempt)return interval;
        const auto elapsed=now-last_attempt;
        return elapsed>=interval?0:interval-elapsed;
    }
    HRESULT pump(IMMDevice* device,uint64_t now) noexcept {
        if(!due(now))return S_FALSE;
        attempted=true;last_attempt=now;++attempts;
        const auto& edit=*pending;
        last=require_complete(publisher.publish(device,edit.rate,edit.channels,edit.domain,edit.first,edit.second,edit.dynamic,edit.room,edit.bypass_effects));
        if(last==S_OK){stored=edit.ticket;pending.reset();attempts=0;}
        else if(!transient(last)||attempts>=max_attempts){pending.reset();attempts=0;publisher.release_writer();}
        return last;
    }
    // Reuse the active writer lease. Verify the exact saved snapshot just
    // before writing to the volatile store. Never fall back to a user write.
    HRESULT preview(IMMDevice* device,const wire::PreviewRequest& temp) noexcept {
        if(pending||temp.sequence!=stored_revision()||!temp.valid_at(GetTickCount64()))return E_INVALIDARG;
        return publisher.with_user_store(device,[&](IPropertyStore* saved,std::u16string_view id) noexcept -> HRESULT {
            Microsoft::WRL::ComPtr<IPropertyStore> transient_store;
            auto hr=open_user_profile_store(device,STGM_READWRITE,transient_store.GetAddressOf(),nullptr,true);
            if(hr!=S_OK)return hr;
            wire::NativeProfile original{};
            const bool linked_only=temp.action==wire::PreviewAction::tone||temp.action==wire::PreviewAction::solo;
            if(read_profile_property(saved,id,original)!=S_OK||!publisher.matches_confirmed(original)||
               (original.domain&&(linked_only||original.second.bypass))||original.first.bypass||
               original.bypass_effects)return E_UNEXPECTED;
            if((hr=publisher.verify_endpoint(device))!=S_OK)return hr;
            return write_preview_property(transient_store.Get(),id,temp);
        });
    }
    // Explicit advanced-profile transaction on the same serialized owner.
    // Wait until the static edit queue is drained, and require a confirmed
    // compatible static snapshot. S_OK/S_FALSE report storage, not playback.
    // The stream must relock to consume the advanced property.
    HRESULT publish_advanced(IMMDevice* device,unsigned rate,unsigned channels,const AdvancedProfile& candidate) noexcept {
        if(pending)return HRESULT_FROM_WIN32(ERROR_BUSY);
        if(!valid_advanced(candidate,rate)||(channels!=1&&channels!=2))return E_INVALIDARG;
        if(!publisher.confirmed_revision())return E_UNEXPECTED;
        const auto hr=publisher.with_user_store(device,[&](IPropertyStore* store,std::u16string_view id) noexcept {
            // Check ownership immediately before mutation (after reading the
            // old advanced value) and after exact advanced readback. Finish
            // each guard with endpoint validation because static reads can
            // block across a disconnect. This is not a CAPX atomic CAS.
            const auto verify=[&]() noexcept {
                const auto owned=verify_confirmed_profile(store,id,rate,channels,
                    [&](const wire::NativeProfile& current) noexcept {return publisher.matches_confirmed(current);});
                return owned==S_OK?publisher.verify_endpoint(device):owned;
            };
            const auto initial=verify();if(initial!=S_OK)return initial;
            return publish_advanced_property_checked(store,id,rate,candidate,verify);
        });
        if(FAILED(hr))publisher.release_writer();
        return hr;
    }
    // Cancellation never attempts to restore/overwrite the persisted profile.
    // Any authorized handoff or rollback is a separate operation.
    void cancel()noexcept{pending.reset();attempts=0;last=HRESULT_FROM_WIN32(ERROR_CANCELLED);}
    void release_writer()noexcept{cancel();publisher.release_writer();}
};
}

#pragma once
#include <unknwn.h>
// Private in-process test interface. No proxy/stub, service registration or
// remote activation. Call on a single control thread, not the audio callback.
// Lock/unlock/reset must be quiescent with respect to processing and control.
MIDL_INTERFACE("0D507E56-7D2C-4C33-A860-7D887E7FB280")
ILjeqTrialControl : public IUnknown {
    // Versioned control_wire packet; S_OK means queued, not yet audible.
    virtual HRESULT STDMETHODCALLTYPE SubmitProfile(UINT32 size,const BYTE* packet)=0;
    virtual HRESULT STDMETHODCALLTYPE GetAcceptedSequence(UINT64* sequence)=0;
    // DSP transition completed on PCM, not proof of physical playback.
    virtual HRESULT STDMETHODCALLTYPE GetProcessedSequence(UINT64* sequence)=0;
};

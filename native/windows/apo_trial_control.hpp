#pragma once
#include <unknwn.h>
// Private in-process test interface. No proxy/stub, service registration or
// remote activation. Call on a single control thread, not the audio callback.
// Lock/unlock/reset must be quiescent with respect to processing and control.
MIDL_INTERFACE("D2B8E9D4-8A47-48E0-9B7C-213B691FEFDA")
ILjeqTrialControl : public IUnknown {
    // Versioned control_wire packet; S_OK means queued, not yet audible.
    virtual HRESULT STDMETHODCALLTYPE SubmitProfile(UINT32 size,const BYTE* packet)=0;
    virtual HRESULT STDMETHODCALLTYPE GetAcceptedSequence(UINT64* sequence)=0;
};

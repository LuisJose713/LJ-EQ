# Windows native endpoint diagnostic (experimental)

This development branch adds a read-only MMDevice diagnostic using IMMDeviceEnumerator, IMMDevice::GetId, IPropertyStore and IAudioClient::GetMixFormat. It does not call Initialize or Start, capture audio, install drivers, change defaults or send IDs anywhere. Device IDs are local opaque identifiers; do not publish them in logs.

**Not compiled with Windows SDK yet.** Requires MSVC and Windows SDK. From a Visual Studio developer prompt:

    cmake -S native -B native-win -A x64 -DLJEQ_WINDOWS_PROBE=ON
    cmake --build native-win --config Release
    ctest --test-dir native-win -C Release --output-on-failure
    native-win\Release\ljeq_endpoint_probe.exe

Verify real active render/capture endpoint names and IDs, supported mix rates/depths, unsupported devices, unplug/replug and empty lists. No physical stream claim. Next, implement event-driven shared capture and render with explicit distinct endpoints, format conversion, drift control, cancellation and safe fallback; do not auto-route or claim system-wide processing until validated. Keep this opt-in and do not merge before SDK compilation.

References: https://learn.microsoft.com/en-us/windows/win32/coreaudio/device-properties
https://learn.microsoft.com/en-us/windows/win32/api/mmdeviceapi/nf-mmdeviceapi-immdeviceenumerator-enumaudioendpoints
https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-getmixformat

Stage 3A portable stream bridge: bounded capture → decode → FIFO → native DSP → render encoding. Linux Release 8/8 CTest passed, including live -6 dB at 8 kHz, 24-bit integer to float, six integer output container/valid-bit combinations and silence on underrun. No resampler, clock drift compensation, dither or Windows audio execution. Engine must be created with the same rate/channel count as both formats and outlive the bridge. The bridge is tested independently of the Windows SDK.

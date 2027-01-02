#pragma once
#include <windows.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <array>
#include <cstring>
#include "studio_resources.h"

// The design fonts travel inside the executable (SIL Open Font License, see
// windows/fonts). GDI receives them as private memory fonts for the native
// edit controls; DirectWrite reads them through a small in-memory collection.
// Without the resources both fall back to the system fonts.
namespace studio_ui::fonts {
inline constexpr const wchar_t* regular=L"LJ Manrope";
inline constexpr const wchar_t* extra_light=L"LJ Manrope ExtraLight";
inline constexpr const wchar_t* semi_bold=L"LJ Manrope SemiBold";
inline constexpr const wchar_t* bold=L"LJ Manrope Bold";
inline constexpr const wchar_t* mono=L"IBM Plex Mono";

struct Blob { const void* data=nullptr; DWORD size=0; };
inline constexpr std::array<int,6> ids{IDR_FONT_MANROPE_200,IDR_FONT_MANROPE_400,IDR_FONT_MANROPE_600,
    IDR_FONT_MANROPE_700,IDR_FONT_PLEX_400,IDR_FONT_PLEX_500};
inline const std::array<Blob,6>& blobs(){
    static const std::array<Blob,6> loaded=[]{
        std::array<Blob,6> out{};
        const auto module=GetModuleHandleW(nullptr);
        for(unsigned i=0;i<ids.size();++i){
            const auto found=FindResourceW(module,MAKEINTRESOURCEW(ids[i]),MAKEINTRESOURCEW(10) /* RT_RCDATA */);
            if(!found)continue;
            const auto handle=LoadResource(module,found);
            const auto data=handle?LockResource(handle):nullptr;
            if(data)out[i]={data,SizeofResource(module,found)};
        }
        return out;
    }();
    return loaded;
}
// GDI registration lasts for the life of the process.
inline void register_gdi(){
    static const bool done=[]{
        for(const auto& blob:blobs())if(blob.data){
            DWORD count=0;
            AddFontMemResourceEx(const_cast<void*>(blob.data),blob.size,nullptr,&count);
        }
        return true;
    }();
    (void)done;
}

// GDI text of the dialogs and native controls in the design family.
inline HFONT ui_font(int height,int weight=FW_NORMAL,DWORD quality=CLEARTYPE_QUALITY){
    register_gdi();
    const bool own=blobs()[1].data!=nullptr;
    const wchar_t* face=!own?L"Segoe UI":weight>=FW_BOLD?bold:weight>=FW_SEMIBOLD?semi_bold:regular;
    return CreateFontW(-height,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,quality,DEFAULT_PITCH|FF_DONTCARE,face);
}

// COM objects with static lifetime: reference counting is not needed.
template<class Interface>
struct Fixed:Interface {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,void** out) override {
        if(!out)return E_POINTER;
        if(riid==__uuidof(IUnknown)||riid==__uuidof(Interface)){*out=static_cast<Interface*>(this);return S_OK;}
        *out=nullptr;return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return 1;}
    ULONG STDMETHODCALLTYPE Release() override {return 1;}
};
class Stream final:public IDWriteFontFileStream {
    Blob blob;
    LONG references=1;
public:
    explicit Stream(Blob source):blob(source){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,void** out) override {
        if(!out)return E_POINTER;
        if(riid==__uuidof(IUnknown)||riid==__uuidof(IDWriteFontFileStream)){*out=this;AddRef();return S_OK;}
        *out=nullptr;return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return static_cast<ULONG>(InterlockedIncrement(&references));}
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left=InterlockedDecrement(&references);
        if(!left)delete this;
        return static_cast<ULONG>(left);
    }
    HRESULT STDMETHODCALLTYPE ReadFileFragment(const void** fragment,UINT64 offset,UINT64 size,void** context) override {
        if(!fragment||!context||offset>blob.size||size>blob.size-offset)return E_FAIL;
        *fragment=static_cast<const unsigned char*>(blob.data)+offset;*context=nullptr;return S_OK;
    }
    void STDMETHODCALLTYPE ReleaseFileFragment(void*) override {}
    HRESULT STDMETHODCALLTYPE GetFileSize(UINT64* size) override {if(!size)return E_POINTER;*size=blob.size;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetLastWriteTime(UINT64* time) override {if(!time)return E_POINTER;*time=0;return S_OK;}
};
struct FileLoader final:Fixed<IDWriteFontFileLoader> {
    HRESULT STDMETHODCALLTYPE CreateStreamFromKey(const void* key,UINT32 size,IDWriteFontFileStream** out) override {
        if(!key||size!=sizeof(unsigned)||!out)return E_INVALIDARG;
        unsigned index=0;std::memcpy(&index,key,sizeof(index));
        if(index>=ids.size()||!blobs()[index].data)return E_INVALIDARG;
        *out=new(std::nothrow) Stream(blobs()[index]);
        return *out?S_OK:E_OUTOFMEMORY;
    }
};
inline FileLoader& file_loader(){static FileLoader loader;return loader;}
class Enumerator final:public IDWriteFontFileEnumerator {
    Microsoft::WRL::ComPtr<IDWriteFactory> factory;
    Microsoft::WRL::ComPtr<IDWriteFontFile> current;
    unsigned next=0;
    LONG references=1;
public:
    explicit Enumerator(IDWriteFactory* source):factory(source){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,void** out) override {
        if(!out)return E_POINTER;
        if(riid==__uuidof(IUnknown)||riid==__uuidof(IDWriteFontFileEnumerator)){*out=this;AddRef();return S_OK;}
        *out=nullptr;return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return static_cast<ULONG>(InterlockedIncrement(&references));}
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left=InterlockedDecrement(&references);
        if(!left)delete this;
        return static_cast<ULONG>(left);
    }
    HRESULT STDMETHODCALLTYPE MoveNext(BOOL* has) override {
        if(!has)return E_POINTER;
        *has=FALSE;current.Reset();
        while(next<ids.size()&&!blobs()[next].data)++next;
        if(next>=ids.size())return S_OK;
        const unsigned index=next++;
        const auto hr=factory->CreateCustomFontFileReference(&index,sizeof(index),&file_loader(),current.ReleaseAndGetAddressOf());
        if(SUCCEEDED(hr))*has=TRUE;
        return hr;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentFontFile(IDWriteFontFile** out) override {
        if(!out)return E_POINTER;
        *out=current.Get();
        if(!*out)return E_FAIL;
        (*out)->AddRef();return S_OK;
    }
};
struct CollectionLoader final:Fixed<IDWriteFontCollectionLoader> {
    HRESULT STDMETHODCALLTYPE CreateEnumeratorFromKey(IDWriteFactory* factory,const void*,UINT32,IDWriteFontFileEnumerator** out) override {
        if(!factory||!out)return E_INVALIDARG;
        *out=new(std::nothrow) Enumerator(factory);
        return *out?S_OK:E_OUTOFMEMORY;
    }
};
// Null when the fonts are not embedded; callers then use the system set.
inline IDWriteFontCollection* collection(IDWriteFactory* factory){
    static IDWriteFontCollection* set=nullptr; // lives as long as the process
    static bool tried=false;
    if(!tried&&factory){
        tried=true;
        static CollectionLoader loader;
        bool any=false;for(const auto& blob:blobs())any|=blob.data!=nullptr;
        if(any&&SUCCEEDED(factory->RegisterFontFileLoader(&file_loader()))&&
           SUCCEEDED(factory->RegisterFontCollectionLoader(&loader))){
            const unsigned key=1;
            if(FAILED(factory->CreateCustomFontCollection(&loader,&key,sizeof(key),&set)))set=nullptr;
        }
    }
    return set;
}
}

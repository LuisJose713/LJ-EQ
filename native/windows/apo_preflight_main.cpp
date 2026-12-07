#include "native_preflight.hpp"
#include <iostream>
#include <string_view>
int main(int argc,char** argv){
    try{
        const bool lab=argc==2&&std::string_view(argv[1])=="--lab-ready";
        if(argc!=1&&!lab){std::wcerr<<L"Unknown argument. No changes made.\n";return 64;}
        const auto r=ljeq::windows::inspect_native_audio();
        std::wcout<<r.detail;
        return r.code==0&&lab&&!r.lab_candidate?6:r.code;
    }catch(...){std::wcerr<<L"Preflight aborted. No changes made.\n";return 2;}
}

#include "native_preflight.hpp"
#include <iostream>
int main(){
    try{
        const auto r=ljeq::windows::inspect_native_audio();
        std::wcout<<r.detail;return r.code;
    }catch(...){std::wcerr<<L"Preflight aborted. No changes made.\n";return 2;}
}

#pragma once
// Steady pace for the live graph. WM_TIMER is coarse and yields to every other
// message, so a small thread posts one message per frame instead. It never
// queues a second one, and it sleeps while there is nothing to animate.
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <system_error>
#include <thread>

namespace studio_ui {
inline constexpr UINT frame_message=WM_APP+74;
class FrameClock {
    HWND window=nullptr;
    HANDLE wake=nullptr;
    std::atomic<bool> on{false},pending{false},closing{false};
    std::atomic<unsigned> micros{16667};
    std::thread worker;
    void run(){
        // High resolution timers need Windows 10 1803; otherwise a normal one.
        HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,0x2,TIMER_ALL_ACCESS);
        if(!timer)timer=CreateWaitableTimerExW(nullptr,nullptr,0,TIMER_ALL_ACCESS);
        while(!closing.load()){
            if(!on.load()){WaitForSingleObject(wake,INFINITE);continue;}
            DWORD result=WAIT_TIMEOUT;
            LARGE_INTEGER due{};due.QuadPart=-static_cast<LONGLONG>(micros.load())*10;
            if(timer&&SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)){
                const HANDLE both[]={wake,timer};
                result=WaitForMultipleObjects(2,both,FALSE,INFINITE);
            }else result=WaitForSingleObject(wake,std::max(1u,micros.load()/1000))==WAIT_TIMEOUT?WAIT_OBJECT_0+1:WAIT_OBJECT_0;
            if(result==WAIT_FAILED)Sleep(16);
            if(result!=WAIT_OBJECT_0+1||closing.load()||!on.load())continue;
            if(!pending.exchange(true)&&!PostMessageW(window,frame_message,0,0))pending.store(false);
        }
        if(timer)CloseHandle(timer);
    }
public:
    FrameClock()=default;
    FrameClock(const FrameClock&)=delete;
    FrameClock& operator=(const FrameClock&)=delete;
    ~FrameClock(){stop();}
    void attach(HWND hwnd){window=hwnd;}
    bool active()const noexcept {return on.load();}
    void resume(){
        if(!window||on.load())return;
        if(!worker.joinable()){
            if(!wake)wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
            if(!wake)return;
            closing.store(false);
            try{worker=std::thread([this]{run();});}catch(const std::system_error&){return;}
        }
        on.store(true);SetEvent(wake);
    }
    void pause()noexcept {on.store(false);}
    // Call at the end of each frame. Always leave the UI thread
    // free time for the mouse, even when painting is slow (a 5K window).
    void finished(double interval_ms,double cost_ms)noexcept {
        micros.store(static_cast<unsigned>(std::clamp(std::max(interval_ms,cost_ms*1.7),4.,250.)*1000.));
        pending.store(false);
    }
    void stop(){
        on.store(false);closing.store(true);
        if(worker.joinable()){SetEvent(wake);worker.join();}
        if(wake){CloseHandle(wake);wake=nullptr;}
        window=nullptr;pending.store(false);
    }
};
}

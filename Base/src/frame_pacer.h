#pragma once
#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <thread>
// Per-process high-resolution timer; never changes system timer resolution.
class FramePacer {
public:
    using Clock=std::chrono::steady_clock;
    FramePacer() { timer_=CreateWaitableTimerExW(nullptr,nullptr,0x00000002,TIMER_ALL_ACCESS); if(!timer_)timer_=CreateWaitableTimerW(nullptr,FALSE,nullptr); }
    ~FramePacer(){if(timer_)CloseHandle(timer_);}
    void WaitUntil(Clock::time_point deadline) {
        auto left=deadline-Clock::now();if(left<=Clock::duration::zero())return;
        // Sleep with the high-resolution timer for the bulk of the wait, then
        // spin/yield the last slice so timer wake-up jitter does not cap the
        // 144-300 Hz sampler and render loops.
        constexpr auto kSpin=std::chrono::microseconds(600);
        if(timer_&&left>kSpin){
            const auto waitLeft=left-kSpin;
            LARGE_INTEGER due{};due.QuadPart=-std::max<LONGLONG>(1,std::chrono::duration_cast<std::chrono::nanoseconds>(waitLeft).count()/100);
            if(SetWaitableTimerEx(timer_,&due,0,nullptr,nullptr,nullptr,0))WaitForSingleObject(timer_,100);
        }
        for(;;){
            const auto remaining=deadline-Clock::now();
            if(remaining<=Clock::duration::zero())break;
            if(remaining>std::chrono::microseconds(150))std::this_thread::yield();
            else YieldProcessor();
        }
    }
private: HANDLE timer_{};
};

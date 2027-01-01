#pragma once
// Splits per-row work across a few cores. Bands never overlap, so callers may
// write their own rows freely. A second caller (the map preloader) runs on its own thread.
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <system_error>
#include <thread>
#include <vector>

namespace parallel {

class Pool {
    std::mutex lock,caller;
    std::condition_variable wake,idle;
    std::vector<std::thread> workers;
    void (*call)(void*,int,int)=nullptr;
    void* job=nullptr;
    int count=0,band=1,running=0;
    unsigned ticket=0;
    std::atomic<int> next{0};
    inline static thread_local bool inBand=false;
    void work(){
        inBand=true;
        for(int a;(a=next.fetch_add(band))<count;)call(job,a,std::min(count,a+band));
        inBand=false;
    }
public:
    Pool(){
        // Leave cores for the game, its audio and the desktop.
        int extra=std::clamp(int(std::thread::hardware_concurrency())/2-1,0,11);
        try{
            for(int i=0;i<extra;i++)workers.emplace_back([this]{
                unsigned seen=0;
                std::unique_lock hold(lock);
                for(;;){
                    wake.wait(hold,[&]{return ticket!=seen;});
                    seen=ticket;
                    hold.unlock();
                    work();
                    hold.lock();
                    if(!--running)idle.notify_one();
                }
            });
        }catch(const std::system_error&){}  // fewer workers still draw everything
    }
    template<class F> void run(int n,F& f){
        if(n<=0)return;
        if(n<32||workers.empty()||inBand){f(0,n);return;}  // also what a job may start itself
        std::unique_lock mine(caller,std::try_to_lock);
        if(!mine){f(0,n);return;}
        {
            std::lock_guard hold(lock);
            call=[](void* p,int a,int b){(*static_cast<F*>(p))(a,b);};
            job=&f;count=n;band=std::max(1,n/(int(workers.size()+1)*3));
            next=0;running=int(workers.size());++ticket;
        }
        wake.notify_all();
        work();
        std::unique_lock hold(lock);
        idle.wait(hold,[&]{return !running;});
    }
};

// Share workers across all lambda types and translation units. Never
// destroyed: at exit the map preloader may still be using them.
inline Pool& sharedPool(){
    static Pool* pool=new Pool;
    return *pool;
}

// f(begin,end) covers [0,n) in bands. f must not throw.
template<class F> void rows(int n,F f){
    sharedPool().run(n,f);
}
}

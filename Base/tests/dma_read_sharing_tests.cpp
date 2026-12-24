#include "dma_read_sharing.h"
#include <array>
#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main(){try{
    {
        DmaReadSharing sharing;std::promise<void> entered,release;
        auto enteredFuture=entered.get_future();auto released=release.get_future().share();
        std::array<unsigned char,16> first{};std::array<unsigned char,4> second{};bool a=false,b=false;
        std::atomic_uint calls{};
        std::jthread owner([&]{a=sharing.Read(0x10000,first.data(),16,[&](auto,auto out,auto n){
            ++calls;entered.set_value();released.wait();std::memset(out,42,n);return true;
        });});
        enteredFuture.wait();
        std::jthread subscriber([&]{b=sharing.Read(0x10004,second.data(),4,[&](auto,auto,auto){++calls;return false;});});
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        while(!sharing.Stats().shared&&std::chrono::steady_clock::now()<deadline)std::this_thread::yield();
        release.set_value();owner.join();subscriber.join();
        Check(a&&b&&calls==1&&first[0]==42&&second[3]==42,"concurrent contained read shares hardware result");
        std::array<unsigned char,4> next{};
        Check(sharing.Read(0x10004,next.data(),4,[&](auto,auto out,auto n){++calls;std::memset(out,43,n);return true;})&&calls==2&&next[0]==43,
            "next sample is fresh, never a TTL cache");
    }
    {
        DmaReadSharing sharing;std::promise<void> entered,release;auto began=entered.get_future();auto resume=release.get_future().share();
        unsigned old{},afterWrite{};bool oldOk=false;
        std::jthread reader([&]{oldOk=sharing.Read(0x20000,&old,4,[&](auto,auto out,auto){
            const unsigned captured=1;entered.set_value();resume.wait();std::memcpy(out,&captured,4);return true;
        });});
        began.wait();sharing.Invalidate();
        const bool newOk=sharing.Read(0x20000,&afterWrite,4,[](auto,auto out,auto){const unsigned v=2;std::memcpy(out,&v,4);return true;});
        release.set_value();reader.join();
        Check(oldOk&&newOk&&old==1&&afterWrite==2&&sharing.Stats().physical==2,"verification after write never joins old in-flight read");
    }
    {
        std::array<unsigned char,16> a{},b{};std::array<unsigned char,4> inside{};std::array<unsigned char,8> overlap{},separate{};
        std::array<DmaRequest,5> requests{{{0x10000,a.data(),16},{0x10000,b.data(),16},{0x10004,inside.data(),4},
            {0x1000c,overlap.data(),8},{0x11000,separate.data(),8}}};
        DmaBatchReadPlan plan(requests.data(),unsigned(requests.size()));
        Check(plan.Physical().size()==2,"duplicate, contained and overlapping batch ranges submitted once");
        for(auto& r:plan.Physical()){
            for(unsigned i=0;i<r.size;++i)static_cast<unsigned char*>(r.data)[i]=static_cast<unsigned char>(r.address+i);
            r.bytesRead=r.size;
        }
        plan.Complete();Check(a==b&&inside[0]==4&&overlap[0]==12&&overlap[7]==19,"batch fan-out preserves byte offsets");
        for(const auto& r:requests)Check(r.bytesRead==r.size,"all original byte counts completed");
    }
    {
        unsigned a=123,b=456;std::array<DmaRequest,2> requests{{{0x10000,&a,4},{0x10000,&b,4}}};
        DmaBatchReadPlan plan(requests.data(),2);plan.Physical()[0].bytesRead=2;plan.Complete();
        Check(a==123&&b==456&&!requests[0].bytesRead&&!requests[1].bytesRead,"partial reads cannot publish stale or zero-padded data");
    }
    std::cout<<"DMA concurrent sharing, invalidation and scatter deduplication passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}

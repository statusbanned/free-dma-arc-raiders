#pragma once
#include "dma_api.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

// Shares only reads still in flight. No TTL cache: the next sample is a fresh
// hardware read, and post-write verification cannot reuse a pre-write result.
class DmaReadSharing {
public:
    struct Statistics {std::uint64_t requests{},physical{},shared{};};
    template<class Reader>bool Read(std::uint64_t address,void* out,unsigned size,Reader&& reader){
        if(!out||!size||address>std::numeric_limits<std::uint64_t>::max()-size)return false;
        ++requests_;
        const Key key{address,size};std::shared_ptr<Pending> pending;std::uint64_t offset{};
        {
            std::unique_lock lock(mutex_);
            for(const auto& [range,value]:active_)if(range.first<=address&&address-range.first<=range.second
                &&size<=range.second-(address-range.first)){
                pending=value;offset=address-range.first;++shared_;
                pending->ready.wait(lock,[&]{return pending->done;});
                if(pending->ok)std::memcpy(out,pending->bytes.data()+offset,size);
                return pending->ok;
            }
            pending=std::make_shared<Pending>();pending->bytes.resize(size);active_.emplace(key,pending);
        }
        ++physical_;bool ok=false;
        try{ok=reader(address,pending->bytes.data(),size);}catch(...){ok=false;}
        {
            std::lock_guard lock(mutex_);pending->ok=ok;pending->done=true;
            const auto it=active_.find(key);if(it!=active_.end()&&it->second==pending)active_.erase(it);
            if(ok)std::memcpy(out,pending->bytes.data(),size);
        }
        pending->ready.notify_all();return ok;
    }
    void Invalidate(){std::lock_guard lock(mutex_);active_.clear();}
    Statistics Stats()const{return {requests_.load(),physical_.load(),shared_.load()};}
private:
    using Key=std::pair<std::uint64_t,unsigned>;
    struct Pending {std::vector<unsigned char> bytes;bool done{},ok{};std::condition_variable ready;};
    std::mutex mutex_;
    std::map<Key,std::shared_ptr<Pending>> active_;
    std::atomic_uint64_t requests_{},physical_{},shared_{};
};

// One scatter snapshot: overlapping/identical ranges are submitted once and
// copied to all consumers after a complete read. Failed ranges are not cached.
class DmaBatchReadPlan {
public:
    DmaBatchReadPlan(DmaRequest* requests,unsigned count):original_(requests){
        struct Range {std::uint64_t begin,end;unsigned index;};std::vector<Range> sorted;
        for(unsigned i=0;i<count;++i){
            auto& r=requests[i];r.bytesRead=0;
            if(r.address&&r.data&&r.size&&r.size<=65536&&r.address<=std::numeric_limits<std::uint64_t>::max()-r.size)
                sorted.push_back({r.address,r.address+r.size,i});
        }
        std::sort(sorted.begin(),sorted.end(),[](const auto& a,const auto& b){return a.begin<b.begin||(a.begin==b.begin&&a.end>b.end);});
        for(auto r:sorted){
            if(groups_.empty()||r.begin>=groups_.back().end||std::max(r.end,groups_.back().end)-groups_.back().begin>65536)
                groups_.push_back({r.begin,r.end,{},{}});
            auto& g=groups_.back();g.end=std::max(g.end,r.end);g.aliases.push_back(r.index);
        }
        physical_.reserve(groups_.size());
        for(auto& g:groups_){g.bytes.resize(static_cast<size_t>(g.end-g.begin));physical_.push_back({g.begin,g.bytes.data(),unsigned(g.bytes.size())});}
    }
    std::vector<DmaRequest>& Physical(){return physical_;}
    void Complete(){
        for(size_t i=0;i<groups_.size();++i){
            const auto& g=groups_[i];if(physical_[i].bytesRead!=g.bytes.size())continue;
            for(auto index:g.aliases){auto& r=original_[index];std::memcpy(r.data,g.bytes.data()+(r.address-g.begin),r.size);r.bytesRead=r.size;}
        }
    }
private:
    struct Group {std::uint64_t begin{},end{};std::vector<unsigned> aliases;std::vector<unsigned char> bytes;};
    DmaRequest* original_;
    std::vector<Group> groups_;
    std::vector<DmaRequest> physical_;
};

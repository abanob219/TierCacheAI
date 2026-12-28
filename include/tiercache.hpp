#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <limits>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace tc {
using u64 = std::uint64_t;
using Bytes = std::vector<unsigned char>;
inline u64 mix(u64 n) {
    n += 0x9e3779b97f4a7c15ULL;
    n = (n ^ (n >> 30)) * 0xbf58476d1ce4e5b9ULL;
    n = (n ^ (n >> 27)) * 0x94d049bb133111ebULL;
    return n ^ (n >> 31);
}
inline void put64(Bytes &b, size_t p, u64 v) {
    for (unsigned i=0;i<8;++i) b.at(p+i)=static_cast<unsigned char>(v>>(8*i));
}
inline u64 get64(const Bytes &b, size_t p) {
    u64 v=0; for(unsigned i=0;i<8;++i) v |= u64(b.at(p+i))<<(8*i); return v;
}
struct Shape { u64 blocks, bytes, seed; };
constexpr u64 magic = 0x314b434f4c424354ULL;
constexpr unsigned header_size = 48;
inline void validate(Shape s) {
    if (!s.blocks || s.blocks > 1048576 || s.bytes < 64 || s.bytes > 1048576 || s.bytes % 8 ||
        s.blocks > (1ULL<<34)/s.bytes) throw std::runtime_error("invalid shape (64..1048576 byte aligned blocks; 16 GiB maximum)");
}
inline u64 sample(Shape s,u64 block,u64 word) {
    return mix(s.seed ^ mix(block) ^ mix(word+0xcafe1234ULL));
}
inline void fill(Shape s,u64 block, Bytes &b) {
    for(size_t i=0;i<b.size();i+=8) put64(b,i,sample(s,block,i/8));
}
inline bool correct(Shape s,u64 block,const Bytes &b) {
    if(b.size()!=s.bytes) return false;
    for(size_t i=0;i<b.size();i+=8) if(get64(b,i)!=sample(s,block,i/8)) return false;
    return true;
}
inline void generate(const std::string &file,Shape s) {
    validate(s);
    std::ofstream out(file,std::ios::binary|std::ios::trunc);
    if(!out) throw std::runtime_error("cannot open output");
    Bytes h(header_size),b(s.bytes);
    put64(h,0,magic); put64(h,8,1); put64(h,16,s.blocks); put64(h,24,s.bytes); put64(h,32,s.seed);
    put64(h,40,mix(magic^1^s.blocks^mix(s.bytes)^mix(s.seed)));
    out.write(reinterpret_cast<const char*>(h.data()),h.size());
    for(u64 i=0;i<s.blocks;++i) { fill(s,i,b); out.write(reinterpret_cast<const char*>(b.data()),b.size()); }
    out.close(); if(!out) throw std::runtime_error("output write failed");
}
class Reader {
    std::ifstream in_;
    Shape shape_{};
public:
    explicit Reader(const std::string &file): in_(file,std::ios::binary) {
        Bytes h(header_size);
        if(!in_.read(reinterpret_cast<char*>(h.data()),h.size())) throw std::runtime_error("truncated header");
        shape_={get64(h,16),get64(h,24),get64(h,32)};
        if(get64(h,0)!=magic || get64(h,8)!=1 || get64(h,40)!=mix(magic^1^shape_.blocks^mix(shape_.bytes)^mix(shape_.seed)))
            throw std::runtime_error("invalid header/version/check");
        validate(shape_);
        in_.seekg(0,std::ios::end);
        if(in_.tellg()!=std::streamoff(header_size+shape_.blocks*shape_.bytes)) throw std::runtime_error("invalid file length");
    }
    Shape shape() const { return shape_; }
    void read(u64 id,Bytes &b) {
        if(id>=shape_.blocks || b.size()!=shape_.bytes) throw std::runtime_error("invalid block read");
        in_.seekg(static_cast<std::streamoff>(header_size+id*shape_.bytes));
        if(!in_.read(reinterpret_cast<char*>(b.data()),b.size())) throw std::runtime_error("block read failed");
        if(!correct(shape_,id,b)) throw std::runtime_error("block data corruption at "+std::to_string(id));
    }
};
enum class Policy { lru, clock };
inline Policy policy(std::string p) {
    if(p=="lru")return Policy::lru;
    if(p=="clock")return Policy::clock;
    throw std::runtime_error("policy must be lru or clock");
}
struct Stats {
    u64 requests=0,hits=0,misses=0,evictions=0,demand_loads=0,prefetch_attempts=0,prefetch_existing=0,
        prefetch_loads=0,prefetch_useful=0,prefetch_wasted=0,read_bytes=0,peak_resident=0,checksum=0;
    u64 demand_ns=0,read_ns=0,prefetch_ns=0;
};
using Time = std::chrono::steady_clock;
inline u64 elapsed(Time::time_point start) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Time::now()-start).count();
}
class Cache {
    static constexpr size_t none=std::numeric_limits<size_t>::max();
    struct Slot {
        Bytes data; u64 id=0; size_t prev=none,next=none; bool active=false,ref=false,pred=false;
        explicit Slot(size_t n):data(n){}
    };
    Reader &r_;
    Policy p_;
    bool prefetch_;
    std::vector<Slot> slots_;
    std::unordered_map<u64,size_t> lookup_;
    size_t hand_=0, head_=none, tail_=none;
    u64 prev_=0,run_=0;
    bool have_prev_=false;
    Stats stats_;
    // Intrusive doubly linked list: MRU at head, LRU at tail.
    // The links live in the slot array; no additional node allocations.
    void unlink(size_t i) {
        auto &s=slots_[i];
        if(s.prev!=none)slots_[s.prev].next=s.next;else head_=s.next;
        if(s.next!=none)slots_[s.next].prev=s.prev;else tail_=s.prev;
        s.prev=s.next=none;
    }
    void push_front(size_t i) {
        auto &s=slots_[i];s.prev=none;s.next=head_;
        if(head_!=none)slots_[head_].prev=i;else tail_=i;
        head_=i;
    }
    void touch(size_t i) {
        if(p_==Policy::lru&&i!=head_) {unlink(i);push_front(i);}
    }
    size_t victim() {
        if(lookup_.size()<slots_.size()) {
            // Slots fill monotonically until full; evictions always immediately replace.
            return lookup_.size();
        }
        size_t i=0;
        if(p_==Policy::lru) {
            i=tail_;unlink(i);
        } else {
            while(slots_[hand_].ref) { slots_[hand_].ref=false; hand_=(hand_+1)%slots_.size(); }
            i=hand_; hand_=(hand_+1)%slots_.size();
        }
        Slot &s=slots_[i];
        if(s.pred)++stats_.prefetch_wasted;
        lookup_.erase(s.id);++stats_.evictions;
        return i;
    }
    size_t load(u64 id,bool pred) {
        const size_t i=victim();
        auto &s=slots_[i];
        const auto start=Time::now();
        r_.read(id,s.data);
        stats_.read_ns+=elapsed(start); stats_.read_bytes+=s.data.size();
        s.id=id;s.active=true;s.ref=!pred;s.pred=pred;
        if(p_==Policy::lru)push_front(i);
        lookup_.emplace(id,i);
        stats_.peak_resident=std::max(stats_.peak_resident,u64(lookup_.size()));
        if(pred) ++stats_.prefetch_loads; else ++stats_.demand_loads;
        return i;
    }
public:
    Cache(Reader &r,Policy p,size_t capacity,bool prefetch)
        :r_(r),p_(p),prefetch_(prefetch) {
        if(!capacity || capacity>65536 || capacity> (1ULL<<30)/r.shape().bytes)throw std::runtime_error("invalid cache capacity (1 GiB maximum payload)");
        slots_.reserve(capacity);lookup_.reserve(capacity);
        for(size_t i=0;i<capacity;++i)slots_.emplace_back(r.shape().bytes);
    }
    // Validate the payload before prefetch may overwrite its slot. Never expose a dangling view.
    void demand(u64 id) {
        const auto start=Time::now(); ++stats_.requests;
        if(id>=r_.shape().blocks)throw std::runtime_error("demand outside dataset");
        auto it=lookup_.find(id);
        size_t i;
        if(it==lookup_.end()) {++stats_.misses; i=load(id,false);}
        else {
            ++stats_.hits;i=it->second;
            if(slots_[i].pred) {++stats_.prefetch_useful;slots_[i].pred=false;}
            touch(i);slots_[i].ref=true;
        }
        if(!correct(r_.shape(),id,slots_[i].data))throw std::runtime_error("cache corruption");
        stats_.checksum=mix(stats_.checksum^get64(slots_[i].data,0)^mix(id));
        stats_.demand_ns+=elapsed(start);
        if(have_prev_ && id==prev_+1)++run_;else run_=0;
        prev_=id;have_prev_=true;
        if(prefetch_ && run_>=1 && id+1<r_.shape().blocks && slots_.size()>1) {
            const auto t=Time::now(); ++stats_.prefetch_attempts;
            if(lookup_.count(id+1))++stats_.prefetch_existing;else load(id+1,true);
            stats_.prefetch_ns+=elapsed(t);
        }
    }
    Stats stats() const {return stats_;}
    u64 prefetched_resident() const {
        u64 n=0; for(const auto&s:slots_) if(s.active&&s.pred)++n;return n;
    }
    u64 resident()const{return lookup_.size();}
};
inline std::vector<u64> trace(std::string pattern,u64 count,u64 blocks,u64 seed) {
    if(!count||count>1000000||!blocks)throw std::runtime_error("invalid trace size");
    std::vector<u64> v;v.reserve(count);
    std::mt19937_64 rng(seed);
    const u64 hot=std::max<u64>(1,blocks/32);
    u64 stride=std::max<u64>(1,blocks/16+1);
    for(u64 i=0;i<count;++i) {
        if(pattern=="sequential")v.push_back(i%blocks);
        else if(pattern=="strided")v.push_back((i*stride)%blocks);
        else if(pattern=="mixed")v.push_back((rng()%5==0)?rng()%blocks:rng()%hot);
        else if(pattern=="shift") {
            const u64 phase=(i*4/count)%4;
            v.push_back((phase*(blocks/4)+rng()%hot)%blocks);
        } else throw std::runtime_error("unknown workload");
    }
    return v;
}
}

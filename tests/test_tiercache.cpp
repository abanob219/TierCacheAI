#include "tiercache.hpp"
#include <cassert>
#include <cstdio>
#include <iostream>
using namespace tc;
int main() {
    const std::string f="build/test.blocks";generate(f,{16,64,42});
    Reader r(f);
    for(auto p:{Policy::lru,Policy::clock}) {
        Cache c(r,p,2,false);
        for(u64 id:{0,1,0,2,0,1})c.demand(id);
        auto s=c.stats();assert(s.requests==6);assert(s.hits+s.misses==6);
        assert(s.peak_resident<=2 && c.resident()<=2);assert(s.read_bytes==s.misses*64);
        if(p==Policy::lru){assert(s.hits==2&&s.misses==4&&s.evictions==2);}
        if(p==Policy::clock){assert(s.hits==1&&s.misses==5&&s.evictions==3);}
        Cache pref(r,p,3,true);
        for(u64 id:{0,1,2,3,4})pref.demand(id);
        s=pref.stats();assert(s.hits==3&&s.misses==2&&s.prefetch_loads==4&&s.prefetch_useful==3);
        assert(s.prefetch_loads==s.prefetch_useful+s.prefetch_wasted+pref.prefetched_resident());
        assert(s.read_bytes==(s.demand_loads+s.prefetch_loads)*64);
        Cache plain(r,p,3,false);
        for(u64 id:{0,1,2,3,4})plain.demand(id);
        assert(plain.stats().checksum==s.checksum);
    }
    auto check=trace("mixed",500,16,42);assert(check==trace("mixed",500,16,42));
    assert(check!=trace("mixed",500,16,43));
    for(auto id:check)assert(id<16);
    Bytes b(64);r.read(10,b);assert(correct(r.shape(),10,b));b[0]^=1;assert(!correct(r.shape(),10,b));
    bool rejected=false;try {r.read(16,b);}catch(const std::runtime_error&){rejected=true;}assert(rejected);
    {
        std::fstream out(f,std::ios::binary|std::ios::in|std::ios::out);out.seekg(header_size);char ch;out.get(ch);out.seekp(header_size);out.put(ch^1);
    }
    rejected=false;try {Reader bad(f);bad.read(0,b);}catch(const std::runtime_error&){rejected=true;}assert(rejected);
    {std::ofstream out(f,std::ios::binary|std::ios::trunc);out<<"short";}
    rejected=false;try{Reader bad(f);}catch(const std::runtime_error&){rejected=true;}assert(rejected);
    std::remove(f.c_str());std::cout<<"All C++ unit tests passed.\n";
}

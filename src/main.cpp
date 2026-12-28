#include "tiercache.hpp"
#include <cstdlib>
#include <iostream>
#include <iomanip>
using namespace tc;
static u64 number(const char*s) {
    std::string x(s);if(x.empty()||x.find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error("expected unsigned decimal");
    size_t p=0;auto v=std::stoull(x,&p);if(p!=x.size()) throw std::runtime_error("bad number");return v;
}
static void run(const std::string&file,const std::string&work,const std::string&policy_name,u64 cap,u64 n,bool pf,u64 seed,bool comma) {
    Reader r(file);
    auto t=trace(work,n,r.shape().blocks,seed);
    Cache cache(r,policy(policy_name),cap,pf);
    const auto start=Time::now();
    for(auto id:t)cache.demand(id);
    const auto ns=elapsed(start);
    auto s=cache.stats();
    if(comma)std::cout<<",\n";
    std::cout<<"{\"workload\":\""<<work<<"\",\"policy\":\""<<policy_name<<"\",\"prefetch\":"<<(pf?"true":"false")
    <<",\"capacity_blocks\":"<<cap<<",\"block_bytes\":"<<r.shape().bytes<<",\"dataset_blocks\":"<<r.shape().blocks
    <<",\"capacity_payload_bytes\":"<<cap*r.shape().bytes;
#define FIELD(f) std::cout<<",\"" #f "\":"<<s.f
    FIELD(requests);FIELD(hits);FIELD(misses);FIELD(evictions);FIELD(demand_loads);FIELD(prefetch_attempts);FIELD(prefetch_existing);
    FIELD(prefetch_loads);FIELD(prefetch_useful);FIELD(prefetch_wasted);FIELD(read_bytes);FIELD(peak_resident);
    FIELD(demand_ns);FIELD(read_ns);FIELD(prefetch_ns);
#undef FIELD
    std::cout<<",\"prefetch_unconsumed\":"<<cache.prefetched_resident()<<",\"elapsed_ns\":"<<ns
      <<",\"checksum\":\""<<std::hex<<s.checksum<<std::dec<<"\"}";
}
int main(int argc,char**argv) {
    try {
        if(argc==6 && std::string(argv[1])=="generate") {
            generate(argv[2],{number(argv[3]),number(argv[4]),number(argv[5])});std::cout<<"Generated validated block dataset\n";
        } else if(argc==9 && std::string(argv[1])=="run") {
            auto pf=number(argv[7]);if(pf>1)throw std::runtime_error("prefetch is 0 or 1");
            run(argv[2],argv[3],argv[4],number(argv[5]),number(argv[6]),pf,number(argv[8]),false);std::cout<<"\n";
        } else if(argc==5 && std::string(argv[1])=="benchmark") {
            const u64 n=number(argv[3]),seed=number(argv[4]);bool comma=false;
            std::cout<<"[\n";
            for(auto w:{"sequential","strided","mixed","shift"})
            for(auto p:{"lru","clock"})
            for(u64 cap:{16,64,256})
            for(bool pf:{false,true}) {run(argv[2],w,p,cap,n,pf,seed,comma);comma=true;}
            std::cout<<"\n]\n";
        } else {
            std::cerr<<"Usage:\n  tiercache generate FILE BLOCKS BLOCK_BYTES SEED\n  tiercache run FILE WORKLOAD POLICY CAPACITY REQUESTS PREFETCH SEED\n  tiercache benchmark FILE REQUESTS SEED\n";return 2;
        }
    } catch(const std::exception&e) {std::cerr<<"error: "<<e.what()<<"\n";return 1;}
}

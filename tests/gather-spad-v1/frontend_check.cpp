#include "VGatherSpadFrontendCheck.h"
#include "verilated.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static void check(bool ok,const char *why) {
    if(!ok) {std::fprintf(stderr,"[FAIL] %s\n",why);std::exit(1);}
}
static void tick(VGatherSpadFrontendCheck &d) {d.clock=0;d.eval();d.clock=1;d.eval();}
static void reset(VGatherSpadFrontendCheck &d) {
    d.io_inValid=0;d.io_outReady=1;d.io_dmaReady=0;d.io_dmaBusy=0;d.io_dmaCompleted=0;
    d.io_funct=0;d.io_rs1=0;d.io_rs2=0;d.reset=1;
    for(int i=0;i<4;i++)tick(d);
    d.reset=0;tick(d);check(!d.io_busy,"reset busy");
}
static void send(VGatherSpadFrontendCheck &d,unsigned fn,uint64_t a,uint64_t b) {
    d.io_inValid=1;d.io_funct=fn;d.io_rs1=a;d.io_rs2=b;
    for(int i=0;i<100;i++) {
        d.clock=0;d.eval();bool fire=d.io_inReady;tick(d);
        if(fire){d.io_inValid=0;return;}
    }
    check(false,"command input timeout");
}
struct Req {uint64_t src,dst;unsigned lane,cols,scale,spad;};
static Req observe(VGatherSpadFrontendCheck &d) {
    return {d.io_src,d.io_dst,d.io_lane,d.io_cols,d.io_scale,unsigned(d.io_dstSpad)};
}
static bool same(Req a,Req b) {
    return a.src==b.src && a.dst==b.dst && a.lane==b.lane && a.cols==b.cols && a.scale==b.scale && a.spad==b.spad;
}
static void exercise(VGatherSpadFrontendCheck &d,unsigned rows,const std::vector<unsigned> &channels,
                     bool spad,unsigned pattern,const char *negative=nullptr) {
    reset(d);
    unsigned k=0;for(auto c:channels)k+=c;
    unsigned stride=spad?((k+31)/32)*32:k+13;
    if(negative && !std::strcmp(negative,"--negative-stride"))stride++;
    const uint64_t base=spad?4090:0x3f90000040ULL;
    send(d,26,base,uint64_t(rows)|(uint64_t(k)<<16)|(uint64_t(stride)<<32)|
         (uint64_t(channels.size())<<48)|(uint64_t(spad)<<51));
    std::vector<Req> expected;
    unsigned offset=0;
    for(unsigned b=0;b<channels.size();b++) {
        uint64_t src=0x3f80000001ULL+b*0x100000;
        unsigned srcStride=channels[b]+7,scale=0x0c000003+b;
        unsigned configOffset=offset;
        if(negative && !std::strcmp(negative,"--negative-overlap") && b==1)configOffset--;
        send(d,27,src,uint64_t(srcStride)|(uint64_t(channels[b])<<16)|(uint64_t(configOffset)<<32)|(uint64_t(b)<<48));
        send(d,28,scale,b);
        for(unsigned r=0;r<rows;r++) for(unsigned c=0;c<channels[b];) {
            unsigned col=offset+c,lane=spad?col%32:0;
            unsigned n=std::min(channels[b]-c,spad?32-lane:32);
            uint64_t dst=spad?base+((r/32)*((k+31)/32)+col/32)*32+r%32:
                                  base+uint64_t(r)*stride+col;
            expected.push_back({src+uint64_t(r)*srcStride+c,dst,lane,n,scale,unsigned(spad)});
            c+=n;
        }
        offset+=channels[b];
    }
    send(d,29,0,0);tick(d);
    if(negative){for(int i=0;i<20;i++)tick(d);check(false,"invalid config did not assert");}
    d.io_dmaBusy=1;
    // Queue a following ordinary instruction: it must wait for completion.
    send(d,3,0x80001000,0x10001000000000ULL);
    unsigned seen=0;bool stalled=false;Req held{};
    for(unsigned cycle=0;cycle<100000 && seen<expected.size();cycle++) {
        d.io_dmaReady=cycle>=19 && (cycle+pattern)%5!=0 && (cycle+pattern)%7!=0;
        d.clock=0;d.eval();
        check(d.io_busy && !d.io_outValid,"premature frontend release");
        if(stalled)check(d.io_dmaValid && same(held,observe(d)),"request changed under backpressure");
        if(d.io_dmaValid && d.io_dmaReady) {
            check(same(observe(d),expected[seen]),"source, tiled destination, lane, length, scale or order mismatch");
            seen++;
        }
        stalled=d.io_dmaValid && !d.io_dmaReady;if(stalled)held=observe(d);
        tick(d);
    }
    check(seen==expected.size(),"fragment stream timeout");
    for(int i=0;i<7;i++){tick(d);check(d.io_busy && !d.io_outValid,"completed before DMA drain");}
    d.io_dmaBusy=0;
    for(int i=0;i<7;i++){tick(d);check(d.io_busy && !d.io_outValid,"ignored explicit write-completed dependency");}
    d.io_dmaCompleted=1;tick(d);d.io_dmaCompleted=0;
    bool passed=false;
    for(int i=0;i<8;i++) {
        d.clock=0;d.eval();
        if(d.io_outValid){check(!passed && d.io_outFunct==3,"following command changed or duplicated");passed=true;}
        tick(d);
    }
    check(passed && !d.io_busy,"completion failed to release following command");
}
int main(int argc,char **argv) {
    Verilated::commandArgs(argc,argv);VGatherSpadFrontendCheck d;
    if(argc>1 && !std::strncmp(argv[1],"--negative-",11)) {
        exercise(d,4,{16,32},true,0,argv[1]);return 1;
    }
    unsigned count=0;
    const std::vector<std::vector<unsigned>> branches={{16,32},{7,33,25,1},{32,32,32,32},{1},{256,128}};
    for(bool spad:{false,true})for(unsigned rows:{1,4,31,32,33,65})
        for(auto &cs:branches)for(unsigned pattern=0;pattern<4;pattern++) {
            exercise(d,rows,cs,spad,pattern);count++;
        }
    std::printf("[PASS] frontend cases=%u: legacy DRAM, SPAD DIM32 tile layout, 1..4 branches, channel/I/K tails, bank boundary, backpressure, completion ordering\n",count);
}

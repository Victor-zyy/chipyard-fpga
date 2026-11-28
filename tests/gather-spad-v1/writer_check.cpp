#include "VGatherSpadWriterCheck.h"
#include "verilated.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>

static void check(bool ok,const char *why) {
    if(!ok){std::fprintf(stderr,"[FAIL] %s\n",why);std::exit(1);}
}
static void tick(VGatherSpadWriterCheck &d){d.clock=0;d.eval();d.clock=1;d.eval();}
static void reset(VGatherSpadWriterCheck &d) {
    d.io_inValid=0;d.io_allowWrite=15;d.io_normalValid=0;d.io_readValid=0;
    d.io_row=0;d.io_lane=0;d.io_cols=1;d.io_tag=0;d.io_normalRow=0;d.io_normalMask=0;
    d.io_readBank=0;d.io_readRow=0;
    for(int i=0;i<8;i++){d.io_data[i]=0;d.io_normalData[i]=0;}
    d.reset=1;for(int i=0;i<4;i++)tick(d);d.reset=0;tick(d);
}
struct Fragment {unsigned row,lane,cols,tag;std::array<uint8_t,32> data;};
static uint8_t byte(const uint32_t *p,unsigned n){return (p[n/4]>>(8*(n%4)))&255;}
// Chisel Vec ports are flattened into separate Verilator members.
static unsigned writeRow(VGatherSpadWriterCheck &d,unsigned b) {
    switch(b){case 0:return d.io_writeRow_0;case 1:return d.io_writeRow_1;
              case 2:return d.io_writeRow_2;default:return d.io_writeRow_3;}
}
static uint32_t writeMask(VGatherSpadWriterCheck &d,unsigned b) {
    switch(b){case 0:return d.io_writeMask_0;case 1:return d.io_writeMask_1;
              case 2:return d.io_writeMask_2;default:return d.io_writeMask_3;}
}
static const uint32_t *writeData(VGatherSpadWriterCheck &d,unsigned b) {
    switch(b){case 0:return d.io_writeData_0.data();case 1:return d.io_writeData_1.data();
              case 2:return d.io_writeData_2.data();default:return d.io_writeData_3.data();}
}
static Fragment fragment(unsigned n) {
    Fragment f{};f.row=(n*37)%256;f.lane=(n*13)%32;f.cols=1+(n*7)%(32-f.lane);f.tag=n%32;
    if(n%17==0){f.lane=0;f.cols=32;}
    for(unsigned i=0;i<32;i++)f.data[i]=(n*53+i*17)&255;
    return f;
}
static void offer(VGatherSpadWriterCheck &d,const Fragment &f) {
    d.io_inValid=1;d.io_row=f.row;d.io_lane=f.lane;d.io_cols=f.cols;d.io_tag=f.tag;
    for(unsigned i=0;i<8;i++)d.io_data[i]=uint32_t(f.data[4*i])|(uint32_t(f.data[4*i+1])<<8)|
        (uint32_t(f.data[4*i+2])<<16)|(uint32_t(f.data[4*i+3])<<24);
}
int main(int argc,char **argv) {
    Verilated::commandArgs(argc,argv);VGatherSpadWriterCheck d;reset(d);
    if(argc>1 && !std::strncmp(argv[1],"--negative-",11)) {
        auto f=fragment(0);f.row=!std::strcmp(argv[1],"--negative-row")?256:0;
        f.lane=!std::strcmp(argv[1],"--negative-fragment")?31:0;f.cols=2;
        offer(d,f);for(int i=0;i<10;i++)tick(d);check(false,"invalid fragment did not assert");
    }
    if(argc>1 && !std::strcmp(argv[1],"--watchdog")) {
        d.io_allowWrite=0;offer(d,fragment(0));tick(d);d.io_inValid=0;
        for(unsigned i=0;i<(1U<<20)+8;i++)tick(d);
        check(d.io_stalled && d.io_busy && d.io_committed==0,"blocked writer lost sticky stall diagnostic or retired early");
        d.io_allowWrite=15;for(int i=0;i<8;i++)tick(d);
        check(!d.io_busy && d.io_committed==1 && d.io_stalled,"stall recovery changed data accounting");
        puts("[PASS] writer stall diagnostic: 2^20 blocked cycles, no early commit, drain, sticky cause retained");return 0;
    }
    std::array<std::array<uint8_t,32>,256> memory{};
    // Initialize every actual SRAM byte through the normal writer port.
    for(int i=0;i<8;i++)d.io_normalData[i]=0x55555555;
    d.io_normalMask=0xffffffff;d.io_normalValid=15;
    for(unsigned row=0;row<64;row++){d.io_normalRow=row;tick(d);}
    d.io_normalValid=0;for(auto &row:memory)row.fill(0x55);
    std::deque<Fragment> pending;unsigned sent=0,committed=0;
    const unsigned total=4096;
    for(unsigned cycle=0;cycle<100000 && committed<total;cycle++) {
        Fragment offered=fragment(sent);
        if(sent<total)offer(d,offered);else d.io_inValid=0;
        d.io_allowWrite=cycle<80?0:((cycle%11==0)?0:((cycle*5)^9)&15);
        d.io_normalValid=cycle>=80 && cycle%3==0?((cycle*7)&15):0;
        d.io_normalRow=(cycle*3)%64;d.io_normalMask=0x00ff00ffU^(cycle*7919);
        for(unsigned i=0;i<8;i++)d.io_normalData[i]=0x10203040U+cycle*13+i;
        d.clock=0;d.eval();
        bool accepted=d.io_inValid && d.io_inReady;
        if(accepted)pending.push_back(offered);
        if(d.io_gatherFire) {
            check(!pending.empty(),"write without accepted fragment");
            const auto &f=pending.front();unsigned bank=f.row/64;
            check(d.io_writtenTag==f.tag && (d.io_writeFire&(1U<<bank)),"tag or physical write handshake mismatch");
            check(!(d.io_normalValid&(1U<<bank)),"Gather stole normal writer priority");
            uint32_t mask=f.cols==32?0xffffffffU:((1U<<f.cols)-1)<<f.lane;
            check(writeRow(d,bank)==f.row%64 && writeMask(d,bank)==mask,"row or byte mask mismatch");
            for(unsigned c=0;c<f.cols;c++) {
                check(byte(writeData(d,bank),c+f.lane)==f.data[c],"shifted data mismatch");
                memory[f.row][c+f.lane]=f.data[c];
            }
            pending.pop_front();committed++;
        }
        for(unsigned b=0;b<4;b++)if((d.io_writeFire&(1U<<b)) && (d.io_normalValid&(1U<<b))) {
            check(writeRow(d,b)==d.io_normalRow && writeMask(d,b)==d.io_normalMask,"normal writer changed");
            for(unsigned c=0;c<32;c++)if(d.io_normalMask&(1U<<c)) {
                auto value=byte(d.io_normalData.data(),c);
                check(byte(writeData(d,b),c)==value,"normal data changed");
                memory[b*64+d.io_normalRow][c]=value;
            }
        }
        tick(d);if(accepted)sent++;
        check(d.io_accepted==sent && d.io_committed==committed,"accepted/committed accounting mismatch");
        if(cycle==79)check(d.io_committed==0 && d.io_busy && !d.io_inReady,"queue failed to backpressure under bank stall");
    }
    check(sent==total && committed==total && pending.empty(),"writer timeout");
    d.io_inValid=0;d.io_normalValid=0;d.io_allowWrite=15;tick(d);check(!d.io_busy,"busy after drain");
    // Read back the real ScratchpadBank memories, including untouched mask lanes.
    for(unsigned row=0;row<256;row++) {
        d.io_readBank=row/64;d.io_readRow=row%64;d.io_readValid=1;
        d.clock=0;d.eval();check(d.io_readReady,"read request unexpectedly stalled");tick(d);d.io_readValid=0;
        bool found=false;
        for(int t=0;t<8;t++) {
            d.clock=0;d.eval();
            if(d.io_readOutValid) {
                for(unsigned c=0;c<32;c++)check(byte(d.io_readData.data(),c)==memory[row][c],"SRAM readback mismatch, masked bytes clobbered");
                found=true;tick(d);break;
            }
            tick(d);
        }
        check(found,"SRAM readback timeout");
    }
    puts("[PASS] writer 4096 fragments: byte mask/data/tag, all banks, registered queue, bank backpressure, normal-writer priority, real SRAM readback");
}

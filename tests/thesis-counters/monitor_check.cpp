#include "VThesisPerfMonitorCheck.h"
#include "verilated.h"
#include <cstdio>
#include <cstring>

static void tick(VThesisPerfMonitorCheck &d) {
    d.clock=0;d.eval();d.clock=1;d.eval();
}
int main(int argc,char **argv) {
    Verilated::commandArgs(argc,argv);
    VThesisPerfMonitorCheck d;
    d.reset=1;d.io_begin=0;d.io_end=0;d.io_tag=0;
    d.io_eventIncrement=0;d.io_byteIncrement=0;
    tick(d);tick(d);d.reset=0;tick(d);
    const bool negative=argc==2 && !std::strcmp(argv[1],"--unmatched-end");
    if(negative) {d.io_tag=99;d.io_end=1;tick(d);return 2;}
    d.io_tag=7;d.io_begin=1;d.io_eventIncrement=99;d.io_byteIncrement=999;tick(d);
    d.io_begin=0;
    d.io_eventIncrement=1;d.io_byteIncrement=16;tick(d);
    d.io_eventIncrement=0;d.io_byteIncrement=4;tick(d);
    d.io_eventIncrement=1;d.io_byteIncrement=64;tick(d);
    d.io_end=1;d.io_eventIncrement=99;d.io_byteIncrement=999;tick(d);
    d.io_end=0;tick(d);tick(d);
    d.io_tag=8;d.io_begin=1;tick(d);d.io_begin=0;
    d.io_eventIncrement=0;d.io_byteIncrement=0;tick(d);
    d.io_eventIncrement=1;d.io_byteIncrement=8;tick(d);
    d.io_end=1;tick(d);d.final();
    std::puts("THESIS_MONITOR_STIMULUS_END status=PASS");return 0;
}

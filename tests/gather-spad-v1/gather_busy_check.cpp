#include "VGatherBusyCheck.h"
#include "verilated.h"
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <vector>

struct Command { unsigned fn; uint64_t a, b; };
struct Event { bool input, output, dma; Command command; };
static void require(bool ok, const char *why) {
    if (!ok) { std::fprintf(stderr, "[FAIL] %s\n", why); std::exit(1); }
}
static Event tick(VGatherBusyCheck &d) {
    d.clock=0; d.eval();
    require(!d.io_outValid || d.io_busy,
        "ordinary command in ExactGather passthrough queue is missing from busy");
    require(!d.io_dmaBusy || d.io_busy, "pending DMA is missing from busy");
    Event e{bool(d.io_inValid && d.io_inReady), bool(d.io_outValid && d.io_outReady),
        bool(d.io_dmaValid && d.io_dmaReady), {d.io_outFunct, d.io_outRs1, d.io_outRs2}};
    d.clock=1; d.eval();
    return e;
}
static void reset(VGatherBusyCheck &d) {
    d.reset=1; d.io_inValid=0; d.io_outReady=0;
    d.io_funct=0; d.io_rs1=0; d.io_rs2=0;
    d.io_dmaReady=0; d.io_dmaBusy=0; d.io_dmaCompleted=0;
    for (unsigned i=0;i<4;i++) { d.clock=0; d.eval(); d.clock=1; d.eval(); }
    d.reset=0; tick(d);
    require(!d.io_busy, "idle after reset");
}
static void offer(VGatherBusyCheck &d, Command c) {
    d.io_inValid=1; d.io_funct=c.fn; d.io_rs1=c.a; d.io_rs2=c.b;
}
static bool equal(Command a, Command b) { return a.fn==b.fn && a.a==b.a && a.b==b.b; }
static void send(VGatherBusyCheck &d, Command c) {
    offer(d,c);
    unsigned n=0;
    while (!tick(d).input) require(++n<100, "command acceptance timeout");
    d.io_inValid=0;
}
int main(int argc, char **argv) {
    Verilated::commandArgs(argc,argv);
    // Single MVOUT: upstream empties immediately while the real inputQ holds it.
    VGatherBusyCheck d;
    reset(d);
    const Command mvout{3,0x80007040ULL,0x00100010a0000200ULL};
    send(d,mvout);
    for (unsigned i=0;i<20;i++) {
        auto e=tick(d);
        require(d.io_busy && d.io_outValid && equal(e.command,mvout),
            "stalled single MVOUT lost busy or payload");
    }
    d.io_outReady=1;
    require(tick(d).output, "MVOUT did not drain");
    tick(d); require(!d.io_busy, "busy stuck after passthrough drain");
    puts("[PASS] isolated MVOUT: upstream empty, 20-cycle backpressure, drain");

    // Saturation, refill, simultaneous enqueue/dequeue, and valid bubbles.
    const unsigned functions[]={0,1,2,3,4,5,6,7,8,9,14,15,23,30,35,126};
    for (unsigned pattern=0;pattern<16;pattern++) {
        reset(d);
        std::vector<Command> commands;
        for (unsigned i=0;i<96;i++) commands.push_back({functions[i%16],
            0x80000000ULL+i*64,0x0010001000000000ULL+i});
        std::deque<Command> pending;
        unsigned sent=0, received=0; bool offering=false;
        for (unsigned t=0;t<2000 && received<commands.size();t++) {
            if (!offering && sent<commands.size() && (t+pattern)%5!=0) offering=true;
            if (offering) offer(d,commands[sent]); else d.io_inValid=0;
            d.io_outReady=t>=20 && (t+pattern)%4!=0 && (t+pattern)%7!=0;
            auto e=tick(d);
            if (e.output) {
                require(!pending.empty() && equal(e.command,pending.front()),
                    "passthrough lost, reordered or changed a command");
                pending.pop_front(); received++;
            }
            if (e.input) { pending.push_back(commands[sent++]); offering=false; }
        }
        d.io_inValid=0; d.io_outReady=1; tick(d);
        require(sent==96 && received==96 && pending.empty() && !d.io_busy,
            "stream timeout or busy stuck after drain");
    }
    puts("[PASS] 16 backpressure patterns, 1536 ordinary commands preserved");

    // Ensure the queue fix preserves locally consumed config / execute semantics.
    reset(d); d.io_outReady=1;
    send(d,{26,0x80009000ULL,1ULL|(16ULL<<16)|(16ULL<<32)|(1ULL<<48)});
    tick(d); tick(d); require(!d.io_busy && !d.io_outValid, "bounds config drain");
    send(d,{27,0x80008000ULL,16ULL|(16ULL<<16)});
    tick(d); tick(d); require(!d.io_busy && !d.io_outValid, "branch config drain");
    send(d,{28,0x12345678,0});
    tick(d); tick(d); require(!d.io_busy && !d.io_outValid, "scale config drain");
    send(d,{29,0,0}); tick(d);
    for (unsigned i=0;i<12;i++) {
        d.clock=0; d.eval();
        require(d.io_busy && d.io_dmaValid && !d.io_outValid &&
            d.io_dmaSrc==0x80008000ULL && d.io_dmaDst==0x80009000ULL &&
            d.io_dmaCols==16 && d.io_dmaScale==0x12345678, "gather DMA request changed");
        tick(d);
    }
    d.io_dmaReady=1; d.io_dmaBusy=1;
    require(tick(d).dma, "gather DMA request missing");
    for (unsigned i=0;i<12;i++) { tick(d); require(d.io_busy, "gather completed too early"); }
    d.io_dmaBusy=0;
    for (unsigned i=0;i<4;i++) { tick(d); require(d.io_busy, "gather lost wait-completion busy"); }
    d.io_dmaCompleted=1; tick(d); d.io_dmaCompleted=0; tick(d);
    require(!d.io_busy && !d.io_outValid, "gather completion failed to drain");
    d.io_dmaBusy=1; tick(d); require(d.io_busy, "DMA-only busy missing");
    d.io_dmaBusy=0; tick(d); require(!d.io_busy, "DMA-only busy failed to clear");
    puts("[PASS] Gather config, request backpressure, DMA drain and completion preserved");
    puts("[PASS] ExactGather busy regression (module RTL, not full SoC/board)");
}

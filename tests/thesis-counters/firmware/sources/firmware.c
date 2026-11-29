/* Executes on the real simulated Rocket/Gemmini. No Linux or host arithmetic
 * stand-in is used for the measured accelerator path. Expected data are built
 * offline, and comparisons/printf/readback are outside each measurement window.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "include/gemmini.h"
#include "workload.h"

#if DIM!=32 || BANK_NUM!=4 || BANK_ROWS!=4096 || ACC_ROWS!=1024 || MAX_BYTES!=64
#error "Thesis suite requires DIM32 SP512 ACC128 DMA64"
#endif
#ifndef HAS_EXACT_GATHER_SPAD
#error "Gather-SPAD simulation configuration is required"
#endif
#define ALIGN64 __attribute__((aligned(64)))
#define ACC_BASE UINT32_C(0x80000000)
#define ACC_FULL UINT32_C(0x20000000)
#define MAGIC UINT64_C(0x5448504300000000)
extern volatile unsigned th_mode;
extern const unsigned char th_source[],th_weights[],th_bias[],th_reference[],th_lut[];
static inline void publish(void) {__asm__ volatile("fence rw,rw" ::: "memory");}
static inline void drain(void) {gemmini_fence();publish();}
static inline void window(unsigned id,unsigned end) {
    uint64_t result,magic=MAGIC,token=((uint64_t)id<<1)|end;
    publish();ROCC_INSTRUCTION(XCUSTOM_ACC,result,magic,token,k_COUNTER);publish();
    (void)result;
}
extern void tohost_exit(uintptr_t code) __attribute__((noreturn));
void __assert_func(const char *file,int line,const char *function,const char *expression) {
    printf("THESIS_ASSERT file=%s line=%d function=%s expression=%s\n",file,line,function,expression);
    tohost_exit(3);
}
uintptr_t handle_trap(uintptr_t cause,uintptr_t epc,uintptr_t regs[32]) {
    (void)regs;printf("THESIS_TRAP cause=%lu epc=%lx\n",(unsigned long)cause,(unsigned long)epc);
    tohost_exit(2);
}
static int equal(const char *label,const void *a,const void *b,size_t n) {
    const unsigned char *x=a,*y=b;
    for(size_t i=0;i<n;i++) if(x[i]!=y[i]) {
        printf("THESIS_MISMATCH name=%s byte=%lu got=%u expected=%u\n",label,(unsigned long)i,x[i],y[i]);
        return 1;
    }
    return 0;
}
static int guard(const char *label,const void *a,size_t n) {
    const unsigned char *x=a;
    for(size_t i=0;i<n;i++)if(x[i]!=0xa7){printf("THESIS_GUARD_FAIL name=%s byte=%lu\n",label,(unsigned long)i);return 1;}
    return 0;
}
static uint64_t digest(const void *a,size_t n) {
    const uint8_t *p=a;uint64_t h=UINT64_C(14695981039346656037);
    for(size_t i=0;i<n;i++)h=(h^p[i])*UINT64_C(1099511628211);
    return h;
}

#if TH_KIND==0
static elem_t output[128] ALIGN64;
static int execute(void) {
    gemmini_config_ld(32);gemmini_config_st(32);drain();
    window(1,0);gemmini_extended_mvin(th_source,0,32,4);drain();window(1,1);
    window(2,0);gemmini_extended_mvout(output,0,32,4);drain();window(2,1);
    return equal("calibration128",output,th_source,128);
}
#elif TH_KIND==1
static struct {uint8_t pre[64];elem_t data[TH_M*32];uint8_t post[64];} output ALIGN64;
static acc_t intermediate[TH_M*32] ALIGN64;
static int half_rne(int x) {
    unsigned mag=x<0?(unsigned)-x:(unsigned)x;
    unsigned q=mag/2;if((mag&1)&&(q&1))q++;
    int v=x<0?-(int)q:(int)q;return v< -128?-128:v>127?127:v;
}
static int execute(void) {
    if(th_mode!=1 && th_mode!=2)return 1;
    memset(&output,0xa7,sizeof output);
    window(9,0);gemmini_load_silu_lut((const elem_t *)th_lut);drain();window(9,1);
    gemmini_config_ld(32*sizeof(acc_t));drain();
    window(10,0);
    gemmini_extended_mvin(th_source,ACC_BASE,32,TH_M);
    if(th_mode==2) {
        gemmini_extended_config_st_twoscale_silu_loaded(32,0.5f);
        gemmini_extended_mvout(output.data,ACC_BASE,32,TH_M);drain();
    } else {
        gemmini_extended_config_st(32*sizeof(acc_t),NO_ACTIVATION,ACC_SCALE_IDENTITY);
        gemmini_extended_mvout(intermediate,ACC_BASE|ACC_FULL,32,TH_M);drain();
        for(unsigned i=0;i<TH_M*32;i++)output.data[i]=((const elem_t *)th_lut)[(uint8_t)(int8_t)half_rne(intermediate[i])];
    }
    window(10,1);
    return equal("silu",output.data,th_reference,sizeof output.data) ||
        guard("silu.pre",output.pre,64)||guard("silu.post",output.post,64);
}
#elif TH_KIND==2
/* Modes: 3 DRAM serial, 4 SPAD single-buffer, 5 SPAD ping-pong serial,
 * 6 SPAD ping-pong overlap. Modes 5/6 differ only in an intermediate fence.
 * INT32 C deliberately isolates Gather/Matmul from activation effects.
 */
static struct {uint8_t pre[64];acc_t data[TH_M*TH_N];uint8_t post[64];} output ALIGN64;
static elem_t temporary[256*TH_K] ALIGN64;
static elem_t seed[(TH_A_ROWS+1)*32] ALIGN64,readback[(TH_A_ROWS+1)*32] ALIGN64;
extern const unsigned char th_shadow0[],th_shadow1[];
static void rows_io(elem_t *data,unsigned base,unsigned count,int write) {
    if(write) {gemmini_config_ld(32);} else {gemmini_config_st(32);}
    for(unsigned r=0;r<count;r+=32) {
        unsigned n=count-r<32?count-r:32;
        if(write) {gemmini_extended_mvin(data+(size_t)r*32,base+r,32,n);}
        else {gemmini_extended_mvout(data+(size_t)r*32,base+r,32,n);}
    }
    drain();
}
static void setup(void) {
    gemmini_extended_config_ex(WEIGHT_STATIONARY,NO_ACTIVATION,0,1,false,false);
    gemmini_config_norm(0,0,0,0,0,0,0);
    gemmini_extended_config_st(TH_N*sizeof(acc_t),NO_ACTIVATION,ACC_SCALE_IDENTITY);
    gemmini_extended3_config_ld(TH_K,MVIN_SCALE_IDENTITY,false,0);
    gemmini_extended3_config_ld(TH_N,MVIN_SCALE_IDENTITY,false,1);
    gemmini_extended3_config_ld(0,MVIN_SCALE_IDENTITY,false,2);
}
static unsigned aid(unsigned i) {return th_mode>=5?1+(i&1):1;}
static void fill(unsigned index) {
    const struct th_job *j=&th_jobs[index];
    struct gemmini_exact_gather_branch bs[4]={0};
    for(unsigned b=0;b<TH_BRANCHES;b++) {
        bs[b]=(struct gemmini_exact_gather_branch){
            (const elem_t *)th_source+th_branch[b].source_offset+(size_t)j->row*th_branch[b].stride,
            th_branch[b].stride,th_branch[b].channels,th_branch[b].destination,
            th_branch[b].multiplier,th_branch[b].shift};
    }
    gemmini_loop_exact_gather(th_mode==3?(uintptr_t)temporary:(aid(index)-1)*(BANK_NUM*BANK_ROWS/2),
        j->rows,TH_K,th_mode==3?TH_K:((TH_K+31)/32)*32,bs,TH_BRANCHES,th_mode!=3);
}
static void compute(unsigned index) {
    const struct th_job *j=&th_jobs[index];
    const elem_t *b=j->reload?(const elem_t *)th_weights+j->column:NULL;
    sp_tiled_matmul_ws(th_mode==3?temporary:NULL,b,(const acc_t *)th_bias+j->column,
        output.data+(size_t)j->row*TH_N+j->column,1,1,1,j->i,j->j,j->k,
        j->pad_i,j->pad_j,j->pad_k,TH_K,TH_N,TH_N,TH_N,
        false,false,true,false,false,true,NO_ACTIVATION,aid(index),j->bid);
}
static int execute(void) {
    if(th_mode<3 || th_mode>6)return 1;
    memset(&output,0xa7,sizeof output);memset(seed,0x55,sizeof seed);
    rows_io(seed,0,TH_A_ROWS+1,1);rows_io(seed,BANK_NUM*BANK_ROWS/2,TH_A_ROWS+1,1);
    setup();drain();
    window(20,0);
    if(th_mode==6) {
        fill(0);drain();
        for(unsigned i=0;i<TH_JOBS;i++) {
            compute(i);if(i+1<TH_JOBS)fill(i+1);drain();
        }
    } else {
        for(unsigned i=0;i<TH_JOBS;i++) {fill(i);drain();compute(i);drain();}
    }
    window(20,1);
    if(equal("matmul",output.data,th_reference,sizeof output.data)||
       guard("output.pre",output.pre,64)||guard("output.post",output.post,64))return 1;
    if(th_mode>=5) {
        rows_io(readback,0,TH_A_ROWS+1,0);
        if(equal("A0+padding+guard",readback,th_shadow0,sizeof readback))return 1;
        rows_io(readback,BANK_NUM*BANK_ROWS/2,TH_A_ROWS+1,0);
        if(equal("A1+padding+guard",readback,th_shadow1,sizeof readback))return 1;
    }
    printf("THESIS_OUTPUT digest=%lx bytes=%lu\n",(unsigned long)digest(output.data,sizeof output.data),(unsigned long)sizeof output.data);
    return 0;
}
#elif TH_KIND==3
static struct {uint8_t pre[64];elem_t data[TH_H*TH_W*32];uint8_t post[64];} output ALIGN64;
static void setup(void) {
    gemmini_config_norm(0,0,0,0,0,0,0);
    gemmini_extended_config_st(32,NO_ACTIVATION,0.125f);
}
static int execute(void) {
    if(th_mode<7 || th_mode>9)return 1;
    memset(&output,0xa7,sizeof output);
    gemmini_extended3_config_ex(WEIGHT_STATIONARY,0,0,0,1,1,false,false,false);
    drain();window(30,0);
    if(th_mode>=8)setup();
    unsigned tile=0;
    for(unsigned y=0;y<TH_H;y+=TH_TILE_ROWS,tile++) {
        unsigned rows=TH_H-y<TH_TILE_ROWS?TH_H-y:TH_TILE_ROWS;
        unsigned up=y==0,down=y+rows==TH_H;
        const elem_t *a=(const elem_t *)th_source+(size_t)(y?y-1:0)*TH_W*32;
        const elem_t *b=th_mode==9 && tile?NULL:(const elem_t *)th_weights;
        if(th_mode==7)setup();
        sp_tiled_conv(1,TH_H,TH_W,32,32,TH_H,TH_W,TH_H,TH_W,
            1,1,3,1,32,32,32,1,1,0,1,rows,TH_W,32,3,3,32,
            1,1,up,down,0,0,0,0,a,b,output.data+(size_t)y*TH_W*32,
            (const acc_t *)th_bias,NO_ACTIVATION,ACC_SCALE_IDENTITY,
            false,false,false,false,false,false,true,false,false,false,0,th_mode==9?1:0);
    }
    drain();window(30,1);
    return equal("loopconv",output.data,th_reference,sizeof output.data)||
        guard("conv.pre",output.pre,64)||guard("conv.post",output.post,64);
}
#else
#error "Unknown workload kind"
#endif

int main(void) {
    printf("THESIS_TEST_BEGIN workload=%s mode=%u scope=baremetal_satp_bare\n",TH_NAME,th_mode);
    gemmini_flush(0);drain();
    int failed=execute();
    printf("THESIS_TEST_END workload=%s mode=%u status=%s\n",TH_NAME,th_mode,failed?"FAIL":"PASS");
    return failed?1:0;
}

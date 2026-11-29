#ifndef TH_WORKLOAD_H
#define TH_WORKLOAD_H
#define TH_KIND 2
#define TH_NAME "neck20_consumer"
#define TH_M 400
#define TH_N 128
#define TH_K 384
#define TH_A_ROWS 1536
struct th_branch {unsigned source_offset,stride,channels,destination;int multiplier;unsigned shift;};
struct th_job {unsigned row,rows,column,i,j,k,pad_i,pad_j,pad_k,bid,reload;};
#define TH_BRANCHES 2
#define TH_JOBS 4
static const struct th_branch th_branch[]={
{0,137,128,0,1,0},
{54864,265,256,128,3,1},
};
static const struct th_job th_jobs[]={
{0,128,0,4,4,12,0,0,0,1,1},
{128,128,0,4,4,12,0,0,0,1,0},
{256,128,0,4,4,12,0,0,0,1,1},
{384,16,0,1,4,12,16,0,0,1,0},
};
#endif

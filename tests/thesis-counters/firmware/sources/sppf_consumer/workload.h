#ifndef TH_WORKLOAD_H
#define TH_WORKLOAD_H
#define TH_KIND 2
#define TH_NAME "sppf_consumer"
#define TH_M 100
#define TH_N 256
#define TH_K 512
#define TH_A_ROWS 2048
struct th_branch {unsigned source_offset,stride,channels,destination;int multiplier;unsigned shift;};
struct th_job {unsigned row,rows,column,i,j,k,pad_i,pad_j,pad_k,bid,reload;};
#define TH_BRANCHES 4
#define TH_JOBS 2
static const struct th_branch th_branch[]={
{0,137,128,0,1,0},
{13764,137,128,128,3,1},
{27528,137,128,256,-2,3},
{41292,137,128,384,7,7},
};
static const struct th_job th_jobs[]={
{0,100,0,4,4,16,28,0,0,1,1},
{0,100,128,4,4,16,28,0,0,2,1},
};
#endif

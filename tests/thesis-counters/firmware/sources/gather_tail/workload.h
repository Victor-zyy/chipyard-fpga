#ifndef TH_WORKLOAD_H
#define TH_WORKLOAD_H
#define TH_KIND 2
#define TH_NAME "gather_tail"
#define TH_M 65
#define TH_N 33
#define TH_K 65
#define TH_A_ROWS 96
struct th_branch {unsigned source_offset,stride,channels,destination;int multiplier;unsigned shift;};
struct th_job {unsigned row,rows,column,i,j,k,pad_i,pad_j,pad_k,bid,reload;};
#define TH_BRANCHES 3
#define TH_JOBS 3
static const struct th_branch th_branch[]={
{0,16,7,0,1,0},
{1104,42,33,7,3,1},
{3898,34,25,40,-2,3},
};
static const struct th_job th_jobs[]={
{0,32,0,1,2,3,0,31,31,1,1},
{32,32,0,1,2,3,0,31,31,1,1},
{64,1,0,1,2,3,31,31,31,1,1},
};
#endif

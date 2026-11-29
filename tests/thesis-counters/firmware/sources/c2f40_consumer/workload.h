#ifndef TH_WORKLOAD_H
#define TH_WORKLOAD_H
#define TH_KIND 2
#define TH_NAME "c2f40_consumer"
#define TH_M 1600
#define TH_N 64
#define TH_K 128
#define TH_A_ROWS 1024
struct th_branch {unsigned source_offset,stride,channels,destination;int multiplier;unsigned shift;};
struct th_job {unsigned row,rows,column,i,j,k,pad_i,pad_j,pad_k,bid,reload;};
#define TH_BRANCHES 4
#define TH_JOBS 7
static const struct th_branch th_branch[]={
{0,41,32,0,1,0},
{65664,41,32,32,3,1},
{131328,41,32,64,-2,3},
{196992,41,32,96,7,7},
};
static const struct th_job th_jobs[]={
{0,256,0,8,2,4,0,0,0,1,1},
{256,256,0,8,2,4,0,0,0,1,1},
{512,256,0,8,2,4,0,0,0,1,1},
{768,256,0,8,2,4,0,0,0,1,1},
{1024,256,0,8,2,4,0,0,0,1,1},
{1280,256,0,8,2,4,0,0,0,1,1},
{1536,64,0,2,2,4,0,0,0,1,1},
};
#endif

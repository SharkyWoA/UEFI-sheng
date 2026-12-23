#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../feedback.h"
typedef unsigned ULONG;
typedef FB_U64 ULONG64, KAFFINITY;
typedef struct { long long QuadPart; } LARGE_INTEGER;
typedef struct { KAFFINITY Mask; } GROUP_AFFINITY;
typedef struct { unsigned char *page; unsigned online, screen, busy; } FB_CONTEXT;
typedef FB_CONTEXT *WDFDEVICE, *WDFWORKITEM;
#define VOID void
#define FbContext(x) (x)
#define WdfWorkItemGetParentObject(x) (x)
#define __isb(x) ((void)(x))
#define InterlockedExchange(p,v) (*(p)=(v))
#define READ_REGISTER_ULONG64(p) (*(p))
#define WRITE_REGISTER_ULONG64(p,value) (*(p)=(value))
static unsigned count=8,cpu=99,calls,mode;
static FB_U64 page[512], previous[512],timeTicks;
static FB_CONTEXT ctx={(unsigned char *)page,1,1,1};
static unsigned KeQueryActiveProcessorCountEx(unsigned g){assert(!g);return count;}
static unsigned KeGetCurrentProcessorIndex(void){return cpu;}
static void KeSetSystemGroupAffinityThread(GROUP_AFFINITY *a,GROUP_AFFINITY *old){
    assert(cpu==99);old->Mask=99; for(cpu=0;cpu<8;cpu++) if(a->Mask==(1u<<cpu))break;assert(cpu<8);}
static void KeRevertToUserGroupAffinityThread(GROUP_AFFINITY *old){assert(old->Mask==99);cpu=99;}
static LARGE_INTEGER KeQueryPerformanceCounter(LARGE_INTEGER *freq){
    if(freq)freq->QuadPart=10000000;
    return (LARGE_INTEGER){(long long)timeTicks};}
static ULONG64 ReadTimeStampCounter(void){
    calls++;
    if(calls%2)return 10000;
    if(mode==1)return 999;
    if(mode==2)ctx.screen=0;
    if(mode==3)ctx.online=0;
    return 10000+(cpu<3?33000:cpu<7?54000:59095);
}
static void KeStallExecutionProcessor(unsigned us){assert(us==20);timeTicks+=mode==4?2000:200;}
#include "../driver/sample.inc"
static void run(unsigned m){mode=m;calls=0;ctx.busy=1;Sample(&ctx);assert(cpu==99&&!ctx.busy);}
int main(void){
    page[0]=FB_MAGIC;page[1]=FB_BASE;page[2]=FB_STRIDE;page[3]=FB_COUNT;
    run(0);run(0);assert(calls==16);
    for(unsigned i=0;i<8;i++){
        unsigned off=FB_OFFSET(i)/8;
        assert(page[off]==768 && page[off+1]==2*(i<3?33000:i<7?54000:59095));
        for(unsigned j=2;j<8;j++)assert(!page[off+j]);
    }
    memcpy(previous,page,sizeof(page));
    for(unsigned m=1;m<=4;m++){
        ctx.online=ctx.screen=1;run(m);assert(!memcmp(previous,page,sizeof(page)));
        if(m==2||m==3){assert(calls==2);run(0);assert(!calls);}
    }
    count=7;run(0);assert(!calls && !memcmp(previous,page,sizeof(page)));
    count=8;page[8]=~0ULL;page[17]=~0ULL;run(0);
    assert(page[8]==~0ULL && page[9]==previous[9] && page[16]==previous[16] && page[17]==~0ULL);
    assert(page[0]==FB_MAGIC && page[1]==FB_BASE && page[2]==FB_STRIDE && page[3]==FB_COUNT);
    puts("PASS KMDF worker simulation: two rounds, eight CPUs, affinity restore, screen/D0 cancellation, invalid samples and overflow");
}

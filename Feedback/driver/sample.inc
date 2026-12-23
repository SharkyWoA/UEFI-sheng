// Shared worker implementation for KMDF and the offline test harness.
static VOID Sample(WDFWORKITEM work) {
    FB_CONTEXT *ctx=FbContext((WDFDEVICE)WdfWorkItemGetParentObject(work));
    LARGE_INTEGER freq;
    KeQueryPerformanceCounter(&freq);
    for (ULONG cpu=0;cpu<FB_COUNT;++cpu) {
        if (!FbReady(ctx->online,ctx->screen,KeQueryActiveProcessorCountEx(0))) break;
        GROUP_AFFINITY affinity={0},old={0};
        affinity.Mask=(KAFFINITY)1<<cpu;
        KeSetSystemGroupAffinityThread(&affinity,&old);
        FB_U64 ref=0,del=0;
        if (KeGetCurrentProcessorIndex()==cpu) {
            LARGE_INTEGER t=KeQueryPerformanceCounter(NULL);
            __isb(0xf);
            ULONG64 a=ReadTimeStampCounter();
            KeStallExecutionProcessor(20);
            __isb(0xf);
            ULONG64 b=ReadTimeStampCounter();
            LARGE_INTEGER end=KeQueryPerformanceCounter(NULL);
            if (KeGetCurrentProcessorIndex()==cpu && end.QuadPart>t.QuadPart)
                FbDelta(cpu,freq.QuadPart,end.QuadPart-t.QuadPart,a,b,&ref,&del);
        }
        KeRevertToUserGroupAffinityThread(&old);
        if (ref && del && ctx->online && ctx->screen) {
            volatile ULONG64 *slot=(volatile ULONG64 *)(ctx->page+FB_OFFSET(cpu));
            ULONG64 oldRef=READ_REGISTER_ULONG64(slot), oldDel=READ_REGISTER_ULONG64(slot+1);
            if (oldRef+ref<oldRef || oldDel+del<oldDel) continue;
            WRITE_REGISTER_ULONG64(slot+1,oldDel+del);
            WRITE_REGISTER_ULONG64(slot,oldRef+ref);
        }
    }
    InterlockedExchange(&ctx->busy,0);
}

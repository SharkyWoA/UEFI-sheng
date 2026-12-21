// SPDX-License-Identifier: MIT
// Experimental ARM64 driver. No device interface, IOCTL, clock or PMU writes.
#include <ntddk.h>
#include <wdf.h>
#include "../feedback.h"
static const GUID DisplayState = {0x6fe69556,0x704a,0x47a0,{0x8f,0x24,0xc2,0x8d,0x93,0x6f,0xda,0x47}};
typedef struct {
    PUCHAR page;
    WDFTIMER timer;
    WDFWORKITEM worker;
    PVOID displayHandle;
    volatile LONG online, screen, busy;
} FB_CONTEXT;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(FB_CONTEXT, FbContext)
DRIVER_INITIALIZE DriverEntry;
static EVT_WDF_DRIVER_DEVICE_ADD AddDevice;
static EVT_WDF_DEVICE_PREPARE_HARDWARE Prepare;
static EVT_WDF_DEVICE_RELEASE_HARDWARE Release;
static EVT_WDF_DEVICE_D0_ENTRY Enter;
static EVT_WDF_DEVICE_D0_EXIT Leave;
static EVT_WDF_TIMER Tick;
static EVT_WDF_WORKITEM Sample;
static POWER_SETTING_CALLBACK Screen;
static NTSTATUS Prepare(WDFDEVICE device,WDFCMRESLIST raw,WDFCMRESLIST translated) {
    UNREFERENCED_PARAMETER(raw);
    FB_CONTEXT *ctx=FbContext(device);
    if (!translated || ctx->page) return STATUS_DEVICE_CONFIGURATION_ERROR;
    PCM_PARTIAL_RESOURCE_DESCRIPTOR r = NULL;
    for (ULONG i=0; i<WdfCmResourceListGetCount(translated); ++i) {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR candidate = WdfCmResourceListGetDescriptor(translated,i);
        if (candidate && candidate->Type==CmResourceTypeMemory &&
            !(candidate->Flags & (CM_RESOURCE_MEMORY_READ_ONLY|CM_RESOURCE_MEMORY_WRITE_ONLY)) &&
            FbResource(candidate->u.Memory.Start.QuadPart,candidate->u.Memory.Length,1)) {
            if (r) return STATUS_DEVICE_CONFIGURATION_ERROR;
            r = candidate;
        }
    }
    if (!r) return STATUS_DEVICE_CONFIGURATION_ERROR;
    PUCHAR p=(PUCHAR)MmMapIoSpaceEx(r->u.Memory.Start,FB_SIZE,PAGE_READWRITE|PAGE_NOCACHE);
    if (!p) return STATUS_INSUFFICIENT_RESOURCES;
    volatile ULONG64 *h=(volatile ULONG64 *)p;
    if (READ_REGISTER_ULONG64(h)!=FB_MAGIC || READ_REGISTER_ULONG64(h+1)!=(ULONG64)r->u.Memory.Start.QuadPart ||
        READ_REGISTER_ULONG64(h+2)!=FB_STRIDE || READ_REGISTER_ULONG64(h+3)!=FB_COUNT) {
        MmUnmapIoSpace(p,FB_SIZE);
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    }
    ctx->page=p;
    return STATUS_SUCCESS;
}
static NTSTATUS Release(WDFDEVICE device,WDFCMRESLIST list) {
    UNREFERENCED_PARAMETER(list);
    FB_CONTEXT *ctx=FbContext(device);
    if (ctx->page) { MmUnmapIoSpace(ctx->page,FB_SIZE); ctx->page=NULL; }
    return STATUS_SUCCESS;
}
static NTSTATUS Screen(LPCGUID guid,PVOID value,ULONG length,PVOID context) {
    UNREFERENCED_PARAMETER(guid);
    FB_CONTEXT *ctx=(FB_CONTEXT *)context;
    LONG on=(value && length==sizeof(ULONG) && *(UNALIGNED ULONG *)value==1);
    InterlockedExchange(&ctx->screen,on);
    if (on && ctx->online) WdfTimerStart(ctx->timer,WDF_REL_TIMEOUT_IN_MS(250));
    else WdfTimerStop(ctx->timer,FALSE);
    return STATUS_SUCCESS;
}
static NTSTATUS Enter(WDFDEVICE device,WDF_POWER_DEVICE_STATE previous) {
    UNREFERENCED_PARAMETER(previous);
    FB_CONTEXT *ctx=FbContext(device);
    if (!ctx->page) return STATUS_DEVICE_CONFIGURATION_ERROR;
    // Processor group reporting may vary. Sampling still validates each slot.
    InterlockedExchange(&ctx->screen,1);
    NTSTATUS st=PoRegisterPowerSettingCallback(WdfDeviceWdmGetDeviceObject(device),&DisplayState,Screen,ctx,&ctx->displayHandle);
    if (!NT_SUCCESS(st)) return st;
    InterlockedExchange(&ctx->online,1);
    if (ctx->screen) WdfTimerStart(ctx->timer,WDF_REL_TIMEOUT_IN_MS(250));
    return STATUS_SUCCESS;
}
static NTSTATUS Leave(WDFDEVICE device,WDF_POWER_DEVICE_STATE target) {
    UNREFERENCED_PARAMETER(target);
    FB_CONTEXT *ctx=FbContext(device);
    InterlockedExchange(&ctx->online,0);
    if (ctx->displayHandle) { PoUnregisterPowerSettingCallback(ctx->displayHandle); ctx->displayHandle=NULL; }
    WdfTimerStop(ctx->timer,TRUE);
    WdfWorkItemFlush(ctx->worker);
    return STATUS_SUCCESS;
}
static VOID Tick(WDFTIMER timer) {
    FB_CONTEXT *ctx=FbContext((WDFDEVICE)WdfTimerGetParentObject(timer));
    if (ctx->online && ctx->screen && InterlockedCompareExchange(&ctx->busy,1,0)==0) WdfWorkItemEnqueue(ctx->worker);
}
#include "sample.inc"
static NTSTATUS AddDevice(WDFDRIVER driver,PWDFDEVICE_INIT init) {
    UNREFERENCED_PARAMETER(driver);
    WDF_PNPPOWER_EVENT_CALLBACKS power;
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&power);
    power.EvtDevicePrepareHardware=Prepare; power.EvtDeviceReleaseHardware=Release;
    power.EvtDeviceD0Entry=Enter; power.EvtDeviceD0Exit=Leave;
    WdfDeviceInitSetPnpPowerEventCallbacks(init,&power);
    WDF_OBJECT_ATTRIBUTES attr;
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attr,FB_CONTEXT);
    WDFDEVICE device;
    NTSTATUS st=WdfDeviceCreate(&init,&attr,&device);
    if (!NT_SUCCESS(st)) return st;
    FB_CONTEXT *ctx=FbContext(device);
    WDF_OBJECT_ATTRIBUTES_INIT(&attr); attr.ParentObject=device;
    WDF_WORKITEM_CONFIG worker;
    WDF_WORKITEM_CONFIG_INIT(&worker,Sample); worker.AutomaticSerialization=FALSE;
    st=WdfWorkItemCreate(&worker,&attr,&ctx->worker);
    if (!NT_SUCCESS(st)) return st;
    WDF_TIMER_CONFIG timer;
    WDF_TIMER_CONFIG_INIT_PERIODIC(&timer,Tick,250); timer.AutomaticSerialization=FALSE;
    return WdfTimerCreate(&timer,&attr,&ctx->timer);
}
NTSTATUS DriverEntry(PDRIVER_OBJECT driver,PUNICODE_STRING path) {
    WDF_DRIVER_CONFIG config;
    WDF_DRIVER_CONFIG_INIT(&config,AddDevice);
    return WdfDriverCreate(driver,path,WDF_NO_OBJECT_ATTRIBUTES,&config,WDF_NO_HANDLE);
}

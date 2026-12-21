// SPDX-License-Identifier: MIT
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#define STATIC static
#define CONST const
#define OUT
#define TRUE 1
#define FALSE 0
typedef char CHAR8;
typedef uint8_t BOOLEAN, UINT8;
typedef uint16_t UINT16;
typedef uint32_t UINT32;
static UINT16 ReadUnaligned16(const UINT16 *p) { UINT16 v; memcpy(&v,p,2); return v; }
static UINT32 ReadUnaligned32(const UINT32 *p) { UINT32 v; memcpy(&v,p,4); return v; }
#define SHENG_DDR_CAPTURE 1
#define SHENG_DDR_HOST 1
#define VOID void
#define AsciiSPrint snprintf
typedef struct {
    UINT8 Manufacturer;
    UINT16 Speed, ConfiguredMemoryClockSpeed;
    UINT32 ExtendedSpeed, ExtendedConfiguredMemorySpeed;
} SMBIOS_TABLE_TYPE17;
static struct { CHAR8 *Strings[4]; } mSmBiosType17;
#pragma pack(push, 1)
typedef struct { UINT8 Type, Length; UINT16 Handle; } EFI_SMBIOS_TABLE_HEADER;
typedef struct {
    EFI_SMBIOS_TABLE_HEADER Hdr;
    UINT8 ChannelType, MaximumChannelLoad, MemoryDeviceCount;
    struct { UINT8 DeviceLoad; UINT16 DeviceHandle; } MemoryDevice[1];
} SMBIOS_TABLE_TYPE37;
#pragma pack(pop)
enum { SMBIOS_TYPE_MEMORY_CHANNEL=37, MemoryChannelTypeOther=1 };
static int channels;
static void RegisterTable(EFI_SMBIOS_TABLE_HEADER *hdr, char **strings, UINT16 *handle) {
    SMBIOS_TABLE_TYPE37 *c=(SMBIOS_TABLE_TYPE37 *)hdr;
    assert(!strings && !handle && hdr->Type==37 && hdr->Length==10);
    assert(c->ChannelType==1 && c->MaximumChannelLoad==1 && c->MemoryDeviceCount==1);
    assert(c->MemoryDevice[0].DeviceLoad==1 && c->MemoryDevice[0].DeviceHandle==0x1234);
    channels++;
}
#include "ShengDdrSmbios.h"
_Static_assert(sizeof(SHENG_DDR_INFO)==24, "HOB data must be aligned");

// Cached allocations include cacheline padding, excluded from the item size.
static size_t allocation(int cached) { return cached ? 544 : 536; }

static UINT8 smem[SHENG_SMEM_SIZE];
static void w32(UINT8 *p, UINT32 x) { memcpy(p,&x,4); }
static void w16(UINT8 *p, UINT16 x) { memcpy(p,&x,2); }
static UINT8 *make_item(int cached) {
    memset(smem,0,sizeof(smem));
    UINT8 *toc=smem+sizeof(smem)-4096, *part=smem+4096;
    memcpy(toc,"$TOC",4); w32(toc+8,1); w32(toc+32,4096); w32(toc+36,4096);
    w32(toc+44,0xfffefffe); w32(toc+48,32);
    UINT32 len=(UINT32)allocation(cached);
    memcpy(part,"$PRT",4); w32(part+12,cached ? 32 : 48+len); w32(part+16,cached ? 4096-32-len : 4096);
    UINT8 *hdr=part+(cached ? 4096-32 : 32);
    w16(hdr,0xa5a5); w16(hdr+2,603); w32(hdr+4,len); w16(hdr+8,(UINT16)(len-536));
    UINT8 *d=cached ? hdr-len : hdr+16;
    d[0]=6; d[1]=9; d[208]=4; d[184]=3;
    w32(d+72,200000); d[76]=1; w32(d+80,2133000); d[84]=1;
    w32(d+88,2300000); d[92]=0;
    memset(d+192,0xff,8); // An invalid firmware pointer must never be followed.
    return d;
}
static void check_vendor(SHENG_DDR_INFO info, const char *expected) {
    SMBIOS_TABLE_TYPE17 ram={0};
    mSmBiosType17.Strings[2]=NULL;
    ShengApplyDdrSnapshot(&ram,&info);
    if (expected) {
        assert(ram.Manufacturer==3 && mSmBiosType17.Strings[2]);
        assert(!strcmp(mSmBiosType17.Strings[2],expected));
    } else {
        assert(!ram.Manufacturer && !mSmBiosType17.Strings[2]);
    }
}
static void check_taskmgr_plan(int cached) {
    // Synthetic interior entries, with the exact limits and counts from sheng.
    UINT8 *d=make_item(cached);
    d[0]=255; d[1]=8; d[184]=11;
    const UINT32 khz[]={0,200000,547000,768000,1555000,1708000,2092000,2736000,3187000,3686000,4224000};
    for (unsigned i=0; i<11; i++) { w32(d+72+8*i,khz[i]); d[76+8*i]=1; }
    SHENG_DDR_INFO info=ShengReadDdr(smem);
    SMBIOS_TABLE_TYPE17 ram={0};
    ShengApplyDdrSnapshot(&ram,&info);
    channels=0;
    ShengRegisterChannels(0xfffe);
    ShengRegisterChannels(0xffff);
    assert(channels==0);
    ShengRegisterChannels(0x1234);
    assert(channels==4);
    assert(!strcmp(ShengDdrLocator(),"Onboard LPDDR5 (4 ch)"));
    assert(ram.Speed==8448 && ram.ConfiguredMemoryClockSpeed==8448 && ram.Manufacturer==3);
    assert(!strcmp(mShengDdrRate,"DDR: Type 17 plan estimate 8448 MT/s"));
    ram=(SMBIOS_TABLE_TYPE17){.Speed=6400};
    ShengApplyDdrSnapshot(&ram,&info);
    assert(ram.Speed==6400 && !ram.ConfiguredMemoryClockSpeed);
    ram=(SMBIOS_TABLE_TYPE17){.ConfiguredMemoryClockSpeed=6400};
    ShengApplyDdrSnapshot(&ram,&info);
    assert(!ram.Speed && ram.ConfiguredMemoryClockSpeed==6400);
    ram=(SMBIOS_TABLE_TYPE17){0};
    for (unsigned i=0;i<10;i++) {
        SHENG_DDR_INFO bad=info;
        switch(i) {
            case 0: bad.Bytes--;break;
            case 1: bad.Type=0;break;
            case 2: bad.Channels=2;break;
            case 3: bad.Count=0;break;
            case 4: bad.LastKHz=0;break;
            case 5: bad.MaxPlanKHz=0xffffffff;break;
            case 6: bad.OutOfRange=1;break;
            case 7: bad.Flags=1;break;
            case 8: bad.Used=1;break;
            case 9: bad.Zero=0;break;
        }
        ShengApplyDdrSnapshot(&ram,&bad);
        channels=0;
        ShengRegisterChannels(0x1234);
        assert(channels==(i<3 ? 0 : 4));
        assert(!strcmp(ShengDdrLocator(),i<3 ? "Onboard LPDDR5" : "Onboard LPDDR5 (4 ch)"));
        assert(!ram.Speed && !ram.ConfiguredMemoryClockSpeed);
    }
}
int main(void) {
    check_vendor(ShengReadDdr(smem),NULL);
    assert(strstr(mShengDdrSource,"not found"));
    for (int cached=0;cached<=1;++cached) {
        UINT8 *d=make_item(cached);
        SHENG_DDR_INFO r=ShengReadDdr(smem);
        assert(r.Bytes==536 && r.Mr5==6 && r.Type==9 && r.Channels==4 && r.Count==3);
        assert(r.Used==2 && !r.Flags && r.FirstKHz==200000 && r.LastKHz==2133000 && r.MaxPlanKHz==2133000);
        check_vendor(r,"SK hynix");
        assert(!strcmp(mShengDdrSource,"DDR: SMEM 603 v7 MR5=0x06 type=9 ch=4 count=3"));
        assert(strstr(mShengDdrVendor,"applied"));
        SMBIOS_TABLE_TYPE17 ram={.Manufacturer=3};
        mSmBiosType17.Strings[2]="Platform";
        ShengApplyDdrSnapshot(&ram,&r);
        assert(!strcmp(mSmBiosType17.Strings[2],"Platform") && strstr(mShengDdrVendor,"retained"));
        d[0]=42; check_vendor(ShengReadDdr(smem),NULL);
        assert(strstr(mShengDdrVendor,"unknown MR5") && strstr(mShengDdrPlan,"max=2133000"));
        d[0]=1; d[1]=5; check_vendor(ShengReadDdr(smem),NULL);
        assert(strstr(mShengDdrVendor,"unsupported memory type"));
        d[1]=8; d[208]=0; d[184]=0; memset(d+72,0,112);
        check_vendor(ShengReadDdr(smem),"Samsung");
        assert(strstr(mShengDdrPlan,"max=0 used=0"));
        d[0]=255; w32(d+176,4224000); d[180]=2; // Only the last slot is used.
        r=ShengReadDdr(smem); check_vendor(r,"Micron");
        assert(r.Used==1 && r.MaxPlanKHz==4224000 && r.Flags==3);
        d[0]=19; d[184]=255; d[208]=255; d[76]=1;
        w32(d+80,0xffffffff); d[84]=1; w32(d+88,999); d[92]=1;
        w32(d+96,4500000); d[100]=1; w32(d+104,4500000); d[108]=1;
        r=ShengReadDdr(smem); check_vendor(r,"CXMT");
        assert(r.Used==3 && r.Zero==1 && r.OutOfRange==2 && r.Flags==6);
        assert(r.FirstKHz==4500000 && r.LastKHz==4224000 && r.MaxPlanKHz==4500000);
        assert(strstr(mShengDdrSource,"ch=255 count=255") && strstr(mShengDdrRows,"flags=0x06"));
        UINT32 len=(UINT32)allocation(cached);
        UINT8 *hdr=cached ? d+len : d-16;
        w16(hdr+8,(UINT16)(len-535)); r=ShengReadDdr(smem); check_vendor(r,NULL);
        assert(r.Bytes==535 && r.Mr5==0 && strstr(mShengDdrSource,"unsupported size 535"));
        w16(hdr+8,600); assert(!ShengReadDdr(smem).Bytes);
        w16(hdr+8,0); w32(hdr+4,0xffffffff); assert(!ShengReadDdr(smem).Bytes);
        w32(hdr+4,len); w16(hdr+8,(UINT16)(len-536)); w16(hdr+2,402); assert(!ShengReadDdr(smem).Bytes);
        const UINT8 *ptr=NULL; UINT32 size=0;
        assert(ShengSmemFindItem(smem,402,&ptr,&size) && ptr==d && size==536);
        w32(smem+sizeof(smem)-4096+32,0xfffffff0); assert(!ShengSmemFindItem(smem,402,&ptr,&size));
    }
    memset(smem,0,sizeof(smem));
    UINT8 *legacy=smem+0xd0+402*16;
    w32(legacy,1); w32(legacy+4,8192); w32(legacy+8,100);
    const UINT8 *p=NULL; UINT32 n=0;
    assert(ShengSmemFindItem(smem,402,&p,&n) && n==100 && p==smem+8192);
    w32(legacy+4,0xfffffff0); assert(!ShengSmemFindItem(smem,402,&p,&n));
    assert(!ShengDdrVendor(0) && !strcmp(ShengDdrVendor(1),"Samsung") && !strcmp(ShengDdrVendor(255),"Micron"));
    check_taskmgr_plan(0); check_taskmgr_plan(1);
    puts("SMEM RAM, DDR and Type 17 rate fixtures passed");
}

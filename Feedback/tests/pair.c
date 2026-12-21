// SPDX-License-Identifier: MIT
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../feedback.h"
#define FB_HOST_TEST 1
#ifdef SHENG_VRAM_8GB
#define SHENG_VRAM_START 0x940000000ULL
#else
#define SHENG_VRAM_START 0xA40000000ULL
#endif
#define STATIC static
#define CONST const
#define STATIC_ASSERT _Static_assert
#define VOID void
#define FALSE 0
#define TRUE 1
#define EFI_ERROR(s) ((s)!=0)
#define ZeroMem(p,n) memset(p,0,n)
#define FB_PTR(addr) ((void)(addr),page)
#define WriteBackInvalidateDataCacheRange(p,n) do {assert((p)==page && (n)==4096); flushed++;} while(0)
typedef uint8_t UINT8, BOOLEAN;
typedef uint64_t UINT64,UINTN,EFI_PHYSICAL_ADDRESS;
typedef int EFI_GUID,EFI_STATUS;
enum {EFI_ACPI_TABLE_PROTOCOL_GUID=1,EFI_ALREADY_STARTED,EFI_UNSUPPORTED,EFI_COMPROMISED_DATA,AllocateAddress,EfiReservedMemoryType,EFI_PAGE_SIZE=4096};
static UINT64 page[512];
static int locateStatus,allocStatus,wrongAddress,installStatus,freed,flushed,installed;
static UINT8 CalculateCheckSum8(UINT8 *p, size_t n){UINT8 x=0;while(n--)x-=*p++;return x;}
typedef struct Protocol {int (*InstallAcpiTable)(struct Protocol*,void*,UINTN,UINTN*);} EFI_ACPI_TABLE_PROTOCOL;
static int install(struct Protocol*p,void*t,UINTN n,UINTN*k){
    assert(p && k && n>3000 && !CalculateCheckSum8(t,n));
    assert(!memcmp((char *)t+16,"SHNGPMU1",8));
    assert(page[0]==FB_MAGIC && page[1]==FB_BASE && page[2]==FB_STRIDE && page[3]==8);
    for(int i=4;i<512;i++) assert(page[i]==0);
    assert(flushed==installed+1);installed++;return installStatus;
}
static EFI_ACPI_TABLE_PROTOCOL proto={install};
static int locate(int*g,void*r,void**p){assert(*g==1&&!r);*p=&proto;return locateStatus;}
static int alloc(int t,int k,UINTN n,UINT64*p){
    assert(t==AllocateAddress && k==EfiReservedMemoryType && n==1 && *p==FB_BASE);
    if(wrongAddress)*p+=FB_SIZE;
    return allocStatus;
}
static void release(UINT64 p,UINTN n){assert(n==1 && p==FB_BASE+(wrongAddress?FB_SIZE:0));freed++;}
static struct Services{int (*LocateProtocol)(int*,void*,void**);int (*AllocatePages)(int,int,UINTN,UINT64*);void(*FreePages)(UINT64,UINTN);} svc={locate,alloc,release},*gBS=&svc;
#include "../firmware/ShengCppc.h"
int main(void){
    memset(page,0xaa,sizeof(page));
    locateStatus=7;assert(ShengInstallCppc()==7&&!freed&&!installed); locateStatus=0;
    allocStatus=8;assert(ShengInstallCppc()==8&&!freed&&!installed); allocStatus=0;
    wrongAddress=1;assert(ShengInstallCppc()==EFI_UNSUPPORTED && freed==1&&!installed);wrongAddress=0;
    assert(page[0]==0xaaaaaaaaaaaaaaaaULL);
    installStatus=9;assert(ShengInstallCppc()==9 && freed==2 && installed==1);installStatus=0;
    assert(ShengInstallCppc()==0 && freed==2 && installed==2);
    assert(ShengInstallCppc()==EFI_ALREADY_STARTED && installed==2);
    puts("PASS firmware mock: protocol absent, busy/wrong page, rollback, zeroing, checksum, single install");
    assert(FbResource(FB_BASE_8GB,4096,1) && FbResource(FB_BASE_LARGE,4096,1));
    assert(!FbResource(FB_BASE-4096,4096,1));
    assert(!FbResource(FB_BASE+4096,4096,1) && !FbResource(FB_BASE,4095,1) && !FbResource(FB_BASE,4096,2));
    assert(FbReady(1,1,8) && !FbReady(0,1,8) && !FbReady(1,0,8) && !FbReady(1,1,7));
    for(unsigned cpu=0;cpu<8;cpu++){
        assert(FB_OFFSET(cpu)+FB_LIMITED+4<=FB_SIZE && !(FB_OFFSET(cpu)%64));
        unsigned cycles=cpu<3?40320:cpu<7?56064:63744;
        FB_U64 r=0,d=0;
        assert(FbDelta(cpu,10000000,200,500,500+cycles,&r,&d) && r==384 && d==cycles);
        assert(FbDelta(cpu,19200000,384,500,500+cycles,&r,&d) && r==384 && d==cycles);
        assert(!FbDelta(cpu,10000000,200,500,501+cycles,&r,&d));
        assert(!FbDelta(cpu,10000000,200,500,500,&r,&d));
        assert(!FbDelta(cpu,10000000,200,~0ULL,8,&r,&d));
        assert(!FbDelta(cpu,10000000,600,0,cycles,&r,&d));
        assert(!FbDelta(cpu,10000000,0,0,cycles,&r,&d));
        assert(!FbDelta(cpu,0,200,0,cycles,&r,&d));
        assert(!FbDelta(cpu,10000000,200,0,~0ULL,&r,&d));
        assert(!FbDelta(cpu,10000000,200,0,cycles/64,&r,&d));
        assert(r==384 && d==cycles);
    }
    FB_U64 ref=0,del=0;
    assert(FbDelta(7,10000000,200,0,59095,&ref,&del));
    assert(del*19200/ref==2954750); // kHz, measured interval, not the DT ceiling
    assert(!FbDelta(8,10000000,200,0,59095,&ref,&del));
    puts("PASS feedback: resource checks, power gates, 8 CPUs, idle gaps, wrap, invalid timestamps, 2954.75 MHz fixture");
}

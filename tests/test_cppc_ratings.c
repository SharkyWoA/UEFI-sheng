// SPDX-License-Identifier: MIT
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uint32_t base, enabled, lut[40];
static uint32_t MmioRead32(uint32_t a) {
    if (a == base) return enabled;
    assert(a >= base+0x100 && a < base+0x1a0 && !(a & 3));
    return lut[(a-base-0x100)/4];
}
#include "ShengCppcRatings.h"
#define OPP(n) ((1u<<30) | (n))
#define BOOST(n) (OPP(n) | (1u<<16))
int main(void) {
    const unsigned lo[] = {16,26,31}, normal[] = {87,141,154}, hi[] = {105,146,166};
    SHENG_CPPC_PROBE probe;
    assert(!ShengCppcNominal(3,5952,31872,&probe));
    assert(!ShengCppcNominal(1,0,28032,&probe));
    assert(!ShengCppcNominal(1,4992,4992,&probe));
    assert(!ShengCppcNominal(1,4992,65536,&probe));
    for (unsigned d=0; d<3; ++d) {
        base = 0x17d91000u + 4096*d;
        unsigned low = lo[d]*192, high = hi[d]*192;
        enabled=1; lut[0]=OPP(lo[d]); lut[1]=OPP(normal[d]);
        lut[2]=BOOST(hi[d]); lut[3]=OPP(hi[d]);
        assert(ShengCppcNominal(d,low,high,&probe)==normal[d]*192 && !probe.Reason);
        lut[2]=OPP(hi[d]);
        assert(ShengCppcNominal(d,low,high,&probe)==high && !probe.Reason);
#define FALLBACK(reason,idx,raw) do { \
    assert(ShengCppcNominal(d,low,high,&probe)==high); \
    assert(probe.Reason && !strcmp(probe.Reason,reason)); \
    assert(probe.Index==(idx) && probe.Raw==(raw)); \
} while (0)
        lut[2]=OPP(lo[d]); FALLBACK("descending row",2,lut[2]);
        lut[2]=lut[1]; FALLBACK("early end",2,lut[2]);
        lut[2]=~0u; FALLBACK("unreadable row",2,~0u);
        lut[2]=OPP(hi[d]+1); FALLBACK("above ceiling",2,lut[2]);
        lut[2]=BOOST(hi[d]); lut[1]=BOOST(normal[d]); FALLBACK("no nominal row",3,lut[3]);
        lut[0]=OPP(lo[d]+1); FALLBACK("first frequency",0,lut[0]);
        enabled=0; FALLBACK("domain enable",0,enabled);
        enabled=~0u; FALLBACK("domain enable",0,enabled);
        enabled=1;
        for (unsigned i=0; i<40; ++i) lut[i]=OPP(lo[d]+i);
        FALLBACK("missing end",39,lut[39]);
#undef FALLBACK
    }
    puts("PASS: CPPC normal/boost, invalid bounds and per-domain DTB fallback diagnostics");
}

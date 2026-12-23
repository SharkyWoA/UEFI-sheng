// SPDX-License-Identifier: MIT
// Shared between UEFI, KMDF and the host fixtures.
#ifndef SHENG_FEEDBACK_H
#define SHENG_FEEDBACK_H
#define FB_BASE_8GB 0x93FFFF000ULL
#define FB_BASE_LARGE 0xA3FFFF000ULL
#ifdef SHENG_VRAM_8GB
#define FB_BASE FB_BASE_8GB
#else
#define FB_BASE FB_BASE_LARGE
#endif
#define FB_SIZE 4096u
#define FB_MAGIC 0x314D5053474E4853ULL
#define FB_REF_HZ 19200000ULL
#define FB_STRIDE 64u
#define FB_OFFSET(cpu) (FB_STRIDE * (1u + (cpu)))
#define FB_DELIVERED 8u
#define FB_DESIRED 16u
#define FB_LIMITED 24u
#define FB_COUNT 8u
typedef unsigned long long FB_U64;
static inline int FbResource(FB_U64 base, FB_U64 length, unsigned count) {
    return (base == FB_BASE_8GB || base == FB_BASE_LARGE) && length == FB_SIZE && count == 1;
}
static inline int FbReady(unsigned d0, unsigned display, unsigned count) {
    return d0 == 1 && display == 1 && count == FB_COUNT;
}
// Only accumulate measured, bounded bursts. No extrapolation over idle gaps.
static inline int FbDelta(unsigned cpu, FB_U64 hz, FB_U64 elapsed, FB_U64 start,
                          FB_U64 end, FB_U64 *reference, FB_U64 *delivered) {
    if (cpu >= FB_COUNT || hz < 1000000 || hz > 1000000000 || end <= start ||
        elapsed < hz/100000 || elapsed > hz/20000) return 0;
    FB_U64 cycles = end - start;
    if (cycles > 170000) return 0;
    FB_U64 maxHz = cpu < 3 ? 2016000000ULL : (cpu < 7 ? 2803200000ULL : 3187200000ULL);
    FB_U64 minHz = cpu < 3 ? 307200000ULL : (cpu < 7 ? 499200000ULL : 595200000ULL);
    if (cycles*hz > elapsed*maxHz || cycles*hz < elapsed*minHz*9/10) return 0;
    *reference = (elapsed*FB_REF_HZ + hz/2)/hz;
    *delivered = cycles;
    return 1;
}
#endif

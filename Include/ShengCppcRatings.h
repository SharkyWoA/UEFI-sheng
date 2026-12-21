// SPDX-License-Identifier: MIT
// Read only the stock frequency LUT. Never change an EPSS vote or voltage.
#ifndef SHENG_CPPC_RATINGS_H
#define SHENG_CPPC_RATINGS_H
#include "SharkyBootConfig.h"

// Keep the boot-time observation separate from the rating published in AML.
// A later Windows driver can see a complete LUT even when this early read fails.
typedef struct {
  sharky_u32 Index;
  sharky_u32 Raw;
  const char *Reason;
} SHENG_CPPC_PROBE;

static inline sharky_u32 ShengCppcNominal (sharky_u32 Domain, sharky_u32 Low,
                                          sharky_u32 High, SHENG_CPPC_PROBE *Probe)
{
  Probe->Index = 0;
  Probe->Raw = 0;
  Probe->Reason = "invalid bounds";
  if (Domain >= 3 || Low == 0 || High <= Low || High > 65535u) { return 0; }
  sharky_u32 Base = 0x17D91000u + Domain * 0x1000u;
  Probe->Raw = MmioRead32 (Base);
  Probe->Reason = "domain enable";
  if (Probe->Raw == 0xffffffffu || !(Probe->Raw & 1u)) { return High; }
  sharky_u32 Prev = 0, Normal = 0;
  for (sharky_u32 I = 0; I < 40; ++I) {
    sharky_u32 Row = MmioRead32 (Base + 0x100u + 4u * I);
    Probe->Index = I;
    Probe->Raw = Row;
    if (Row == 0xffffffffu) { Probe->Reason = "unreadable row"; return High; }
    sharky_u32 Perf = (Row >> 30) ? (Row & 255u) * 192u : 3000u;
    if (!I && Perf != Low) { Probe->Reason = "first frequency"; return High; }
    if (Perf < Prev) { Probe->Reason = "descending row"; return High; }
    if (Perf > High) { Probe->Reason = "above ceiling"; return High; }
    if (Perf == Prev) {
      // The terminal duplicate does not change boost eligibility.
      if (I < 2 || Prev != High) { Probe->Reason = "early end"; return High; }
      if (Normal <= Low) { Probe->Reason = "no nominal row"; return High; }
      Probe->Reason = NULL;
      return Normal;
    }
    if (((Row >> 16) & 7u) != 1u) { Normal = Perf; }
    Prev = Perf;
  }
  Probe->Reason = "missing end";
  return High;
}
#endif

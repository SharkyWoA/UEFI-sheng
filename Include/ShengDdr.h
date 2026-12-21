// SPDX-License-Identifier: MIT
// Capture scalars only. Never dereference a pointer supplied by another firmware.
#ifndef SHENG_DDR_H
#define SHENG_DDR_H

#define SHENG_DDR_GUID { 0x9a668ce1, 0x9669, 0x4211, {0xa3,0x8c,0xfe,0xe1,0xc9,0x97,0x8a,0xcb} }
// Qualcomm DDRDetails.h v7, AArch64, four DDR regions. No version field.
#define SHENG_DDR_V7_SIZE       536U
#define SHENG_DDR_ROWS           14U
#define SHENG_DDR_HEADER_SIZE   216U
#define SHENG_DDR_PLAN_OFFSET    72U
#define SHENG_DDR_COUNT_OFFSET  184U
#define SHENG_DDR_CH_OFFSET     208U

typedef struct {
  UINT32 Bytes;
  UINT32 MaxPlanKHz;
  UINT32 FirstKHz;
  UINT32 LastKHz;
  UINT8  Mr5;
  UINT8  Type;
  UINT8  Channels;
  UINT8  Count;
  UINT8  Used;
  UINT8  Zero;
  UINT8  OutOfRange;
  UINT8  Flags;
} SHENG_DDR_INFO;

#define SHENG_DDR_PAST_COUNT  1U
#define SHENG_DDR_ENABLE_GT1  2U
#define SHENG_DDR_NONRISING   4U

#if defined(SHENG_DDR_CAPTURE)
#include "ShengSmem.h"
STATIC SHENG_DDR_INFO
ShengReadDdr (CONST UINT8 *Smem)
{
  SHENG_DDR_INFO Info = {0};
  CONST UINT8 *Data = NULL;
  UINT32 Size = 0;
  if (!ShengSmemFindItem (Smem, SHENG_SMEM_ITEM_DDR, &Data, &Size)) { return Info; }
  Info.Bytes = Size;
  if (Size != SHENG_DDR_V7_SIZE) { return Info; }
  Info.Mr5 = Data[0];
  Info.Type = Data[1];
  Info.Channels = Data[SHENG_DDR_CH_OFFSET];
  Info.Count = Data[SHENG_DDR_COUNT_OFFSET];

  // As in Linux drivers/soc/qcom/smem_dramc.c, inspect all 14 v7 slots.
  // num_ddr_freqs is metadata. A sparse plan can have entries beyond it.
  // Keep diagnostics for the checks that rejected the entire old snapshot.
  for (UINT32 I = 0; I < SHENG_DDR_ROWS; ++I) {
    CONST UINT8 *Row = Data + SHENG_DDR_PLAN_OFFSET + I * 8U;
    if (Row[4] == 0) { continue; }
    if (I >= Info.Count) { Info.Flags |= SHENG_DDR_PAST_COUNT; }
    if (Row[4] > 1) { Info.Flags |= SHENG_DDR_ENABLE_GT1; }
    UINT32 Khz = ReadUnaligned32 ((CONST UINT32 *)Row);
    if (Khz == 0) { ++Info.Zero; continue; }
    if (Khz < 1000U || Khz > 5000000U) { ++Info.OutOfRange; continue; }
    if (Info.Used == 0) { Info.FirstKHz = Khz; }
    if (Khz <= Info.LastKHz) { Info.Flags |= SHENG_DDR_NONRISING; }
    Info.LastKHz = Khz;
    if (Khz > Info.MaxPlanKHz) { Info.MaxPlanKHz = Khz; }
    ++Info.Used;
  }
  return Info;
}
#endif

#if defined(SHENG_DDR_TEST) || defined(SHENG_DDR_HOST)
STATIC CHAR8 *
ShengDdrVendor (UINT8 Mr5)
{
  switch (Mr5) {
    case 1:   return "Samsung";
    case 6:   return "SK hynix";
    case 19:  return "CXMT";
    case 255: return "Micron";
    default:  return NULL;
  }
}
#endif
#endif

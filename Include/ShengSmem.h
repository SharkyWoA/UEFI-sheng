// SPDX-License-Identifier: BSD-3-Clause
// Read-only access to the global sheng SMEM partition. Callers supply the mapped base.
#ifndef SHENG_SMEM_H
#define SHENG_SMEM_H
#define SHENG_SMEM_BASE              0x81D00000ULL
#define SHENG_SMEM_SIZE              0x00200000U
#define SHENG_SMEM_PTABLE_TAIL       0x00001000U
#define SHENG_SMEM_GLOBAL_HOST       0xFFFEU
#define SHENG_SMEM_PRIVATE_CANARY    0xA5A5U
#define SHENG_SMEM_ITEM_RAM_PTABLE   402U
#define SHENG_SMEM_ITEM_DDR          603U

STATIC BOOLEAN
ShengSmemFindItem (CONST UINT8 *Smem, UINT16 Item, OUT CONST UINT8 **OutPtr, OUT UINT32 *OutSize)
{
  if (Item != SHENG_SMEM_ITEM_RAM_PTABLE && Item != SHENG_SMEM_ITEM_DDR) { return FALSE; }
  UINT32 PtOff = SHENG_SMEM_SIZE - SHENG_SMEM_PTABLE_TAIL;

  /* 1. Search SMEM v12 $TOC -> global $PRT partition (0xFFFE/0xFFFE or 0xFFFF/0xFFFF). */
  if (Smem[PtOff] == '$' && Smem[PtOff + 1] == 'T' && Smem[PtOff + 2] == 'O' && Smem[PtOff + 3] == 'C') {
    UINT32 PtNum = ReadUnaligned32 ((CONST UINT32 *)(Smem + PtOff + 8U));
    UINT32 MaxE  = (SHENG_SMEM_PTABLE_TAIL - 32U) / 48U;
    if (PtNum > MaxE) { PtNum = MaxE; }
    for (UINT32 I = 0; I < PtNum; I++) {
      UINT32 Eo   = PtOff + 32U + I * 48U;
      UINT32 Poff = ReadUnaligned32 ((CONST UINT32 *)(Smem + Eo + 0U));
      UINT32 Psz  = ReadUnaligned32 ((CONST UINT32 *)(Smem + Eo + 4U));
      UINT16 H0   = ReadUnaligned16 ((CONST UINT16 *)(Smem + Eo + 12U));
      UINT16 H1   = ReadUnaligned16 ((CONST UINT16 *)(Smem + Eo + 14U));
      UINT32 Cl   = ReadUnaligned32 ((CONST UINT32 *)(Smem + Eo + 16U));
      if (Poff == 0U || Psz < 64U || Poff >= PtOff || Psz > PtOff - Poff) { continue; }
      if (!((H0 == SHENG_SMEM_GLOBAL_HOST && H1 == SHENG_SMEM_GLOBAL_HOST) ||
            (H0 == 0xFFFFU && H1 == 0xFFFFU))) { continue; }
      if (Smem[Poff] != '$' || Smem[Poff + 1] != 'P' || Smem[Poff + 2] != 'R' || Smem[Poff + 3] != 'T') {
        continue;
      }
      UINT32 Lim = ReadUnaligned32 ((CONST UINT32 *)(Smem + Poff + 12U));
      if (Lim < 32U || Lim > Psz) { continue; }
      UINT32 Pos = 32U;
      for (UINT32 C = 0; C < 512U && Pos + 16U <= Lim; C++) {
        if (ReadUnaligned16 ((CONST UINT16 *)(Smem + Poff + Pos)) != SHENG_SMEM_PRIVATE_CANARY) { break; }
        UINT16 It   = ReadUnaligned16 ((CONST UINT16 *)(Smem + Poff + Pos + 2U));
        UINT32 Esz  = ReadUnaligned32 ((CONST UINT32 *)(Smem + Poff + Pos + 4U));
        UINT16 PadD = ReadUnaligned16 ((CONST UINT16 *)(Smem + Poff + Pos + 8U));
        UINT16 PadH = ReadUnaligned16 ((CONST UINT16 *)(Smem + Poff + Pos + 10U));
        UINT32 Drel = Pos + 16U + (UINT32)PadH;
        UINT32 Next = Drel + Esz;
        if (Drel > Lim || Esz > Lim - Drel) { break; }
        if (It == Item && PadD <= Esz) {
          *OutPtr  = Smem + Poff + Drel;
          *OutSize = Esz - PadD;
          return TRUE;
        }
        Pos = Next;
      }
      UINT32 FreeCac = ReadUnaligned32 ((CONST UINT32 *)(Smem + Poff + 16U));
      UINT32 Cli = (Cl >= 16U && Cl <= 1024U) ? Cl : 32U;
      UINT32 Hs  = (16U + Cli - 1U) & ~(Cli - 1U);
      if (FreeCac < Psz && Psz >= Hs && FreeCac >= Lim && (Cli & (Cli - 1U)) == 0) {
        UINT32 Cp = Psz - Hs;
        for (UINT32 C = 0; C < 512U && Cp > FreeCac; C++) {
          if (ReadUnaligned16 ((CONST UINT16 *)(Smem + Poff + Cp)) != SHENG_SMEM_PRIVATE_CANARY) { break; }
          UINT16 It   = ReadUnaligned16 ((CONST UINT16 *)(Smem + Poff + Cp + 2U));
          UINT32 Esz  = ReadUnaligned32 ((CONST UINT32 *)(Smem + Poff + Cp + 4U));
          UINT16 PadD = ReadUnaligned16 ((CONST UINT16 *)(Smem + Poff + Cp + 8U));
          if (Esz == 0U || Esz > Cp || Cp - Esz < FreeCac) { break; }
          UINT32 Drel = Cp - Esz;
          if (It == Item && PadD <= Esz) {
            *OutPtr  = Smem + Poff + Drel;
            *OutSize = Esz - PadD;
            return TRUE;
          }
          if (Drel < Hs) { break; }
          Cp = Drel - Hs;
        }
      }
    }
  }

  // DDR probing requires a validated global partition, never a guessed offset.
  if (Item != SHENG_SMEM_ITEM_RAM_PTABLE) { return FALSE; }

  /* 2. Fallback: legacy global SMEM TOC at SMEM_BASE + 0x0D0 + 402 * 16. */
  UINT32 TocOff = 0x0D0U + SHENG_SMEM_ITEM_RAM_PTABLE * 16U;
  UINT32 Alloc  = ReadUnaligned32 ((CONST UINT32 *)(Smem + TocOff + 0U));
  UINT32 Off    = ReadUnaligned32 ((CONST UINT32 *)(Smem + TocOff + 4U));
  UINT32 Sz     = ReadUnaligned32 ((CONST UINT32 *)(Smem + TocOff + 8U));
  if (Alloc != 0U && Off != 0U && Sz >= 24U && Off < SHENG_SMEM_SIZE && Sz <= SHENG_SMEM_SIZE - Off) {
    *OutPtr  = Smem + Off;
    *OutSize = Sz;
    return TRUE;
  }
  return FALSE;
}

#endif

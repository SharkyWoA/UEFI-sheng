// SPDX-License-Identifier: MIT
// Windows CPPC trial. Install a separate SSDT, leaving the base DSDT intact.
#include <Protocol/AcpiTable.h>
#include <Library/IoLib.h>
#include "ShengCppcRatings.h"
#include "ShengCppcAml.h"

STATIC EFI_STATUS
ShengInstallCppc (VOID)
{
  STATIC BOOLEAN Installed = FALSE;
  EFI_GUID Guid = EFI_ACPI_TABLE_PROTOCOL_GUID;
  EFI_ACPI_TABLE_PROTOCOL *Tables = NULL;
  EFI_PHYSICAL_ADDRESS Slots = 0;
  UINTN Key;
  UINT64 Features, Rate;
  if (Installed) { return EFI_ALREADY_STARTED; }
  __asm__ volatile ("mrs %0, id_aa64pfr0_el1" : "=r" (Features));
  __asm__ volatile ("mrs %0, cntfrq_el0" : "=r" (Rate));
  if (((Features >> 44) & 15) != 1 || Rate != 19200000) { return EFI_UNSUPPORTED; }
  EFI_STATUS Status = gBS->LocateProtocol (&Guid, NULL, (VOID **)&Tables);
  if (EFI_ERROR (Status)) { return Status; }
  UINT8 *Table = AllocateCopyPool (sizeof (mShengCppcAml), mShengCppcAml);
  if (Table == NULL) { return EFI_OUT_OF_RESOURCES; }
  // Keep HighestPerformance at the DTB ceiling, but derive the nominal
  // performance and MHz pair from each cluster's non-turbo EPSS rows.
  STATIC_ASSERT (ARRAY_SIZE (mShengCppcRatings) == 8, "CPPC CPU count");
  UINT32 Nominal[3] = { 0, 0, 0 };
  for (UINTN I = 0; I < ARRAY_SIZE (mShengCppcRatings); ++I) {
    CONST UINT16 *Row = mShengCppcRatings[I];
    UINTN Domain = Row[0];
    if (Domain >= ARRAY_SIZE (Nominal) || Row[3] + 2u > sizeof (mShengCppcAml) ||
        Row[4] + 2u > sizeof (mShengCppcAml)) {
      FreePool (Table);
      return EFI_COMPROMISED_DATA;
    }
    if (Nominal[Domain] == 0) {
      SHENG_CPPC_PROBE Probe;
      Nominal[Domain] = ShengCppcNominal ((UINT32)Domain, Row[1], Row[2], &Probe);
      if (Nominal[Domain] == 0) {
        FreePool (Table);
        return EFI_COMPROMISED_DATA;
      }
      // The generated, DTB-checked AML already uses High as its static
      // estimate. Keep it for this domain only if the early LUT is unusable.
      if (Probe.Reason != NULL) {
        DEBUG ((DEBUG_ERROR, "[WIN] CPPC domain %u DTB fallback: %a index=%u raw=0x%08x\n",
                (UINT32)Domain, Probe.Reason, Probe.Index, Probe.Raw));
      }
      DEBUG ((DEBUG_ERROR, "[WIN] CPPC domain %u nominal/peak (100 kHz): %u/%u\n",
              (UINT32)Domain, Nominal[Domain], (UINT32)Row[2]));
    }
    UINT16 Perf = (UINT16)Nominal[Domain];
    UINT16 MHz = (Perf + 5u) / 10u;
    CopyMem (Table + Row[3], &Perf, sizeof (Perf));
    CopyMem (Table + Row[4], &MHz, sizeof (MHz));
  }
  // FxPPM maps SystemMemory GAS as noncached device memory. Use an
  // isolated reserved page rather than an OS-managed ACPI NVS page.
  Status = gBS->AllocatePages (AllocateAnyPages, EfiReservedMemoryType, 1, &Slots);
  if (!EFI_ERROR (Status)) {
    // One isolated page for unused Desired and Limited slots in autonomous
    // mode. No hardware register is writable via this SSDT. Only the AMU
    // counters supply feedback. SM8550Perf retains all clock/thermal control.
    ZeroMem ((VOID *)(UINTN)Slots, EFI_PAGE_SIZE);
    WriteBackInvalidateDataCacheRange ((VOID *)(UINTN)Slots, EFI_PAGE_SIZE);
    STATIC_ASSERT (ARRAY_SIZE (mShengCppcOffsets) == 16, "CPPC slot count");
    for (UINTN I = 0; I < ARRAY_SIZE (mShengCppcOffsets); ++I) {
      UINT64 Address = Slots + I * sizeof (UINT32);
      CopyMem (Table + mShengCppcOffsets[I], &Address, sizeof (Address));
    }
    Table[9] = 0;
    Table[9] = CalculateCheckSum8 (Table, sizeof (mShengCppcAml));
    Status = Tables->InstallAcpiTable (Tables, Table, sizeof (mShengCppcAml), &Key);
    if (EFI_ERROR (Status)) {
      gBS->FreePages (Slots, 1);
    } else {
      Installed = TRUE;
    }
  }
  FreePool (Table);
  return Status;
}

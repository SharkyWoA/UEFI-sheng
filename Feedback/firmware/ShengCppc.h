// SPDX-License-Identifier: MIT
// The AML and the UEFI allocator must select the same page.
#ifndef FB_HOST_TEST
#include <Protocol/AcpiTable.h>
#define FB_PTR(address) ((UINT64 *)(UINTN)(address))
#endif
#include "feedback.h"
#ifdef SHENG_VRAM_8GB
#include "QcomCpuPerf8Aml.h"
#else
#include "QcomCpuPerfAml.h"
#endif
STATIC EFI_STATUS ShengInstallCppc (VOID)
{
  STATIC BOOLEAN Installed = FALSE;
  EFI_GUID Guid = EFI_ACPI_TABLE_PROTOCOL_GUID;
  EFI_ACPI_TABLE_PROTOCOL *Tables = NULL;
  EFI_PHYSICAL_ADDRESS Page = FB_BASE;
  UINTN Key;
  if (Installed) { return EFI_ALREADY_STARTED; }
  EFI_STATUS Status = gBS->LocateProtocol (&Guid, NULL, (VOID **)&Tables);
  if (EFI_ERROR (Status)) { return Status; }
  STATIC_ASSERT (EFI_PAGE_SIZE == FB_SIZE, "shared page size");
  STATIC_ASSERT (FB_BASE == FB_AML_BASE && FB_BASE + FB_SIZE == SHENG_VRAM_START, "must end before SGVR");
  if (CalculateCheckSum8 ((UINT8 *)mQcomCpuPerf, sizeof (mQcomCpuPerf)) != 0) {
    return EFI_COMPROMISED_DATA;
  }
  Status = gBS->AllocatePages (AllocateAddress, EfiReservedMemoryType, 1, &Page);
  if (EFI_ERROR (Status)) { return Status; }
  if (Page != FB_BASE) {
    gBS->FreePages (Page, 1);
    return EFI_UNSUPPORTED;
  }
  UINT64 *Header = FB_PTR (Page);
  ZeroMem (Header, FB_SIZE);
  Header[0] = FB_MAGIC;
  Header[1] = FB_BASE;
  Header[2] = FB_STRIDE;
  Header[3] = FB_COUNT;
  WriteBackInvalidateDataCacheRange (Header, FB_SIZE);
  Status = Tables->InstallAcpiTable (Tables, (VOID *)mQcomCpuPerf, sizeof (mQcomCpuPerf), &Key);
  if (EFI_ERROR (Status)) {
    gBS->FreePages (Page, 1);
  } else {
    Installed = TRUE;
  }
  return Status;
}

// SPDX-License-Identifier: MIT
// Sheng Windows boot. Reserve only conventional, currently free pages.
#include <Protocol/AcpiTable.h>
#ifdef SHENG_VRAM_8GB
#define SHENG_VRAM_START  0x940000000ULL
#else
#define SHENG_VRAM_START  0xA40000000ULL
#endif
#define SHENG_VRAM_BYTES  0x08000000ULL

STATIC EFI_STATUS
ShengReserveVram (VOID)
{
  STATIC BOOLEAN Published = FALSE;
  EFI_GUID Guid = EFI_ACPI_TABLE_PROTOCOL_GUID;
  EFI_ACPI_TABLE_PROTOCOL *Tables = NULL;
  EFI_PHYSICAL_ADDRESS Addr = SHENG_VRAM_START;
  UINTN Pages = EFI_SIZE_TO_PAGES (SHENG_VRAM_BYTES);
  UINTN Key;
  // ACPI description header, followed by two little-endian UINT64s.
  UINT8 Record[52] = {
    'S','G','V','R', 52,0,0,0, 1,0, 'X','I','A','O','M','I',
    'S','H','N','G','V','R','0','1', 1,0,0,0, 'S','H','N','G', 1,0,0,0
  };
  UINT64 Bytes = SHENG_VRAM_BYTES;
  EFI_STATUS Status;
  if (Published) { return EFI_ALREADY_STARTED; }
  Status = gBS->LocateProtocol (&Guid, NULL, (VOID **)&Tables);
  if (EFI_ERROR (Status)) { return Status; }
  Status = gBS->AllocatePages (AllocateAddress, EfiReservedMemoryType, Pages, &Addr);
  if (EFI_ERROR (Status)) { return Status; }
  if (Addr != SHENG_VRAM_START) {
    gBS->FreePages (Addr, Pages);
    return EFI_UNSUPPORTED;
  }
  CopyMem (Record + 36, &Addr, sizeof (Addr));
  CopyMem (Record + 44, &Bytes, sizeof (Bytes));
  Record[9] = CalculateCheckSum8 (Record, sizeof (Record));
  Status = Tables->InstallAcpiTable (Tables, Record, sizeof (Record), &Key);
  if (EFI_ERROR (Status)) {
    gBS->FreePages (Addr, Pages);
  } else {
    Published = TRUE;
  }
  return Status;
}

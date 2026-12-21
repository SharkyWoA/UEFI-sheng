// SPDX-License-Identifier: MIT
// Included after the generic and Qualcomm SMBIOS helpers have run.
STATIC VOID
ShengCacheSize (SMBIOS_TABLE_TYPE7 *Cache, UINT16 KiB)
{
  Cache->InstalledSize.Size     = KiB;
  Cache->MaximumCacheSize.Size  = KiB;
  Cache->InstalledSize2.Size    = KiB;
  Cache->MaximumCacheSize2.Size = KiB;
}

STATIC VOID
ShengUpdateHardwareInfo (VOID)
{
  // Leave unprovisioned serial, board revision and asset strings unreferenced.
  // The platform library owns the family string in slot 5 until cleanup.
  mSmBiosType1.Table.SerialNumber = 0;
  mSmBiosType2.Table.Version = 0;
  mSmBiosType2.Table.SerialNumber = 0;
  mSmBiosType2.Table.AssetTag = 0;
  mSmBiosType2.Table.LocationInChassis = 3;
  mSmBiosType2.Strings[2] = "Mainboard";
  mSmBiosType2.Strings[3] = NULL;
  mSmBiosType3.Table.Version = 0;
  mSmBiosType3.Table.SerialNumber = 0;
  mSmBiosType3.Table.AssetTag = 0;
  mSmBiosType3.Strings[1] = NULL;

  SMBIOS_TABLE_TYPE4 *Cpu = &mSmBiosType4.Table;
  Cpu->SerialNumber = 0;
  Cpu->AssetTag = 0;
  Cpu->PartNumber = 4;
  mSmBiosType4.Strings[3] = mSmBiosType4.Strings[5];
  Cpu->SocketType = 5;
  mSmBiosType4.Strings[4] = "Soldered SoC";
  mSmBiosType4.Strings[5] = NULL;
  Cpu->ProcessorFamily2 = ProcessorFamilyARMv9;
  Cpu->ProcessorUpgrade = ProcessorUpgradeNone;
  // ProcessorId is MIDR, not SMCCC_ARCH_SOC_ID. AArch64, multicore, XN, DVFS.
  Cpu->ProcessorCharacteristics = BIT2 | BIT3 | BIT5 | BIT7;
  Cpu->Status = 0x41;
  Cpu->MaxSpeed = 3187;
  if (Cpu->CurrentSpeed > Cpu->MaxSpeed) { Cpu->CurrentSpeed = 0; }

  // Per-package capacities. Count the A510 pair's shared L2 and DSU L3 once.
  // scripts/sheng_pptt.py checks these totals against Resources/sheng.dtb.
  ShengCacheSize (&mSmBiosType7_L1I.Table, 288);
  ShengCacheSize (&mSmBiosType7_L1D.Table, 288);
  ShengCacheSize (&mSmBiosType7_L2.Table, 3456);
  ShengCacheSize (&mSmBiosType7_L3.Table, 8192);

  SMBIOS_TABLE_TYPE17 *Ram = &mSmBiosType17.Table;
  mSmBiosType17.Strings[0] = "Onboard Memory";
  mSmBiosType17.Strings[1] = "LPDDR5X";
  // The Qualcomm helper uses raw MR5 codes. They are not JEP106 module IDs.
  // Keep any known manufacturer text, never synthesize a part or serial number.
  if (mSmBiosType17.Strings[2] == NULL ||
      AsciiStrCmp (mSmBiosType17.Strings[2], "Not Specified") == 0) {
    Ram->Manufacturer = 0;
    mSmBiosType17.Strings[2] = NULL;
  }
  Ram->ModuleManufacturerID = 0;
#if defined(SHENG_DDR_TEST)
  ShengApplyDdrInfo (Ram);
#endif
  Ram->SerialNumber = 0;
  Ram->AssetTag = 0;
  Ram->PartNumber = 0;
  Ram->FirmwareVersion = 0;
  mSmBiosType17.Strings[3] = NULL;
  Ram->TotalWidth = 64;
  Ram->DataWidth = 64;
#if defined(SHENG_DDR_TEST)
  // One non-removable memory device. Four channels do not imply four slots.
  mSmBiosType16.Table.NumberOfMemoryDevices = 1;
  Ram->FormFactor = MemoryFormFactorChip;
  Ram->DeviceSet = 0;
  mSmBiosType17.Strings[0] = ShengDdrLocator ();
#else
  Ram->FormFactor = MemoryFormFactorRowOfChips;
#endif
  Ram->MemoryType = MemoryTypeLpddr5;
  Ram->TypeDetail.Unknown = 0;
  Ram->TypeDetail.Synchronous = 1;
  Ram->TypeDetail.Unbuffered = 1;
  Ram->MemoryOperatingModeCapability.Bits.Unknown = 0;
  Ram->MemoryOperatingModeCapability.Bits.VolatileMemory = 1;
  Ram->CacheSize = 0;
  // One logical soldered array. The controller is not the DRAM vendor.
  Ram->MemorySubsystemControllerManufacturerID = 0;
  mSmBiosType19.Table.PartitionWidth = 1;
}

STATIC VOID
ShengRegisterOemStrings (VOID)
{
  CHAR8 *Strings[] = {
    "Platform: Xiaomi sheng / Qualcomm SM8550 (Kailua)",
    "CPU: 3x Cortex-A510, 2x Cortex-A715, 2x Cortex-A710",
    "CPU: 1x Cortex-X3 (Prime)",
    "EPSS maximum OPP (MHz): 2016 / 2803.2 / 3187.2",
    "GPU: Qualcomm Adreno 740 (integrated, shared system memory)",
    "Memory: LPDDR5X, 64-bit, onboard",
#if defined(SHENG_DDR_TEST)
    mShengDdrSource,
    mShengDdrVendor,
    mShengDdrPlan,
    mShengDdrRows,
    mShengDdrRate,
#endif
    "Panel: 3048 x 2032, dual DSI",
    "Storage interface: UFS",
    "Wireless: Qualcomm WCN7850",
    NULL
  };
  SMBIOS_TABLE_TYPE11 Oem = { { SMBIOS_TYPE_OEM_STRINGS, sizeof (SMBIOS_TABLE_TYPE11), 0 }, ARRAY_SIZE (Strings) - 1 };
  RegisterTable ((EFI_SMBIOS_TABLE_HEADER *)&Oem, Strings, NULL);
}

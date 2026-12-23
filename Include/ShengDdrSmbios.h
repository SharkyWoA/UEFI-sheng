// SPDX-License-Identifier: MIT
// Independent 12 GiB inventory experiment. No clock, voltage or power changes.
#if !defined(SHENG_DDR_HOST)
#include <Library/HobLib.h>
#endif
#include "ShengDdr.h"

STATIC UINT8 mShengChannelCount;

// Some inventory tools only display the Type 17 locator. Keep the physical
// package and Type 37 links intact, and only label confirmed configurations.
STATIC CHAR8 *
ShengDdrLocator (VOID)
{
  return mShengChannelCount == 4 ? "Onboard LPDDR5 (4 ch)" : "Onboard LPDDR5";
}

// Type 37 describes connections. All four channels connect to the single
// soldered package, each with one load. Do not multiply the Type 17 capacity.
STATIC VOID
ShengRegisterChannels (UINT16 DeviceHandle)
{
  if (DeviceHandle >= 0xfffe || mShengChannelCount != 4) { return; }
  for (UINT8 Index = 0; Index < mShengChannelCount; ++Index) {
    SMBIOS_TABLE_TYPE37 Channel = {0};
    Channel.Hdr.Type = SMBIOS_TYPE_MEMORY_CHANNEL;
    Channel.Hdr.Length = sizeof (Channel);
    Channel.ChannelType = MemoryChannelTypeOther;
    Channel.MaximumChannelLoad = 1;
    Channel.MemoryDeviceCount = 1;
    Channel.MemoryDevice[0].DeviceLoad = 1;
    Channel.MemoryDevice[0].DeviceHandle = DeviceHandle;
    RegisterTable ((EFI_SMBIOS_TABLE_HEADER *)&Channel, NULL, NULL);
  }
}

STATIC CHAR8 mShengDdrSource[64] = "DDR: no SEC handoff";
STATIC CHAR8 mShengDdrVendor[64] = "DDR: no identity data";
STATIC CHAR8 mShengDdrPlan[64] = "DDR: frequency plan unavailable";
STATIC CHAR8 mShengDdrRows[64] = "DDR: no plan diagnostics";

STATIC CHAR8 mShengDdrRate[64] = "DDR: Type 17 plan estimate unavailable";

// Task Manager display experiment, restricted to the observed sheng plan.
// Kalama DCVS models 4 bytes/channel per cycle on 4 x 16-bit DDR channels.
// Assume the enabled plan ceiling is the configured limit. This is an
// estimate, not a runtime clock measurement. Never overwrite platform data.
STATIC VOID
ShengTryDdrRate (SMBIOS_TABLE_TYPE17 *Ram, CONST SHENG_DDR_INFO *Info)
{
  if ((Info->Type != 8 && Info->Type != 9) || Info->Channels != 4 ||
      Info->Count != 11 || Info->Used != 10 || Info->Zero != 1 ||
      Info->OutOfRange != 0 || Info->Flags != 0 || Info->FirstKHz != 200000U ||
      Info->LastKHz != 4224000U || Info->MaxPlanKHz != Info->LastKHz ||
      Ram->Speed != 0 || Ram->ConfiguredMemoryClockSpeed != 0 ||
      Ram->ExtendedSpeed != 0 || Ram->ExtendedConfiguredMemorySpeed != 0) {
    return;
  }
  UINT16 Rate = (UINT16)(Info->MaxPlanKHz * 2U / 1000U);
  Ram->Speed = Rate;
  Ram->ConfiguredMemoryClockSpeed = Rate;
  AsciiSPrint (mShengDdrRate, sizeof (mShengDdrRate),
               "DDR: Type 17 plan estimate %u MT/s", (UINT32)Rate);
}

STATIC VOID
ShengApplyDdrSnapshot (SMBIOS_TABLE_TYPE17 *Ram, CONST SHENG_DDR_INFO *Info)
{
  mShengChannelCount = 0;
  if (Info->Bytes == 0) {
    AsciiSPrint (mShengDdrSource, sizeof (mShengDdrSource), "DDR: SMEM 603 not found or empty");
    return;
  }
  if (Info->Bytes != SHENG_DDR_V7_SIZE) {
    AsciiSPrint (mShengDdrSource, sizeof (mShengDdrSource),
                 "DDR: SMEM 603 unsupported size %u", Info->Bytes);
    return;
  }
  AsciiSPrint (mShengDdrSource, sizeof (mShengDdrSource),
               "DDR: SMEM 603 v7 MR5=0x%02x type=%u ch=%u count=%u",
               (UINT32)Info->Mr5, (UINT32)Info->Type, (UINT32)Info->Channels, (UINT32)Info->Count);
  if ((Info->Type == 8 || Info->Type == 9) && Info->Channels == 4) {
    mShengChannelCount = Info->Channels;
  }
  ShengTryDdrRate (Ram, Info);
  AsciiSPrint (mShengDdrPlan, sizeof (mShengDdrPlan),
               "DDR: plan kHz max=%u used=%u zero=%u bad=%u", Info->MaxPlanKHz,
               (UINT32)Info->Used, (UINT32)Info->Zero, (UINT32)Info->OutOfRange);
  AsciiSPrint (mShengDdrRows, sizeof (mShengDdrRows),
               "DDR: plan kHz first=%u last=%u flags=0x%02x",
               Info->FirstKHz, Info->LastKHz, (UINT32)Info->Flags);

  // A missing clock plan or channel count does not invalidate the MR5 byte.
  CHAR8 *Vendor = ShengDdrVendor (Info->Mr5);
  if (Info->Type != 8 && Info->Type != 9) {
    AsciiSPrint (mShengDdrVendor, sizeof (mShengDdrVendor), "DDR: unsupported memory type");
  } else if (Vendor == NULL) {
    AsciiSPrint (mShengDdrVendor, sizeof (mShengDdrVendor), "DDR: unknown MR5");
  } else if (Ram->Manufacturer != 0) {
    AsciiSPrint (mShengDdrVendor, sizeof (mShengDdrVendor), "DDR: retained platform manufacturer");
  } else {
    mSmBiosType17.Strings[2] = Vendor;
    Ram->Manufacturer = 3;
    AsciiSPrint (mShengDdrVendor, sizeof (mShengDdrVendor), "DDR: MR5 applied to Type 17");
  }
}

#if !defined(SHENG_DDR_HOST)
STATIC VOID
ShengApplyDdrInfo (SMBIOS_TABLE_TYPE17 *Ram)
{
  EFI_GUID Guid = SHENG_DDR_GUID;
  VOID *Hob = GetFirstGuidHob (&Guid);
  if (Hob == NULL || GET_GUID_HOB_DATA_SIZE (Hob) != sizeof (SHENG_DDR_INFO)) { return; }
  ShengApplyDdrSnapshot (Ram, GET_GUID_HOB_DATA (Hob));
}
#endif

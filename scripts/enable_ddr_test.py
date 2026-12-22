#!/usr/bin/env python3
"""Prepare an isolated, read-only DDR experiment in the 12 GiB build tree."""
from pathlib import Path
import shutil
import sys

root = Path(sys.argv[1])
pkg = root / 'Silicon/Silicium/SiliciumPkg'
include = Path(__file__).resolve().parents[1] / 'Include'
sec = pkg / 'Sec/Sec.c'
dxe = pkg / 'Drivers/SmBiosTableDxe/SmBiosTable.c'
inf = dxe.parent / 'SmBiosTableDxe.inf'
dsc = root / 'Platforms/Xiaomi/shengPkg/sheng.dsc'
qcom_smbios = root / 'Silicon/Qualcomm/QcomPkg/Library/SmBiosTableLib/SmBiosTable.c'
dxe_headers = tuple(dxe.parent / name for name in ('ShengDdr.h', 'ShengDdrSmbios.h', 'ShengHardwareInfo.h'))
sec_headers = tuple(sec.parent / name for name in ('ShengDdr.h', 'ShengSmem.h', 'DDRDetails.h'))


def patch(path, edits):
    s = path.read_text()
    for before, after in edits:
        assert s.count(before) == 1, (path, before)
        s = s.replace(before, after)
    backup = path.with_name(path.name + '.daily')
    assert not backup.exists()
    shutil.copy2(path, backup)
    path.write_text(s)


if sys.argv[2:] == ['--restore']:
    for path in (sec, dxe, inf, dsc, qcom_smbios):
        path.with_name(path.name + '.daily').replace(path)
    # Headers are copied into the temporary source tree. Remove them when the
    # original tree did not contain them, or restore a pre-existing header.
    for path in dxe_headers + sec_headers:
        backup = path.with_name(path.name + '.daily')
        if backup.exists():
            backup.replace(path)
        elif path.exists():
            path.unlink()
    sys.exit(0)
assert len(sys.argv) == 2

# Keep the hardware identity part of the fork's CI patch in this standalone
# experiment. It is deliberately scoped to the temporary build tree and is
# restored with the rest of the experiment. No signing or release settings are
# touched here.
model = b"Qualcomm(R) Snapdragon(TM) 8 Gen 2\0"
proc_model = 'gSiliciumPkgTokenSpaceGuid.PcdSmbiosProcessorModel|{' + ','.join(
    f'0x{byte:02X}' for byte in model) + '}'
proc_part = 'gSiliciumPkgTokenSpaceGuid.PcdSmbiosProcessorPartNumber|{0x53,0x4D,0x38,0x35,0x35,0x30,0x00}'
fw_vendor = 'gEfiMdeModulePkgTokenSpaceGuid.PcdFirmwareVendor|L"Xiaomi"'
fw_version = 'gEfiMdeModulePkgTokenSpaceGuid.PcdFirmwareVersionString|L"UEFI-Xiaomi Pad 6S Pro"'
patch(dsc, [
    ('PcdSmbiosSystemModel|"sheng"', 'PcdSmbiosSystemModel|"Pad 6S Pro 12.4"'),
    ('PcdSmbiosSystemRetailModel|"sheng"', 'PcdSmbiosSystemRetailModel|"Xiaomi Pad 6S Pro 12.4"'),
    ('PcdSmbiosSystemRetailSku|"sheng"', 'PcdSmbiosSystemRetailSku|"24018RPACC"'),
    ('PcdSmbiosSystemBoardModel|"sheng"', 'PcdSmbiosSystemBoardModel|"Pad 6S Pro"'),
    ('PcdSmbiosSystemManufacturer|"Xiaomi"',
     'PcdSmbiosSystemManufacturer|"Xiaomi"\n  ' + proc_model + '\n  ' + proc_part +
     '\n  ' + fw_vendor + '\n  ' + fw_version),
])
patch(qcom_smbios, [
    ('Type4->Strings[0] = "Qualcomm";', 'Type4->Strings[0] = "SM8550";'),
    ('  Status = GetChipIdString (ChipIdString);',
     '  Status = GetChipIdString (ChipIdString);\n'
     '  AsciiStrCpyS (ChipIdString, 16, "Xiaomi Pad"); /* SHENG_SMBIOS_FAMILY */\n'
     '  Status = EFI_SUCCESS;'),
])
for name, destination in zip(('ShengDdr.h', 'ShengSmem.h'), sec_headers[:2]):
    backup = destination.with_name(destination.name + '.daily')
    if destination.exists():
        assert not backup.exists(), destination
        shutil.copy2(destination, backup)
    shutil.copy2(include / name, destination)
for name, destination in zip(('ShengDdr.h', 'ShengDdrSmbios.h', 'ShengHardwareInfo.h'), dxe_headers):
    backup = destination.with_name(destination.name + '.daily')
    if destination.exists():
        assert not backup.exists(), destination
        shutil.copy2(destination, backup)
    shutil.copy2(include / name, destination)
ddr_details = sec_headers[2]
ddr_details_backup = ddr_details.with_name(ddr_details.name + '.daily')
if ddr_details.exists():
    assert not ddr_details_backup.exists(), ddr_details
    shutil.copy2(ddr_details, ddr_details_backup)
shutil.copy2(root / 'Silicon/Qualcomm/QcomPkg/Include/Protocol/DDRDetails.h', ddr_details)
# SEC can read the same SMEM window used by sheng's memory-map fallback. Pass
# just the scalar snapshot into DXE after the normal HOB list is ready.
patch(sec, [
    ('#include "Sec.h"', '''#include "Sec.h"
#include <Library/BaseLib.h>
#include "DDRDetails.h"
#define SHENG_DDR_CAPTURE 1
#include "ShengDdr.h"
STATIC_ASSERT (DDR_DETAILS_STRUCT_VERSION == 0x70000, "DDR version");
STATIC_ASSERT (DDR_INFO_SMEM_END == SHENG_DDR_V7_SIZE, "DDR SMEM size");
STATIC_ASSERT (sizeof (SHENG_DDR_INFO) % 8 == 0, "DDR HOB alignment");
STATIC_ASSERT (OFFSET_OF (ddr_details_entry, manufacturer_id) == 0, "DDR MR5");
STATIC_ASSERT (OFFSET_OF (ddr_details_entry, device_type) == 1, "DDR type");
STATIC_ASSERT (DDR_TYPE_LPDDR5 == 8 && DDR_TYPE_LPDDR5X == 9, "DDR types");
STATIC_ASSERT (sizeof (struct ddr_freq_table) == 8, "DDR stride");
STATIC_ASSERT (OFFSET_OF (struct ddr_freq_table, enable) == 4, "DDR enable");
STATIC_ASSERT (SHENG_DDR_PLAN_OFFSET + 8 * SHENG_DDR_ROWS == SHENG_DDR_COUNT_OFFSET, "DDR slots");
STATIC_ASSERT (sizeof (ddr_details_entry) == SHENG_DDR_HEADER_SIZE, "DDR size");
STATIC_ASSERT (OFFSET_OF (ddr_details_entry, ddr_freq_tbl) == SHENG_DDR_PLAN_OFFSET, "DDR start");
STATIC_ASSERT (OFFSET_OF (ddr_details_entry, ddr_freq_tbl.num_ddr_freqs) == SHENG_DDR_COUNT_OFFSET, "DDR rows");
STATIC_ASSERT (OFFSET_OF (ddr_details_entry, num_channels) == SHENG_DDR_CH_OFFSET, "DDR channels");'''),
    ('  PlatformInitialize ();', '''  PlatformInitialize ();
  SHENG_DDR_INFO DdrInfo = ShengReadDdr ((CONST UINT8 *)(UINTN)SHENG_SMEM_BASE);'''),
    ('  // Pass on what the previous stage handed over', '''  EFI_GUID DdrGuid = SHENG_DDR_GUID;
  BuildGuidDataHob (&DdrGuid, &DdrInfo, sizeof (DdrInfo));

  // Pass on what the previous stage handed over'''),
])
patch(inf, [('[LibraryClasses]\n', '[LibraryClasses]\n  HobLib\n')])
patch(dxe, [
    ('STATIC EFI_SMBIOS_PROTOCOL *mSmBiosProtocol = NULL;',
     'STATIC EFI_SMBIOS_HANDLE mShengRamHandle = SMBIOS_HANDLE_PI_RESERVED;\n'
     'STATIC EFI_SMBIOS_PROTOCOL *mSmBiosProtocol = NULL;'),
    ('mSmBiosType17.Strings, NULL);', 'mSmBiosType17.Strings, &mShengRamHandle);'),
    ('  PlatformUpdateSmBiosTables (&SmBiosTables);',
     '  PlatformUpdateSmBiosTables (&SmBiosTables);\n'
     '  // Apply sheng hardware identity and DDR inventory after Qualcomm helpers.\n'
     '  ShengUpdateHardwareInfo ();'),
    ('  RegisterSmBiosTables ();',
     '  RegisterSmBiosTables ();\n'
     '  ShengRegisterChannels (mShengRamHandle);\n'
     '  ShengRegisterOemStrings ();'),
    ('#include "TableDefinitions.h"', '''#include "TableDefinitions.h"
#define SHENG_DDR_TEST 1
#include "ShengDdrSmbios.h"
#include "ShengHardwareInfo.h"''')])

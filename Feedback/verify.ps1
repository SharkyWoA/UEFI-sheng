param([Parameter(Mandatory)][string]$Uefi,[Parameter(Mandatory)][string]$Python,
      [Parameter(Mandatory)][string]$Iasl,[Parameter(Mandatory)][string]$LLVM,
      [Parameter(Mandatory)][string]$Kits,[Parameter(Mandatory)][string]$VC)
# Offline only. No signing, service registration, device access or flashing.
$ErrorActionPreference='Stop'
$out="$PSScriptRoot/out"
& $Python -B "$PSScriptRoot/firmware/generate.py" $Uefi $Iasl
if($LASTEXITCODE){throw 'AML'}
& "$PSScriptRoot/build-driver.ps1" -Kits $Kits -VC $VC
foreach($test in 'pair','worker') {
  & "$LLVM/aarch64-w64-mingw32-clang.exe" -Wall -Wextra -Werror -std=c11 -O2 "-I$PSScriptRoot" "-I$out" "$PSScriptRoot/tests/$test.c" -o "$out/$test-test.exe"
  if ($LASTEXITCODE){throw 'host compilation'}
  & "$out/$test-test.exe"
  if ($LASTEXITCODE){throw 'host test'}
}
$asm=& "$LLVM/llvm-objdump.exe" -d --no-show-raw-insn "$out/QcomCpuPerf.sys"
if($LASTEXITCODE -or !($asm -match 'coff-arm64') -or @($asm -match '\bmrs\s+.*PMCCNTR_EL0').Count -ne 2 -or ($asm -match '\bmsr\s|AMCNTEN|AMEVCNTR')){throw 'unexpected ARM64 instructions'}
if ((Get-AuthenticodeSignature -LiteralPath "$out/QcomCpuPerf.sys").Status -ne 'NotSigned') {throw 'expected unsigned output'}
'PASS ARM64 binary: unsigned, two cycle reads, no AMU counter instructions or system register writes'
$pkg=(New-Item -ItemType Directory -Force -Path "$out/unsigned/QcomCpuPerf").FullName
Copy-Item -LiteralPath "$PSScriptRoot/driver/QcomCpuPerf.inf","$out/QcomCpuPerf.sys" -Destination $pkg
& "$Kits/bin/10.0.26100.0/x86/Inf2Cat.exe" "/driver:$pkg" /os:10_GE_ARM64 /uselocaltime /nocat
if ($LASTEXITCODE){throw 'INF package'}
'PASS ARM64 Inf2Cat /nocat. No signing or installation.'
foreach ($name in ''WinShengCpuVerify'',''WinShengCpuVerify-diagnostics'') {
  $args = @(''-O2'',''-Wall'',''-Wextra'',''-Werror'', "$PSScriptRoot/tools/WinShengCpuVerify.c", ''-o'', "$out/$name.exe", ''-lpowrprof'')
  if ($name.EndsWith(''-diagnostics'')) { $args += ''-DWINSHENG_DIAGNOSTICS_BUILD'' }
  & "$LLVM/aarch64-w64-mingw32-clang.exe" @args
  if ($LASTEXITCODE){throw "CPU verifier compile: $name"}
}
''PASS ARM64 CPU verifier binaries: normal and diagnostics builds (not executed offline)''
param([Parameter(Mandatory)][string]$Kits,[Parameter(Mandatory)][string]$VC)
$ErrorActionPreference='Stop'
$bin="$VC/bin/Hostarm64/arm64"; $env:Path="$bin;$env:Path"
$inc="$Kits/Include/10.0.26100.0"; $lib="$Kits/Lib/10.0.26100.0/km/arm64"
$out="$PSScriptRoot/out"
& "$bin/cl.exe" /nologo /c /kernel /Zl /GS /Oi /O2 /W3 /WX /D_ARM64_ /DARM64 /DNTDDI_VERSION=0x0A000010 /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 /DKMDF_VERSION_MAJOR=1 /DKMDF_VERSION_MINOR=33 "/I$inc/km" "/I$inc/km/crt" "/I$inc/shared" "/I$VC/include" "/I$Kits/Include/wdf/kmdf/1.33" "$PSScriptRoot/driver/QcomCpuPerf.c" "/Fo$out/QcomCpuPerf.obj"
if($LASTEXITCODE){throw 'compile'}
& "$bin/link.exe" /nologo /DRIVER /SUBSYSTEM:NATIVE,10.00 /ENTRY:FxDriverEntry /NODEFAULTLIB /INTEGRITYCHECK /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA "/LIBPATH:$lib" "/LIBPATH:$Kits/Lib/wdf/kmdf/arm64/1.33" "/OUT:$out/QcomCpuPerf.sys" "$out/QcomCpuPerf.obj" wdfdriverentry.lib wdfldr.lib ntoskrnl.lib hal.lib BufferOverflowFastFailK.lib libcntpr.lib
if($LASTEXITCODE){throw 'link'}
& "$bin/dumpbin.exe" /imports "$out/QcomCpuPerf.sys" | Set-Content "$out/imports.txt"
if ($LASTEXITCODE) {throw 'imports'}

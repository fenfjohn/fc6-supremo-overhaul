# Reproducible build & verification script for FC6 Supremo Overhaul Native (DLL + Multi-Plugin version.dll)
$ErrorActionPreference = "Stop"

$zig = "D:\gemini\ds2_canteen_lv2_unlock\.tools\zig\zig.exe"
$root = "E:\fc6\fc6_supremo_overhaul"
$srcDir = Join-Path $root "native"
$distNative = Join-Path $root "dist\native"

New-Item -ItemType Directory -Force -Path $distNative | Out-Null

Write-Host "[1/4] Compiling fc6_supremo_overhaul.dll (x86_64-windows-gnu, C++20, -O2 -Wall -Wextra)..."
$outDll = Join-Path $distNative "fc6_supremo_overhaul.dll"
& $zig c++ -target x86_64-windows-gnu -std=c++20 -O2 -Wall -Wextra -Werror -shared -s `
  (Join-Path $srcDir "supremo_overhaul.cpp") `
  -o $outDll `
  -luser32 -lkernel32
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Remove-Item (Join-Path $distNative "*.lib") -Force -ErrorAction SilentlyContinue

Write-Host "[2/4] Compiling upgraded multi-plugin version.dll proxy loader..."
$outProxy = Join-Path $distNative "version.dll"
& $zig c++ -target x86_64-windows-gnu -std=c++20 -O2 -Wall -Wextra -Werror -shared -s `
  (Join-Path $srcDir "version_proxy.cpp") `
  (Join-Path $srcDir "version_proxy.def") `
  -o $outProxy `
  -lkernel32
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Remove-Item (Join-Path $distNative "*.lib") -Force -ErrorAction SilentlyContinue

Write-Host "[3/4] Running C++ unit tests & isolated multi-plugin version.dll proxy test..."
$unitExe = Join-Path $root "scratch\test_unit.exe"
New-Item -ItemType Directory -Force -Path (Join-Path $root "scratch") | Out-Null
& $zig c++ -target x86_64-windows-gnu -std=c++20 -O2 -Wall -Wextra -Werror -static `
  (Join-Path $srcDir "test_unit.cpp") `
  -o $unitExe `
  -lkernel32
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $unitExe
$urc = $LASTEXITCODE
Remove-Item $unitExe -Force -ErrorAction SilentlyContinue
if ($urc -ne 0) { exit $urc }

# Isolated temp folder multi-plugin proxy test (uses fc6_supremo_overhaul.dll + dummy companion peek_jump_drop_aim.dll)
$proxyTestDir = Join-Path $root "scratch\proxy_test"
New-Item -ItemType Directory -Force -Path $proxyTestDir | Out-Null
Copy-Item -Force $outProxy (Join-Path $proxyTestDir "version.dll")
Copy-Item -Force $outDll (Join-Path $proxyTestDir "fc6_supremo_overhaul.dll")
Copy-Item -Force (Join-Path $distNative "fc6_supremo_overhaul.ini") (Join-Path $proxyTestDir "fc6_supremo_overhaul.ini")

$dummyPeekSrc = Join-Path $proxyTestDir "dummy_peek.cpp"
Set-Content -Path $dummyPeekSrc -Encoding UTF8 -Value @'
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
extern "C" __declspec(dllexport) const char* NAME = "Dummy Peek Companion";
BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }
'@
& $zig c++ -target x86_64-windows-gnu -std=c++20 -O2 -shared -s `
  $dummyPeekSrc -o (Join-Path $proxyTestDir "peek_jump_drop_aim.dll") -lkernel32
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$proxyTestExe = Join-Path $proxyTestDir "test_version_proxy.exe"
& $zig c++ -target x86_64-windows-gnu -std=c++20 -O2 -Wall -Wextra -Werror -static -municode `
  (Join-Path $srcDir "test_version_proxy.cpp") `
  -o $proxyTestExe `
  -lkernel32
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $proxyTestExe (Join-Path $proxyTestDir "version.dll")
$prc = $LASTEXITCODE
$logFile = Join-Path $proxyTestDir "fc6_supremo_overhaul.log"
if ($prc -eq 0) {
  if (!(Test-Path $logFile)) {
    Write-Error "fc6_supremo_overhaul.log was not created in isolated proxy test!"
    $prc = 1
  } else {
    $logTxt = Get-Content $logFile -Raw
    if ($logTxt -notmatch "FC6 Supremo Overhaul Native v1\.0 initialized") {
      Write-Error "Expected initialization banner missing from fc6_supremo_overhaul.log!"
      $prc = 1
    } else {
      Write-Host "  [PASS] Auto-loaded fc6_supremo_overhaul.dll & companion peek_jump_drop_aim.dll initialized cleanly!"
    }
  }
}
Remove-Item (Join-Path $root "scratch") -Recurse -Force -ErrorAction SilentlyContinue
if ($prc -ne 0) { exit $prc }

Write-Host "[4/4] Verifying PE headers, exports, imports, INI, and FC_m64d3d12.dll signatures..."
node (Join-Path $root "src\verify_native_binary.js")
exit $LASTEXITCODE

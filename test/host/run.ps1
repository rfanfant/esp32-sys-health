# Builds and runs the PC tests. Exit code 0 = every check passed.
#   powershell -ExecutionPolicy Bypass -File test\host\run.ps1
#   powershell -ExecutionPolicy Bypass -File test\host\run.ps1 -Ref v1.0.0   # the header as it was at a tag
# Needs g++: on the PATH, or its full path in the GXX environment variable.
param([string]$Ref = '')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$gxx = $env:GXX
if (-not $gxx) { $gxx = (Get-Command g++ -ErrorAction SilentlyContinue).Source }
if (-not $gxx) { Write-Host 'No g++ found. Put it on the PATH, or its full path in GXX.'; exit 2 }
$env:PATH = "$(Split-Path -Parent $gxx);$env:PATH"      # g++ needs its own DLLs and tools

$out = Join-Path $root '.pio\host_tests'
New-Item -ItemType Directory -Force $out | Out-Null
$src = Join-Path $root 'src'
if ($Ref) {
    $src = Join-Path $out "src-$($Ref -replace '[^\w.-]', '_')"
    New-Item -ItemType Directory -Force $src | Out-Null
    $text = git -C $root show "${Ref}:src/sys_health.h"
    if ($LASTEXITCODE -ne 0) { Write-Host "No src/sys_health.h at $Ref"; exit 2 }
    [IO.File]::WriteAllLines((Join-Path $src 'sys_health.h'), $text)
}
$exe = Join-Path $out 'test_heap_sample.exe'
& $gxx -std=gnu++17 -O1 -Wall -Wextra -Wno-unused-function -static `
    -I $src -I (Join-Path $PSScriptRoot 'stubs') (Join-Path $PSScriptRoot 'test_heap_sample.cpp') -o $exe
if ($LASTEXITCODE -ne 0) { Write-Host 'Compile FAILED'; exit 1 }
& $exe
exit $LASTEXITCODE

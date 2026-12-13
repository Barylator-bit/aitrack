# Pobiera zależności potrzebne do zbudowania AITrackera do katalogu Dependencies\
# i sprawdza sumę SHA256 każdego pobranego pliku. Zła suma = przerwanie buildu.
#
# Zastępuje "cmake ." (CMake był używany tylko do pobierania, a jego krok ONNX Runtime
# kończył się błędem, bo plik z GitHub Release 1.4.0 nie jest już dostępny).
#
# Użycie (PowerShell, w katalogu repozytorium):   .\scripts\get-dependencies.ps1
# Wymaga 7-Zip (7z.exe) w PATH lub w "C:\Program Files\7-Zip".

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'   # Invoke-WebRequest jest dużo szybszy bez paska postępu

$root = Split-Path -Parent $PSScriptRoot
$deps = Join-Path $root 'Dependencies'
$downloads = Join-Path $deps '_downloads'
New-Item -ItemType Directory -Force $deps, $downloads | Out-Null

$packages = @(
    @{
        Name   = 'OpenCV 4.6.0'
        Url    = 'https://github.com/opencv/opencv/releases/download/4.6.0/opencv-4.6.0-vc14_vc15.exe'
        File   = 'opencv-4.6.0-vc14_vc15.exe'
        Sha256 = '3fb046e14dc5b50719a86ea0395b5b1e3299e2343111ebd2e31828aa31d6d477'
    },
    @{
        Name   = 'libusb 1.0.23'
        Url    = 'https://github.com/libusb/libusb/releases/download/v1.0.23/libusb-1.0.23.7z'
        File   = 'libusb-1.0.23.7z'
        Sha256 = 'd3087e7d09ec4e463f5f4b394dcfec0b90e835545318af1a75575de59d2dfaac'
    },
    @{
        Name   = 'ONNX Runtime 1.20.1 (NuGet Microsoft.ML.OnnxRuntime)'
        Url    = 'https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.20.1/microsoft.ml.onnxruntime.1.20.1.nupkg'
        File   = 'microsoft.ml.onnxruntime.1.20.1.nupkg'
        Sha256 = '9c32108e9a1c78b090a95c2a219f244dd5f067d4caf68fb0f967103f3f20839c'
    }
)

function Find-7z {
    $cmd = Get-Command 7z -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $p = 'C:\Program Files\7-Zip\7z.exe'
    if (Test-Path $p) { return $p }
    throw '7-Zip (7z.exe) not found'
}
$sevenZip = Find-7z

function Get-Verified($pkg) {
    $path = Join-Path $downloads $pkg.File
    if (Test-Path $path) {
        $have = (Get-FileHash $path -Algorithm SHA256).Hash.ToLower()
        if ($have -eq $pkg.Sha256) { Write-Host "[deps] $($pkg.Name): cached, SHA256 OK"; return $path }
        Remove-Item $path -Force
    }
    Write-Host "[deps] $($pkg.Name): downloading $($pkg.Url)"
    Invoke-WebRequest -Uri $pkg.Url -OutFile $path -UseBasicParsing
    $hash = (Get-FileHash $path -Algorithm SHA256).Hash.ToLower()
    Write-Host "[deps] $($pkg.Name): $((Get-Item $path).Length) bytes, SHA256 $hash"
    if ($hash -ne $pkg.Sha256) {
        throw "SHA256 mismatch for $($pkg.Name): expected $($pkg.Sha256), got $hash"
    }
    return $path
}

function Invoke-7z([string[]]$arguments) {
    & $sevenZip @arguments | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "7-Zip failed ($LASTEXITCODE): $($arguments -join ' ')" }
}

# --- OpenCV: Dependencies\OpenCV\{include,lib} + DLL w Dependencies\OpenCVextracted\...\bin
$opencv = Get-Verified $packages[0]
$ocvExtract = Join-Path $deps 'OpenCVextracted'
if (-not (Test-Path (Join-Path $ocvExtract 'opencv\build\x64\vc15\bin\opencv_world460.dll'))) {
    Remove-Item -Recurse -Force $ocvExtract -ErrorAction SilentlyContinue
    Invoke-7z @('x', $opencv, "-o$ocvExtract", '-y')
}
$ocvBuild = Join-Path $ocvExtract 'opencv\build'
$ocv = Join-Path $deps 'OpenCV'
Remove-Item -Recurse -Force $ocv -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$ocv\lib", "$ocv\include" | Out-Null
Copy-Item "$ocvBuild\x64\vc15\lib\*" "$ocv\lib" -Recurse
Copy-Item "$ocvBuild\include\*" "$ocv\include" -Recurse
# Jak w dawnym CMakeLists: nagłówki .hpp z include\opencv2 także bezpośrednio w include\
robocopy "$ocvBuild\include\opencv2" "$ocv\include" *.hpp /S /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw "robocopy failed ($LASTEXITCODE)" }
$global:LASTEXITCODE = 0

# --- libusb: Dependencies\libusb\{include,MS64}
$libusb = Get-Verified $packages[1]
$usb = Join-Path $deps 'libusb'
Remove-Item -Recurse -Force $usb -ErrorAction SilentlyContinue
Invoke-7z @('x', $libusb, "-o$usb", '-y')

# --- ONNX Runtime: Dependencies\onnxruntime\{include,lib}
$onnx = Get-Verified $packages[2]
$onnxTmp = Join-Path $downloads 'onnx_tmp'
Remove-Item -Recurse -Force $onnxTmp -ErrorAction SilentlyContinue
Invoke-7z @('x', $onnx, "-o$onnxTmp", '-y')
$ort = Join-Path $deps 'onnxruntime'
Remove-Item -Recurse -Force $ort -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$ort\include", "$ort\lib" | Out-Null
Copy-Item "$onnxTmp\build\native\include\*" "$ort\include" -Recurse
Copy-Item "$onnxTmp\runtimes\win-x64\native\onnxruntime.*" "$ort\lib"
Remove-Item -Recurse -Force $onnxTmp   # żeby pakowanie nie zbierało stąd drugich kopii DLL

# --- Kontrola: pliki, których potrzebuje build i pakowanie
$required = @(
    'OpenCV\include\opencv2\opencv.hpp',
    'OpenCV\lib\opencv_world460.lib',
    'OpenCVextracted\opencv\build\x64\vc15\bin\opencv_world460.dll',
    'libusb\include\libusb-1.0\libusb.h',
    'libusb\MS64\static\libusb-1.0.lib',
    'onnxruntime\include\onnxruntime_cxx_api.h',
    'onnxruntime\lib\onnxruntime.lib',
    'onnxruntime\lib\onnxruntime.dll'
)
$missing = $required | Where-Object { -not (Test-Path (Join-Path $deps $_)) }
if ($missing) { throw "Missing after extraction: $($missing -join ', ')" }
Write-Host '[deps] All dependencies ready and verified.'

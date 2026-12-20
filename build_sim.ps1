# Builds the browser simulator: compiles the firmware's C core to WebAssembly with clang (LLVM) and packs it into
# one self-contained page, docs\index.html (also the GitHub Pages page), that opens with a double-click.
$ErrorActionPreference = "Stop"
Set-Location -Path $PSScriptRoot

$clang = "C:\Program Files\LLVM\bin\clang.exe"
if (-not (Test-Path $clang)) {
    $found = Get-Command clang -ErrorAction SilentlyContinue
    if ($null -eq $found) { throw "clang was not found. Install LLVM: winget install LLVM.LLVM" }
    $clang = $found.Source
}

New-Item -ItemType Directory -Force -Path build, docs | Out-Null

$src = @("src\sd_params.c", "src\sd_world.c", "src\sd_synth.c", "src\sd_audio.c", "src\sd_gfx.c", "src\sd_scene.c",
         "src\sd_core.c", "web\sd_wasm.c")
$flags = @("--target=wasm32", "-O2", "-std=c99", "-ffreestanding", "-nostdlib", "-fno-builtin", "-Wall", "-Wextra",
           "-Wno-unused-parameter", "-Isrc", "-Ivendor\fm1-base\include", "-Wl,--no-entry", "-Wl,--export-dynamic",
           "-Wl,--initial-memory=8388608", "-Wl,-z,stack-size=1048576", "-o", "build\sd.wasm")

Write-Host "Compiling the firmware core to WebAssembly..."
& $clang @flags @src
if ($LASTEXITCODE -ne 0) { throw "The compile failed (see above)." }

$wasm = [Convert]::ToBase64String([IO.File]::ReadAllBytes((Join-Path $PSScriptRoot "build\sd.wasm")))
$shell = [IO.File]::ReadAllText((Join-Path $PSScriptRoot "web\shell.html"))
$page = $shell.Replace("%%WASM_BASE64%%", $wasm)
[IO.File]::WriteAllText((Join-Path $PSScriptRoot "docs\index.html"), $page, (New-Object Text.UTF8Encoding $false))

Write-Host "Done: docs\index.html  (double-click it to open in your browser)"

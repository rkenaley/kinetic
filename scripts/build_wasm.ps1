$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
New-Item -ItemType Directory -Force -Path "$Root\web-simulator" | Out-Null

$Sources = @(
    "$Root\core\src\board_engine.cpp",
    "$Root\core\src\config.cpp",
    "$Root\core\src\eye_controller.cpp",
    "$Root\core\src\fire_mode.cpp",
    "$Root\core\src\kinetic_c.cpp",
    "$Root\core\src\protocol.cpp",
    "$Root\core\src\sequencer.cpp",
    "$Root\core\src\telemetry.cpp",
    "$Root\core\src\trigger_filter.cpp",
    "$Root\targets\wasm\wasm_bridge.cpp"
)

$OutWasm = "$Root\web-simulator\kinetic.wasm"

& python-zig c++ --target=wasm32-wasi -std=c++17 -O2 -fno-exceptions -fno-rtti `
    -DKINETIC_NO_HEAP -Wall -Wextra -Wpedantic -Werror `
    -mexec-model=reactor `
    "-I$Root\core\include" "-I$Root\hal\include" `
    "-Wl,--export-memory" `
    -o $OutWasm @Sources

if ($LASTEXITCODE -ne 0) {
    throw "WASM build failed with exit code $LASTEXITCODE"
}

$Info = Get-Item $OutWasm
Write-Host "Built $($Info.FullName) ($($Info.Length) bytes)"

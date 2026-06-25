# run-tests.ps1    run the Blargg DMG test ROMs headless and print a pass/fail table
Set-Location $PSScriptRoot

$bin = "build\Release\gbemu.exe"
if (-not (Test-Path $bin)) { $bin = "build\gbemu.exe" }
if (-not (Test-Path $bin)) { Write-Host "Emulator not built. Run build.ps1 first."; exit 1 }

$R = "roms\gb-test-roms-master"
$pass = 0; $total = 0

function Run($name, $rom, $frames) {
    $script:total++
    & $bin --test $frames "$R\$rom" *> $null
    if ($LASTEXITCODE -eq 0) {
        Write-Host "  PASS  $name" -ForegroundColor Green; $script:pass++
    } else {
        Write-Host "  FAIL  $name" -ForegroundColor Red
    }
}

Write-Host "Running Blargg DMG test suite..."
Run "cpu_instrs   (CPU instructions)"      "cpu_instrs\cpu_instrs.gb"       7000
Run "instr_timing (instruction timing)"    "instr_timing\instr_timing.gb"   2000
Run "mem_timing   (memory access timing)"  "mem_timing\mem_timing.gb"       3000
Run "mem_timing-2 (memory timing, strict)" "mem_timing-2\mem_timing.gb"     4000
Run "dmg_sound    (audio, 12 sub-tests)"   "dmg_sound\dmg_sound.gb"         8000
Run "oam_bug      (OAM corruption bug)"    "oam_bug\oam_bug.gb"             250000
Run "halt_bug     (HALT instruction bug)"  "halt_bug.gb"                    3000

Write-Host ""
Write-Host "Passed $pass / $total suites."
if ($pass -ne $total) { exit 1 }

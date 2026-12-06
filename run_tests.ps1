# ===========================================================================
#  run_tests.ps1 — Automated build + test runner for Sentinel
#  Usage:  powershell -ExecutionPolicy Bypass -File run_tests.ps1
# ===========================================================================
param(
    [string]$Generator = "Visual Studio 17 2022",
    [string]$Config    = "Debug"
)

$ErrorActionPreference = "Continue"
$buildDir   = "build"
$passed     = 0
$failed     = 0
$total      = 0

function Log-Pass($msg) { Write-Host "  [PASS] $msg" -ForegroundColor Green; $script:passed++ }
function Log-Fail($msg) { Write-Host "  [FAIL] $msg" -ForegroundColor Red;   $script:failed++ }
function Log-Info($msg) { Write-Host "  [INFO] $msg" -ForegroundColor Cyan }

# ── Build ────────────────────────────────────────────────────────────────
Write-Host "`n=== Building Sentinel ===" -ForegroundColor Yellow
if (!(Test-Path $buildDir)) { New-Item -ItemType Directory $buildDir | Out-Null }

Push-Location $buildDir
cmake .. -G $Generator -A x64 2>&1 | Out-Null
$buildOutput = cmake --build . --config $Config 2>&1
Pop-Location

if ($LASTEXITCODE -ne 0) {
    Write-Host "BUILD FAILED:" -ForegroundColor Red
    Write-Host $buildOutput
    exit 1
}
Write-Host "  Build OK" -ForegroundColor Green

# ── Unit tests ───────────────────────────────────────────────────────────
Write-Host "`n=== Unit Tests ===" -ForegroundColor Yellow
$total++

$unitExe = "$buildDir\$Config\test_main.exe"
if (!(Test-Path $unitExe)) {
    Log-Fail "test_main.exe not found at $unitExe"
} else {
    $output = & $unitExe 2>&1
    if ($LASTEXITCODE -eq 0) {
        Log-Pass "test_main (unit tests)"
    } else {
        Log-Fail "test_main (unit tests)"
        $output | ForEach-Object { Write-Host "    $_" }
    }
}

# ── Crash tests ──────────────────────────────────────────────────────────
Write-Host "`n=== Crash Tests ===" -ForegroundColor Yellow

$crashTests = @(
    @{
        Name     = "crash_null_deref"
        Exe      = "$buildDir\$Config\crash_null_deref.exe"
        Keywords = @("Sentinel Crash Report", "NULL", "CRASH STACKTRACE",
                     "ALL THREAD STACKS")
    },
    @{
        Name     = "crash_cross_thread_free"
        Exe      = "$buildDir\$Config\crash_cross_thread_free.exe"
        Keywords = @("Sentinel Crash Report", "CRASH STACKTRACE",
                     "CROSS-THREAD OPERATIONS", "CleanupThread")
    },
    @{
        Name     = "crash_buffer_overflow"
        Exe      = "$buildDir\$Config\crash_buffer_overflow.exe"
        Keywords = @("Sentinel Crash Report", "CRASH STACKTRACE",
                     "GuardPageTester")
    },
    @{
        Name     = "crash_double_free"
        Exe      = "$buildDir\$Config\crash_double_free.exe"
        Keywords = @("Sentinel Crash Report", "CRASH STACKTRACE",
                     "Double frees detected", "DoubleFreeTester")
    },
    @{
        Name     = "crash_stack_overflow"
        Exe      = "$buildDir\$Config\crash_stack_overflow.exe"
        Keywords = @("Sentinel Crash Report", "STACK OVERFLOW",
                     "StackOverflowTester")
    },
    @{
        Name     = "crash_use_after_free"
        Exe      = "$buildDir\$Config\crash_use_after_free.exe"
        Keywords = @("Sentinel Crash Report", "CRASH STACKTRACE",
                     "UAF-Tester")
    },
    @{
        # 스레드 이름에 큰따옴표와 백슬래시를 넣고 크래시시킨다.
        # 리포터가 이스케이프를 빠뜨리면 JSON 은 파싱 불가가 되고
        # DOT 은 Graphviz 가 거부한다.
        Name     = "crash_hostile_names"
        Exe      = "$buildDir\$Config\crash_hostile_names.exe"
        Keywords = @("Sentinel Crash Report", "CRASH STACKTRACE",
                     "he said")
    }
)

foreach ($test in $crashTests) {
    $total++
    $reportPath = "sentinel_crash_report.txt"

    # Clean old report
    if (Test-Path $reportPath) { Remove-Item $reportPath -Force }

    if (!(Test-Path $test.Exe)) {
        Log-Fail "$($test.Name): executable not found"
        continue
    }

    Log-Info "Running $($test.Name)..."
    & $test.Exe > $null 2>&1

    # Expect non-zero exit (it crashed)
    if (!(Test-Path $reportPath)) {
        Log-Fail "$($test.Name): no report generated"
        continue
    }

    $report = Get-Content $reportPath -Raw -ErrorAction SilentlyContinue
    $allFound = $true
    foreach ($kw in $test.Keywords) {
        if ($report -notmatch [regex]::Escape($kw)) {
            Log-Fail "$($test.Name): missing keyword '$kw'"
            $allFound = $false
        }
    }
    if ($allFound) {
        Log-Pass "$($test.Name)"
    }
}

# ── Summary ──────────────────────────────────────────────────────────────
Write-Host "`n=== Summary ===" -ForegroundColor Yellow
Write-Host "  Total: $total  Passed: $passed  Failed: $failed"

if ($failed -gt 0) {
    Write-Host "  SOME TESTS FAILED" -ForegroundColor Red
    exit 1
} else {
    Write-Host "  ALL TESTS PASSED" -ForegroundColor Green
    exit 0
}

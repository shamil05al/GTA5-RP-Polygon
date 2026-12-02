<#
    Сборка проекта и прогон тестов одной командой.
    Не требует прав администратора.

    Использование:
        powershell -ExecutionPolicy Bypass -File build.ps1
        powershell -ExecutionPolicy Bypass -File build.ps1 -Clean
#>

param(
    [switch]$Clean,
    [string]$BuildDir = 'build',
    [string]$Config = 'Release'
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot

function Find-Tool([string]$name, [string[]]$candidates) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) { return $candidate }
    }

    return $null
}

$cmake = Find-Tool 'cmake' @('C:\tools\cmake\bin\cmake.exe', 'C:\Program Files\CMake\bin\cmake.exe')
if (-not $cmake) {
    Write-Host "CMake не найден. Сначала запусти install-toolchain.ps1 от администратора." -ForegroundColor Red
    exit 1
}

$vcpkgToolchain = 'C:\tools\vcpkg\scripts\buildsystems\vcpkg.cmake'
$args = @('-B', (Join-Path $root $BuildDir), '-S', $root)

if (Test-Path $vcpkgToolchain) {
    $cmakeArgs += "-DCMAKE_TOOLCHAIN_FILE=$vcpkgToolchain"
} else {
    Write-Host "vcpkg не найден — сборка без внешних зависимостей (тесты будут пропущены)" -ForegroundColor Yellow
}

if ($Clean -and (Test-Path (Join-Path $root $BuildDir))) {
    Write-Host "Очищаю $BuildDir" -ForegroundColor Yellow
    Remove-Item -Recurse -Force (Join-Path $root $BuildDir)
}

Write-Host "Конфигурирую..." -ForegroundColor Cyan
& $cmake @cmakeArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Собираю..." -ForegroundColor Cyan
& $cmake --build (Join-Path $root $BuildDir) --config $Config
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$tests = Join-Path $root "$BuildDir\tests.exe"
if (Test-Path $tests) {
    Write-Host "Прогоняю тесты..." -ForegroundColor Cyan
    & ctest --test-dir (Join-Path $root $BuildDir) -C $Config --output-on-failure
} else {
    Write-Host "Тесты не собраны (нет Catch2)" -ForegroundColor Yellow
}

Write-Host "Готово." -ForegroundColor Green

<#
    Установка тулчейна для gta5_custom_mp (Фаза 0 спеки).
    Запускать от имени администратора: правый клик -> «Запустить с правами администратора».

    Что ставит:
      1. Visual Studio 2022 Build Tools + C++ workload (MSVC v143)
      2. CMake
      3. Git
      4. Node.js 20
      5. vcpkg + бутстрап
    Затем печатает команды для сборки.
#>

$ErrorActionPreference = 'Stop'
$log = Join-Path $PSScriptRoot 'toolchain-install.log'

function Write-Step([string]$text) {
    $line = "[$(Get-Date -Format 'HH:mm:ss')] $text"
    Write-Host $line -ForegroundColor Cyan
    Add-Content -Path $log -Value $line -Encoding UTF8
}

function Test-Admin {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = New-Object Security.Principal.WindowsPrincipal($identity)
    return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

if (-not (Test-Admin)) {
    Write-Host "Нужны права администратора. Запусти скрипт ещё раз от имени администратора." -ForegroundColor Red
    Read-Host "Enter для выхода"
    exit 1
}

Write-Step "Начало установки тулчейна"
$temp = Join-Path $env:TEMP 'gmp-toolchain'
New-Item -ItemType Directory -Force -Path $temp | Out-Null

# ---------------------------------------------------------------- Visual Studio
$vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsInstalled = $false

if (Test-Path $vsWhere) {
    $found = & $vsWhere -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
    if ($found) { $vsInstalled = $true }
}

if ($vsInstalled) {
    Write-Step "MSVC уже установлен — пропускаю"
} else {
    Write-Step "Скачиваю Visual Studio Build Tools (это несколько ГБ)"
    $vsUrl = 'https://aka.ms/vs/17/release/vs_BuildTools.exe'
    $vsExe = Join-Path $temp 'vs_BuildTools.exe'
    Invoke-WebRequest -Uri $vsUrl -OutFile $vsExe -UseBasicParsing

    Write-Step "Устанавливаю C++ workload (20-40 минут, окно не закрывать)"
    $vsArgs = @(
        '--quiet', '--wait', '--norestart', '--nocache',
        '--add', 'Microsoft.VisualStudio.Workload.VCTools',
        '--includeRecommended'
    )
    $proc = Start-Process -FilePath $vsExe -ArgumentList $vsArgs -PassThru -Wait
    Write-Step "VS Build Tools: код возврата $($proc.ExitCode)"
}

# ---------------------------------------------------------------------- CMake
$cmakeDir = 'C:\tools\cmake'
if (Test-Path (Join-Path $cmakeDir 'bin\cmake.exe')) {
    Write-Step "CMake уже установлен"
} else {
    Write-Step "Скачиваю CMake"
    $cmakeUrl = 'https://github.com/Kitware/CMake/releases/download/v3.30.5/cmake-3.30.5-windows-x86_64.zip'
    $cmakeZip = Join-Path $temp 'cmake.zip'
    Invoke-WebRequest -Uri $cmakeUrl -OutFile $cmakeZip -UseBasicParsing

    Expand-Archive -Path $cmakeZip -DestinationPath $temp -Force
    $inner = Get-ChildItem $temp -Directory -Filter 'cmake-*' | Select-Object -First 1
    if ($inner) {
        New-Item -ItemType Directory -Force -Path $cmakeDir | Out-Null
        Copy-Item -Path (Join-Path $inner.FullName '*') -Destination $cmakeDir -Recurse -Force
    }
    Write-Step "CMake установлен в $cmakeDir"
}

# ------------------------------------------------------------------------ Git
$git = Get-Command git -ErrorAction SilentlyContinue
if ($git) {
    Write-Step "Git уже установлен"
} else {
    Write-Step "Скачиваю Git"
    $gitUrl = 'https://github.com/git-for-windows/git/releases/download/v2.46.2.windows.1/Git-2.46.2-64-bit.exe'
    $gitExe = Join-Path $temp 'git.exe'
    Invoke-WebRequest -Uri $gitUrl -OutFile $gitExe -UseBasicParsing

    $proc = Start-Process -FilePath $gitExe -ArgumentList '/VERYSILENT', '/NORESTART' -PassThru -Wait
    Write-Step "Git: код возврата $($proc.ExitCode)"
}

# ----------------------------------------------------------------------- Node
$node = Get-Command node -ErrorAction SilentlyContinue
if ($node) {
    Write-Step "Node.js уже установлен"
} else {
    Write-Step "Скачиваю Node.js 20"
    $nodeUrl = 'https://nodejs.org/dist/v20.18.0/node-v20.18.0-x64.msi'
    $nodeMsi = Join-Path $temp 'node.msi'
    Invoke-WebRequest -Uri $nodeUrl -OutFile $nodeMsi -UseBasicParsing

    $proc = Start-Process -FilePath 'msiexec.exe' -ArgumentList '/i', $nodeMsi, '/qn' -PassThru -Wait
    Write-Step "Node.js: код возврата $($proc.ExitCode)"
}

# ---------------------------------------------------------------------- vcpkg
$vcpkgDir = 'C:\tools\vcpkg'
if (Test-Path (Join-Path $vcpkgDir 'vcpkg.exe')) {
    Write-Step "vcpkg уже установлен"
} else {
    Write-Step "Клонирую vcpkg"
    & git clone --depth 1 https://github.com/microsoft/vcpkg.git $vcpkgDir | Out-Null
    Write-Step "Бутстрап vcpkg"
    & (Join-Path $vcpkgDir 'bootstrap-vcpkg.bat')
}

Write-Step "Готово. Что дальше — см. STATUS.md в папке проекта"
Write-Host ""
Write-Host "Не забудь добавить в PATH:" -ForegroundColor Yellow
Write-Host "  $cmakeDir\bin"
Write-Host "  $vcpkgDir"
Write-Host ""
Read-Host "Enter для выхода"

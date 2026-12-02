@echo off
REM Запуск лаунчера Polygon RP.
REM Требуется .NET 8 Desktop Runtime (если его нет - лаунчер скажет об этом).

cd /d "%~dp0"

if not exist "PolygonLauncher.exe" (
    echo [ОШИБКА] Рядом с этим файлом нет PolygonLauncher.exe
    pause
    exit /b 1
)

if not exist "payload\polygon_client.asi" (
    echo [ОШИБКА] Нет папки payload с файлами клиента.
    pause
    exit /b 1
)

start "" "PolygonLauncher.exe"

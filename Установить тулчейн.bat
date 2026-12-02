@echo off
REM Установка тулчейна для GTA5MP.
REM Двойной клик по этому файлу. Появится запрос UAC - подтвердить.

cd /d "%~dp0"

echo ============================================================
echo   GTA5MP - установка компилятора и библиотек
echo ============================================================
echo.
echo Будет установлено:
echo   - Visual Studio 2022 Build Tools (C++), 20-40 минут
echo   - CMake, Git, Node.js
echo   - vcpkg
echo.
echo Нужны права администратора. Сейчас появится запрос UAC.
echo.
pause

powershell -NoProfile -ExecutionPolicy Bypass -Command "Start-Process -FilePath 'powershell.exe' -ArgumentList '-NoProfile','-ExecutionPolicy','Bypass','-File','%~dp0install-toolchain.ps1' -Verb RunAs"

if errorlevel 1 (
    echo.
    echo [ОШИБКА] Не удалось запустить установку.
    echo Проверь, что в системе вообще есть UAC, и запусти от администратора.
    pause
    exit /b 1
)

echo.
echo Установка запущена в отдельном окне. Не закрывай его.
echo Прогресс пишется в файл toolchain-install.log рядом с этим файлом.
echo.
timeout /t 8 /nobreak >nul

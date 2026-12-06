@echo off
setlocal
cd /d "%~dp0"

echo [1/3] cmake configure...
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 goto :err

echo [2/3] build...
cmake --build build --config Release
if errorlevel 1 goto :err

echo [3/3] install to AviUtl2...
if not defined AVIUTL2_DATA set "AVIUTL2_DATA=%ProgramData%\aviutl2"
if not exist "%AVIUTL2_DATA%\Plugin\LayerChange" mkdir "%AVIUTL2_DATA%\Plugin\LayerChange"
copy /y "build\Release\LayerChange.aux2" "%AVIUTL2_DATA%\Plugin\LayerChange\" >nul
if errorlevel 1 goto :err
if exist "Language\*.aul2" copy /y "Language\*.aul2" "%AVIUTL2_DATA%\Language\" >nul

echo.
echo Done: %AVIUTL2_DATA%\Plugin\LayerChange\LayerChange.aux2
echo Restart AviUtl2, select objects in the timeline and right-click.
pause
exit /b 0

:err
echo.
echo Build failed.
pause
exit /b 1

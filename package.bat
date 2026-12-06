@echo off
setlocal
cd /d "%~dp0"

if not exist "build\Release\LayerChange.aux2" (
    echo [!] build\Release\LayerChange.aux2 not found. Run build.bat first.
    pause
    exit /b 1
)

set "STAGE=dist\stage"
if exist "dist" rmdir /s /q "dist"
mkdir "%STAGE%\Plugin\LayerChange" 2>nul
mkdir "%STAGE%\Language" 2>nul

copy /y "build\Release\LayerChange.aux2" "%STAGE%\Plugin\LayerChange\LayerChange.aux2" >nul
if errorlevel 1 goto :err
copy /y "Language\*.aul2" "%STAGE%\Language\" >nul
if errorlevel 1 goto :err
copy /y "package\package.ini" "%STAGE%\package.ini" >nul
if errorlevel 1 goto :err
copy /y "package\package.txt" "%STAGE%\package.txt" >nul
if errorlevel 1 goto :err

powershell -NoProfile -Command "Compress-Archive -Path '%STAGE%\*' -DestinationPath 'dist\LayerChange.au2pkg.zip' -Force"
if errorlevel 1 goto :err

rmdir /s /q "%STAGE%"

echo.
echo Done: dist\LayerChange.au2pkg.zip
echo Drag and drop this file onto the AviUtl2 preview window to install.
pause
exit /b 0

:err
echo.
echo Packaging failed.
pause
exit /b 1

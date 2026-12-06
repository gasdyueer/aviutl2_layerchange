@echo off
chcp 65001 >nul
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
copy /y "build\Release\LayerChange.aux2" "%AVIUTL2_DATA%\Plugin\" >nul
if errorlevel 1 goto :err
if exist "Language\*.aul2" copy /y "Language\*.aul2" "%AVIUTL2_DATA%\Language\" >nul

echo.
echo 完了: %AVIUTL2_DATA%\Plugin\LayerChange.aux2
echo AviUtl2 を再起動して、レイヤー編集でオブジェクトを複数選択 - 右クリック で確認してください。
pause
exit /b 0

:err
echo.
echo ビルドに失敗しました。
pause
exit /b 1

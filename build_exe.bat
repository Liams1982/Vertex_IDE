@echo off
setlocal
cd /d "%~dp0"
title Vertex IDE - build EXE

where python >nul 2>nul
if errorlevel 1 (
  echo Python was not found on PATH. Install Python 3.10+ from python.org and tick "Add to PATH".
  pause & exit /b 1
)

echo [1/4] Installing build tools...
python -m pip install --upgrade pip pyinstaller pillow || goto :fail

echo [2/4] Building VertexIDE.exe...
python -m PyInstaller --noconfirm --clean VertexIDE.spec || goto :fail

echo [3/4] Assembling release folder...
set REL=release\Vertex_IDE
if exist release rmdir /s /q release
mkdir "%REL%"
copy /y dist\VertexIDE.exe "%REL%\" >nul
for %%F in (vertexc.exe vcl.vtx documentation.pdf README.md LICENSE logo.jpg icone.ico icone.png) do (
  if exist "%%F" copy /y "%%F" "%REL%\" >nul
)
xcopy /e /i /y examples "%REL%\examples" >nul
:: do not ship build leftovers / personal paths
del /q "%REL%\examples\*.o" "%REL%\examples\output.cpp" 2>nul

echo [4/4] Done.
echo.
echo   Your IDE:  %CD%\%REL%\VertexIDE.exe
echo   (keep vertexc.exe and vcl.vtx in the same folder as the EXE)
echo.
pause
exit /b 0

:fail
echo.
echo Build failed - see the messages above.
pause
exit /b 1

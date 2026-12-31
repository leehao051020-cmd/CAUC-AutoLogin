@echo off
setlocal
pushd "%~dp0" || exit /b 1
where cl.exe >nul 2>nul
if errorlevel 1 (
  echo Please run this script in the x64 Native Tools Command Prompt for Visual Studio.
  goto fail
)
if not exist build mkdir build
if not exist build goto fail
cl.exe /nologo /std:c++17 /EHsc /utf-8 /O2 /MT /W4 /Fo"build\CAUCLogin.obj" /Fe"build\CAUCLogin.exe" "src\CAUCLogin.cpp" /link /SUBSYSTEM:WINDOWS winhttp.lib advapi32.lib user32.lib gdi32.lib ole32.lib oleaut32.lib
if errorlevel 1 goto fail
start "" /wait "build\CAUCLogin.exe" --self-test
if errorlevel 1 goto fail
echo Build and offline self-test passed. Output: build\CAUCLogin.exe
popd
exit /b 0
:fail
echo Build or self-test failed.
popd
exit /b 1

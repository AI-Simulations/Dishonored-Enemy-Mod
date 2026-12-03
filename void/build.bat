@echo off
rem Builds build\d2_dinput8.dll and build\doto_dinput8.dll (the same code, it recognises the game at start).
call "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0.."
if not exist build\obj_void mkdir build\obj_void
cl /nologo /std:c++17 /W3 /EHa /MT /O2 /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /LD void\*.cpp /Fe:build\d2_dinput8.dll /Fo:build\obj_void\ /link user32.lib d3d11.lib dxgi.lib /DEF:void\dinput8.def /MAP:build\d2_dinput8.map || exit /b 1
copy /y build\d2_dinput8.dll build\doto_dinput8.dll >nul

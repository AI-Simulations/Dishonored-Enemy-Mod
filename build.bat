@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars32.bat" >nul
cd /d "%~dp0"
if "%OUTDLL%"=="" set OUTDLL=build\enemy_mode
if not exist build\obj_d1 mkdir build\obj_d1
cl /nologo /std:c++17 /W3 /EHa /MT /O2 /Oy- /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /LD d1\*.cpp /Fe:%OUTDLL%.dll /Fo:build\obj_d1\ /link user32.lib /MAP:%OUTDLL%.map

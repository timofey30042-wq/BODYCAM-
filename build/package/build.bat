@echo off
rem ================================================================
rem  BODYCAM ULTRA — сборка из исходников (Windows, MSVC 2022)
rem  Требуется: Visual Studio 2022 (или Build Tools) + Vulkan SDK
rem  Запускать из "Developer Command Prompt".
rem ================================================================
setlocal
set ROOT=%~dp0
set SRC=%ROOT%source\engine\src
set SHADERS=%ROOT%source\engine\shaders
set OUT=%ROOT%
set VULKAN_SDK_HINT=%VULKAN_SDK%

if "%VULKAN_SDK%"=="" (
  echo [!] Не найден Vulkan SDK — установите его с https://vulkan.lunarg.com
  echo     (нужны заголовки vulkan/vulkan.h и glslang/glslangValidator)
  pause
  exit /b 1
)

echo --- компиляция шейдеров ---
if not exist shaders mkdir shaders
for %%f in (%SHADERS%\*.vert %SHADERS%\*.frag %SHADERS%\*.comp) do (
  call :shader "%%f"
)
goto :cpp

:shader
set SRCF=%~1
set BASE=%~n1
set STAGE=%~x1
set TMPF=%TEMP%\bc_%BASE%%STAGE%
findstr /b /c:"#version" "%SRCF%" >nul 2>&1
if %errorlevel%==0 (
  copy /y "%SRCF%" "%TMPF%" >nul
) else (
  echo #version 460> "%TMPF%"
  echo #extension GL_EXT_scalar_block_layout : require>> "%TMPF%"
  echo #extension GL_EXT_nonuniform_qualifier : require>> "%TMPF%"
  echo #extension GL_GOOGLE_include_directive : require>> "%TMPF%"
  type "%SRCF%" >> "%TMPF%"
)
%VULKAN_SDK%\Bin\glslangValidator.exe -V --target-env vulkan1.3 -I%SHADERS% "%TMPF%" -o "%OUT%shaders\%BASE%.spv"
if errorlevel 1 (
  echo ОШИБКА шейдера: %BASE%
  exit /b 1
)
goto :eof

:cpp
echo --- компиляция C++ ---
if not exist build_obj mkdir build_obj
set CLFLAGS=/std:c++20 /O2 /EHsc /I"%SRC%" /I"%VULKAN_SDK%\Include" /nologo
set LIBS=winmm.lib user32.lib kernel32.lib gdi32.lib shell32.lib ole32.lib
set OBJS=
for %%f in core assets geom vk renderer renderer_frame physics anim audio level game game2 png platform_win do (
  cl %CLFLAGS% /c "%SRC%\%%f.cpp" /Fo"build_obj\%%f.obj" || goto :fail
  set OBJS=!OBJS! build_obj\%%f.obj
)
setlocal enabledelayedexpansion
link /nologo /OUT:"%OUT%BodycamUltra.exe" %OBJS% %LIBS% || goto :fail
endlocal
echo.
echo Готово: %OUT%BodycamUltra.exe
goto :eof

:fail
echo ОШИБКА сборки
exit /b 1

@echo off
REM Windows build. Needs CUDA Toolkit 12.8+ (for sm_120 / RTX 50-series) and
REM the MSVC build tools. Run from a "x64 Native Tools Command Prompt".
REM
REM   build.bat            -> flower.exe (still renderer)
REM   build.bat preview    -> flower.exe with the interactive window
REM                           (set GLFW_DIR to your GLFW install first)

set ARCH=120

if "%1"=="preview" goto preview

nvcc -O3 -std=c++14 --use_fast_math ^
  -gencode arch=compute_%ARCH%,code=sm_%ARCH% ^
  src\main.cu src\render.cu -o flower.exe
goto end

:preview
if "%GLFW_DIR%"=="" (
  echo set GLFW_DIR to your GLFW folder ^(containing include\ and lib-vc2022\^)
  exit /b 1
)
nvcc -O3 -std=c++14 --use_fast_math -DWITH_GLFW ^
  -gencode arch=compute_%ARCH%,code=sm_%ARCH% ^
  -I"%GLFW_DIR%\include" ^
  src\main.cu src\render.cu -o flower.exe ^
  -L"%GLFW_DIR%\lib-vc2022" glfw3.lib opengl32.lib gdi32.lib user32.lib shell32.lib

:end

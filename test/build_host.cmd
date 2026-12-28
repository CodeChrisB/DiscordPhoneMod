@call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
@cd /d %~dp0
@cl /nologo /EHsc /D_CRT_SECURE_NO_WARNINGS host.cpp user32.lib d3d11.lib ole32.lib
@del host.obj host.lib host.exp

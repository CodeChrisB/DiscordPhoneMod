@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d %~dp0
cl /nologo /std:c++20 /O2 /MT /EHsc /W3 /LD /d1trimfile:"%~dp0\" /Isdk_include phone_discord.cpp /Fe:phone_discord.asi /link /DLL sdk_include\WebView2LoaderStatic.lib user32.lib ole32.lib advapi32.lib shell32.lib version.lib gdi32.lib crypt32.lib delayimp.lib /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll shlwapi.lib d3d11.lib dwmapi.lib mmdevapi.lib windowsapp.lib

@echo off
rem Builds build\eax.dll (the mod) and build\FreedomFighters-SplitScreen-Setup.exe (the setup with the mod inside).
rem Needs: Visual Studio (Desktop development with C++, x86 tools), Node.js, and the .NET Framework 4 that comes with Windows.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set VS=%%i
if not defined VS ( echo Visual Studio was not found. & exit /b 1 )
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
node src\gen.js src\ffprobe.c src\coop_part.c build\ffcoop.c || exit /b 1
rc /nologo /fobuild\version.res src\version.rc || exit /b 1
cl /nologo /W4 /O2 /MT /GS /DFF_RELEASE /c build\ffcoop.c /Fobuild\player.obj || exit /b 1
link /nologo /DLL /MACHINE:X86 /OUT:build\eax.dll build\player.obj build\version.res kernel32.lib ole32.lib || exit /b 1
> build\app.manifest echo ^<?xml version="1.0" encoding="UTF-8" standalone="yes"?^>^<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0"^>^<assemblyIdentity version="0.2.0.0" name="FreedomFightersSplitScreen.Setup"/^>^<trustInfo xmlns="urn:schemas-microsoft-com:asm.v3"^>^<security^>^<requestedPrivileges^>^<requestedExecutionLevel level="asInvoker" uiAccess="false"/^>^</requestedPrivileges^>^</security^>^</trustInfo^>^</assembly^>
"%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe" /nologo /codepage:65001 /optimize+ /target:winexe /platform:anycpu /win32manifest:build\app.manifest /resource:build\eax.dll,eax.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:Microsoft.CSharp.dll /out:build\FreedomFighters-SplitScreen-Setup.exe setup\Core.cs setup\Ui.cs || exit /b 1
echo BUILD OK

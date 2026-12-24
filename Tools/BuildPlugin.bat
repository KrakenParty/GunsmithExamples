set EnginePath=%1
set BuildPath=%2

if [%BuildPath%] == [] set BuildPath=%CD%

:: Catches link errors that only happen on Mac
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0CheckClangLink.ps1" -EnginePath "%~1" || exit /b 1

%EnginePath%/Engine/Build/BatchFiles/RunUAT.bat BuildPlugin -Plugin=%CD%/Plugins/Gunsmith/Gunsmith.uplugin -Package=%BuildPath%/Gunsmith -TargetPlatforms=Win64+Android+Linux -Rocket -Verbose
PAUSE
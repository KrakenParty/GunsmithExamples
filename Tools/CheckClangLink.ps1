# Builds the plugin's editor modules with Clang on Windows, to catch engine functions that aren't exported and so fail to link on Mac.
# Clang can call these directly where MSVC doesn't, and Linux and Android link everything into one binary, so the other builds miss them
param(
    [Parameter(Mandatory = $true)][string]$EnginePath,

    [string]$PluginPath = "",

    # The Linux toolchain to take Clang from, which can also target Windows
    [string]$ToolchainPath = "",

    # Wiped at the start of every run
    [string]$WorkRoot = ""
)

$ErrorActionPreference = "Stop"

$MinimumClangVersion = [version]"20.1.8"

$PluginName = "Gunsmith"
if (-not $PluginPath) { $PluginPath = Join-Path $PSScriptRoot "..\Plugins\$PluginName" }
if (-not $WorkRoot) { $WorkRoot = Join-Path $env:TEMP "$($PluginName)ClangLink" }

function Fail([string]$Description) {
    $Escaped = $Description -replace '\|', '||' -replace "'", "|'" -replace '\[', '|[' -replace '\]', '|]' -replace "`r", '|r' -replace "`n", '|n'
    Write-Host "##teamcity[buildProblem description='$Escaped']"
    Write-Host "ERROR: $Description"
    exit 1
}

$Descriptor = Get-Content (Join-Path $PluginPath "$PluginName.uplugin") -Raw | ConvertFrom-Json
$MissingPlatforms = @($Descriptor.Modules | Where-Object { -not $_.PlatformAllowList -and -not $_.PlatformDenyList } | ForEach-Object { $_.Name })
if ($MissingPlatforms.Count -gt 0) {
    Fail "Fab requires a PlatformAllowList or PlatformDenyList for every module. Missing from: $($MissingPlatforms -join ', ')"
}

if (-not $ToolchainPath) {
    $ToolchainRoot = if ($env:LINUX_MULTIARCH_ROOT) { Split-Path $env:LINUX_MULTIARCH_ROOT.TrimEnd('\', '/') } else { "C:\UnrealToolchains" }
    $ToolchainPath = Get-ChildItem $ToolchainRoot -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '_clang-(\d+\.\d+\.\d+)' -and [version]$Matches[1] -ge $MinimumClangVersion } |
        Sort-Object { [version]($_.Name -replace '^.*_clang-(\d+\.\d+\.\d+).*$', '$1') } |
        Select-Object -Last 1 -ExpandProperty FullName
}
if (-not $ToolchainPath) { Fail "No Linux toolchain with Clang $MinimumClangVersion or newer was found" }

$ClangRoot = Join-Path $ToolchainPath "x86_64-unknown-linux-gnu"
if (-not (Test-Path "$ClangRoot\bin\clang.exe")) { Fail "Clang not found in $ClangRoot" }

if (Test-Path $WorkRoot) { Remove-Item $WorkRoot -Recurse -Force }

# Clang and LLD act as the Windows compiler and linker when they have these names
$LlvmPath = Join-Path $WorkRoot "LLVM"
New-Item -ItemType Directory -Force -Path "$LlvmPath\bin", "$LlvmPath\lib" | Out-Null
Copy-Item "$ClangRoot\bin\clang.exe" "$LlvmPath\bin\clang-cl.exe"
Copy-Item "$ClangRoot\bin\lld.exe" "$LlvmPath\bin\lld-link.exe"
Copy-Item "$ClangRoot\lib\clang" "$LlvmPath\lib\clang" -Recurse

$ProjectDir = Join-Path $WorkRoot "HostProject"
$ProjectFile = Join-Path $ProjectDir "HostProject.uproject"
$ProjectPluginDir = Join-Path $ProjectDir "Plugins\$PluginName"
New-Item -ItemType Directory -Force -Path $ProjectPluginDir | Out-Null
[System.IO.File]::WriteAllText($ProjectFile, "{ `"FileVersion`": 3, `"Plugins`": [ { `"Name`": `"$PluginName`", `"Enabled`": true } ] }")
Copy-Item (Join-Path $PluginPath "$PluginName.uplugin") $ProjectPluginDir
foreach ($Folder in "Config", "Resources", "Source") {
    if (Test-Path (Join-Path $PluginPath $Folder)) { Copy-Item (Join-Path $PluginPath $Folder) $ProjectPluginDir -Recurse }
}

$env:LLVM_PATH = $LlvmPath
# Reports missing symbols as warnings, so that every module is linked
$env:LINK = "/FORCE:UNRESOLVED /ERRORLIMIT:0"

$BuildLog = Join-Path $WorkRoot "Build.log"
$BuildBat = Join-Path $EnginePath "Engine\Build\BatchFiles\Build.bat"
$BuildArgs = "UnrealEditor Win64 Development -Project=`"$ProjectFile`" -plugin=`"$ProjectPluginDir\$PluginName.uplugin`" -manifest=`"$WorkRoot\Manifest.xml`" -Compiler=Clang -noubtmakefiles -nohotreload -WaitMutex"
& cmd.exe /c "`"$BuildBat`" $BuildArgs 2>&1" | Tee-Object -FilePath $BuildLog | Write-Host
$BuildExitCode = $LASTEXITCODE

# An engine built with MSVC doesn't export the Windows functions that its headers declare for Clang
$MissingSymbols = @(Select-String -Path $BuildLog -Pattern 'undefined symbol: (.+)$' |
    ForEach-Object { $_.Matches[0].Groups[1].Value.Trim() } |
    Where-Object { $_ -notmatch '^__declspec\(dllimport\) .*\bWindows::\w+\(' } | Select-Object -Unique)

if ($MissingSymbols.Count -gt 0) {
    Fail "The engine doesn't export these, so $PluginName would fail to link on Mac with $EnginePath`: $($MissingSymbols -join '; ')"
}
if ($BuildExitCode -ne 0) { Fail "$PluginName failed to build with Clang for $EnginePath (exit code $BuildExitCode)" }
if (-not (Select-String -Path $BuildLog -Pattern "Link \[x64\] UnrealEditor-$PluginName\.dll" -Quiet)) { Fail "$PluginName wasn't linked, so nothing was checked" }

Remove-Item $WorkRoot -Recurse -Force
Write-Host "$PluginName compiled and linked with Clang"
exit 0

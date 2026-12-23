# Builds RAND into a folder you can double-click: Packaged\Windows\RAND.exe
#
#   powershell -ExecutionPolicy Bypass -File C:\RAND\Scripts\build_and_package.ps1
#
# Steps: copy Epic's template content if it is missing, compile, generate the
# Marshalltown map, then cook and package. -SkipMap reuses the map on disk.
param(
    [string]$Engine = "C:\Epic\UE_5.8",
    [switch]$SkipMap
)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$Project = Join-Path $Root "RAND.uproject"
$Out = Join-Path $Root "Packaged"

function Invoke-Step([string]$Name, [scriptblock]$Command) {
    Write-Host "== $Name"
    $Started = Get-Date
    & $Command
    if ($LASTEXITCODE -ne 0) { throw "$Name failed (exit $LASTEXITCODE)" }
    Write-Host ("   done in {0:n0} s" -f ((Get-Date) - $Started).TotalSeconds)
}

if (-not (Test-Path (Join-Path $Root "Content\Vehicles\SportsCar"))) {
    Invoke-Step "Copy engine template content" {
        powershell -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "import_engine_content.ps1")
    }
}

Invoke-Step "Compile" {
    & "$Engine\Engine\Build\BatchFiles\Build.bat" RANDEditor Win64 Development "-Project=$Project" -WaitMutex
}

if (-not $SkipMap) {
    $MapScript = (Join-Path $PSScriptRoot "make_marshalltown.py").Replace("\", "/")
    Invoke-Step "Generate map" {
        & "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $Project -RenderOffscreen -unattended -nosplash -nosound "-ExecCmds=py $MapScript"
    }
}

Invoke-Step "Cook and package" {
    & "$Engine\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Project" -noP4 -platform=Win64 `
        -clientconfig=Development -build -cook -stage -pak -iostore -compressed -package -archive "-archivedirectory=$Out" -unattended -utf8output
}

Write-Host "Play: $(Join-Path $Out 'Windows\RAND.exe')"

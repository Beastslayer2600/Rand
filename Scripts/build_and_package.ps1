# Builds RAND into a folder you can double-click: Packaged\Windows\RAND.exe
#
#   powershell -ExecutionPolicy Bypass -File C:\RAND\Scripts\build_and_package.ps1
#
# Steps: copy Epic's template content if it is missing, compile, generate the
# buildings and the Marshalltown map, then cook and package. -SkipMap reuses the map on
# disk, -FreshCity remakes the textures, materials and building meshes too, and
# -FreshPeople the characters. The first time, the characters are downloaded (867 MB,
# from Microsoft's GitHub: see Scripts\fetch_people.py).
param(
    [string]$Engine = "C:\Epic\UE_5.8",
    [switch]$SkipMap,
    [switch]$FreshCity,
    [switch]$FreshPeople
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

$Editor = "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Guard = (Join-Path $PSScriptRoot "run_or_quit.py").Replace("\", "/")   # closes the editor if a script fails
$Meshes = Join-Path $Root "Content\RAND\City\Meshes\SM_*.uasset"
if ($FreshCity -or @(Get-ChildItem $Meshes -ErrorAction SilentlyContinue).Count -lt 18) {
    $Pngs = @(Get-ChildItem (Join-Path $Root "SourceArt\Textures\T_*.png") -ErrorAction SilentlyContinue)
    if ($FreshCity -or $Pngs.Count -lt 19) {
        Invoke-Step "Paint textures" { py (Join-Path $PSScriptRoot "make_textures.py") }
    }
    $CityScript = (Join-Path $PSScriptRoot "make_city_assets.py").Replace("\", "/")
    $Since = Get-Date
    Invoke-Step "Make buildings" {
        & $Editor $Project -RenderOffscreen -unattended -nosplash -nosound "-ExecCmds=py $Guard $CityScript, QUIT_EDITOR"
    }
    $New = @(Get-ChildItem $Meshes -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $Since })
    if ($New.Count -lt 18) { throw "Make buildings made $($New.Count) of 18 meshes: see Saved\Logs\RAND.log" }
}

$Bodies = Join-Path $Root "Content\RAND\People\Meshes\SK_*.uasset"
if ($FreshPeople -or @(Get-ChildItem $Bodies -ErrorAction SilentlyContinue).Count -lt 14) {
    $PeopleScript = (Join-Path $PSScriptRoot "make_people.py").Replace("\", "/")
    Invoke-Step "Download people" { py (Join-Path $PSScriptRoot "fetch_people.py") }
    $env:PEOPLE_STEP = "skeleton"
    Invoke-Step "Read the mannequin's skeleton" {
        & $Editor $Project -RenderOffscreen -RemakingPeople -unattended -nosplash -nosound "-ExecCmds=py $Guard $PeopleScript, QUIT_EDITOR"
    }
    $env:PEOPLE_STEP = ""
    Invoke-Step "Fit people to it" { py (Join-Path $PSScriptRoot "fit_people.py") }
    $Since = Get-Date
    Invoke-Step "Import people" {
        & $Editor $Project -RenderOffscreen -RemakingPeople -unattended -nosplash -nosound "-ExecCmds=py $Guard $PeopleScript, QUIT_EDITOR"
    }
    $New = @(Get-ChildItem $Bodies -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $Since })
    if ($New.Count -lt 14) { throw "Import people made $($New.Count) of 14: see Saved\Logs\RAND.log" }
}

if (-not $SkipMap) {
    $MapScript = (Join-Path $PSScriptRoot "make_marshalltown.py").Replace("\", "/")
    $Since = Get-Date
    Invoke-Step "Generate map" {
        & $Editor $Project -RenderOffscreen -unattended -nosplash -nosound "-ExecCmds=py $Guard $MapScript"
    }
    $Map = Join-Path $Root "Content\Maps\L_Marshalltown.umap"
    if (-not (Test-Path $Map) -or (Get-Item $Map).LastWriteTime -lt $Since) { throw "Generate map wrote no map: see Saved\Logs\RAND.log" }
}

Invoke-Step "Cook and package" {
    & "$Engine\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Project" -noP4 -platform=Win64 `
        -clientconfig=Development -build -cook -stage -pak -iostore -compressed -package -archive "-archivedirectory=$Out" -unattended -utf8output
}

Copy-Item (Join-Path $Root "Licenses") (Join-Path $Out "Windows") -Recurse -Force
Write-Host "Play: $(Join-Path $Out 'Windows\RAND.exe')"

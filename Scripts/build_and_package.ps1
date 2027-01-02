# Builds RAND into a folder you can double-click: Packaged\Windows\RAND.exe
#
#   powershell -ExecutionPolicy Bypass -File C:\RAND\Scripts\build_and_package.ps1
#
# Steps: copy Epic's template content if it is missing, compile, generate the buildings, the
# estate and shops, the cars, the guns, the trees, the street furniture, the sky and the map of
# the city, then cook and package. -SkipMap reuses the map on disk, -FreshCity remakes everything
# in it too, and -FreshPeople the characters. The first time, the characters are downloaded (867 MB,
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

if (-not (Test-Path (Join-Path $Root "Content\Vehicles\SportsCar")) -or -not (Test-Path (Join-Path $Root "Content\Weapons\Rifle"))) {
    Invoke-Step "Copy engine template content" {
        powershell -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "import_engine_content.ps1")
    }
    $SkipMap = $false   # the map step also prepares the copied cars for crashing
}

Invoke-Step "Compile" {
    & "$Engine\Engine\Build\BatchFiles\Build.bat" RANDEditor Win64 Development "-Project=$Project" -WaitMutex
}

$Editor = "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Guard = (Join-Path $PSScriptRoot "run_or_quit.py").Replace("\", "/")   # closes the editor if a script fails
$Meshes = Join-Path $Root "Content\RAND\City\Meshes\SM_*.uasset"

# Surfaces, leaves and the sheet with every poster and street name: 30 pictures, drawn in Python.
function Get-Paint([bool]$Again) {
    $Pngs = @(Get-ChildItem (Join-Path $Root "SourceArt\Textures\T_*.png") -ErrorAction SilentlyContinue)
    if (-not $Again -and $Pngs.Count -ge 30) { return }
    Invoke-Step "Paint textures" { py (Join-Path $PSScriptRoot "make_textures.py") }
    Invoke-Step "Paint leaves" { py (Join-Path $PSScriptRoot "make_foliage.py") }
    Invoke-Step "Paint posters and signs" { py (Join-Path $PSScriptRoot "make_street_art.py") }
}

if ($FreshCity -or @(Get-ChildItem $Meshes -ErrorAction SilentlyContinue).Count -lt 50) {
    Get-Paint $FreshCity
    $CityScript = (Join-Path $PSScriptRoot "make_city_assets.py").Replace("\", "/")
    $Since = Get-Date
    Invoke-Step "Make buildings" {
        & $Editor $Project -RenderOffscreen -unattended -nosplash -nosound "-ExecCmds=py $Guard $CityScript, QUIT_EDITOR"
    }
    $New = @(Get-ChildItem $Meshes -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $Since })
    if ($New.Count -lt 50) { throw "Make buildings made $($New.Count) of 50 meshes: see Saved\Logs\RAND.log" }
}

# Sandton, Centurion and the highway: where everything goes there is worked out here, outside the editor (needs shapely).
$Plans = "Sandton", "Centurion", "Highway" | ForEach-Object { Join-Path $Root "Saved\Towns\$_.json" }
if ($FreshCity -or @($Plans | Where-Object { Test-Path $_ }).Count -lt 3) {
    Invoke-Step "Plan the towns" { py (Join-Path $PSScriptRoot "town_plan.py") }
    Invoke-Step "Plan the veld between them" { py (Join-Path $PSScriptRoot "veld_plan.py") }
}

# A script each, and the folder and number of assets it must leave behind.
$Kits = @(
    @("Build the estate", "make_house.py", "Content\RAND\City\House\SM_*.uasset", 23),
    @("Make the cars", "make_cars.py", "Content\RAND\City\Cars\SM_*.uasset", 11),
    @("Make the guns", "make_weapons.py", "Content\RAND\Weapons\*.uasset", 10),
    @("Grow the trees", "make_trees.py", "Content\RAND\City\Trees\SM_*.uasset", 16),
    @("Make the street furniture", "make_street.py", "Content\RAND\City\Street\SM_*.uasset", 47),
    @("Make the sky", "make_sky.py", "Content\RAND\City\Materials\M_[CR][la][oi][un]*.uasset", 2),
    @("Lay the towns", "make_towns.py", "Content\RAND\City\Towns\SM_*.uasset", 400)
)
foreach ($Kit in $Kits) {
    $Made = Join-Path $Root $Kit[2]
    if (-not $FreshCity -and @(Get-ChildItem $Made -ErrorAction SilentlyContinue).Count -ge $Kit[3]) { continue }
    if ($Kit[1] -ne "make_weapons.py") { Get-Paint $false }
    $KitScript = (Join-Path $PSScriptRoot $Kit[1]).Replace("\", "/")
    $Since = Get-Date
    Invoke-Step $Kit[0] {
        & $Editor $Project -RenderOffscreen -unattended -nosplash -nosound "-ExecCmds=py $Guard $KitScript, QUIT_EDITOR"
    }
    $New = @(Get-ChildItem $Made -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $Since })
    if ($New.Count -lt $Kit[3]) { throw "$($Kit[0]) made $($New.Count) of $($Kit[3]) assets: see Saved\Logs\RAND.log" }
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

$Suits = Join-Path $Root "Content\RAND\People\Materials\MI_Business_Male_03_body_?.uasset"
if ($FreshPeople -or @(Get-ChildItem $Suits -ErrorAction SilentlyContinue).Count -lt 4) {
    $SuitScript = (Join-Path $PSScriptRoot "make_outfits.py").Replace("\", "/")
    Invoke-Step "Paint the suits" { py $SuitScript }
    Invoke-Step "Import the suits" {
        & $Editor $Project -RenderOffscreen -unattended -nosplash -nosound "-ExecCmds=py $Guard $SuitScript, QUIT_EDITOR"
    }
    if (@(Get-ChildItem $Suits -ErrorAction SilentlyContinue).Count -lt 4) { throw "Import the suits made too few: see Saved\Logs\RAND.log" }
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

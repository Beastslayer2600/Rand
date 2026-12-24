# Copies the Epic template content RAND uses (mannequins, sports car, two guns) out of
# your own Unreal Engine 5.8 install into Content/. These folders are gitignored
# on purpose: Epic's EULA does not allow redistributing them in a public repo.
# Run once per fresh clone, before opening or building the project:
#   powershell -ExecutionPolicy Bypass -File Scripts\import_engine_content.ps1
param([string]$Engine = "")

$ErrorActionPreference = "Stop"
if (-not $Engine) {
    $builds = Get-ItemProperty "HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds" -ErrorAction SilentlyContinue
    if ($builds -and $builds."5.8") { $Engine = $builds."5.8" }
    elseif (Test-Path "C:\Epic\UE_5.8") { $Engine = "C:\Epic\UE_5.8" }
    else { $Engine = "C:\Program Files\Epic Games\UE_5.8" }
}
$res = Join-Path $Engine "Templates\TemplateResources"
if (-not (Test-Path $res)) { throw "Template content not found at $res. Pass -Engine <path to UE_5.8>." }

$content = Join-Path (Split-Path $PSScriptRoot -Parent) "Content"
$pairs = @(
    @("High\Characters\Content\Mannequins", "Characters\Mannequins"),
    @("Standard\Vehicles\Content\SportsCar", "Vehicles\SportsCar"),
    @("Standard\Vehicles\Content\PhysicsMaterials", "Vehicles\PhysicsMaterials"),
    @("Standard\Weapons\Content\Pistol", "Weapons\Pistol"),
    @("Standard\Weapons\Content\Rifle", "Weapons\Rifle")
)
foreach ($p in $pairs) {
    $dst = Join-Path $content $p[1]
    if (Test-Path (Join-Path $dst "*")) { Write-Host "Already here: $($p[1])"; continue }
    New-Item -ItemType Directory -Force $dst | Out-Null
    Copy-Item (Join-Path $res "$($p[0])\*") $dst -Recurse -Force
    Write-Host "Imported $($p[1])"
}

# Verify the two stock overrides, asset footprint and optional heat-crosshair overlap.
#Requires -Version 7.4
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $Pak,
    [Parameter(Mandatory)] [string] $StockAssets,
    [Parameter(Mandatory)] [string] $Repak,
    [Parameter(Mandatory)] [string] $UAssetApiDll,
    [string] $WeaponHeatCrosshairPak
)

$ErrorActionPreference = 'Stop'
$project = Split-Path $PSScriptRoot -Parent
$out = Join-Path (Split-Path $project -Parent) "agent/codex/BetterSinusoidalAmplifierHUD/verify-$(Get-Date -Format 'yyyyMMdd-HHmmss-fff')"
$parent = 'FSD/Content/WeaponsNTools/_Crosshairs/NewCrossHairs/HUD_Crosshair_MicrowaveGun'
$child = 'FSD/Content/WeaponsNTools/MicrowaveGun/HUD_Crosshair_SinusoidalCharge'
$entries = @(& $Repak list $Pak)
if ($LASTEXITCODE -ne 0) { throw 'Pak list failed.' }
$expectedPackages = @($parent,$child) + @('InitSpacerig','InitCave','T_SAI_Band','T_SAI_Peak' | ForEach-Object { "FSD/Content/SinusoidalAmplifierIndicator/$_" })
$required = @('FSD/AssetRegistry.bin') + @($expectedPackages | ForEach-Object { "$_.uasset"; "$_.uexp" })
$optional = @($expectedPackages | Where-Object { $_ -match '/T_SAI_' } | ForEach-Object { "$_.ubulk" })
if (($entries | Where-Object { $_ -notin $required -and $_ -notin $optional }) -or ($required | Where-Object { $_ -notin $entries })) {
    throw "Unexpected Pak footprint: $($entries -join ', ')"
}
$null = New-Item -ItemType Directory -Force -Path $out
& $Repak unpack $Pak -o $out
if ($LASTEXITCODE -ne 0) { throw 'Pak extraction failed.' }
Add-Type -Path (Resolve-Path -LiteralPath $UAssetApiDll).Path
$engine = [UAssetAPI.UnrealTypes.EngineVersion]::VER_UE4_27
$oldParent = [UAssetAPI.UAsset]::new((Join-Path $StockAssets "$parent.uasset"), $engine)
$newParent = [UAssetAPI.UAsset]::new((Join-Path $out "$parent.uasset"), $engine)
$oldChild = [UAssetAPI.UAsset]::new((Join-Path $StockAssets "$child.uasset"), $engine)
$newChild = [UAssetAPI.UAsset]::new((Join-Path $out "$child.uasset"), $engine)

# Verify the package's edits and compare all other exports at the data level.
function Compare-Exports($Old, $New, [bool] $IsParent) {
    if ($Old.Exports.Count -ne $New.Exports.Count) { throw 'Widget export count changed.' }
    $changes = 0
    for ($i = 0; $i -lt $New.Exports.Count; $i++) {
        $before = $Old.Exports[$i]
        $after = $New.Exports[$i]
        $name = $after.ObjectName.ToString()
        if ($before.ObjectName.ToString() -cne $name) { throw 'Widget export order changed.' }
        if ($IsParent -and $name -match '^HUD_Crosshair_SinusoidalCharge(?:_1)?$') {
            $opacity = $after.Data | Where-Object { $_.Name.ToString() -eq 'MaxOpacity' }
            if ($opacity.Value -ne [single]0.88) { throw "Unexpected opacity at $name." }
            $opacity.Value = ($before.Data | Where-Object { $_.Name.ToString() -eq 'MaxOpacity' }).Value
            $changes++
        } elseif (!$IsParent -and $name -match '^Element_[0-3]$') {
            $brush = $after.Data | Where-Object { $_.Name.ToString() -eq 'Brush' }
            $oldBrush = $before.Data | Where-Object { $_.Name.ToString() -eq 'Brush' }
            $resource = $brush.Value | Where-Object { $_.Name.ToString() -eq 'ResourceObject' }
            $import = $New.Imports[-$resource.Value.Index-1]
            $expected = if ($name -eq 'Element_3') { 'T_SAI_Peak' } else { 'T_SAI_Band' }
            if ($import.ObjectName.ToString() -ne $expected) { throw "Unexpected brush at $name." }
            $resource.Value = ($oldBrush.Value | Where-Object { $_.Name.ToString() -eq 'ResourceObject' }).Value
            $changes++
        }
        if ($after.PSObject.Properties['Data'] -and ($Old.SerializeJsonObject($before.Data,$false) -cne $New.SerializeJsonObject($after.Data,$false))) {
            throw "Unrelated data changed in $name."
        }
    }
    if ($changes -ne $(if ($IsParent) { 2 } else { 4 })) { throw 'Incomplete expected edits.' }
}
Compare-Exports $oldParent $newParent $true
Compare-Exports $oldChild $newChild $false
Write-Output 'Stock widget data matches after accounting for two opacity values and four brush references.'

if ($WeaponHeatCrosshairPak) {
    $heat = @(& $Repak list $WeaponHeatCrosshairPak)
    if ($LASTEXITCODE -ne 0) { throw 'Could not list the heat-crosshair archive.' }
    $overlap = @($entries | Where-Object { $_ -in $heat -and $_ -ne 'FSD/AssetRegistry.bin' })
    if ($overlap.Count) { throw "Weapon Heat Crosshair has overlapping packages: $($overlap -join ', ')" }
    Write-Output 'No package overlap with Weapon Heat Crosshair apart from the registry merge input.'
}
Get-FileHash -LiteralPath $Pak -Algorithm SHA256

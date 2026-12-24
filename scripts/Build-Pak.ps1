# Assemble a standalone client Pak for the selected HUD variant.
#Requires -Version 7.4
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $StockPak,
    [Parameter(Mandatory)] [string] $Repak,
    [Parameter(Mandatory)] [string] $UAssetApiDll,
    [string] $EngineRoot = (Join-Path $env:ProgramFiles 'Epic Games/UE_4.27'),
    [switch] $EnableTrend
)

$ErrorActionPreference = 'Stop'
$project = Split-Path $PSScriptRoot -Parent
$variant = if ($EnableTrend) { 'Trend' } else { 'Static' }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$run = Join-Path (Split-Path $project -Parent) "agent/codex/BetterSinusoidalAmplifierHUD/build-$variant-$stamp"
$original = Join-Path $run 'stock'
$masks = Join-Path $run 'masks'
$cooked = Join-Path $run 'cooked'
$payload = Join-Path $run 'payload'
$dist = Join-Path $project 'dist'
$edition = $variant
# The public Pak uses a stable import name while the optional cook remains identifiable.
$pakName = if ($EnableTrend) { 'BetterSinusoidalAmplifierHUD_Trend' } else { 'BetterSinusoidalAmplifierHUD' }
$output = Join-Path $dist "${pakName}_P.pak"
# A rebuild keeps any previously delivered Pak and its editable assets.
if (Test-Path -LiteralPath $output) {
    $edition = "$variant-$stamp"
    $output = Join-Path $dist "${pakName}_${stamp}_P.pak"
}
$resources = Join-Path $project "source-resources/$edition"
$engine = Join-Path $EngineRoot 'Engine'
$editor = Join-Path $engine 'Binaries/Win64/UE4Editor-Cmd.exe'
$uproject = Join-Path $project 'engine/FSD/FSD.uproject'
$mount = 'SinusoidalAmplifierIndicator'
$content = Join-Path $project "engine/FSD/Content/$mount"
$stockParent = 'FSD/Content/WeaponsNTools/_Crosshairs/NewCrossHairs/HUD_Crosshair_MicrowaveGun'
$stockChild = 'FSD/Content/WeaponsNTools/MicrowaveGun/HUD_Crosshair_SinusoidalCharge'
$stockTexture = 'FSD/Content/Art/UI/Crosshairs/New_Crosshairs/Crosshair_Brackets_Shotgun_MiniGun'
$owned = @('InitCave', 'InitSpacerig', 'T_SAI_Band', 'T_SAI_Peak')
# Match the normalized native fade used by the authored graph.
$opacityLimit = [single]0.88

# Keep one diagnostic log per build step.
function Invoke-Step([string] $Name, [string] $Tool, [string[]] $Arguments) {
    $log = Join-Path $run "$Name.log"
    & $Tool @Arguments *> $log
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath $log -Tail 25
        throw "$Name failed. Log: $log"
    }
}

# Append an import using the existing package's name map.
function Add-Import($Asset, [string] $ClassPackage, [string] $ClassName, $Outer, [string] $ObjectName) {
    $Asset.Imports.Add([UAssetAPI.Import]::new($ClassPackage, $ClassName, $Outer, $ObjectName, $false, $Asset))
    return [UAssetAPI.UnrealTypes.FPackageIndex]::new(-$Asset.Imports.Count)
}

# Keep resource metadata changes scoped to the two native indicator instances.
function Set-Opacity($Asset) {
    $widgets = @($Asset.Exports | Where-Object { $_.ObjectName.ToString() -match '^HUD_Crosshair_SinusoidalCharge(?:_1)?$' })
    if ($widgets.Count -ne 2) { throw 'Expected two mirrored stock indicators.' }
    foreach ($widget in $widgets) {
        $property = $widget.Data | Where-Object { $_.Name.ToString() -eq 'MaxOpacity' }
        if ($property -isnot [UAssetAPI.PropertyTypes.Objects.FloatPropertyData]) { throw 'Missing native opacity override.' }
        $property.Value = $opacityLimit
    }
}

# Redirect the four brushes to like-sized masks without touching the WidgetTree layout.
function Set-Brushes($Asset) {
    $indices = @{}
    foreach ($name in @('T_SAI_Band', 'T_SAI_Peak')) {
        $outer = Add-Import $Asset '/Script/CoreUObject' 'Package' ([UAssetAPI.UnrealTypes.FPackageIndex]::new(0)) "/Game/$mount/$name"
        $indices[$name] = Add-Import $Asset '/Script/Engine' 'Texture2D' $outer $name
    }
    $images = @($Asset.Exports | Where-Object { $_.ObjectName.ToString() -match '^Element_[0-3]$' })
    if ($images.Count -ne 4) { throw 'Expected the original four image exports.' }
    foreach ($image in $images) {
        $brush = $image.Data | Where-Object { $_.Name.ToString() -eq 'Brush' }
        $resource = $brush.Value | Where-Object { $_.Name.ToString() -eq 'ResourceObject' }
        $mask = if ($image.ObjectName.ToString() -eq 'Element_3') { 'T_SAI_Peak' } else { 'T_SAI_Band' }
        if ($resource -isnot [UAssetAPI.PropertyTypes.Objects.ObjectPropertyData]) { throw 'Missing stock image resource.' }
        $resource.Value = $indices[$mask]
    }
}

$null = New-Item -ItemType Directory -Force -Path $original,$masks,$dist,$content,$resources
Invoke-Step 'Extract' $Repak @('unpack',$StockPak,'-o',$original,'-i',"$stockParent.*",'-i',"$stockChild.*",'-i',"$stockTexture.*")
Invoke-Step 'Masks' 'node' @((Join-Path $PSScriptRoot 'Prepare-Brackets.cjs'), (Join-Path $original "$stockTexture.uexp"), $masks)

# These four paths contain generated authoring outputs only.
foreach ($name in $owned) { [IO.File]::Delete((Join-Path $content "$name.uasset")) }
Invoke-Step 'EditorBuild' (Join-Path $engine 'Build/BatchFiles/Build.bat') @('FSDEditor','Win64','Development',"-Project=$uproject",'-WaitMutex','-NoHotReloadFromIDE')
$common = @($uproject,'-unattended','-nullrhi','-nosplash','-nosound','-nocrashreports')
$author = @('-run=SAIAuthor',"-TextureInput=$masks","-abslog=$(Join-Path $run 'Author-UE.log')")
if ($EnableTrend) { $author += '-EnableTrend' }
Invoke-Step 'Author' $editor ($common + $author)
foreach ($name in $owned) { Copy-Item -LiteralPath (Join-Path $content "$name.uasset") -Destination $resources }
$check = @('-run=SAIAuthor','-Check',"-abslog=$(Join-Path $run 'Check-UE.log')")
if ($EnableTrend) { $check += '-EnableTrend' }
Invoke-Step 'Check' $editor ($common + $check)
if (!(Select-String -LiteralPath (Join-Path $run 'Check-UE.log') -SimpleMatch 'SAI_BLUEPRINT_CHECK_PASS' -Quiet)) {
    throw 'The Blueprint check did not execute.'
}
Invoke-Step 'Cook' $editor ($common + @('-run=Cook','-TargetPlatform=WindowsNoEditor',"-CookDir=$content","-OutputDir=$cooked",
    '-NoDefaultMaps','-NoGameAlwaysCook',"-abslog=$(Join-Path $run 'Cook-UE.log')"))

$registry = Join-Path $payload 'FSD/AssetRegistry.bin'
$null = New-Item -ItemType Directory -Force -Path (Split-Path $registry)
Invoke-Step 'Registry' $editor ($common + @('-run=SAIAuthor',"-RegistryInput=$(Join-Path $cooked 'FSD/AssetRegistry.bin')",
    "-RegistryOutput=$registry","-abslog=$(Join-Path $run 'Registry-UE.log')"))

Add-Type -Path (Resolve-Path -LiteralPath $UAssetApiDll).Path
foreach ($relative in @($stockParent,$stockChild)) {
    $source = Join-Path $original "$relative.uasset"
    $target = Join-Path $payload "$relative.uasset"
    $null = New-Item -ItemType Directory -Force -Path (Split-Path $target)
    $asset = [UAssetAPI.UAsset]::new($source, [UAssetAPI.UnrealTypes.EngineVersion]::VER_UE4_27)
    if (!$asset.VerifyBinaryEquality()) { throw "Cannot safely serialize $relative." }
    if ($relative -eq $stockParent) { Set-Opacity $asset } else { Set-Brushes $asset }
    $asset.Write($target)
}

$cookedAssets = Join-Path $cooked "FSD/Content/$mount"
$ownedTarget = Join-Path $payload "FSD/Content/$mount"
$null = New-Item -ItemType Directory -Force -Path $ownedTarget
foreach ($name in $owned) {
    foreach ($extension in @('uasset','uexp','ubulk')) {
        $file = Join-Path $cookedAssets "$name.$extension"
        if (Test-Path -LiteralPath $file) { Copy-Item -LiteralPath $file -Destination $ownedTarget }
        elseif ($extension -ne 'ubulk') { throw "Cook did not produce $name.$extension." }
    }
}
Invoke-Step 'Pak' $Repak @('pack',$payload,$output)
Invoke-Step 'PakList' $Repak @('list',$output)
Get-FileHash -LiteralPath $output -Algorithm SHA256
Write-Output "Build files: $run"

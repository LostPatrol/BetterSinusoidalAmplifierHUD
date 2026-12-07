<!-- Developer setup for generating the client-only Pak from local stock assets. -->
# Build from source

Use Windows, PowerShell 7.4 or newer, Unreal Engine 4.27 with its C++ toolchain, Node.js, `repak`, and `UAssetAPI` 1.1.0. Supply the stock `FSD-WindowsNoEditor.pak` from your Steam installation. The tested stock build is `27111607`.

```powershell
./scripts/Build-Pak.ps1 -StockPak 'C:/path/FSD-WindowsNoEditor.pak' `
    -Repak 'C:/path/repak.exe' -UAssetApiDll 'C:/path/UAssetAPI.dll'
```

Use `-EngineRoot` if UE 4.27 is installed outside the default Epic Games folder. The script generates the Blueprint controllers from `engine/FSD/Source/FSD`, runs their editor fixture, and cooks the Pak into `dist`. Stock extracts and intermediate output are written to the build directory printed by the script.

`SaiAuthorCommandlet.cpp` defines the palette and maps the stock wave fades to each blend. `Prepare-Brackets.cjs` makes the thicker masks from the original texture. Supply the build's `stock` subdirectory to `Verify-Pak.ps1` to check the resulting Pak. `-EnableTrend` adds the separate experimental brightness propagation for local testing.

Package the intended Pak as `BetterSinusoidalAmplifierHUD_P.pak` at the root of the release ZIP with `LICENSE`.

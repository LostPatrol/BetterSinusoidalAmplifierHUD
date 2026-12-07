// Compile editor authoring code. Only cooked content is shipped.
using UnrealBuildTool;

public class FSD : ModuleRules
{
    // Bind only to UE4.27 stock editor and Blueprint modules.
    public FSD(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "UnrealEd", "BlueprintGraph",
            "KismetCompiler", "AssetRegistry", "UMG", "SlateCore"
        });
    }
}

// Builds the editor-only Blueprint and texture authoring commandlet.
using UnrealBuildTool;

public class FSDEditorTarget : TargetRules
{
    // Use the UE4.27 editor and the FSD package root.
    public FSDEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V2;
        ExtraModuleNames.Add("FSD");
    }
}

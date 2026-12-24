// Author the local HUD controller and uniquely named thickened stock masks.
#include "SaiAuthorCommandlet.h"
#include "SaiGame.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"
#include "AssetRegistry/AssetRegistryState.h"
#include "AssetRegistryModule.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Components/HorizontalBox.h"
#include "Components/PanelWidget.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Engine/Blueprint.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Factories/TextureFactory.h"
#include "GameFramework/Actor.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ClassDynamicCast.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_MakeStruct.h"
#include "K2Node_Self.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "Styling/SlateColor.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

// Expose existing engine fields while authoring and recooking Blueprint graphs.
class FSAIAuthorModule : public FDefaultGameModuleImpl
{
public:
    virtual void StartupModule() override
    {
        FindFProperty<FProperty>(UUserWidget::StaticClass(), TEXT("WidgetTree"))->SetPropertyFlags(CPF_BlueprintVisible | CPF_BlueprintReadOnly);
        FindFProperty<FProperty>(UWidgetTree::StaticClass(), TEXT("RootWidget"))->SetPropertyFlags(CPF_BlueprintVisible | CPF_BlueprintReadOnly);
        for (auto* Property : TFieldRange<FProperty>(TBaseStructure<FSlateColor>::Get()))
            Property->SetPropertyFlags(CPF_BlueprintVisible);
    }
};
IMPLEMENT_PRIMARY_GAME_MODULE(FSAIAuthorModule, FSD, "FSD");

namespace
{
// Owned packages and the stock widget class resolved by the shipping game.
constexpr TCHAR Mount[] = TEXT("/Game/SinusoidalAmplifierIndicator/");
constexpr TCHAR StockClass[] = TEXT("/Game/WeaponsNTools/MicrowaveGun/HUD_Crosshair_SinusoidalCharge.HUD_Crosshair_SinusoidalCharge_C");
// Separate object discovery from the inexpensive per-widget tint update.
constexpr TCHAR FindSeconds[] = TEXT("0.55");
constexpr TCHAR PaintSeconds[] = TEXT("0.033");
// The optional RGB propagation starts when the second wave is readable.
constexpr TCHAR ReadableAlpha[] = TEXT("0.065");
// Normalize the native fades against the opacity ceiling in the modified widget.
constexpr TCHAR OpacityLimit[] = TEXT("0.88");

#include "SaiGraph.inl"

// Persist a compiled authoring asset at its final package path.
bool Save(UObject* Asset)
{
    auto* Package = Asset->GetOutermost();
    FAssetRegistryModule::AssetCreated(Asset);
    Package->MarkPackageDirty();
    return UPackage::SavePackage(Package, Asset, RF_Public | RF_Standalone,
        *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()));
}

// Serialize only the four owned assets into the mod registry.
bool WriteRegistry(const FString& Input, const FString& Output)
{
    TUniquePtr<FArchive> Source(IFileManager::Get().CreateFileReader(*Input));
    FAssetRegistryState Registry;
    if (!Source || !Registry.Load(*Source)) return false;
    TSet<FName> Packages;
    for (const TCHAR* Name : { TEXT("InitCave"), TEXT("InitSpacerig"), TEXT("T_SAI_Band"), TEXT("T_SAI_Peak") })
        Packages.Add(FName(*(FString(Mount) + Name)));
    FAssetRegistrySerializationOptions Options;
    Options.bSerializeAssetRegistry = true;
    Options.bSerializePackageData = true;
    Registry.PruneAssetData(Packages, {}, Options);
    for (const FName Package : Packages)
    {
        if (Registry.GetAssetsByPackageName(Package).Num() == 0)
        {
            UE_LOG(LogTemp, Error, TEXT("Cooked registry is missing %s"), *Package.ToString());
            return false;
        }
    }
    TArray<FAssetData> Assets;
    Registry.GetAllAssets({}, Assets);
    if (Assets.ContainsByPredicate([&Packages](const FAssetData& Asset) { return !Packages.Contains(Asset.PackageName); }))
        return false;
    TUniquePtr<FArchive> Destination(IFileManager::Get().CreateFileWriter(*Output));
    UE_LOG(LogTemp, Display, TEXT("SAI_REGISTRY_PACKAGES=%d assets=%d"), Packages.Num(), Registry.GetNumAssets());
    return Destination && Registry.Save(*Destination, Options);
}

// Keep the original mask dimensions and import the traced stroke as a UI texture.
bool MakeTexture(const FString& Directory, const TCHAR* Name)
{
    auto* Factory = NewObject<UTextureFactory>();
    bool Canceled = false;
    const FString Source = Directory / (FString(Name) + TEXT(".tga"));
    auto* Texture = ::Cast<UTexture2D>(Factory->ImportObject(UTexture2D::StaticClass(),
        CreatePackage(*(FString(Mount) + Name)), FName(Name), RF_Public | RF_Standalone, Source, nullptr, Canceled));
    if (!Texture || Canceled) return false;
    Texture->CompressionSettings = TC_EditorIcon;
    Texture->MipGenSettings = TMGS_NoMipmaps;
    Texture->LODGroup = TEXTUREGROUP_UI;
    Texture->AddressX = TA_Clamp;
    Texture->AddressY = TA_Clamp;
    Texture->PostEditChange();
    return Save(Texture);
}

// Obtain one panel child through the engine's reflected UMG API.
UEdGraphPin* Child(UEdGraph* Graph, UEdGraphPin* Panel, int32 Index)
{
    auto* Item = Call(Graph, UPanelWidget::StaticClass(), TEXT("GetChildAt"));
    Wire(Panel, Item, TEXT("self"));
    Pin(Item, TEXT("Index"))->DefaultValue = FString::FromInt(Index);
    return Pin(Item, TEXT("ReturnValue"));
}

// Read the visibility and independent native image/render opacity channels.
UEdGraphPin* BrushAlpha(UEdGraph* Graph, UEdGraphPin* Band)
{
    auto* Brush = Node<UK2Node_BreakStruct>(Graph);
    Brush->StructType = TBaseStructure<FSlateBrush>::Get();
    Brush->AllocateDefaultPins();
    Wire(Get(Graph, TEXT("Brush"), UImage::StaticClass(), Band), Brush, TEXT("SlateBrush"));
    auto* Tint = Node<UK2Node_BreakStruct>(Graph);
    Tint->StructType = TBaseStructure<FSlateColor>::Get();
    Tint->AllocateDefaultPins();
    Wire(Pin(Brush, TEXT("TintColor")), Tint, TEXT("SlateColor"));
    auto* Color = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("BreakColor"));
    Wire(Pin(Tint, TEXT("SpecifiedColor")), Color, TEXT("InColor"));
    return Pin(Color, TEXT("A"));
}

// Use all three stock opacity channels to determine whether the band is readable.
UEdGraphPin* BandAlpha(UEdGraph* Graph, UEdGraphPin* Band)
{
    auto* Break = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("BreakColor"));
    Wire(Get(Graph, TEXT("ColorAndOpacity"), UImage::StaticClass(), Band), Break, TEXT("InColor"));
    auto* Opacity = Call(Graph, UWidget::StaticClass(), TEXT("GetRenderOpacity"));
    Wire(Band, Opacity, TEXT("self"));
    auto* Visible = Call(Graph, UWidget::StaticClass(), TEXT("GetVisibility"));
    Wire(Band, Visible, TEXT("self"));
    auto* Shown = Math(Graph, TEXT("BooleanAND"),
        Math(Graph, TEXT("NotEqual_ByteByte"), Pin(Visible, TEXT("ReturnValue")), nullptr, TEXT("1")),
        Math(Graph, TEXT("NotEqual_ByteByte"), Pin(Visible, TEXT("ReturnValue")), nullptr, TEXT("2")));
    auto* Select = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("SelectFloat"));
    auto* ImageOpacity = Math(Graph, TEXT("Multiply_FloatFloat"), Pin(Break, TEXT("A")), Pin(Opacity, TEXT("ReturnValue")));
    Wire(Math(Graph, TEXT("Multiply_FloatFloat"), ImageOpacity, BrushAlpha(Graph, Band)), Select, TEXT("A"));
    Wire(Shown, Select, TEXT("bPickA"));
    return Pin(Select, TEXT("ReturnValue"));
}

// Confine a float expression to a physical range.
UEdGraphPin* Clamp(UEdGraph* Graph, UEdGraphPin* Value, const TCHAR* Min, const TCHAR* Max)
{
    auto* Item = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("FClamp"));
    Wire(Value, Item, TEXT("Value"));
    Pin(Item, TEXT("Min"))->DefaultValue = Min;
    Pin(Item, TEXT("Max"))->DefaultValue = Max;
    return Pin(Item, TEXT("ReturnValue"));
}

// Convert a stock fade to the same normalized progress for color and brightness.
UEdGraphPin* BandProgress(UEdGraph* Graph, UEdGraphPin* Alpha)
{
    return Clamp(Graph, Math(Graph, TEXT("Divide_FloatFloat"), Alpha, nullptr, OpacityLimit), TEXT("0"), TEXT("1"));
}

// Blend the whole reticle toward each outer band's anchor as that band fades in.
UEdGraphPin* BandColor(UEdGraph* Graph, UEdGraphPin* const* Alphas)
{
    // User-specified colors in sRGB; UMG expects linear-light tint parameters.
    const FColor Palette[] = { FColor(255, 100, 100), FColor(255, 171, 80), FColor(255, 229, 102), FColor(100, 245, 154) };
    UEdGraphPin* Color = nullptr;
    for (int32 Index = 1; Index < UE_ARRAY_COUNT(Palette); ++Index)
    {
        auto* Blend = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("LinearColorLerp"));
        if (Color) Wire(Color, Blend, TEXT("A"));
        else Pin(Blend, TEXT("A"))->DefaultValue = FLinearColor(Palette[0]).ToString();
        Pin(Blend, TEXT("B"))->DefaultValue = FLinearColor(Palette[Index]).ToString();
        Wire(BandProgress(Graph, Alphas[Index]), Blend, TEXT("Alpha"));
        Color = Pin(Blend, TEXT("ReturnValue"));
    }
    return Color;
}

// Animate RGB only. The game remains the source of progress, timing and opacity.
void AddTrend(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* const* Bands, UEdGraphPin* const* Alphas)
{
    UEdGraphPin* Fill = nullptr;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        auto* Normalized = BandProgress(Graph, Alphas[Index]);
        Fill = Fill ? Math(Graph, TEXT("Add_FloatFloat"), Fill, Normalized) : Normalized;
    }
    auto* Front = Clamp(Graph, Math(Graph, TEXT("Subtract_FloatFloat"), Fill, nullptr, TEXT("1")), TEXT("0"), TEXT("3"));
    // The last native fade restores equal light before and at the peak.
    auto* PeakStart = Math(Graph, TEXT("Subtract_FloatFloat"), Alphas[3], nullptr, TEXT("0.60"));
    auto* PeakBlend = Clamp(Graph, Math(Graph, TEXT("Divide_FloatFloat"), PeakStart, nullptr, TEXT("0.24")), TEXT("0"), TEXT("1"));
    auto* Move = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("SelectFloat"));
    Wire(Math(Graph, TEXT("Subtract_FloatFloat"), nullptr, PeakBlend), Move, TEXT("A"));
    auto* Remaining = Pin(Move, TEXT("A"))->LinkedTo[0]->GetOwningNode();
    Pin(Remaining, TEXT("A"))->DefaultValue = TEXT("1");
    Pin(Move, TEXT("B"))->DefaultValue = TEXT("0");
    Wire(Math(Graph, TEXT("GreaterEqual_FloatFloat"), Alphas[1], nullptr, ReadableAlpha), Move, TEXT("bPickA"));

    for (int32 Index = 0; Index < 4; ++Index)
    {
        auto* Distance = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("Abs"));
        const FString BandIndex = FString::FromInt(Index);
        Wire(Math(Graph, TEXT("Subtract_FloatFloat"), Front, nullptr, *BandIndex), Distance, TEXT("A"));
        auto* Tail = Clamp(Graph, Math(Graph, TEXT("Divide_FloatFloat"), Pin(Distance, TEXT("ReturnValue")), nullptr, TEXT("1.3")), TEXT("0"), TEXT("1"));
        auto* Dimming = Math(Graph, TEXT("Multiply_FloatFloat"), Tail, Pin(Move, TEXT("ReturnValue")));
        auto* Gain = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("Subtract_FloatFloat"));
        Pin(Gain, TEXT("A"))->DefaultValue = TEXT("1");
        Wire(Math(Graph, TEXT("Multiply_FloatFloat"), Dimming, nullptr, TEXT("0.18")), Gain, TEXT("B"));

        auto* Color = Call(Graph, UKismetMathLibrary::StaticClass(), TEXT("MakeColor"));
        for (const TCHAR* Channel : { TEXT("R"), TEXT("G"), TEXT("B") })
            Wire(Pin(Gain, TEXT("ReturnValue")), Color, Channel);
        Wire(BrushAlpha(Graph, Bands[Index]), Color, TEXT("A"));

        auto* Slate = Node<UK2Node_MakeStruct>(Graph);
        Slate->StructType = TBaseStructure<FSlateColor>::Get();
        Slate->AllocateDefaultPins();
        Wire(Pin(Color, TEXT("ReturnValue")), Slate, TEXT("SpecifiedColor"));
        auto* Tint = Call(Graph, UImage::StaticClass(), TEXT("SetBrushTintColor"), Exec);
        Wire(Bands[Index], Tint, TEXT("self"));
        Wire(*Slate->Pins.FindByPredicate([](const UEdGraphPin* Item) { return Item->Direction == EGPD_Output; }),
            Tint, TEXT("TintColor"));
        Exec = Pin(Tint, TEXT("then"));
    }
}

// Traverse the existing tree; the stock slot order runs from outer to inner.
void MakePaintWidget(UBlueprint* Blueprint, bool Trend)
{
    auto* Entry = Function(Blueprint, TEXT("PaintStockWidget"));
    auto* Graph = Entry->GetGraph();
    auto* Widget = Entry->CreateUserDefinedPin(TEXT("Widget"), Type(UEdGraphSchema_K2::PC_Object, UUserWidget::StaticClass()), EGPD_Output);
    auto* Exec = If(Graph, Pin(Entry, TEXT("then")), Valid(Graph, Widget));
    auto* Tree = Get(Graph, TEXT("WidgetTree"), UUserWidget::StaticClass(), Widget);
    Exec = If(Graph, Exec, Valid(Graph, Tree));
    auto* Root = Cast(Graph, Get(Graph, TEXT("RootWidget"), UWidgetTree::StaticClass(), Tree), UPanelWidget::StaticClass());
    Exec = If(Graph, Exec, Valid(Graph, Root));
    auto* Row = Cast(Graph, Child(Graph, Root, 0), UPanelWidget::StaticClass());
    Exec = If(Graph, Exec, Valid(Graph, Row));

    UEdGraphPin* Bands[4];
    UEdGraphPin* Alphas[4];
    for (int32 Index = 0; Index < 4; ++Index)
    {
        auto* Box = Cast(Graph, Child(Graph, Row, 3 - Index), UPanelWidget::StaticClass());
        Exec = If(Graph, Exec, Valid(Graph, Box));
        Bands[Index] = Cast(Graph, Child(Graph, Box, 0), UImage::StaticClass());
        Exec = If(Graph, Exec, Valid(Graph, Bands[Index]));
        Alphas[Index] = BandAlpha(Graph, Bands[Index]);
    }
    auto* SetColor = Call(Graph, UUserWidget::StaticClass(), TEXT("SetColorAndOpacity"), Exec);
    Wire(Widget, SetColor, TEXT("self"));
    Wire(BandColor(Graph, Alphas), SetColor, TEXT("InColorAndOpacity"));
    if (Trend) AddTrend(Graph, Pin(SetColor, TEXT("then")), Bands, Alphas);
}

// Cache only instances of the exact stock child Widget Blueprint.
#include "SaiPersistent.inl"
void MakeSearch(UBlueprint* Blueprint, bool Cave)
{
    auto* Entry = Function(Blueprint, TEXT("FindStockWidgets"));
    auto* Graph = Entry->GetGraph();
    auto* Path = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("MakeSoftClassPath"));
    Pin(Path, TEXT("PathString"))->DefaultValue = StockClass;
    auto* Soft = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("Conv_SoftClassPathToSoftClassRef"));
    Wire(Pin(Path, TEXT("ReturnValue")), Soft, TEXT("SoftClassPath"));
    auto* Load = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("LoadClassAsset_Blocking"), Pin(Entry, TEXT("then")));
    Wire(Pin(Soft, TEXT("ReturnValue")), Load, TEXT("AssetClass"));
    auto* WidgetClass = Node<UK2Node_ClassDynamicCast>(Graph);
    WidgetClass->TargetType = UUserWidget::StaticClass();
    WidgetClass->SetPurity(true);
    WidgetClass->AllocateDefaultPins();
    Wire(Pin(Load, TEXT("ReturnValue")), WidgetClass->GetCastSourcePin());
    auto* ClassValid = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("IsValidClass"));
    Wire(WidgetClass->GetCastResultPin(), ClassValid, TEXT("Class"));
    auto* Checked = If(Graph, Pin(Load, TEXT("then")), Pin(ClassValid, TEXT("ReturnValue")));
    if(Cave)
    {
        auto* Prepare=Call(Graph,Blueprint->SkeletonGeneratedClass,TEXT("PreparePulse"),Checked);
        Wire(WidgetClass->GetCastResultPin(),Prepare,TEXT("PulseClass"));
        Checked=Pin(Prepare,TEXT("then"));
    }
    auto* Find = Call(Graph, UWidgetBlueprintLibrary::StaticClass(), TEXT("GetAllWidgetsOfClass"), Checked);
    Wire(Self(Graph), Find, TEXT("WorldContextObject"));
    Wire(WidgetClass->GetCastResultPin(), Find, TEXT("WidgetClass"));
    Pin(Find, TEXT("TopLevelOnly"))->DefaultValue = TEXT("false");
    Set(Graph, Pin(Find, TEXT("then")), TEXT("StockWidgets"), Pin(Find, TEXT("FoundWidgets")));
}

// Run both timers through the normal local Blueprint lifecycle.
bool MakeController(const TCHAR* Name, bool Trend)
{
    auto* Blueprint = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(),
        CreatePackage(*(FString(Mount) + Name)), FName(Name), BPTYPE_Normal,
        UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass(), TEXT("SAI"));
    check(FBlueprintEditorUtils::AddMemberVariable(Blueprint, TEXT("StockWidgets"), Type(UEdGraphSchema_K2::PC_Object, UUserWidget::StaticClass(), true)));
    MakePaintWidget(Blueprint, Trend);
    const bool Cave=FString(Name)==TEXT("InitCave");
    if(Cave)
    {
        BuildPair(Blueprint);
        BuildPulseVisibility(Blueprint);
        FKismetEditorUtilities::CompileBlueprint(Blueprint);
    }
    MakeSearch(Blueprint,Cave);
    FKismetEditorUtilities::CompileBlueprint(Blueprint);

    auto* Update = Function(Blueprint, TEXT("UpdateReticles"));
    auto* UpdateGraph = Update->GetGraph();
    auto* Tick=Pin(Update,TEXT("then"));
    if(Cave) Tick=Pin(Call(UpdateGraph,Blueprint->SkeletonGeneratedClass,TEXT("RefreshPulse"),Tick),TEXT("then"));
    auto* Loop = ForEach(UpdateGraph, Tick, Get(UpdateGraph, TEXT("StockWidgets")));
    auto* Paint = Call(UpdateGraph, Blueprint->SkeletonGeneratedClass, TEXT("PaintStockWidget"), Pin(Loop, TEXT("LoopBody")));
    Wire(Pin(Loop, TEXT("Array Element")), Paint, TEXT("Widget"));

    auto* Events = FBlueprintEditorUtils::FindEventGraph(Blueprint);
    auto* Begin = Node<UK2Node_Event>(Events);
    Begin->EventReference.SetExternalMember(TEXT("ReceiveBeginPlay"), AActor::StaticClass());
    Begin->bOverrideFunction = true;
    Begin->AllocateDefaultPins();
    auto* Search = Call(Events, Blueprint->SkeletonGeneratedClass, TEXT("FindStockWidgets"), Pin(Begin, TEXT("then")));
    auto* FindTimer = Call(Events, UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"), Pin(Search, TEXT("then")));
    auto* PaintTimer = Call(Events, UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"), Pin(FindTimer, TEXT("then")));
    for (auto* Timer : { FindTimer, PaintTimer })
    {
        Wire(Self(Events), Timer, TEXT("Object"));
        Pin(Timer, TEXT("bLooping"))->DefaultValue = TEXT("true");
    }
    Pin(FindTimer, TEXT("FunctionName"))->DefaultValue = TEXT("FindStockWidgets");
    Pin(FindTimer, TEXT("Time"))->DefaultValue = FindSeconds;
    Pin(PaintTimer, TEXT("FunctionName"))->DefaultValue = TEXT("UpdateReticles");
    Pin(PaintTimer, TEXT("Time"))->DefaultValue = PaintSeconds;

    FCompilerResultsLog Log;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::None, &Log);
    return Log.NumErrors == 0 && Blueprint->Status != BS_Error && Save(Blueprint);
}

#include "SaiFixture.inl"
}

// Dispatch authoring, Blueprint fixture verification or asset registry pruning.
int32 USAIAuthorCommandlet::Main(const FString& Params)
{
    FString RegistryInput, RegistryOutput;
    if (FParse::Value(*Params, TEXT("RegistryInput="), RegistryInput)
        && FParse::Value(*Params, TEXT("RegistryOutput="), RegistryOutput))
        return WriteRegistry(RegistryInput, RegistryOutput) ? 0 : 1;

    if (FParse::Param(*Params, TEXT("Check")))
        return CheckController(FParse::Param(*Params, TEXT("EnableTrend"))) ? 0 : 4;

    FString Directory;
    if (!FParse::Value(*Params, TEXT("TextureInput="), Directory)) return 2;
    const bool Trend = FParse::Param(*Params, TEXT("EnableTrend"));
    if (!MakeTexture(Directory, TEXT("T_SAI_Band")) || !MakeTexture(Directory, TEXT("T_SAI_Peak"))
        || !MakeController(TEXT("InitCave"), Trend) || !MakeController(TEXT("InitSpacerig"), Trend)) return 3;
    UE_LOG(LogTemp, Display, TEXT("SAI_AUTHOR_COMPLETE"));
    return 0;
}

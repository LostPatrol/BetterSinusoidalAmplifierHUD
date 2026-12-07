// Run the generated Blueprint in UE4.27 against a transient stock-shaped tree.

// Read the resulting group tint without relying on editor-only Blueprint flags.
FLinearColor GroupTint(UUserWidget* Widget)
{
    const auto* Field = FindFProperty<FStructProperty>(UUserWidget::StaticClass(), TEXT("ColorAndOpacity"));
    return *Field->ContainerPtrToValuePtr<FLinearColor>(Widget);
}

// Exercise real Blueprint VM calls, rank changes and the optional brightness path.
bool CheckController(bool Trend)
{
    auto* Blueprint = LoadObject<UBlueprint>(nullptr, TEXT("/Game/SinusoidalAmplifierIndicator/InitCave.InitCave"));
    if (!Blueprint || !Blueprint->GeneratedClass)
    {
        UE_LOG(LogTemp, Error, TEXT("SAI fixture could not load the authored controller"));
        return false;
    }

    auto* World = UWorld::CreateWorld(EWorldType::Game, false);
    auto* Actor = World->SpawnActor<AActor>(Blueprint->GeneratedClass);
    auto* Widget = NewObject<USAICheckWidget>(World);
    auto* Tree = NewObject<UWidgetTree>(Widget);
    Widget->WidgetTree = Tree;
    auto* Root = Tree->ConstructWidget<UScaleBox>();
    Tree->RootWidget = Root;
    auto* Row = Tree->ConstructWidget<UHorizontalBox>();
    Root->AddChild(Row);
    UImage* Bands[4] = {};
    for (int32 Index = 3; Index >= 0; --Index)
    {
        auto* Box = Tree->ConstructWidget<USizeBox>();
        Row->AddChild(Box);
        Bands[Index] = Tree->ConstructWidget<UImage>(UImage::StaticClass(), *FString::Printf(TEXT("Element_%d"), Index));
        Box->AddChild(Bands[Index]);
    }

    UFunction* Paint = Actor ? Actor->FindFunction(TEXT("PaintStockWidget")) : nullptr;
    if (!Paint)
    {
        UE_LOG(LogTemp, Error, TEXT("SAI fixture could not find the paint function"));
        return false;
    }
    FStructOnScope Args(Paint);
    auto* WidgetArgument = FindFProperty<FObjectProperty>(Paint, TEXT("Widget"));
    if (!WidgetArgument)
    {
        UE_LOG(LogTemp, Error, TEXT("SAI fixture could not resolve the paint argument"));
        return false;
    }
    WidgetArgument->SetObjectPropertyValue_InContainer(Args.GetStructMemory(), Widget);

    // Check all four exact sRGB colors while passing native opacity unchanged.
    const FColor Expected[] = { FColor(255, 100, 100), FColor(255, 171, 80), FColor(255, 229, 102), FColor(100, 245, 154) };
    for (int32 Level = 0; Level < 4; ++Level)
    {
        for (int32 Index = 0; Index < 4; ++Index) Bands[Index]->SetOpacity(Index <= Level ? 0.88f : 0.0f);
        // Bypass the editor-only AActor play-state gate in the headless fixture.
        Actor->UObject::ProcessEvent(Paint, Args.GetStructMemory());
        if (!GroupTint(Widget).Equals(FLinearColor(Expected[Level]), .002f))
        {
            UE_LOG(LogTemp, Error, TEXT("SAI fixture level %d tint=%s expected=%s visible=%d renderOpacity=%g"),
                Level + 1, *GroupTint(Widget).ToString(), *FLinearColor(Expected[Level]).ToString(),
                Bands[Level]->IsVisible(), Bands[Level]->GetRenderOpacity());
            return false;
        }
        for (int32 Index = 0; Index < 4; ++Index)
            if (!FMath::IsNearlyEqual(Bands[Index]->ColorAndOpacity.A, Index <= Level ? .88f : 0.f)) return false;
        // The wave peak and the single-band state remain at full RGB brightness.
        if (Trend && (Level == 0 || Level == 3) && !Bands[0]->Brush.TintColor.GetSpecifiedColor().Equals(FLinearColor::White, .002f)) return false;
    }

    // Sample both directions, including both sides of the old discrete cutoff.
    const float Fade[] = { 0.f, .06f, .07f, .22f, .44f, .66f, .88f, .66f, .44f, .22f, .07f, .06f, 0.f };
    for (int32 Next = 1; Next < UE_ARRAY_COUNT(Expected); ++Next)
    {
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Bands); ++Index)
            Bands[Index]->SetOpacity(Index < Next ? .88f : 0.f);
        for (const float Alpha : Fade)
        {
            Bands[Next]->SetOpacity(Alpha);
            Actor->UObject::ProcessEvent(Paint, Args.GetStructMemory());
            const FLinearColor Blend = FMath::Lerp(FLinearColor(Expected[Next - 1]), FLinearColor(Expected[Next]), Alpha / .88f);
            if (!GroupTint(Widget).Equals(Blend, .002f) || !FMath::IsNearlyEqual(Bands[Next]->ColorAndOpacity.A, Alpha))
            {
                UE_LOG(LogTemp, Error, TEXT("SAI fixture transition %d to %d alpha=%g tint=%s expected=%s"),
                    Next, Next + 1, Alpha, *GroupTint(Widget).ToString(), *Blend.ToString());
                return false;
            }
        }
    }

    // Sample the brush opacity channel as well as the image opacity channel.
    Bands[3]->SetOpacity(.88f);
    Bands[3]->SetBrushTintColor(FSlateColor(FLinearColor(1, 1, 1, .02f)));
    Actor->UObject::ProcessEvent(Paint, Args.GetStructMemory());
    if (!GroupTint(Widget).Equals(FMath::Lerp(FLinearColor(Expected[2]), FLinearColor(Expected[3]), .02f), .002f)
        || !FMath::IsNearlyEqual(Bands[3]->Brush.TintColor.GetSpecifiedColor().A, .02f)) return false;
    Bands[3]->SetBrushTintColor(FSlateColor(FLinearColor::White));

    // Confirm that a change in native opacity moves the RGB front in both directions.
    if (Trend)
    {
        Bands[3]->SetOpacity(0.f);
        Bands[2]->SetOpacity(.15f);
        Actor->UObject::ProcessEvent(Paint, Args.GetStructMemory());
        const float Before = Bands[2]->Brush.TintColor.GetSpecifiedColor().R;
        Bands[2]->SetOpacity(.85f);
        Actor->UObject::ProcessEvent(Paint, Args.GetStructMemory());
        const float After = Bands[2]->Brush.TintColor.GetSpecifiedColor().R;
        Bands[2]->SetOpacity(.15f);
        Actor->UObject::ProcessEvent(Paint, Args.GetStructMemory());
        if (After <= Before || !FMath::IsNearlyEqual(Before, Bands[2]->Brush.TintColor.GetSpecifiedColor().R)) return false;
    }

    World->DestroyWorld(false);
    UE_LOG(LogTemp, Display, TEXT("SAI_BLUEPRINT_CHECK_PASS trend=%d"), Trend);
    return true;
}

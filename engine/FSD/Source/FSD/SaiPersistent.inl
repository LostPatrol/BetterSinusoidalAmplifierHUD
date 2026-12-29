// Use the actual secondary, never a crosshair belonging to another player.
UEdGraphPin* LocalInventory(UEdGraph* G)
{
    auto* Pawn=Call(G,UGameplayStatics::StaticClass(),TEXT("GetPlayerPawn"));
    auto* Component=Call(G,AActor::StaticClass(),TEXT("GetComponentByClass"));
    Wire(Pin(Pawn,TEXT("ReturnValue")),Component,TEXT("self"));
    Pin(Component,TEXT("ComponentClass"))->DefaultObject=UInventoryComponent::StaticClass();
    return Cast(G,Pin(Component,TEXT("ReturnValue")),UInventoryComponent::StaticClass());
}

UEdGraphPin* Secondary(UEdGraph* G,UEdGraphPin* Inv)
{
    auto* Item=Call(G,UInventoryComponent::StaticClass(),TEXT("GetItem"));
    Wire(Inv,Item,TEXT("self"));
    Pin(Item,TEXT("Category"))->DefaultValue=TEXT("1");
    return Cast(G,Pin(Item,TEXT("ReturnValue")),AMicrowaveWeapon::StaticClass());
}

UEdGraphPin* WidgetAction(UEdGraph* G,UEdGraphPin* At,UEdGraphPin* Widget,const TCHAR* Method,
    const TCHAR* Arg=nullptr,const TCHAR* Value=nullptr)
{
    auto* N=Call(G,UUserWidget::StaticClass(),Method,At);
    Wire(Widget,N,TEXT("self"));
    if(Arg) Pin(N,Arg)->DefaultValue=Value;
    return Pin(N,TEXT("then"));
}

// Detach the two original charge widgets once, then keep them across weapon switches.
void BuildPair(UBlueprint* BP)
{
    auto* Native=UMicrowaveSinusoidalChargeWidget::StaticClass();
    for(auto* Id:{TEXT("LeftPulse"),TEXT("RightPulse")})
        check(FBlueprintEditorUtils::AddMemberVariable(BP,Id,Type(UEdGraphSchema_K2::PC_Object,Native)));
    check(FBlueprintEditorUtils::AddMemberVariable(BP,TEXT("PulseWeapon"),Type(UEdGraphSchema_K2::PC_Object,AMicrowaveWeapon::StaticClass())));
    check(FBlueprintEditorUtils::AddMemberVariable(BP,TEXT("HasPulse"),Type(UEdGraphSchema_K2::PC_Boolean)));
    check(FBlueprintEditorUtils::AddMemberVariable(BP,TEXT("LastPulseAlpha"),Type(UEdGraphSchema_K2::PC_Float)));
    auto AlignmentType=Type(UEdGraphSchema_K2::PC_Struct);
    AlignmentType.PinSubCategoryObject=TBaseStructure<FVector2D>::Get();
    for(auto* Id:{TEXT("LeftAlignment"),TEXT("RightAlignment")})
        check(FBlueprintEditorUtils::AddMemberVariable(BP,Id,AlignmentType));
    FKismetEditorUtilities::CompileBlueprint(BP);
    auto* Entry=Function(BP,TEXT("PreparePulse"));
    auto* G=Entry->GetGraph();
    // Use both original children from the same local weapon HUD. Their native
    // rotations identify the sides independently of widget enumeration order.
    auto* Inv=LocalInventory(G);
    auto* At=If(G,Pin(Entry,TEXT("then")),Valid(G,Inv));
    auto* Gun=Secondary(G,Inv);
    At=If(G,At,Valid(G,Gun));
    auto* PairValid=Math(G,TEXT("BooleanAND"),Valid(G,Get(G,TEXT("LeftPulse"))),Valid(G,Get(G,TEXT("RightPulse"))));
    auto* Current=Math(G,TEXT("EqualEqual_ObjectObject"),Gun,Get(G,TEXT("PulseWeapon")));
    auto* Ready=Math(G,TEXT("BooleanAND"),PairValid,Current);
    auto* Skip=Node<UK2Node_IfThenElse>(G);
    Skip->AllocateDefaultPins();
    Wire(At,Skip,TEXT("execute"));
    Wire(Ready,Skip,TEXT("Condition"));
    auto Alignment=[&](UEdGraphPin* W)
    {
        auto* Read=Call(G,UUserWidget::StaticClass(),TEXT("GetAlignmentInViewport"));
        Wire(W,Read,TEXT("self"));
        return Pin(Read,TEXT("ReturnValue"));
    };
    auto BindPair=[&](UEdGraphPin* Exec)
    {
        for(auto* Id:{TEXT("LeftPulse"),TEXT("RightPulse")})
        {
            auto* W=Get(G,Id);
            auto* Bind=Call(G,Native,TEXT("BindToMicrowaveWeapon"),Exec);
            Wire(W,Bind,TEXT("self"));
            Wire(Gun,Bind,TEXT("Weapon"));
            const TCHAR* Cache=FString(Id)==TEXT("LeftPulse")?TEXT("LeftAlignment"):TEXT("RightAlignment");
            Exec=Set(G,Pin(Bind,TEXT("then")),Cache,Alignment(W));
        }
    };

    // Another HUD can reattach these same widgets after initialisation. That
    // breaks the charge binding. Rebind on a placement change, without taking
    // the widgets back or continuously reapplying our layout.
    auto* MovedLeft=Math(G,TEXT("NotEqualExactly_Vector2DVector2D"),Alignment(Get(G,TEXT("LeftPulse"))),Get(G,TEXT("LeftAlignment")));
    auto* MovedRight=Math(G,TEXT("NotEqualExactly_Vector2DVector2D"),Alignment(Get(G,TEXT("RightPulse"))),Get(G,TEXT("RightAlignment")));
    BindPair(If(G,Pin(Skip,TEXT("then")),Math(G,TEXT("BooleanOR"),MovedLeft,MovedRight)));

    auto* Loop=ForEach(G,Pin(Skip,TEXT("else")),Get(G,TEXT("StockWidgets")));
    auto* Item=Cast(G,Pin(Loop,TEXT("Array Element")),Native);
    auto* Check=If(G,Pin(Loop,TEXT("LoopBody")),Valid(G,Item));
    auto* Owner=Call(G,UUserWidget::StaticClass(),TEXT("GetOwningPlayer"));
    Wire(Item,Owner,TEXT("self"));
    auto* Player=Call(G,UGameplayStatics::StaticClass(),TEXT("GetPlayerController"));
    Check=If(G,Check,Math(G,TEXT("EqualEqual_ObjectObject"),Pin(Owner,TEXT("ReturnValue")),Pin(Player,TEXT("ReturnValue"))));
    auto* Angle=Call(G,UWidget::StaticClass(),TEXT("GetRenderTransformAngle"));
    Wire(Item,Angle,TEXT("self"));
    auto* Side=Node<UK2Node_IfThenElse>(G);
    Side->AllocateDefaultPins();
    Wire(Check,Side,TEXT("execute"));
    Wire(Math(G,TEXT("EqualEqual_FloatFloat"),Pin(Angle,TEXT("ReturnValue")),nullptr,TEXT("0")),Side,TEXT("Condition"));
    Set(G,Pin(Side,TEXT("then")),TEXT("LeftPulse"),Item);
    Set(G,Pin(Side,TEXT("else")),TEXT("RightPulse"),Item);

    At=If(G,Pin(Loop,TEXT("Completed")),PairValid);
    At=Set(G,At,TEXT("PulseWeapon"),Gun);
    auto* Off=Call(G,UKismetSystemLibrary::StaticClass(),TEXT("MakeLiteralBool"));
    At=Set(G,At,TEXT("HasPulse"),Pin(Off,TEXT("ReturnValue")));
    auto* Zero=Call(G,UKismetSystemLibrary::StaticClass(),TEXT("MakeLiteralFloat"));
    At=Set(G,At,TEXT("LastPulseAlpha"),Pin(Zero,TEXT("ReturnValue")));
    for(auto* Id:{TEXT("LeftPulse"),TEXT("RightPulse")})
    {
        auto* W=Get(G,Id);
        At=WidgetAction(G,At,W,TEXT("SetRenderOpacity"),TEXT("InOpacity"),TEXT("0"));
        At=WidgetAction(G,At,W,TEXT("RemoveFromParent"));
        At=WidgetAction(G,At,W,TEXT("SetVisibility"),TEXT("InVisibility"),TEXT("HitTestInvisible"));
        At=WidgetAction(G,At,W,TEXT("AddToViewport"),TEXT("ZOrder"),TEXT("1"));
        // Match the native crosshair's 218.41 x 61.82 overlay, with the
        // 1024:1100 charge images aligned to its opposite outer edges.
        const bool Left=FString(Id)==TEXT("LeftPulse");
        At=WidgetAction(G,At,W,TEXT("SetDesiredSizeInViewport"),TEXT("Size"),TEXT("(X=57.55,Y=61.82)"));
        At=WidgetAction(G,At,W,TEXT("SetAlignmentInViewport"),TEXT("Alignment"),Left?TEXT("(X=1.8976,Y=0.5)"):TEXT("(X=-0.8976,Y=0.5)"));
        At=WidgetAction(G,At,W,TEXT("SetAnchorsInViewport"),TEXT("Anchors"),TEXT("(Minimum=(X=0.5,Y=0.5),Maximum=(X=0.5,Y=0.5))"));
    }
    BindPair(At);
}

void BuildPulseVisibility(UBlueprint* BP)
{
    auto* Entry=Function(BP,TEXT("RefreshPulse"));
    auto* G=Entry->GetGraph();
    auto* Left=Get(G,TEXT("LeftPulse"));
    auto* Right=Get(G,TEXT("RightPulse"));
    auto* At=If(G,Pin(Entry,TEXT("then")),Valid(G,Left));
    At=If(G,At,Valid(G,Right));
    auto* Alpha=Get(G,TEXT("Alpha"),UMicrowaveSinusoidalChargeWidget::StaticClass(),Left);
    // Ignore the template value and a constant zero on ordinary Wave Cookers.
    auto* Previous=Get(G,TEXT("LastPulseAlpha"));
    auto* Moving=Math(G,TEXT("BooleanAND"),Math(G,TEXT("Greater_FloatFloat"),Previous,nullptr,TEXT("0")),
        Math(G,TEXT("NotEqual_FloatFloat"),Alpha,Previous));
    auto* Pulse=Math(G,TEXT("BooleanAND"),Moving,Math(G,TEXT("Greater_FloatFloat"),Alpha,nullptr,TEXT("0")));
    At=Set(G,At,TEXT("HasPulse"),Math(G,TEXT("BooleanOR"),Get(G,TEXT("HasPulse")),Pulse));
    At=Set(G,At,TEXT("LastPulseAlpha"),Alpha);
    auto* Inv=LocalInventory(G);
    auto* Gun=Get(G,TEXT("PulseWeapon"));
    auto* Ready=Node<UK2Node_IfThenElse>(G);
    Ready->AllocateDefaultPins();
    Wire(At,Ready,TEXT("execute"));
    Wire(Math(G,TEXT("BooleanAND"),Valid(G,Gun),Valid(G,Inv)),Ready,TEXT("Condition"));
    auto* Hide=WidgetAction(G,Pin(Ready,TEXT("else")),Left,TEXT("SetRenderOpacity"),TEXT("InOpacity"),TEXT("0"));
    WidgetAction(G,Hide,Right,TEXT("SetRenderOpacity"),TEXT("InOpacity"),TEXT("0"));
    auto* Show=Math(G,TEXT("BooleanAND"),Get(G,TEXT("HasPulse")),Math(G,TEXT("EqualEqual_ObjectObject"),Gun,Secondary(G,Inv)));
    auto* Opacity=Call(G,UKismetMathLibrary::StaticClass(),TEXT("SelectFloat"));
    Wire(Show,Opacity,TEXT("bPickA"));
    Pin(Opacity,TEXT("A"))->DefaultValue=TEXT("1");
    At=Pin(Ready,TEXT("then"));
    for(auto* W:{Left,Right})
    {
        auto* Fade=Call(G,UWidget::StaticClass(),TEXT("SetRenderOpacity"),At);
        Wire(W,Fade,TEXT("self"));
        Wire(Pin(Opacity,TEXT("ReturnValue")),Fade,TEXT("InOpacity"));
        At=Pin(Fade,TEXT("then"));
    }
    auto* Events=FBlueprintEditorUtils::FindEventGraph(BP);
    auto* End=Node<UK2Node_Event>(Events);
    End->EventReference.SetExternalMember(TEXT("ReceiveEndPlay"),AActor::StaticClass());
    End->bOverrideFunction=true;
    End->AllocateDefaultPins();
    auto* Cleanup=Pin(End,TEXT("then"));
    for(auto* Id:{TEXT("LeftPulse"),TEXT("RightPulse")})
    {
        auto* W=Get(Events,Id);
        Cleanup=WidgetAction(Events,If(Events,Cleanup,Valid(Events,W)),W,TEXT("RemoveFromParent"));
    }
}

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

// The original pair remains in the gun's crosshair. The holstered pair runs the
// same native tick and shares its binding, but never occupies an input hit area.
void BuildPair(UBlueprint* BP)
{
    auto* Native=UMicrowaveSinusoidalChargeWidget::StaticClass();
    for(auto* Id:{TEXT("LeftPulse"),TEXT("RightPulse")})
        check(FBlueprintEditorUtils::AddMemberVariable(BP,Id,Type(UEdGraphSchema_K2::PC_Object,Native)));
    check(FBlueprintEditorUtils::AddMemberVariable(BP,TEXT("PulseWeapon"),Type(UEdGraphSchema_K2::PC_Object,AMicrowaveWeapon::StaticClass())));
    check(FBlueprintEditorUtils::AddMemberVariable(BP,TEXT("HasPulse"),Type(UEdGraphSchema_K2::PC_Boolean)));
    check(FBlueprintEditorUtils::AddMemberVariable(BP,TEXT("LastPulseAlpha"),Type(UEdGraphSchema_K2::PC_Float)));
    FKismetEditorUtilities::CompileBlueprint(BP);
    auto* Entry=Function(BP,TEXT("PreparePulse"));
    auto* G=Entry->GetGraph();
    auto* Class=Entry->CreateUserDefinedPin(TEXT("PulseClass"),Type(UEdGraphSchema_K2::PC_Class,UUserWidget::StaticClass()),EGPD_Output);
    auto* Inv=LocalInventory(G);
    auto* At=If(G,Pin(Entry,TEXT("then")),Valid(G,Inv));
    auto* Gun=Secondary(G,Inv);
    At=If(G,At,Valid(G,Gun));
    At=If(G,At,Math(G,TEXT("NotEqual_ObjectObject"),Gun,Get(G,TEXT("PulseWeapon"))));
    At=Set(G,At,TEXT("PulseWeapon"),Gun);
    auto* Off=Call(G,UKismetSystemLibrary::StaticClass(),TEXT("MakeLiteralBool"));
    At=Set(G,At,TEXT("HasPulse"),Pin(Off,TEXT("ReturnValue")));
    auto* Zero=Call(G,UKismetSystemLibrary::StaticClass(),TEXT("MakeLiteralFloat"));
    At=Set(G,At,TEXT("LastPulseAlpha"),Pin(Zero,TEXT("ReturnValue")));
    auto* Player=Call(G,UGameplayStatics::StaticClass(),TEXT("GetPlayerController"));
    for(auto* Id:{TEXT("LeftPulse"),TEXT("RightPulse")})
    {
        auto* Test=Node<UK2Node_IfThenElse>(G);
        Test->AllocateDefaultPins();
        Wire(At,Test,TEXT("execute"));
        Wire(Valid(G,Get(G,Id)),Test,TEXT("Condition"));
        auto* Create=Call(G,UWidgetBlueprintLibrary::StaticClass(),TEXT("Create"),Pin(Test,TEXT("else")));
        Wire(Class,Create,TEXT("WidgetType"));
        Wire(Pin(Player,TEXT("ReturnValue")),Create,TEXT("OwningPlayer"));
        At=Set(G,Pin(Create,TEXT("then")),Id,Cast(G,Pin(Create,TEXT("ReturnValue")),Native));
        auto* W=Get(G,Id);
        At=If(G,At,Valid(G,W));
        auto* Limit=Node<UK2Node_VariableSet>(G);
        Limit->VariableReference.SetExternalMember(TEXT("MaxOpacity"),Native);
        Limit->AllocateDefaultPins();
        Wire(At,Limit,TEXT("execute"));
        Wire(W,Limit,TEXT("self"));
        Pin(Limit,TEXT("MaxOpacity"))->DefaultValue=OpacityLimit;
        At=WidgetAction(G,Pin(Limit,TEXT("then")),W,TEXT("SetRenderOpacity"),TEXT("InOpacity"),TEXT("0"));
        At=WidgetAction(G,At,W,TEXT("SetVisibility"),TEXT("InVisibility"),TEXT("HitTestInvisible"));
        At=WidgetAction(G,At,W,TEXT("AddToViewport"),TEXT("ZOrder"),TEXT("1"));
        At=WidgetAction(G,At,W,TEXT("SetDesiredSizeInViewport"),TEXT("Size"),TEXT("(X=74,Y=80)"));
        const bool Left=FString(Id)==TEXT("LeftPulse");
        At=WidgetAction(G,At,W,TEXT("SetAlignmentInViewport"),TEXT("Alignment"),Left?TEXT("(X=1.49,Y=0.5)"):TEXT("(X=-0.49,Y=0.5)"));
        At=WidgetAction(G,At,W,TEXT("SetAnchorsInViewport"),TEXT("Anchors"),TEXT("(Minimum=(X=0.5,Y=0.5),Maximum=(X=0.5,Y=0.5))"));
        if(!Left) At=WidgetAction(G,At,W,TEXT("SetRenderTransformAngle"),TEXT("Angle"),TEXT("180"));
        auto* Bind=Call(G,Native,TEXT("BindToMicrowaveWeapon"),At);
        Wire(Pin(Test,TEXT("then")),Bind,TEXT("execute"));
        Wire(W,Bind,TEXT("self"));
        Wire(Gun,Bind,TEXT("Weapon"));
        At=Pin(Bind,TEXT("then"));
    }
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
    auto* Held=Call(G,UInventoryComponent::StaticClass(),TEXT("GetEquippedItem"));
    Wire(Inv,Held,TEXT("self"));
    auto* Show=Math(G,TEXT("BooleanAND"),Get(G,TEXT("HasPulse")),
        Math(G,TEXT("BooleanAND"),Math(G,TEXT("EqualEqual_ObjectObject"),Gun,Secondary(G,Inv)),
            Math(G,TEXT("NotEqual_ObjectObject"),Gun,Pin(Held,TEXT("ReturnValue")))));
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

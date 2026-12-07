// Small UE4.27 graph-authoring helpers used by the HUD commandlet.

// Create a graph node with stable, readable placement in the editor.
template <class T> T* Node(UEdGraph* Graph)
{
    auto* Item = NewObject<T>(Graph);
    Graph->AddNode(Item, false, false);
    Item->CreateNewGuid();
    Item->NodePosX = (Graph->Nodes.Num() % 6) * 360;
    Item->NodePosY = (Graph->Nodes.Num() / 6) * 190;
    return Item;
}

// Resolve a required K2 pin and fail at authoring time on a signature mismatch.
UEdGraphPin* Pin(UEdGraphNode* Item, const TCHAR* Name)
{
    auto* Found = Item->FindPin(FName(Name));
    checkf(Found, TEXT("Missing %s on %s"), Name, *Item->GetName());
    return Found;
}

// Use the normal K2 schema for pin conversions and type checks.
void Wire(UEdGraphPin* From, UEdGraphPin* To)
{
    checkf(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(From, To),
        TEXT("Cannot connect %s.%s to %s.%s"), *From->GetOwningNode()->GetName(), *From->PinName.ToString(),
        *To->GetOwningNode()->GetName(), *To->PinName.ToString());
}

// Connect to a named input pin.
void Wire(UEdGraphPin* From, UEdGraphNode* To, const TCHAR* Name) { Wire(From, Pin(To, Name)); }

// Add a known UE4.27 function call and optionally connect its execution pin.
UK2Node_CallFunction* Call(UEdGraph* Graph, UClass* Owner, const TCHAR* Name, UEdGraphPin* Exec = nullptr)
{
    auto* Function = Owner->FindFunctionByName(FName(Name));
    checkf(Function, TEXT("Missing %s.%s"), *Owner->GetName(), Name);
    auto* Item = Node<UK2Node_CallFunction>(Graph);
    Item->SetFromFunction(Function);
    Item->AllocateDefaultPins();
    if (Exec) Wire(Exec, Item, TEXT("execute"));
    return Item;
}

// Get an actor self reference for Blueprint world context or timers.
UEdGraphPin* Self(UEdGraph* Graph)
{
    auto* Item = Node<UK2Node_Self>(Graph);
    Item->AllocateDefaultPins();
    return Pin(Item, TEXT("self"));
}

// Build the pin type for a member, argument, or array.
FEdGraphPinType Type(FName Category, UClass* Class = nullptr, bool Array = false)
{
    FEdGraphPinType Result;
    Result.PinCategory = Category;
    Result.PinSubCategoryObject = Class;
    if (Array) Result.ContainerType = EPinContainerType::Array;
    return Result;
}

// Read a Blueprint member or an actual reflected engine field.
UEdGraphPin* Get(UEdGraph* Graph, const TCHAR* Name, UClass* Owner = nullptr, UEdGraphPin* Target = nullptr)
{
    auto* Item = Node<UK2Node_VariableGet>(Graph);
    if (Owner) Item->VariableReference.SetExternalMember(FName(Name), Owner);
    else Item->VariableReference.SetSelfMember(FName(Name));
    Item->AllocateDefaultPins();
    if (Target) Wire(Target, Item, TEXT("self"));
    return Pin(Item, Name);
}

// Assign a member and return the next execution pin.
UEdGraphPin* Set(UEdGraph* Graph, UEdGraphPin* Exec, const TCHAR* Name, UEdGraphPin* Value)
{
    auto* Item = Node<UK2Node_VariableSet>(Graph);
    Item->VariableReference.SetSelfMember(FName(Name));
    Item->AllocateDefaultPins();
    Wire(Exec, Item, TEXT("execute"));
    Wire(Value, Item, Name);
    return Pin(Item, TEXT("then"));
}

// Use a pure dynamic cast for the stock panel and image objects.
UEdGraphPin* Cast(UEdGraph* Graph, UEdGraphPin* Object, UClass* Class)
{
    auto* Item = Node<UK2Node_DynamicCast>(Graph);
    Item->TargetType = Class;
    Item->SetPurity(true);
    Item->AllocateDefaultPins();
    Wire(Object, Item->GetCastSourcePin());
    return Item->GetCastResultPin();
}

// Prevent updates on a missing stock widget or a destroyed instance.
UEdGraphPin* Valid(UEdGraph* Graph, UEdGraphPin* Object)
{
    auto* Item = Call(Graph, UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
    Wire(Object, Item, TEXT("Object"));
    return Pin(Item, TEXT("ReturnValue"));
}

// Continue only when the supplied condition is true.
UEdGraphPin* If(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Condition)
{
    auto* Item = Node<UK2Node_IfThenElse>(Graph);
    Item->AllocateDefaultPins();
    Wire(Exec, Item, TEXT("execute"));
    Wire(Condition, Item, TEXT("Condition"));
    return Pin(Item, TEXT("then"));
}

// Add a binary Kismet math operation with two inputs or a literal B input.
UEdGraphPin* Math(UEdGraph* Graph, const TCHAR* Name, UEdGraphPin* A, UEdGraphPin* B = nullptr, const TCHAR* Literal = nullptr)
{
    auto* Item = Call(Graph, UKismetMathLibrary::StaticClass(), Name);
    if (A) Wire(A, Item, TEXT("A"));
    if (B) Wire(B, Item, TEXT("B"));
    if (Literal) Pin(Item, TEXT("B"))->DefaultValue = Literal;
    return Pin(Item, TEXT("ReturnValue"));
}

// Add a callable function graph to the local controller Blueprint.
UK2Node_FunctionEntry* Function(UBlueprint* Blueprint, const TCHAR* Name)
{
    auto* Graph = FBlueprintEditorUtils::CreateNewGraph(Blueprint, FName(Name), UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
    FBlueprintEditorUtils::AddFunctionGraph(Blueprint, Graph, true, static_cast<UClass*>(nullptr));
    TArray<UK2Node_FunctionEntry*> Entries;
    Graph->GetNodesOfClass(Entries);
    check(Entries.Num() == 1);
    return Entries[0];
}

// Use the stock ForEachLoop macro to iterate only the cached reticle widgets.
UK2Node_MacroInstance* ForEach(UEdGraph* Graph, UEdGraphPin* Exec, UEdGraphPin* Items)
{
    auto* Standard = LoadObject<UBlueprint>(nullptr, TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros"));
    check(Standard);
    auto** Macro = Standard->MacroGraphs.FindByPredicate([](const UEdGraph* Candidate) {
        return Candidate && Candidate->GetFName() == TEXT("ForEachLoop");
    });
    check(Macro);
    auto* Loop = Node<UK2Node_MacroInstance>(Graph);
    Loop->SetMacroGraph(*Macro);
    Loop->AllocateDefaultPins();
    Wire(Exec, Loop, TEXT("Exec"));
    Wire(Items, Loop, TEXT("Array"));
    return Loop;
}

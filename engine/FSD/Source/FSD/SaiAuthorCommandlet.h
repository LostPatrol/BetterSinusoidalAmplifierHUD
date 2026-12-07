// Author the indicator's cooked UI resources in UE4.27.
#pragma once

#include "Blueprint/UserWidget.h"
#include "Commandlets/Commandlet.h"
#include "SaiAuthorCommandlet.generated.h"

// An uncooked test substitute with the same public UMG tree as the stock widget.
UCLASS()
class USAICheckWidget : public UUserWidget
{
    GENERATED_BODY()
};

UCLASS()
class USAIAuthorCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    // Generate mode-specific local Blueprint logic and the two brush textures.
    virtual int32 Main(const FString& Params) override;
};

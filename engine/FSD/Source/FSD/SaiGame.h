#pragma once
#include "Blueprint/UserWidget.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "SaiGame.generated.h"

// Editor-only signatures. FSD supplies the real classes in Shipping.
UCLASS()
class AItem : public AActor
{
    GENERATED_BODY()
};
UCLASS()
class AMicrowaveWeapon : public AItem
{
    GENERATED_BODY()
};
UCLASS()
class UInventoryComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintPure) AItem* GetItem(uint8 Category) const { return nullptr; }
    UFUNCTION(BlueprintPure) AItem* GetEquippedItem() const { return nullptr; }
};
UCLASS()
class UMicrowaveSinusoidalChargeWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintReadOnly) float Alpha;
    UPROPERTY(BlueprintReadWrite) float MaxOpacity;
    UFUNCTION(BlueprintCallable) void BindToMicrowaveWeapon(AMicrowaveWeapon* Weapon) {}
};

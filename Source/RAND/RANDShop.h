// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IInteractable.h"
#include "RANDShop.generated.h"

class ARANDCharacter;
class ARANDCharacter_NPC;
class ARANDVehicle;
class UBoxComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
struct FRANDOffer;

UENUM(BlueprintType)
enum class ERANDShopKind : uint8 { Food, Medic, Guns, Clothes, Dealer, Workshop };

/**
 * ARANDShop — a shop he can walk into. The walls and shelves are a mesh of their own
 * (Scripts/shop_kit.py); this is the name over the door, the stock, the person at the
 * till and the price list. It stands in the middle of the floor; the door faces its -Y.
 */
UCLASS()
class RAND_API ARANDShop : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDShop();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop") ERANDShopKind Kind = ERANDShopKind::Food;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop") FString ShopName;

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override { return true; }

	/** On the pavement in front of the door. */
	FVector GetDoor() const;
	/** Where he stands to be served. */
	FVector GetTill() const;
	/** Somewhere inside to look at things. */
	FVector GetShelf(int32 Which) const;
	/** One line about it, for the map. */
	const TCHAR* GetLine() const;

	void FillList(TArray<FRANDOffer>& Out);
	/** The car of his that is standing nearest, close enough to work on. */
	ARANDVehicle* GetCarOutside() const;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Shop") TObjectPtr<UBoxComponent> Reach;
	UPROPERTY(VisibleAnywhere, Category = "Shop") TObjectPtr<UTextRenderComponent> Front;
	UPROPERTY(VisibleAnywhere, Category = "Shop") TObjectPtr<UTextRenderComponent> Side;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Stock;
	UPROPERTY() TObjectPtr<ARANDCharacter_NPC> Keeper;
	/** Which page of the workshop's list is open. */
	TSharedRef<int32> WorkPage = MakeShared<int32>(0);

	void Show(class UStaticMesh* Mesh, const FVector& At, const FRotator& Turn, const FLinearColor* Paint = nullptr);
	bool Deliver(int32 Model, const FLinearColor& Paint, FString& Said);
};

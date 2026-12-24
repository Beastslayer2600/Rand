// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IInteractable.h"
#include "RANDGuns.h"
#include "RANDGunDisplay.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

/**
 * ARANDGunDisplay — one gun, laid out to be picked up. On the dealer's table it costs
 * money; on the wall of a house he owns, whatever he has had before hangs there and is his to take.
 */
UCLASS()
class RAND_API ARANDGunDisplay : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDGunDisplay();
	virtual void Tick(float DeltaSeconds) override;

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun") ERANDGun Gun = ERANDGun::Pistol;
	/** The property whose wall this is. Empty for the dealer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun") FString HouseName;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Reach;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	bool IsWall() const { return !HouseName.IsEmpty(); }
};

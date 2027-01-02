// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IInteractable.h"
#include "RANDStation.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
struct FRANDOffer;

/**
 * ARANDStation: a way down to the fast train. E shows where it goes and what that costs; a car of
 * his that stands close by can come along on the wagon behind. The front is its -Y.
 */
UCLASS()
class RAND_API ARANDStation : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDStation();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station") FString StationName;

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override { return true; }

	void FillList(TArray<FRANDOffer>& Out);
	/** Where somebody stands who has just come up the stairs. */
	FVector GetStep() const;
	/** He gets out there, with his car at the kerb if it came along. */
	bool Travel(ARANDStation* To, bool bWithCar);

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Station") TObjectPtr<UBoxComponent> Reach;
	UPROPERTY(VisibleAnywhere, Category = "Station") TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, Category = "Station") TObjectPtr<UTextRenderComponent> Sign;

	class ARANDVehicle* GetCarBeside() const;
};

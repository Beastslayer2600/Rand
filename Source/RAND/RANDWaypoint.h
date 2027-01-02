// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IInteractable.h"
#include "RANDWaypoint.generated.h"

class UStaticMeshComponent;

/**
 * ARANDWaypoint — somewhere to be. A shaft of light you can see down the street;
 * it is reached by driving or walking into it or, with a prompt set, by getting
 * out and pressing E.
 */
UCLASS()
class RAND_API ARANDWaypoint : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDWaypoint();

	/** At a named TargetPoint, or in front of the player when the map has none. */
	static ARANDWaypoint* Place(const UObject* WorldContext, FName Where, const FString& Prompt, const FLinearColor& Color);

	/** The same, exactly there. */
	static ARANDWaypoint* PlaceAt(const UObject* WorldContext, FTransform At, const FString& Prompt, const FLinearColor& Color);

	DECLARE_MULTICAST_DELEGATE(FOnReached);
	FOnReached OnReached;

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override;

	/** On foot or in a car, close enough to count. */
	float Radius = 650.0f;

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Beam;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Parcel;
	FString PromptText;
	bool bReached = false;
	void Reach();
};

// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RANDLampLights.generated.h"

class UPointLightComponent;

/**
 * ARANDLampLights - the light of a few thousand street lamps for the price of two dozen: real
 * lights that go along with whoever looks, each to a lamp near him, and change lamps where it
 * is too far off to see. make_marshalltown.py tells it where the lamps are.
 */
UCLASS()
class RAND_API ARANDLampLights : public AActor
{
	GENERATED_BODY()

public:
	ARANDLampLights();

	/** Where the light of every lamp comes from. */
	UFUNCTION(BlueprintCallable, Category = "Light")
	void SetHeads(const TArray<FVector>& Where) { Heads = Where; }

	int32 NumHeads() const { return Heads.Num(); }
	/** How many are burning at the moment. */
	int32 NumLit() const;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY() TArray<FVector> Heads;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> Lights;
	/** Which lamp each light is at. */
	TArray<int32> At;
	/** The lamps in every square of the map. */
	TMap<FIntPoint, TArray<int32>> Squares;
};

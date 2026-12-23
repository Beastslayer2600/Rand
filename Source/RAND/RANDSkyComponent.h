// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDSkyComponent.generated.h"

class ADirectionalLight;
class ASkyLight;
class UMaterialParameterCollection;

/**
 * URANDSkyComponent — walks the sun across the north side of the sky with the game
 * clock, swaps it for a moon at night, and lights the streets and windows, unless
 * Eskom has other plans.
 */
UCLASS(ClassGroup = "RAND")
class RAND_API URANDSkyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDSkyComponent();
	static URANDSkyComponent* Get(const UObject* WorldContext);

	/** 0 by day, 1 once it is properly dark. */
	float GetNight() const { return Night; }

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	TWeakObjectPtr<ADirectionalLight> Sun;
	TWeakObjectPtr<ASkyLight> Dome;
	UPROPERTY() TObjectPtr<UMaterialParameterCollection> City;
	TArray<TWeakObjectPtr<AActor>> StreetLights;
	float Night = 0.0f;
	bool bLightsOn = true;
};

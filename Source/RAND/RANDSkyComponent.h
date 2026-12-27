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
	/** 0 dry, 1 pouring. Nothing under a roof. */
	float GetRain() const { return Rain; }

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

	/** Where the weather has got to: it comes over the ridge, it does not switch on. */
	float Cloud = 0.3f, Wet = 0.0f, Rain = 0.0f, Fall = 0.0f, Gloom = 0.0f, Haze = 0.02f;
	bool bFirst = true;
	double NextBolt = 0.0;
	TWeakObjectPtr<class APostProcessVolume> Grade;
	TWeakObjectPtr<class AExponentialHeightFog> Fog;
	TWeakObjectPtr<class USkyAtmosphereComponent> Atmosphere;
	UPROPERTY() TObjectPtr<AActor> Vault;      // the clouds
	UPROPERTY() TObjectPtr<AActor> Curtain;    // the rain round the camera
	FTimerHandle BoltTimer;
	void FollowWeather(float DeltaTime);
	/** The light of the hour: bleached at noon, gold at five, sodium at night. */
	void GradeHour(float Hour);
	void Bolt();
};

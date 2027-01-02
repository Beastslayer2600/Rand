// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDWeatherComponent.generated.h"

class AExponentialHeightFog;
class APostProcessVolume;

/** Weather states, from clear skies to a full Highveld thunderstorm. */
UENUM(BlueprintType)
enum class EWeatherState : uint8
{
	Clear		UMETA(DisplayName = "Clear"),
	Overcast	UMETA(DisplayName = "Overcast"),
	LightRain	UMETA(DisplayName = "Light Rain"),
	HeavyRain	UMETA(DisplayName = "Heavy Rain"),
	Thunderstorm	UMETA(DisplayName = "Thunderstorm"),
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnWeatherChanged, EWeatherState, OldState, EWeatherState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLoadSheddingChanged, int32, EskomStage);

/**
 * URANDWeatherComponent — lives on ARANDGameMode. Models Johannesburg's summer
 * afternoon thunderstorms and Eskom load shedding off the game clock.
 *
 * Weather: every game hour between 14:00 and 17:00 there's a 40% chance a storm
 * rolls in (-> Thunderstorm); otherwise the weather eases one step toward Clear.
 * URANDSkyComponent shows it: clouds, rain, wet streets, lightning.
 *
 * Load shedding: once per game day an Eskom stage (0-8) is rolled. The stage says
 * how many two-hour blocks of the day the district is off; the next one is
 * announced by SMS an hour ahead. While it is off URANDSkyComponent keeps street
 * lights and windows dark, and the police lose the cameras (UWantedComponent).
 */
UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API URANDWeatherComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDWeatherComponent();

	// --- Weather ------------------------------------------------------------

	UFUNCTION(BlueprintPure, Category = "Weather")
	EWeatherState GetWeather() const { return CurrentWeather; }

	UFUNCTION(BlueprintCallable, Category = "Weather")
	void SetWeather(EWeatherState NewState);

	/** 0.0-1.0 chance of a storm per hour during the afternoon window. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AfternoonStormChance = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather", meta = (ClampMin = "0", ClampMax = "23"))
	int32 StormWindowStartHour = 14;

	/** Exclusive end hour of the storm window. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather", meta = (ClampMin = "0", ClampMax = "24"))
	int32 StormWindowEndHour = 17;

	UPROPERTY(BlueprintAssignable, Category = "Weather")
	FOnWeatherChanged OnWeatherChanged;

	// --- Load shedding ------------------------------------------------------

	UFUNCTION(BlueprintPure, Category = "Weather|LoadShedding")
	int32 GetEskomStage() const { return EskomStage; }

	UFUNCTION(BlueprintCallable, Category = "Weather|LoadShedding")
	void SetEskomStage(int32 NewStage);

	UFUNCTION(BlueprintPure, Category = "Weather|LoadShedding")
	bool IsLoadShedding() const { return bPowerOut; }

	/** Whether the district is due to be off at this hour. */
	bool IsOutageAt(int32 Day, int32 Hour) const;

	/** For the story: 0 keeps it off, 1 keeps it on, INDEX_NONE gives it back to the timetable. */
	void HoldPower(int32 How);

	UPROPERTY(BlueprintAssignable, Category = "Weather|LoadShedding")
	FOnLoadSheddingChanged OnLoadSheddingChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	EWeatherState CurrentWeather = EWeatherState::Clear;
	int32 EskomStage = 0;
	bool bPowerOut = false;
	int32 Held = INDEX_NONE;

	UFUNCTION()
	void HandleHourPassed(int32 Day, int32 Hour);

	/** The clock can also jump, as when a game is loaded. */
	UFUNCTION()
	void HandleMinutePassed(int32 Day, int32 Hour, int32 Minute);

	int32 PowerHour = 0;

	void UpdatePower(int32 Day, int32 Hour);

	/** One step toward Clear (Thunderstorm -> ... -> Clear). */
	static EWeatherState DecayedState(EWeatherState State);
};

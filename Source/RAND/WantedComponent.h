// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WantedComponent.generated.h"

/**
 * The three law-enforcement agencies that track André's heat in RAND.
 *
 * SAPS  — South African Police Service. Street-level, first to respond.
 * Hawks — Directorate for Priority Crime Investigation. White-collar / organised crime.
 * Rivals— Rival criminal factions. Not law enforcement, but they run their own heat.
 */
UENUM(BlueprintType)
enum class EAgency : uint8
{
	SAPS	UMETA(DisplayName = "SAPS"),
	Hawks	UMETA(DisplayName = "Hawks"),
	Rivals	UMETA(DisplayName = "Rivals"),
};

/**
 * Five heat levels, identical across all agencies. The names map to the GDD
 * language; values are used for threshold comparisons in AI and event triggers.
 *
 *  0  None     — off the radar.
 *  1  Noticed  — witnesses, CCTV pings; no active pursuit yet.
 *  2  Wanted   — active patrol response dispatched.
 *  3  Manhunt  — roadblocks, helicopters; agencies coordinate.
 *  4  Burned   — shoot-on-sight; diplomatic contacts exhausted.
 */
UENUM(BlueprintType)
enum class EHeatLevel : uint8
{
	None		= 0 UMETA(DisplayName = "None"),
	Noticed		= 1 UMETA(DisplayName = "Noticed"),
	Wanted		= 2 UMETA(DisplayName = "Wanted"),
	Manhunt		= 3 UMETA(DisplayName = "Manhunt"),
	Burned		= 4 UMETA(DisplayName = "Burned"),
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnHeatChanged,
	EAgency, Agency, EHeatLevel, OldLevel, EHeatLevel, NewLevel);

/**
 * UWantedComponent — data layer for André's criminal notoriety.
 *
 * Tracks a raw float heat value (0–100) per agency, which decays over time
 * when André stays out of sight. The float is bucketed into EHeatLevel for
 * game logic and HUD use. No AI response is wired here; AI modules subscribe
 * to OnHeatChanged when they are ready.
 *
 * Designer-facing:
 *   AddHeat(Agency, Amount)  — called by mission scripts, AI witnesses, etc.
 *   SetHeat(Agency, Amount)  — direct set for scripted events / cheats.
 *   ClearHeat(Agency)        — immediately zero out one agency.
 *   ClearAllHeat()           — full amnesty.
 */
UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API UWantedComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWantedComponent();

	// --- Configuration ------------------------------------------------------

	/** Rate at which raw heat falls per second (per agency) when decaying. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heat|Decay")
	float HeatDecayRate = 5.0f;

	/**
	 * Seconds the player must remain out of sight before decay begins.
	 * Resets each time AddHeat is called.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heat|Decay")
	float DecayCooldown = 10.0f;

	/** Paper heat fades by the game hour, not the second: 1 game hour is a real minute. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heat|Decay")
	float HawksDecayPerGameHour = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heat|Decay")
	float RivalsDecayPerGameHour = 2.5f;

	// --- The chase ----------------------------------------------------------

	/** The police are after him: they have him in sight, or are looking for him. */
	bool IsChased() const { return GetHeatLevel(EAgency::SAPS) >= EHeatLevel::Wanted; }
	/** Somebody has eyes on him now, and has told the rest. */
	bool IsSeen() const { return IsHunted() && HiddenFor <= 0.0f; }
	/** The first of them is near. Until then there is nobody to hide from, and people ring in with where he is going. */
	bool IsHunted() const { return IsChased() && bHunted; }
	/** They have been where he was reported for a while and he is not there: from now on they have to use their own eyes. */
	void SetHunted();
	/** An officer has eyes on him, here. */
	void Spotted(const FVector& Where);
	/** How long he has been out of sight, and how long it takes: they give up after that. */
	float GetHiddenFor() const { return HiddenFor; }
	float GetHideNeeded() const;
	FVector GetLastKnown() const { return LastKnown; }
	/** Which way he was going there, and how fast. */
	FVector GetLastWay() const { return LastWay; }
	/** They look within this of where he was last seen. */
	float GetSearchRadius() const;
	/** How far an officer on foot can make him out. Shorter with the street lights off. */
	float SightRange() const;
	/** Is he still in the suit, or the car, that was called in? */
	bool FitsDescription() const;
	/** They gave up a while ago, but they have not forgotten what he looked like. */
	bool IsRemembered() const;
	/** "White bakkie", or "Man in a navy suit". */
	FString Describe() const;

	/** Fired when they lose him for good. */
	DECLARE_MULTICAST_DELEGATE(FOnEscaped);
	FOnEscaped OnEscaped;
	/** And when somebody rings in about the car that has just raced past. */
	FOnEscaped OnCaller;
	/** Slower than this nobody looks up, km/h. */
	static constexpr float RacingKmh = 70.0f;

	// --- Mutation -----------------------------------------------------------

	/** Increase raw heat for an agency (clamped 0–100). Resets the decay timer. */
	UFUNCTION(BlueprintCallable, Category = "Heat")
	void AddHeat(EAgency Agency, float Amount);

	/** Directly set raw heat for an agency (clamped 0–100). */
	UFUNCTION(BlueprintCallable, Category = "Heat")
	void SetHeat(EAgency Agency, float Amount);

	/** Zero out a single agency's heat immediately. */
	UFUNCTION(BlueprintCallable, Category = "Heat")
	void ClearHeat(EAgency Agency);

	/** Zero out all agencies' heat immediately. */
	UFUNCTION(BlueprintCallable, Category = "Heat")
	void ClearAllHeat();

	// --- Queries ------------------------------------------------------------

	UFUNCTION(BlueprintPure, Category = "Heat")
	float GetRawHeat(EAgency Agency) const;

	UFUNCTION(BlueprintPure, Category = "Heat")
	EHeatLevel GetHeatLevel(EAgency Agency) const;

	/** Highest heat level across all agencies — useful for global response logic. */
	UFUNCTION(BlueprintPure, Category = "Heat")
	EHeatLevel GetPeakHeatLevel() const;

	// --- Delegates ----------------------------------------------------------

	/** Fired when an agency's bucketed EHeatLevel changes (not on every raw float tick). */
	UPROPERTY(BlueprintAssignable, Category = "Heat")
	FOnHeatChanged OnHeatChanged;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	static constexpr int32 AgencyCount = 3;

	float RawHeat[AgencyCount]     = {};
	float DecayTimer[AgencyCount]  = {};

	float HiddenFor = 0.0f;
	bool bHunted = false;
	double LastSpotted = -1000.0, RememberUntil = -1000.0, ChaseSince = -1000.0;
	FVector LastKnown = FVector::ZeroVector, LastWay = FVector::ZeroVector;
	/** Seconds he has been racing about in the car they are looking for. */
	float Racing = 0.0f;
	/** What was called in. A suit is only known from people who saw him on foot. */
	struct FLook { int32 Outfit = INDEX_NONE; TWeakObjectPtr<const AActor> Car; int32 Model = INDEX_NONE; FLinearColor Paint = FLinearColor::Black; };
	FLook Look;
	void CallIn();
	/** Somebody has just said where he is and what he looks like, before anybody is told that they want him. */
	void Report();
	void TickChase(float DeltaTime);
	/** Where he is now becomes where he was last known to be. */
	void Place();
	bool SomebodyWatches() const;

	/** Converts a raw 0–100 float to the appropriate EHeatLevel bucket. */
	static EHeatLevel BucketHeat(float Raw);

	/**
	 * Applies a raw heat change to one agency, fires OnHeatChanged if the
	 * bucketed level transitions, and resets the decay cooldown when heat rises.
	 */
	void ApplyHeat(EAgency Agency, float NewRaw, bool bResetCooldown);

	static int32 AgencyIndex(EAgency Agency) { return static_cast<int32>(Agency); }
};

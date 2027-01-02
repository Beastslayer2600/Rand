// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDEmpire.generated.h"

class ARANDCharacter;
class ARANDCharacter_NPC;
class ARANDWaypoint;
struct FRANDOffer;
struct FRANDPlace;
enum class ERANDArea : uint8;

/** Who holds what, as the save keeps it. */
USTRUCT()
struct FRANDEmpireState
{
	GENERATED_BODY()

	/** For each territory: -1 nobody, 0 him, 1 and up a crew. Empty in saves from before there was a war. */
	UPROPERTY() TArray<int32> Owner;
	UPROPERTY() TArray<int32> Men;
	/** Steel doors and lookouts, 0 to 3. */
	UPROPERTY() TArray<int32> Walls;
	/** For each crew, the day until which they leave him alone. */
	UPROPERTY() TArray<int32> Truce;
	/** Who is on the way to take something from him, where, with how many, and at which hour (day * 24 + hour). */
	UPROPERTY() int32 RaidOn = -1;
	UPROPERTY() int32 RaidBy = 0;
	UPROPERTY() int32 RaidMen = 0;
	UPROPERTY() int32 RaidAt = 0;
	UPROPERTY() int32 Rank = 0;
	/** The last morning that was paid out. */
	UPROPERTY() int32 PaidDay = 0;
	UPROPERTY() bool bToldPlot = false;
};

/**
 * URANDEmpire - the city as something to be won. Nine territories, three crews and him. Every one
 * has a corner where whoever holds it stands. He challenges them there and fights; what he takes
 * pays him every morning and has to be held with men he hires. The crews grow, fight each other
 * and come for what is his: he can stand there himself or leave it to his men.
 */
UCLASS()
class RAND_API URANDEmpire : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDEmpire();
	static URANDEmpire* Get(const UObject* WorldContext);

	static constexpr int32 Num = 9;
	static constexpr int32 MostMen = 24;
	static constexpr float ManPrice = 6000.0f;
	static constexpr float Wage = 350.0f;

	static const TCHAR* CrewName(int32 Owner);
	static FString NameOf(int32 Turf);
	/** What it pays a day, before wages. */
	static float IncomeOf(int32 Turf);
	static float WallPrice(int32 Level) { return 30000.0f * (Level + 1); }
	static float TrucePrice(int32 Turfs) { return 20000.0f + 15000.0f * Turfs; }

	const FRANDEmpireState& GetState() const { return State; }
	void Load(const FRANDEmpireState& In);
	int32 CountOf(int32 Owner) const;
	/** A day's income less a day's wages. */
	float GetDailyProfit() const;
	FVector GetCorner(int32 Turf) const { return Corners.IsValidIndex(Turf) ? Corners[Turf] : FVector::ZeroVector; }
	void AddPlaces(TArray<FRANDPlace>& Out) const;

	/** The book: the whole city on one page, and a page for each territory. */
	void OpenBook();

	bool Hire(int32 Turf, FString& Said);
	bool Fortify(int32 Turf, FString& Said);
	bool BuyTruce(int32 Crew, FString& Said);
	/** He has walked up to them and said so. */
	void Challenge(int32 Turf);
	/** One morning. */
	void NewDay(int32 Day);
	/** They come for it at this hour. */
	void StartRaid(int32 Turf, int32 Crew, int32 Strength, int32 AtHour);
	/** Nobody stands there but the men: who wins. */
	void SettleRaid();

	bool IsFighting() const { return Fight != EFight::None; }
	int32 CountFoes() const;
	const TArray<TWeakObjectPtr<ARANDCharacter_NPC>>& GetFoes() const { return Foes; }

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	enum class EFight : uint8 { None, Taking, Holding };
	FRANDEmpireState State;
	TArray<FVector> Corners;
	EFight Fight = EFight::None;
	int32 FightAt = INDEX_NONE;
	float Away = 0.0f, NextHelp = 0.0f, NextWave = 0.0f;
	/** Attackers still round the corner. */
	int32 ToCome = 0;
	/** The corner whose people stand there now. */
	int32 Near = INDEX_NONE;
	TArray<TWeakObjectPtr<ARANDCharacter_NPC>> Standing, Foes;
	UPROPERTY() TObjectPtr<ARANDWaypoint> Flag;
	TSharedPtr<int32> Page;

	void Begin();
	void FindCorners();
	int32 Hours() const;
	ARANDCharacter* Him() const;
	void StandThere(int32 Turf);
	void SendThemHome();
	void SpawnFoes(int32 Count, const FVector& At, float Ring, bool bHunt);
	void TickFight(float DeltaTime);
	void Won();
	void Lost(const TCHAR* Why);
	void Take(int32 Turf);
	void CheckRank();
	void Fill(TArray<FRANDOffer>& Out);
	void Text(const FString& Words) const;
	UFUNCTION() void HandleHourPassed(int32 Day, int32 Hour);
};

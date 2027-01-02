// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "RANDPlaytest.generated.h"

/**
 * URANDPlaytest — a bot that plays the game with real key presses and reports what
 * worked. Off unless the game is started with -RANDPlaytest:
 *
 *   -RANDPlaytest          drive, shoot, then play the whole campaign to an ending
 *   -RANDPlaytest=clean    same, refusing every bribe
 *   -RANDPlaytest=resume   press Continue on the title and check the last save comes back
 *   -RANDPlaytest=drive    crash lab: acceleration, braking, cornering
 *   -RANDPlaytest=walls    crash lab: full-width and offset barriers from 8 to 100 km/h
 *   -RANDPlaytest=hits     crash lab: a pole, another car, a pedestrian, then repair
 *   -RANDPlaytest=traffic head on into a coupe and a minibus that are being driven
 *   -RANDPlaytest=audit    saves, endings, resting and sprinting done in the wrong order
 *   -RANDPlaytest=caught   arrested and beaten down in a chase, late twice for the tender box, talking while wanted
 *   -RANDPlaytest=soak     five minutes of traffic, with wrecks left in the road
 *   -RANDPlaytest=jobs     play every side job, then check load shedding
 *   -RANDPlaytest=sound    write every sound to Saved/Playtest/sound.wav
 *   -RANDPlaytest=people   lines up everyone who can turn up and photographs them (with -RANDShots)
 *   -RANDPlaytest=guns     buys, fires, reloads, changes and saves every gun, buys the house, and shoots a drill on its range
 *   -RANDPlaytest=gunlook  photographs him holding each gun (with -RANDShots)
 *   -RANDPlaytest=shootout people who shoot back: how fast, how well, and when they stop;
 *                          shootout2 is the police, men on the street, and shooting at his car
 *   -RANDPlaytest=turf     walks into the yard behind the rank, is warned, stays, takes the bag
 *   -RANDPlaytest=shootlook photographs the gunmen and the yard (with -RANDShots)
 *   -RANDPlaytest=map      routes, left and right, waypoints, fast travel
 *   -RANDPlaytest=mapwalk  a man who knows nothing but the directions
 *   -RANDPlaytest=maplook  photographs the map, small and large (with -RANDShots)
 *   -RANDPlaytest=city     the ground plan, crowd and traffic at every end of town, and what people do with their day
 *   -RANDPlaytest=shops    buys something in every shop
 *   -RANDPlaytest=home     the gate, the safe garden, the garage, the additions, a house of his own, and all of it saved
 *   -RANDPlaytest=cars     drives every kind of car
 *   -RANDPlaytest=chase    the police in cars: how soon, how well they drive, how he loses them, a closed street, an arrest
 *   -RANDPlaytest=newlook  photographs the lot (with -RANDShots; -RANDOnly=shop for a part of it)
 *   -RANDPlaytest=house    photographs the estate, room by room (with -RANDShots, and -RANDHour=20 for after dark)
 *   -RANDPlaytest=look     screenshots of the street and buildings (with -RANDShots), for -RANDHour=19 and the like
 *   -RANDPlaytest=flow     plays the story like a person: walks and drives with the keys, reads at reading speed,
 *                          and logs where the time went, step by step ("FLOW |" lines). About 15 minutes of game.
 *                          flowfoot never takes the car, flowclean refuses every bribe
 *   -RANDShots             also save a screenshot at each step
 *
 * Results are logged as "PLAYTEST PASS/FAIL ..." and the game exits when done.
 */
UCLASS()
class RAND_API URANDPlaytest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(URANDPlaytest, STATGROUP_Tickables); }
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	int32 Step = 0;
	float StepTime = 0.0f;
	float Total = 0.0f;
	float NextTap = 0.0f;
	int32 Fails = 0;
	int32 Shot = 0;
	bool bEntered = false;
	FVector Mark = FVector::ZeroVector;
	float MarkValue = 0.0f;
	FName LastMission;
	TWeakObjectPtr<class ARANDVehicle> Car;

	void Key(const FKey& InKey, bool bDown);
	void Tap(const FKey& InKey);
	void Next();
	void ChooseMode();
	void Check(bool bOk, const FString& What);
	void Snap(const FString& Name);
	void PlayCampaign();
	void CrashLab();
	void TrafficLab();
	void SideJobLab();
	void AuditLab();
	void CaughtLab();
	void GunLab();
	void GunLook();
	void HouseLook();
	void Shootout();
	void TurfLab();
	void ShootLook();
	void MapLab();
	void MapLook();
	// RANDPlaytestCity.cpp
	void CityLab();
	void ShopLab();
	void HomeLab();
	void CarsLab();
	// RANDPlaytestChase.cpp
	void ChaseLab();
	void TownsLab();
	void ThrownLab();
	void VeldLab();
	void TuneLab();
	void DaysLab();
	void AgainLab();
	void WorldLab();
	int32 LabHits = 0;
	void NewLook();
	void PeopleLab();
	void SoakLab();
	double SoakMark = 0.0;
	FString LastQuestion;
	int32 Pick = 0;
	float AskedAt = 0.0f;
	int32 SideJobs = 0;
	TWeakObjectPtr<AActor> LastSide;

	int32 Lab = 0;
	float LabTime = 0.0f, LabSpeed = 0.0f, LabPeak = 0.0f, LabDelta = 0.0f;
	int32 LabMag = 0, LabLoose = 0;
	float LabWorst = 0.0f, LabWorstDelta = 0.0f;
	bool bLabHit = false;
	FTransform LabStart;
	/** What the skid pad reads off the car. Degrees; positive is to the right. */
	struct FSkid { float YawRate = 0.0f, Heading = 0.0f, Slip = 0.0f, WorstSlip = 0.0f, Side = 0.0f, WorstScreech = 0.0f, NextLine = 0.0f; };
	FSkid Skid;
	TWeakObjectPtr<AActor> LabProp, LabCamera;
	bool bLabFresh = true;
	bool IsMode(const TCHAR* Name) const;

	// RANDPlaytestFlow.cpp
	struct FFlow
	{
		FString Mission, Objective, WrongWho;
		float Seconds = 0.0f, Walk = 0.0f, Drive = 0.0f, Talk = 0.0f, Phone = 0.0f, Flee = 0.0f, Nothing = 0.0f, Held = 0.0f, Down = 0.0f, Hurt = 0.0f, Unread = 0.0f, WrongPrompt = 0.0f, Far = 0.0f;
		int32 Messages = 0, Offers = 0, Arrests = 0, Stuck = 0;
	};
	FFlow Flow, FlowSum;
	TSet<FKey> KeysDown;
	TArray<FVector2D> Route;
	TArray<FVector> Way;
	FVector DriveGoal = FVector::ZeroVector, PathGoal = FVector::ZeroVector, StuckFrom = FVector::ZeroVector, WedgedAt = FVector::ZeroVector, FleeTo = FVector::ZeroVector;
	float RouteAt = 0.0f, Blocked = 0.0f, Wedged = 0.0f, BackFor = 0.0f, PathAt = 0.0f, StuckAt = 0.0f, SideStep = 0.0f, ReadUntil = 0.0f, BuzzAt = 0.0f, FleeUntil = 0.0f, FlowSnapAt = 0.0f;
	float LastHealth = 100.0f, LastHeat = 0.0f, ShootAt = 0.0f;
	int32 WayAt = 0, MessagesSeen = 0, MessagesRead = 0, StuckHere = 0;
	bool bStepLeft = false, bNoCar = false, bCarWanted = false, bParked = false, bRescued = false;
	FString Reading;
	TWeakObjectPtr<const AActor> InTheWay;
	TArray<float> Arrived;
	float Creep = 0.0f, CreepUntil = -1.0f;
	void Say(const FString& What);
	void Hold(const FKey& InKey, bool bDown);
	void LetGo();
	void PlanDrive(const FVector& To);
	bool DriveTowards(const FVector& To, float Dt);
	bool WalkTowards(const FVector& To, float Near, float Dt);
	/** Runs the way a person would: to a far street corner that does not lie past any of them, and on from there. */
	void RunFromPolice(float Dt);
	void EndFlowStep(const FString& Mission, const FString& Objective);
	void PlayFlow();

	int32 SaveTest = 0;
	FName SavedMission;
	int64 Frames = 0;
	void Finish();
};

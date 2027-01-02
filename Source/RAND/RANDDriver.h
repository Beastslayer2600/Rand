// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDDriver.generated.h"

class ARANDVehicle;

/**
 * URANDDriver - somebody at the wheel of a real car who is not Andre. Finds the way along the
 * streets, holds the road, goes round what stands in front and backs out of what it has hit. It
 * only ever moves the car the way hands and feet would (ARANDVehicle::DriveBy), so it slides,
 * crumples and can be rammed like anybody else's. Where to, and why, is the subclass's business.
 */
UCLASS(Abstract)
class RAND_API URANDDriver : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDDriver();

	ARANDVehicle* GetCar() const { return Car; }
	/** Seconds it has been going nowhere when it meant to. */
	float GetStuckFor() const { return StuckFor; }
	/** What it is doing, for the log of a playtest. */
	FString Tell() const;

protected:
	UPROPERTY() TObjectPtr<ARANDVehicle> Car;
	/** How far left of the middle of the street, cm: 330 is the lane, 0 between the two. */
	float Lane = 0.0f;
	/** 1 takes a corner at what the tyres hold. */
	float Nerve = 1.0f;
	TArray<FVector2D> Path;

	/** Looks up the way again when that is due or the goal has moved. True when it did. */
	/** Moved by hand: the way from here is another one. */
	void Replan() { PathIn = 0.0f; }
	bool PlanTo(const FVector2D& Goal, float DeltaTime);
	/** The point on the way to steer for, and the speed the corners ahead allow. */
	void FollowPath(FVector2D& OutAt, float& OutSpeed) const;
	/** Pedals and wheel for that point at that speed. Quarry: the one thing it does not go round. */
	void Steer(const FVector2D& At, float Speed, float DeltaTime, const AActor* Quarry = nullptr);
	/** Five times stuck in one place. */
	virtual void GiveUp() {}

	float StuckFor = 0.0f;

private:
	FVector2D PathGoal = FVector2D(1.0e9, 1.0e9);
	float PathIn = 0.0f, LookIn = 0.0f, Aside = 0.0f, Backing = 0.0f, LastStick = 0.0f, FreeFor = 0.0f;
	int32 TimesStuck = 0;

	/** How far to the right of the way it wants to go there is room. */
	float FindWayRound(const FVector2D& Way, float Reach, const AActor* Quarry) const;
};

/**
 * URANDTrip - a car with somewhere to go: a man to be followed, a rival racing Andre to a door,
 * a van with something in it. Drives from stop to stop, waits at each as long as it says there,
 * and stands still at the last one.
 */
UCLASS()
class RAND_API URANDTrip : public URANDDriver
{
	GENERATED_BODY()

public:
	struct FStop
	{
		FVector2D At = FVector2D::ZeroVector;
		float Wait = 0.0f;
	};

	/** bHurry: down the middle and fast into corners, instead of keeping left like somebody with insurance. */
	static URANDTrip* Send(UWorld* World, int32 Model, const FLinearColor& Paint, const FTransform& From, const TArray<FStop>& InStops, float Kmh, bool bHurry = false);

	void SetPace(float Kmh, bool bHurry);
	/** Parked at the last stop. */
	bool IsThere() const { return Stop >= Stops.Num(); }
	int32 GetStop() const { return Stop; }
	bool IsWaiting() const { return WaitFor > 0.0f; }
	/** Standing in traffic, which is nobody's fault. */
	bool IsHeld() const { return HeldFor > 1.5f; }
	/** Metres of street still to go. */
	float GetLeft() const;
	/** Not going anywhere again: on its roof, wrecked, or shoved to a standstill for long enough. */
	bool IsBeaten() const { return bBeaten; }
	/** For somebody who has got out: the car stays, he is no longer in it. */
	void Abandon();

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** Past whatever it is stuck behind, a little further on its way. */
	void GetPast();

	TArray<FStop> Stops;
	int32 Stop = 0;
	float Pace = 1200.0f, WaitFor = 0.0f, OverFor = 0.0f, HeldFor = 0.0f;
	bool bBeaten = false;
};

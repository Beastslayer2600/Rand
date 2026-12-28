// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "RANDDriver.h"
#include "RANDPursuitDriver.generated.h"

class ARANDCharacter;
class ARANDCharacter_NPC;
class UWantedComponent;

/** What a police car is doing about him. */
enum class ERANDMove : uint8 { Drive, Follow, Block, Ram, Search, Stop, Leave };

/**
 * URANDPursuitDriver - two constables in a real car. Far off they come down the middle of the
 * street, between the lanes; close by they follow him, get in front of him or ram him, more of the
 * last the more he has done. When he is on foot or cannot move they stop and get out. Out of
 * sight they look for him where he was last seen, and then round about.
 *
 * How it holds the road is URANDDriver's business.
 */
UCLASS()
class RAND_API URANDPursuitDriver : public URANDDriver
{
	GENERATED_BODY()

public:
	/** A police car there, rolling, with two in it. */
	static URANDPursuitDriver* Send(UWorld* World, const FTransform& At, float Speed);
	/** One parked across the street with an officer behind it, until he has got past or has not come. */
	static URANDPursuitDriver* Stand(UWorld* World, const FTransform& At);

	/** Nothing more to do here: lights off, and gone once nobody is looking. */
	void Leave();
	/** Off the road at once. */
	void Retire();

	/** How many are sitting in it. */
	int32 GetCrew() const { return Crew; }
	ERANDMove GetMove() const { return Move; }
	bool SeesHim() const { return bSees; }
	bool IsLeaving() const { return Move == ERANDMove::Leave; }
	/** Part of a roadblock. */
	bool IsStanding() const { return StandFor > 0.0f; }
	/** Somebody of its crew is still at work, in it or near enough to him to matter. An empty car chases nobody. */
	bool IsInAction() const;

protected:
	virtual void GiveUp() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	TArray<TWeakObjectPtr<ARANDCharacter_NPC>> OnFoot;
	ERANDMove Move = ERANDMove::Drive;
	int32 Crew = 2;
	bool bSees = false, bDirect = false, bWreck = false;

	/** Where it is looking, the sighting that sent it there, and whether it is still on its way to that. */
	FVector2D SearchAt = FVector2D::ZeroVector, SearchFrom = FVector2D::ZeroVector;
	bool bHurry = false;
	/** Seconds it has been where he is said to be. */
	float NearFor = 0.0f;
	float ThinkIn = 0.0f, MoveFor = 0.0f, StillFor = 0.0f, OverFor = 0.0f, Age = 0.0f;
	/** Seconds left of standing across the street, and of waiting for the crew to come back. */
	float StandFor = 0.0f, BoardFor = 0.0f;
	int32 Inside = 0;
	bool bHePassed = false;

	void Think(ARANDCharacter& Him);
	bool CanSee(const AActor& Body, float Away) const;
	void PickMove(const UWantedComponent& Heat);
	/** The point to steer for now, and how fast to be there. */
	void Aim(const ARANDCharacter& Him, FVector2D& OutAt, float& OutSpeed) const;
	void GetOut(int32 HowMany);
	/** The crew on foot runs back to the car; Board counts them in. */
	void CallBack();
	void Board();
};

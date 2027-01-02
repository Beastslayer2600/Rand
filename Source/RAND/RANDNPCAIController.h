// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "RANDErrands.h"
#include "RANDNPCAIController.generated.h"

class UBlackboardComponent;
class UBlackboardData;
class UBehaviorTree;

UCLASS()
class RAND_API ARANDNPCAIController : public AAIController
{
	GENERATED_BODY()

public:
	/** In open country there is no navigation: there he simply walks that way. */
	virtual FPathFollowingRequestResult MoveTo(const FAIMoveRequest& Request, FNavPathSharedPtr* OutPath = nullptr) override;
	ARANDNPCAIController();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI")
	TObjectPtr<UBehaviorTree> BehaviorTreeAsset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI")
	float PatrolRadius = 2500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI")
	float GreetingRadius = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI|Idle")
	float IdleMinSeconds = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI|Idle")
	float IdleMaxSeconds = 5.0f;

	UFUNCTION(BlueprintCallable, Category = "AI")
	void NotifyCrimeWitnessed();

	/** Standing about, with time for somebody. */
	bool IsIdle() const { return State == EAIState::Idle && !bTalking; }
	/** Somebody he knows is on his way over: wait for him, and turn to him. */
	void WaitFor(ARANDCharacter_NPC* Who, float Seconds);
	/** What he is doing, for the playtest. */
	const FRANDErrand& GetErrand() const { return Errand; }
	bool IsThere() const { return bThere; }
	/** How many errands he has finished. */
	int32 GetDone() const { return Done; }

	static const FName Key_HomeLocation;
	static const FName Key_PatrolRadius;
	static const FName Key_PlayerNearby;
	static const FName Key_CrimeWitnessed;
	static const FName Key_DistanceToPlayer;

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

private:
	UPROPERTY()
	TObjectPtr<UBlackboardComponent> BlackboardComp;

	UPROPERTY()
	TObjectPtr<UBlackboardData> BlackboardAsset;

	enum class EAIState : uint8 { Idle, Patrol, Flee, Pursue };
	EAIState State = EAIState::Idle;

	bool bUsingCodeLogic = false;
	bool bGreetedCurrentApproach = false;
	bool bReactedToCrime = false;

	FVector HomeLocation = FVector::ZeroVector;
	FTimerHandle IdleTimer;
	FTimerHandle TalkTimer;
	FRANDErrand Errand;
	int32 Leg = 0, Done = 0, Waited = 0, ChatLine = 0;
	bool bThere = false, bTalking = false, bAnswer = false;
	/** How long an officer has been looking at somebody who fits what was called in. */
	float Stare = 0.0f;
	/** What the walk he is on is for: back to the car, or to look somewhere. When that changes the walk stops. */
	bool bBoarding = false, bSearching = false;
	/** Inside MoveToLocation: a goal he is standing on reports back before the call returns. */
	bool bAsking = false;
	FRotator HomeFacing = FRotator::ZeroRotator;

	void SetupBlackboard(const FVector& Home);
	void EnterIdle();
	void BeginPatrol();
	void GoToPatrolPoint();
	/** The next stretch of the way, or what he came for. */
	void NextLeg();
	void Arrive();
	void Stand(float Seconds);
	/** Turns on the spot. Null lets the legs decide again. */
	void LookAt(const FVector* Where);
	void SayToFriend();
	void HandleGunPointed();
	void UpdateProximity();
	void HandleCrimeReaction();
	void UpdateWantedPursuit();
	bool CanSeePlayer(const APawn& Self, const AActor& Player) const;
	void SetRunning(bool bRunning);

	float CrimeSeenTime = 0.0f;
	void ShowLine(const FText& Line);
};

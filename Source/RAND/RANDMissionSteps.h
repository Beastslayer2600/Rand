// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDMissionSteps.generated.h"

class ARANDCharacter_NPC;
class ARANDWaypoint;

/** One thing to do. Build them with the FRANDStep:: helpers. */
struct FRANDStep
{
	enum EKind { Talk, GoTo, PickUp, Phone, LoseHeat };
	EKind Kind = GoTo;
	FString Text;
	FName Place;
	FString Who, Line;            // Talk: what they say, '|' between lines. PickUp: Line is the prompt.
	float Seconds = 0.0f;         // GoTo: time limit, 0 = none
	FString LateText;             // what the speaker says when the time runs out
	TFunction<void()> OnStart;    // Phone: sends the question

	static FRANDStep TalkTo(const FString& Text, const FString& Who, FName Place, const FString& Line);
	static FRANDStep Go(const FString& Text, FName Place, float Seconds = 0.0f, const FString& Who = FString(), const FString& LateText = FString());
	static FRANDStep Pick(const FString& Text, FName Place, const FString& Prompt);
	static FRANDStep Ask(const FString& Text, TFunction<void()> Send);
	static FRANDStep Hide(const FString& Text);
};

/**
 * URANDMissionSteps — plays a mission as a list of steps, one after the other:
 * spawns the person or the marker, watches for it to be done, ticks the objective
 * off and moves on. The last one finishes the mission in the mission manager,
 * which is what the campaign directors listen to.
 */
UCLASS(ClassGroup = "RAND")
class RAND_API URANDMissionSteps : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDMissionSteps();
	static URANDMissionSteps* Get(const UObject* WorldContext);

	void Begin(FName MissionID, const FString& Name, TArray<FRANDStep> InSteps);

	/** One more thing to do, on the end of the running mission. */
	void Append(const FRANDStep& Step);

	/** The question of this mission's phone step has been dealt with. */
	void Answered(FName MissionID);

	/** Starts a mission after a breath, unless something else has started by then. */
	void Then(FName NextMission, float Delay = 4.0f);

	/** Drops whatever is running: a save is being loaded. */
	void Cancel();

	/** Seconds left on the clock of the current step, negative when it has none. */
	float GetTimeLeft() const { return TimeLeft; }

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	FName Mission;
	TArray<FRANDStep> Steps;
	int32 Current = INDEX_NONE;
	float TimeLeft = -1.0f;
	float StepAge = 0.0f;

	UPROPERTY() TObjectPtr<ARANDCharacter_NPC> Speaker;
	UPROPERTY() TObjectPtr<ARANDWaypoint> Point;
	FTimerHandle NextTimer;

	void StartStep();
	void FinishStep();
	void ClearProps();
	UFUNCTION() void HandleTalkEnded();
};

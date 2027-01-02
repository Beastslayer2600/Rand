// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDGuns.h"
#include "RANDMissionSteps.generated.h"

class ARANDCharacter;
class ARANDCharacter_NPC;
class ARANDWaypoint;

/** One thing said in a scene, and what he can say back. */
struct FRANDSaid
{
	struct FAnswer
	{
		const TCHAR* Words;
		/** The line it leads to, counted from 0; -1 ends it. */
		int32 Next = INDEX_NONE;
		/** Handed to the step's OnAnswer. */
		FName Id;
	};
	FString Who;                  // empty: whoever the scene is with
	FString Line;
	TArray<FAnswer> Answers;      // none: "Go on.", or the end if it is the last line
};

/** One thing to do. Build them with the FRANDStep:: helpers. */
struct FRANDStep
{
	enum EKind { Talk, GoTo, PickUp, Phone, LoseHeat, Until };
	EKind Kind = GoTo;
	FString Text;
	FName Place;
	FString Who, Line;            // Talk: what they say, '|' between lines. PickUp: Line is the prompt.
	TArray<FRANDSaid> Scene;      // Talk: instead of Line, a conversation with choices in it
	TFunction<void(FName)> OnAnswer; // Talk: which answer he gave
	float Seconds = 0.0f;         // GoTo: time limit, 0 = none
	FString LateText;             // GoTo: what Who says the first and second time the clock runs out. LoseHeat: when he is caught. '|' between
	TFunction<void()> OnStart;    // every kind, each time it starts. Phone: sends the question
	TFunction<void()> OnDone;     // every kind, once he has done it

	// Until: anything at all that is over when Done says so. Asked ten times a second.
	TFunction<bool()> Done;
	TFunction<FString()> Failed;  // why it went wrong, or nothing
	TFunction<AActor*()> Marker;  // what the gold diamond hangs over
	TFunction<FString()> Note;    // a few words under the objective that change as he goes: "82 m behind him"
	/** Where he starts again when it fails: this step, or an earlier one. */
	int32 RetryFrom = INDEX_NONE;

	static FRANDStep TalkTo(const FString& Text, const FString& Who, FName Place, const FString& Line);
	static FRANDStep Meet(const FString& Text, const FString& Who, FName Place, TArray<FRANDSaid> Scene, TFunction<void(FName)> OnAnswer = nullptr);
	static FRANDStep Go(const FString& Text, FName Place, float Seconds = 0.0f, const FString& Who = FString(), const FString& LateText = FString());
	static FRANDStep Pick(const FString& Text, FName Place, const FString& Prompt);
	static FRANDStep Ask(const FString& Text, TFunction<void()> Send);
	static FRANDStep Hide(const FString& Who, const FString& CaughtText);
	static FRANDStep Till(const FString& Text, TFunction<bool()> Done, TFunction<FString()> Failed = nullptr, TFunction<AActor*()> Marker = nullptr, TFunction<FString()> Note = nullptr);
};

/**
 * URANDMissionSteps — plays a mission as a list of steps, one after the other:
 * spawns the person or the marker, watches for it to be done, ticks the objective
 * off and moves on. The last one finishes the mission in the mission manager,
 * which is what the campaign directors listen to.
 *
 * It also owns what was put in the world for the mission (Keep, PlaceCrew) and one
 * clock that can run across several steps (StartClock). A step that fails says why,
 * clears its props and starts again a moment later; after the third time somebody
 * else sorts it out, and he is paid less for it.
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

	/** The police have him, or he is on the ground. In a chase that means he lost what he was carrying. */
	void Caught() { bCaught = true; }

	/** He let the clock run out twice, or somebody else had to finish it for him. */
	bool WasLate() const { return TimesLate > 1 || bHelped; }

	/** Being chased or against the clock: not the moment to offer him work. */
	bool IsUrgent() const;

	/** Drops whatever is running: a save is being loaded. */
	void Cancel();

	/** Seconds left on the clock of the current step or the mission, negative when there is none. */
	float GetTimeLeft() const { return Clock > 0.0f ? Clock : TimeLeft; }

	/** For playtests that are about something else: a part that has to be played is over. False when this is not one. */
	bool Pass();

	/** What the current step wants to say about how it is going. */
	FString GetNote() const { return Current != INDEX_NONE && !bRetrying ? Note : FString(); }

	FName GetMission() const { return Mission; }
	int32 GetCurrent() const { return Current; }

	// --- For the steps themselves -------------------------------------------

	/** Put there for this mission: gone when it ends, or when a step starts again. */
	void Keep(AActor* Thing);
	/** Off with it, but not while he is looking. */
	void LetGo(AActor* Thing);

	/** Men with guns and a post each. They mind strangers only once they are told to (Enrage). */
	TArray<TWeakObjectPtr<ARANDCharacter_NPC>> PlaceCrew(const FTransform& Where, TConstArrayView<FVector> Posts, TConstArrayView<ERANDGun> Guns, const TCHAR* Name, float Leash = 4500.0f, bool bMen = true);
	static int32 CountStanding(const TArray<TWeakObjectPtr<ARANDCharacter_NPC>>& Crew);

	/** A clock that runs across steps. Failed decides what happens when it is out. */
	void StartClock(float Seconds) { Clock = Seconds; bClockOut = false; }
	void StopClock() { Clock = -1.0f; bClockOut = false; }
	bool IsClockOut() const { return bClockOut; }
	/** How long this step has been going. */
	/** Played parts lost since the game was started. For playtests. */
	int32 GetLosses() const { return Losses; }
	float GetStepAge() const { return StepAge; }

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	FName Mission;
	TArray<FRANDStep> Steps;
	int32 Current = INDEX_NONE;
	float TimeLeft = -1.0f, Clock = -1.0f;
	float StepAge = 0.0f;
	int32 TimesLate = 0, TimesCaught = 0, TimesFailed = 0, Losses = 0;
	bool bCaught = false, bClockOut = false, bRetrying = false, bHelped = false;
	FString Note;

	UPROPERTY() TObjectPtr<ARANDCharacter_NPC> Speaker;
	UPROPERTY() TObjectPtr<ARANDWaypoint> Point;
	TArray<TWeakObjectPtr<AActor>> Props;
	/** What each step put there: a retry takes away what came after the step it goes back to. */
	TArray<int32> PropStep;
	FTimerHandle NextTimer, RetryTimer;

	void StartStep();
	void FinishStep();
	void StartOver();
	void Fail(const FString& Why);
	void SayPart(const FRANDStep& Step, int32 Part) const;
	void ClearProps();
	void DropCast(int32 FromStep);
	UFUNCTION() void HandleTalkEnded();
	UFUNCTION() void HandleAnswer(FName Id);
};

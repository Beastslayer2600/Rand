// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RANDPlaytest.generated.h"

/**
 * URANDPlaytest — a bot that plays the game with real key presses and reports what
 * worked. Off unless the game is started with -RANDPlaytest:
 *
 *   -RANDPlaytest          drive, shoot, then play the whole campaign to an ending
 *   -RANDPlaytest=clean    same, refusing every bribe
 *   -RANDPlaytest=resume   press Continue on the title and check the last save comes back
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
	void Check(bool bOk, const FString& What);
	void Snap(const FString& Name);
	void PlayCampaign();
	bool IsMode(const TCHAR* Name) const;

	int32 SaveTest = 0;
	FName SavedMission;
	int64 Frames = 0;
	void Finish();
};

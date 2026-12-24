// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IInteractable.h"
#include "RANDShootingRange.generated.h"

class ARANDCharacter;
class UStaticMeshComponent;
class UTextRenderComponent;

/** ARANDRangeTarget — a ringed board on a post that folds down when it is hit in a drill. Faces along its -X. */
UCLASS()
class RAND_API ARANDRangeTarget : public AActor
{
	GENERATED_BODY()

public:
	ARANDRangeTarget();
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	void Stand(bool bUp);
	bool IsUp() const { return bStanding; }
	FVector GetCentre() const;

	DECLARE_DELEGATE_TwoParams(FOnStruck, ARANDRangeTarget*, int32 /*Points*/);
	FOnStruck OnStruck;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Post;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Hinge;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> Rings;
	bool bStanding = true;
	float Fold = 0.0f;   // 0 up, 1 down
};

/**
 * ARANDShootingRange — the firing line. Shooting inside its box is nobody's business
 * but his; E at the stand starts a drill: targets come up one after another, and the
 * middle of the board is worth the most. Looks down range along +X.
 */
UCLASS()
class RAND_API ARANDShootingRange : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDShootingRange();
	virtual void Tick(float DeltaSeconds) override;

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override;

	/** Is this inside some range's box? */
	static bool Covers(const UObject* WorldContext, const FVector& Where);

	/** From the stand: how far down range, to either side, and behind it reaches. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Range") float Length = 4600.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Range") float HalfWidth = 900.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Range") float Behind = 600.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Range") int32 Lanes = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Range") float LaneWidth = 340.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Range") TArray<float> Distances = { 1000.0f, 2200.0f, 3800.0f };
	/** Free once he owns this property. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Range") FString HouseName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Range") float Fee = 1000.0f;

	bool IsRunning() const { return Left > 0 || CountIn > 0.0f; }
	int32 GetScore() const { return Score; }
	int32 GetBest() const { return Best; }
	/** As if nobody had been shooting, for a loaded game. */
	void Reset();
	void SetBest(int32 In) { Best = In; ShowBoard(); }
	const TArray<TObjectPtr<ARANDRangeTarget>>& GetTargets() const { return Targets; }

	static constexpr int32 DrillTargets = 20;

protected:
	virtual void BeginPlay() override;

private:
	void HandleStruck(ARANDRangeTarget* Target, int32 Points);
	void ShowNext();
	void Finish(bool bWalkedOff);
	void ShowBoard();
	bool IsHis() const;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Stand;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> Board;
	UPROPERTY() TArray<TObjectPtr<ARANDRangeTarget>> Targets;
	TWeakObjectPtr<ARANDRangeTarget> Current;

	int32 Left = 0, Score = 0, Downed = 0, Best = 0, LastPoints = -1, FreeHits = 0, FreePoints = 0;
	float CountIn = 0.0f, ShowFor = 0.0f, Gap = 0.0f;
	int32 ShotsAtStart = 0;
};

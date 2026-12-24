// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IInteractable.h"
#include "RANDTurf.generated.h"

class ARANDCharacter;
class ARANDCharacter_NPC;
class UStaticMeshComponent;

/**
 * ARANDTurf — ground the other rank holds with guns, and the week's takings on a table.
 *
 * They tell him to leave first. If he stays, takes a gun out or touches the money, they
 * shoot. The money is one lot a day: once it is gone the crew comes back the next
 * morning, when he is not looking, and so does the bag.
 */
UCLASS()
class RAND_API ARANDTurf : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDTurf();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turf") float Cash = 20000.0f;
	/** Closer than this on foot and they mind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turf") float Radius = 1350.0f;
	/** Where the crew stands, seen from here. The first two carry pistols, then a submachine gun, then a shotgun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turf") TArray<FVector> Posts;

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override;

	enum class EMood : uint8 { Calm, Warned, War };
	EMood GetMood() const { return Mood; }
	bool IsManned() const { return bManned; }
	int32 CountAlive() const;
	const TArray<TWeakObjectPtr<ARANDCharacter_NPC>>& GetCrew() const { return Crew; }
	/** The day he last took the money; 0 for never. */
	bool WasTold() const { return bTold; }
	void SetTold(bool bHas) { bTold = bHas; }
	int32 GetTakenDay() const { return TakenDay; }
	/** As a save left it. The crew takes its places again once he is out of sight. */
	void Reset(int32 InTakenDay, int32 InFellDay = 0);
	/** The day the last of them fell with the money still on the table; 0 once it is gone or they are back. */
	int32 GetFellDay() const { return FellDay; }

	static constexpr float WarnSeconds = 7.0f;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Bag;
	TArray<TWeakObjectPtr<ARANDCharacter_NPC>> Crew;
	EMood Mood = EMood::Calm;
	bool bManned = false, bTold = false, bGoneQuiet = false;
	int32 TakenDay = 0, FellDay = 0;
	/** The day the first of them fell, if some still stand: the gaps are filled the next morning. */
	int32 ThinDay = 0;
	double WarnedAt = 0.0, LeftAt = 0.0;

	void Man();
	void Dismiss();
	void War();
	void SetBag(bool bThere);
	ARANDCharacter_NPC* Nearest(const FVector& To) const;
	bool IsTrespassing(const ARANDCharacter& Him) const;
};

// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDCity.h"
#include "RANDLanguageTypes.h"
#include "RANDCrowd.generated.h"

class ARANDCharacter_NPC;

/**
 * URANDCrowd — the people of the rest of the city. Marshalltown has its own standing
 * crowd (ARANDNPCSpawner); everywhere else a dozen or so are kept on the pavements round
 * the player, put down where he is not looking and taken away once he has left them behind.
 * Who they are depends on the part of town. It also says so when he enters another part.
 */
UCLASS()
class RAND_API URANDCrowd : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDCrowd();
	static URANDCrowd* Get(const UObject* WorldContext);

	/** How many walk about near him, outside Marshalltown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd") int32 Wanted = 13;

	int32 Count() const;
	ERANDArea GetArea() const { return Area; }
	/** Whose streets these are: for the languages spoken and the sounds heard. */
	static EDistrict DistrictOf(ERANDArea Area);

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	TArray<TWeakObjectPtr<ARANDCharacter_NPC>> People;
	ERANDArea Area = ERANDArea::Marshalltown, Entering = ERANDArea::Marshalltown;
	float EnteringFor = 0.0f;

	bool AddOne(const FVector& Him, const FVector& Way, bool bArrived);
	/** Where he was a moment ago: streets away means he has only just arrived here. */
	FVector Was = FVector(1.0e9);
};

// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RANDVeldGrass.generated.h"

class UInstancedStaticMeshComponent;

/**
 * ARANDVeldGrass: the long grass between the towns. Twenty square kilometres of it would not fit
 * anywhere, so there is only ever what stands round the camera: every patch of ground always grows
 * the same tufts, and those left behind are put down again in front. Where it may grow is a map
 * of its own, made by Scripts/veld_plan.py.
 */
UCLASS()
class RAND_API ARANDVeldGrass : public AActor
{
	GENERATED_BODY()

public:
	ARANDVeldGrass();

	/** One bit for every square of Side centimetres, row by row from Corner. */
	UFUNCTION(BlueprintCallable, Category = "Grass")
	void SetGround(const TArray<uint8>& InBits, int32 InAcross, FVector2D InCorner, float InSide);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY() TArray<uint8> Bits;
	UPROPERTY() int32 Across = 0;
	UPROPERTY() FVector2D Corner = FVector2D::ZeroVector;
	UPROPERTY() float Side = 1000.0f;

	/** A square lawn of N by N cells round the camera, Each tufts to a cell. */
	struct FLayer { float Cell; int32 N, Each; float Small, Large; TArray<FIntPoint> Has; };
	TArray<FLayer> Layers;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Parts;

	bool Grows(const FVector2D& At) const;
	void Lay(int32 Index, const FVector2D& Middle);
};

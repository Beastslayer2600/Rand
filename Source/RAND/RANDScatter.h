// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RANDScatter.generated.h"

class UHierarchicalInstancedStaticMeshComponent;

/**
 * One mesh many times over, for the price of a few: the trees, kerbs, garden walls and street
 * furniture of the city. Filled by make_marshalltown.py. Loose things (a bin, a stall) fly
 * when a car hits them and are back in their place once nobody is about to see it.
 */
UCLASS()
class RAND_API ARANDScatter : public AActor
{
	GENERATED_BODY()

public:
	ARANDScatter();

	/** Puts them down. Cull: not drawn beyond this many centimetres (0: always). bSolid: people and cars bump into them. */
	UFUNCTION(BlueprintCallable, Category = "Scatter")
	void Fill(class UStaticMesh* Mesh, class UMaterialInterface* Skin, const TArray<FTransform>& Where, float Cull, bool bSolid, bool bShadow);

	/** The same, and each comes with numbers for its material: as many for every one of them. */
	UFUNCTION(BlueprintCallable, Category = "Scatter")
	void FillNumbered(class UStaticMesh* Mesh, const TArray<FTransform>& Where, const TArray<float>& Numbers, float Cull, bool bSolid, bool bShadow, bool bLoose);

	/** Can this one be knocked over? */
	bool IsLoose() const { return bCanFly; }
	/** A car has hit it at this speed. */
	void Knock(int32 Index, const FVector& Velocity);

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Scatter") TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Parts;
	UPROPERTY() bool bCanFly = false;

	/** What has been knocked away, to be put back. */
	struct FGone { FTransform At; TArray<float> Numbers; double Since = 0.0; };
	TArray<FGone> Gone;
};

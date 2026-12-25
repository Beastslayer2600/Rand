// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RANDScatter.generated.h"

class UHierarchicalInstancedStaticMeshComponent;

/** One mesh many times over, for the price of a few: the trees, kerbs and garden walls of the city. Filled by make_marshalltown.py. */
UCLASS()
class RAND_API ARANDScatter : public AActor
{
	GENERATED_BODY()

public:
	ARANDScatter();

	/** Puts them down. Cull: not drawn beyond this many centimetres (0: always). bSolid: people and cars bump into them. */
	UFUNCTION(BlueprintCallable, Category = "Scatter")
	void Fill(class UStaticMesh* Mesh, class UMaterialInterface* Skin, const TArray<FTransform>& Where, float Cull, bool bSolid, bool bShadow);

private:
	UPROPERTY(VisibleAnywhere, Category = "Scatter") TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Parts;
};

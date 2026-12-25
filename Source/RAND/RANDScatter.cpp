// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDScatter.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

ARANDScatter::ARANDScatter()
{
	PrimaryActorTick.bCanEverTick = false;
	Parts = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("Parts"));
	SetRootComponent(Parts);
	Parts->SetMobility(EComponentMobility::Static);
	Parts->SetGenerateOverlapEvents(false);
}

void ARANDScatter::Fill(UStaticMesh* Mesh, UMaterialInterface* Skin, const TArray<FTransform>& Where, float Cull, bool bSolid, bool bShadow)
{
	Parts->SetStaticMesh(Mesh);
	if (Skin) Parts->SetMaterial(0, Skin);
	Parts->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
	Parts->SetCanEverAffectNavigation(bSolid);
	Parts->SetCastShadow(bShadow);
	Parts->SetCullDistances(static_cast<int32>(Cull * 0.85f), static_cast<int32>(Cull));
	Parts->ClearInstances();
	Parts->AddInstances(Where, false, true);
	Parts->BuildTreeIfOutdated(false, true);
	MarkPackageDirty();
}

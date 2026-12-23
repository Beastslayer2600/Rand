// Copyright Fortitudo Studio. All Rights Reserved.

#include "InteractionComponent.h"
#include "IInteractable.h"

#include "Components/SphereComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

#include "RANDHUD.h"

UInteractionComponent::UInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f; // 10 Hz — cheap enough for proximity checks.
}

void UInteractionComponent::BeginPlay()
{
	Super::BeginPlay();

	// Build a proximity sphere attached to the owner root.
	ProximitySphere = NewObject<USphereComponent>(GetOwner(), TEXT("InteractionSphere"));
	ProximitySphere->SetSphereRadius(InteractionRadius);
	ProximitySphere->SetCollisionProfileName(TEXT("OverlapAll"));
	ProximitySphere->SetGenerateOverlapEvents(true);
	ProximitySphere->RegisterComponent();
	ProximitySphere->AttachToComponent(GetOwner()->GetRootComponent(),
		FAttachmentTransformRules::SnapToTargetNotIncludingScale);
}

void UInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AActor* Best = FindBestTarget();
	if (Best != CurrentTarget.Get())
	{
		CurrentTarget = Best;
		OnTargetChanged.Broadcast(Best);
	}
}

FText UInteractionComponent::GetPromptText() const
{
	if (AActor* Target = CurrentTarget.Get())
	{
		if (IInteractable* Interactable = Cast<IInteractable>(Target))
		{
			return IInteractable::Execute_GetInteractionPrompt(Target);
		}
	}
	return FText::GetEmpty();
}

void UInteractionComponent::TryInteract()
{
	// Mid-conversation, E moves the conversation on.
	if (ARANDHUD* HUD = ARANDHUD::Get(this))
	{
		if (HUD->AdvanceDialogue()) return;
	}

	AActor* Target = CurrentTarget.Get();
	if (!Target)
	{
		return;
	}

	if (Target->Implements<UInteractable>())
	{
		IInteractable::Execute_OnInteract(Target, GetOwner());
		// The same thing can offer something else now: a bought flat is somewhere to sleep.
		CurrentTarget = FindBestTarget();
		OnTargetChanged.Broadcast(CurrentTarget.Get());
	}
}

AActor* UInteractionComponent::FindBestTarget() const
{
	if (!ProximitySphere)
	{
		return nullptr;
	}

	TArray<AActor*> Overlapping;
	ProximitySphere->GetOverlappingActors(Overlapping);

	AActor* Best = nullptr;
	float BestDistSq = FLT_MAX;
	const FVector OwnerLoc = GetOwner()->GetActorLocation();

	for (AActor* Actor : Overlapping)
	{
		if (!Actor || Actor == GetOwner())
		{
			continue;
		}
		if (!Actor->Implements<UInteractable>())
		{
			continue;
		}
		if (!IInteractable::Execute_CanInteract(Actor, GetOwner()))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(OwnerLoc, Actor->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Actor;
		}
	}

	return Best;
}

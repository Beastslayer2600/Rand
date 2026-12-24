// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDTurf.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCombatComponent.h"
#include "RANDHUD.h"
#include "RANDNPCAIController.h"
#include "RANDPhoneWidget.h"
#include "RANDSideHustleComponent.h"
#include "RANDUIStyle.h"
#include "RANDVehicle.h"
#include "TimeComponent.h"
#include "WantedComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** Far enough that nobody sees them take their places. */
	constexpr float OutOfSight = 4200.0f;
	constexpr float GuardLeash = 4500.0f;
}

ARANDTurf::ARANDTurf()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	// A holdall, more or less.
	Bag = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bag"));
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Middle")));
	Bag->SetupAttachment(GetRootComponent());
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Round(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Round.Succeeded()) Bag->SetStaticMesh(Round.Object);
	Bag->SetRelativeScale3D(FVector(0.27f, 0.30f, 0.58f));
	Bag->SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
	Bag->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Bag->SetCollisionResponseToAllChannels(ECR_Overlap);
	Bag->SetGenerateOverlapEvents(true);
	Bag->SetMobility(EComponentMobility::Movable);
	Posts = { FVector(-520.0f, -260.0f, 0.0f), FVector(560.0f, -300.0f, 0.0f), FVector(-160.0f, 330.0f, 0.0f), FVector(330.0f, 360.0f, 0.0f) };
}

void ARANDTurf::BeginPlay()
{
	Super::BeginPlay();
	if (UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RAND/Materials/M_Flat.M_Flat")))
	{
		UMaterialInstanceDynamic* Canvas = UMaterialInstanceDynamic::Create(Flat, this);
		Canvas->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.045f, 0.05f, 0.022f));
		Bag->SetMaterial(0, Canvas);
	}
	SetBag(false);
}

void ARANDTurf::EndPlay(const EEndPlayReason::Type Reason)
{
	Dismiss();
	Super::EndPlay(Reason);
}

void ARANDTurf::SetBag(bool bThere)
{
	Bag->SetVisibility(bThere);
	Bag->SetCollisionEnabled(bThere ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

int32 ARANDTurf::CountAlive() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Crew) if (One.IsValid() && !One->GetHealthComponent()->IsDead()) ++Count;
	return Count;
}

ARANDCharacter_NPC* ARANDTurf::Nearest(const FVector& To) const
{
	ARANDCharacter_NPC* Best = nullptr;
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Crew)
	{
		if (!One.IsValid() || One->GetHealthComponent()->IsDead()) continue;
		if (!Best || FVector::DistSquared(One->GetActorLocation(), To) < FVector::DistSquared(Best->GetActorLocation(), To)) Best = One.Get();
	}
	return Best;
}

void ARANDTurf::Man()
{
	Dismiss();
	static const ERANDGun Guns[] = { ERANDGun::Pistol, ERANDGun::Pistol, ERANDGun::SMG, ERANDGun::Shotgun };
	const FTransform Here(FRotator(0.0f, GetActorRotation().Yaw, 0.0f), GetActorLocation());
	for (int32 i = 0; i < Posts.Num(); ++i)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		const FVector Spot = Here.TransformPosition(Posts[i]);
		ARANDCharacter_NPC* Man = GetWorld()->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), FVector(Spot.X, Spot.Y, 114.0f), FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f), Params);
		if (!Man) continue;
		Man->AssignLanguageFromDistrict(EDistrict::ParkStation);
		Man->SetIdentity(TEXT("Highveld man"), ENPCType::Criminal, false);
		Man->Carries = Guns[i % UE_ARRAY_COUNT(Guns)];
		Man->Leash = GuardLeash;
		if (ARANDNPCAIController* AI = Cast<ARANDNPCAIController>(Man->GetController())) AI->PatrolRadius = 260.0f;
		Crew.Add(Man);
	}
	bManned = true;
	bGoneQuiet = false;
	ThinDay = 0;
	Mood = EMood::Calm;
	SetBag(true);
}

void ARANDTurf::Dismiss()
{
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Crew) if (One.IsValid()) One->Destroy();
	Crew.Reset();
	bManned = false;
}

void ARANDTurf::Reset(int32 InTakenDay, int32 InFellDay)
{
	Dismiss();
	Mood = EMood::Calm;
	TakenDay = InTakenDay;
	FellDay = InFellDay;
	bManned = bGoneQuiet = FellDay > 0; // nobody left, and the bag where they left it
	ThinDay = 0;
	SetBag(FellDay > 0);
	// They were there when he saved, so they are there now, even if he is looking.
	if (FMath::Max(TakenDay, FellDay) <= 0) Man();
}

bool ARANDTurf::IsTrespassing(const ARANDCharacter& Him) const
{
	if (Him.GetHealthComponent()->IsDead() || FMath::Abs(Him.GetActorLocation().Z - GetActorLocation().Z) > 400.0) return false;
	if (Him.GetVehicle() && Him.GetVehicle()->GetSpeedKmh() > 12.0f) return false; // only passing
	return FVector::Dist2D(Him.GetActorLocation(), GetActorLocation()) < Radius;
}

void ARANDTurf::War()
{
	if (Mood != EMood::War)
	{
		Mood = EMood::War;
		if (ARANDCharacter_NPC* Man = Nearest(GetActorLocation())) ARANDHUD::Say(this, Man, TEXT("He was told. Shoot him!"));
	}
	LeftAt = GetWorld()->GetTimeSeconds();
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Crew) if (One.IsValid()) One->Enrage(8.0f);
}

void ARANDTurf::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	const URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
	if (!Him || !Clock) return;
	const double Now = GetWorld()->GetTimeSeconds();
	const float Dist = static_cast<float>(FVector::Dist2D(Him->GetActorLocation(), GetActorLocation()));
	const int32 Today = Clock->GetCurrentDay();

	const int32 Last = FMath::Max(TakenDay, FellDay);
	const auto MorningAfter = [&](int32 Day) { return Today > Day + 1 || (Today == Day + 1 && Clock->GetCurrentHour() >= 6); };
	const bool bDue = Last == 0 || MorningAfter(Last), bGaps = ThinDay > 0 && Mood == EMood::Calm && MorningAfter(ThinDay);
	if (Dist > OutOfSight && bDue && (!bManned || Last > 0 || bGaps))
	{
		TakenDay = TakenDay > 0 ? -1 : TakenDay; // taken once, but not lately
		FellDay = 0;
		Man();
		return;
	}
	if (!bManned) return;
	const int32 Alive = CountAlive();
	if (Alive == 0)
	{
		Mood = EMood::Calm;
		if (!bGoneQuiet)
		{
			bGoneQuiet = true;
			if (Bag->IsVisible()) FellDay = Today;
			if (Bag->IsVisible()) ARANDHUD::Notify(this, TEXT("Nobody left standing. Their money is still on the table."), RANDUI::Gold);
		}
		return;
	}

	if (ThinDay == 0 && Alive < Crew.Num()) ThinDay = Today;

	// Mike knows what is behind his own rank, and Andre only cares once he has a gun himself.
	if (!bTold && TakenDay == 0 && Dist < 7000.0f && URANDSideHustleComponent::KnowsMike(this) && Him->GetCombatComponent()->HasAny())
	{
		bTold = true;
		if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this))
		{
			Phone->ReceiveMessage(TEXT("Bra Mike"), FText::FromString(TEXT("That yard behind my rank is not mine any more. Highveld Long Distance sits there with guns and counts its money on a table. Walk wide, or walk ready.")));
		}
	}

	bool bShotAt = false;
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Crew) bShotAt |= One.IsValid() && One->IsHostile();
	const bool bIn = IsTrespassing(*Him);
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	switch (Mood)
	{
	case EMood::Calm:
		if (bShotAt) { War(); break; }
		if (!bIn || (HUD && HUD->IsInDialogue())) break;
		Mood = EMood::Warned;
		WarnedAt = LeftAt = Now;
		if (ARANDCharacter_NPC* Man = Nearest(Him->GetActorLocation()))
		{
			const FVector To = Him->GetActorLocation() - Man->GetActorLocation();
			if (AAIController* AI = Cast<AAIController>(Man->GetController())) AI->StopMovement();
			Man->SetActorRotation(FRotator(0.0f, To.Rotation().Yaw, 0.0f));
			ARANDHUD::Say(this, Man, TEXT("Hey! Members only, my friend. Turn around."));
		}
		ARANDHUD::Notify(this, TEXT("This yard belongs to the other rank. Leave, or they shoot."), RANDUI::Bad);
		break;
	case EMood::Warned:
		if (bIn) LeftAt = Now;
		if (bShotAt || (bIn && Now - WarnedAt > WarnSeconds) || (bIn && Now - WarnedAt > 1.5 && Him->GetCombatComponent()->IsArmed() && !Him->GetVehicle())) War();
		else if (Now - LeftAt > 3.0) Mood = EMood::Calm;
		break;
	case EMood::War:
		// From inside their reach, or from outside it for as long as he keeps hitting them.
		if (Dist < GuardLeash) LeftAt = Now;
		for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Crew) if (One.IsValid() && Now - One->HurtAt < 20.0) LeftAt = Now;
		if (!Him->GetHealthComponent()->IsDead() && Now - LeftAt < 5.0)
		{
			for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Crew) if (One.IsValid()) One->Enrage(8.0f);
			break;
		}
		Mood = EMood::Calm;
		for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Crew) if (One.IsValid()) One->CalmDown();
		break;
	}
}

FText ARANDTurf::GetInteractionPrompt_Implementation() const
{
	return FText::FromString(FString::Printf(TEXT("[E]  Take the bag, %s"), *ARANDHUD::Rand(Cash)));
}

bool ARANDTurf::CanInteract_Implementation(const AActor*) const { return bManned && Bag->IsVisible(); }

void ARANDTurf::OnInteract_Implementation(AActor* Interactor)
{
	ARANDCharacter* Him = Cast<ARANDCharacter>(Interactor);
	const URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
	if (!Him || !Clock || !Bag->IsVisible()) return;
	SetBag(false);
	TakenDay = Clock->GetCurrentDay();
	FellDay = 0;
	Him->GetEconomyComponent()->AddFunds(Cash, TEXT("Highveld Long Distance takings"));
	Him->GetWantedComponent()->AddHeat(EAgency::Rivals, 15.0f);
	URANDAudio::Play(this, ERANDSound::Cash);
	ARANDHUD::Notify(this, TEXT("Their week's takings. The other rank will be asking about you."), RANDUI::Gold);
	if (CountAlive() > 0) War();
}

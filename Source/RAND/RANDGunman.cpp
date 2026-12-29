// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDGunman.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDGunAnim.h"
#include "RANDHUD.h"
#include "RANDVehicle.h"
#include "HealthComponent.h"
#include "AIController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"

namespace
{
	/** A gun does less to Andre than it does in his hands: about ten a round. He is outnumbered, and has no cover button. */
	constexpr float HurtsHim = 0.35f;
	constexpr float SightRange = 5000.0f;
	const FVector EyesUp(0.0f, 0.0f, 65.0f), ChestUp(0.0f, 0.0f, 55.0f);

	/** Everybody with a gun, so that only so many of them fire at once. */
	TArray<TWeakObjectPtr<URANDGunmanComponent>>& Everyone()
	{
		static TArray<TWeakObjectPtr<URANDGunmanComponent>> List;
		return List;
	}

	/** Where to put a round: high is over a wall, low is the middle of him. In a car, the car. */
	FVector AimAt(const ARANDCharacter& Him, bool bHigh)
	{
		if (const ARANDVehicle* Car = Him.GetVehicle()) return Car->GetActorLocation() + FVector(0.0f, 0.0f, bHigh ? 95.0f : 60.0f);
		return Him.GetActorLocation() + FVector(0.0f, 0.0f, bHigh ? 64.0f : 22.0f);
	}
}

URANDGunmanComponent::URANDGunmanComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics; // it may remove cars and people: never while the physics is using them
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

URANDGunmanComponent* URANDGunmanComponent::Arm(ARANDCharacter_NPC* Who, ERANDGun InGun)
{
	if (!Who) return nullptr;
	URANDGunmanComponent* Has = Who->GetGunman();
	if (!Has)
	{
		Has = NewObject<URANDGunmanComponent>(Who, TEXT("Gunman"));
		Has->RegisterComponent();
		Everyone().Add(Has);

		auto MakePart = [Who, Has](const TCHAR* Shape, USceneComponent* Parent, FName Socket, bool bLoose)
		{
			UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Who);
			Part->SetMobility(EComponentMobility::Movable);
			if (Shape) Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Shape));
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetCastShadow(false);
			Part->SetVisibility(false);
			Part->SetupAttachment(Parent, Socket);
			if (bLoose)
			{
				Part->SetUsingAbsoluteLocation(true);
				Part->SetUsingAbsoluteRotation(true);
				Part->SetUsingAbsoluteScale(true);
			}
			Part->RegisterComponent();
			return Part;
		};
		Has->GunMesh = MakePart(nullptr, Who->GetMesh(), TEXT("HandGrip_R"), false);
		Has->GunMesh->SetCastShadow(true);
		Has->Flash = MakePart(TEXT("/Engine/BasicShapes/Sphere.Sphere"), Has->GunMesh, NAME_None, false);
		for (int32 i = 0; i < 4; ++i) Has->Tracers.Add(MakePart(TEXT("/Engine/BasicShapes/Cube.Cube"), Who->GetRootComponent(), NAME_None, true));
		if (UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RAND/Materials/M_Flat.M_Flat")))
		{
			UMaterialInstanceDynamic* Hot = UMaterialInstanceDynamic::Create(Flat, Has);
			Hot->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.55f, 0.15f));
			Hot->SetScalarParameterValue(TEXT("Glow"), 30.0f);
			Has->Flash->SetMaterial(0, Hot);
			for (UStaticMeshComponent* Part : Has->Tracers) Part->SetMaterial(0, Hot);
		}
		// Andre's own arms: the same walk, with the layer that holds a gun over it.
		if (UClass* Arms = GetDefault<ARANDCharacter>()->GetMesh()->GetAnimClass()) Who->GetMesh()->SetAnimInstanceClass(Arms);
		Who->SetGunman(Has);
	}
	Has->HideShot();
	Has->RoundsLeft = 0;
	Has->ReloadFrom = -1.0;
	Has->Gun = InGun;
	Has->Mag = RANDGuns::Info(InGun).Mag;
	Has->GunMesh->SetStaticMesh(RANDGuns::LoadMesh(InGun));
	return Has;
}

void URANDGunmanComponent::OnUnregister()
{
	Everyone().RemoveAllSwap([this](const TWeakObjectPtr<URANDGunmanComponent>& Other) { return !Other.IsValid() || Other == this; });
	Super::OnUnregister();
}

int32 URANDGunmanComponent::CountFiring(const UWorld* World)
{
	int32 Count = 0;
	for (const TWeakObjectPtr<URANDGunmanComponent>& One : Everyone()) if (One.IsValid() && One->GetWorld() == World && One->IsFiring()) ++Count;
	return Count;
}

ARANDCharacter_NPC* URANDGunmanComponent::Self() const { return Cast<ARANDCharacter_NPC>(GetOwner()); }
AAIController* URANDGunmanComponent::Brain() const { return Self() ? Cast<AAIController>(Self()->GetController()) : nullptr; }
float URANDGunmanComponent::GetSinceSaw() const { return static_cast<float>(GetWorld()->GetTimeSeconds() - LastSaw); }

float URANDGunmanComponent::GetReloadProgress() const
{
	return ReloadFrom < 0.0 ? -1.0f : FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - ReloadFrom) / (RANDGuns::Info(Gun).Reload * 1.25f), 0.0f, 1.0f);
}

/** How near he wants to be before he starts. */
float URANDGunmanComponent::Range() const
{
	switch (Gun)
	{
	case ERANDGun::SMG:     return 1700.0f;
	case ERANDGun::Shotgun: return 1000.0f;
	case ERANDGun::Rifle:   return 3400.0f;
	default:                return 2100.0f;
	}
}

bool URANDGunmanComponent::Sees(const ARANDCharacter& Him) const
{
	const FVector Eyes = GetOwner()->GetActorLocation() + EyesUp;
	if (FVector::DistSquared(Eyes, Him.GetActorLocation()) > FMath::Square(SightRange)) return false;
	FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	Solid.AddObjectTypesToQuery(ECC_Vehicle);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GunmanSight), false, GetOwner());
	Params.AddIgnoredActor(&Him); // the sphere he reaches for things with counts as solid to this kind of trace
	if (Him.GetVehicle()) Params.AddIgnoredActor(Him.GetVehicle());
	return !GetWorld()->LineTraceTestByObjectType(Eyes, AimAt(Him, true), Solid, Params) || !GetWorld()->LineTraceTestByObjectType(Eyes, AimAt(Him, false), Solid, Params);
}

bool URANDGunmanComponent::FindShot(const ARANDCharacter& Him, FVector& OutAim) const
{
	const FVector Chest = GetOwner()->GetActorLocation() + ChestUp;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(GunmanAim), true, GetOwner());
	for (const bool bHigh : { false, true })
	{
		OutAim = AimAt(Him, bHigh);
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Chest, OutAim, ECC_Pawn, Params)) return true;
		if (Hit.GetActor() == &Him || (Him.GetVehicle() && Hit.GetActor() == Him.GetVehicle())) return true;
	}
	return false;
}

/** Degrees off. The first rounds go wide, and it is hard to hit a man who runs. */
float URANDGunmanComponent::Spread(const ARANDCharacter& Him) const
{
	const float Settled = FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - SeenFrom - 0.8) / 4.0f, 0.0f, 1.0f);
	const float Speed = static_cast<float>(Him.GetVehicle() ? Him.GetVehicle()->GetVelocity().Size() : Him.GetVelocity().Size2D());
	float Off = FMath::Lerp(9.0f, 4.6f, Settled);
	Off *= 1.0f + 0.9f * FMath::Clamp((Speed - 120.0f) / 530.0f, 0.0f, 1.0f);
	if (GetOwner()->GetVelocity().Size2D() > 60.0) Off *= 1.3f;
	return Off;
}

void URANDGunmanComponent::Do(EDoing What)
{
	Doing = What;
	Since = GetWorld()->GetTimeSeconds();
	if (What == EDoing::Hide) ++Hides;
	if (What == EDoing::Stand || What == EDoing::Wait)
	{
		if (AAIController* AI = Brain()) AI->StopMovement();
	}
	if (What == EDoing::Stand)
	{
		Bursts = FMath::RandRange(2, 3);
		Patience = FMath::FRandRange(0.8, 2.4);
		LastClear = Since;
	}
	if (What == EDoing::Wait) Patience = FMath::FRandRange(0.7, 2.0);
}

void URANDGunmanComponent::Shout()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastShout < 9.0) return;
	LastShout = Now;
	static const TCHAR* const Police[] = { TEXT("Police! Drop it!"), TEXT("Gun! Take cover!"), TEXT("Armed suspect, armed suspect!"), TEXT("SAPS! On the ground!") };
	static const TCHAR* const Rivals[] = { TEXT("There he is!"), TEXT("Andre! The rank says hello!"), TEXT("Light him up!"), TEXT("You should have stayed in Pretoria!"), TEXT("Don't let him get to a car!") };
	const bool bCop = Self()->NPCType == ENPCType::Police;
	ARANDHUD::Say(this, Self(), bCop ? Police[FMath::RandHelper(UE_ARRAY_COUNT(Police))] : Rivals[FMath::RandHelper(UE_ARRAY_COUNT(Rivals))]);
}

void URANDGunmanComponent::Fight(ARANDCharacter& Him, bool bMayFire, bool bMayChase)
{
	ARANDCharacter_NPC* Me = Self();
	AAIController* AI = Brain();
	if (!Me || !AI || bDone) return;
	const double Now = GetWorld()->GetTimeSeconds();
	const FRANDGunInfo& Info = RANDGuns::Info(Gun);
	if (!bOut)
	{
		bOut = true;
		SetComponentTickEnabled(true);
		GunMesh->SetVisibility(true);
		LastSaw = -100.0;
		Do(EDoing::Close);
	}

	const bool bSee = Sees(Him);
	const float Dist = FVector::Dist(Me->GetActorLocation(), Him.GetActorLocation());
	if (bSee)
	{
		// A second to believe it, less when he has only been round the corner.
		if (Now - LastSaw > 5.0)
		{
			SeenFrom = Now;
			ReactAt = Now + FMath::FRandRange(0.8, 1.3);
			Shout();
		}
		else if (Now - LastSaw > 0.7) ReactAt = Now + FMath::FRandRange(0.35, 0.7);
		LastSaw = Now;
	}
	FVector Aim;
	const bool bShot = bSee && FindShot(Him, Aim);
	if (bShot) LastClear = Now;

	switch (Doing)
	{
	case EDoing::Close:
		if (bShot && Dist <= Range()) { Do(EDoing::Stand); break; }
		if (bSee && !bShot && Dist < 500.0f) { Step(Him); break; }
		if (!bMayChase)
		{
			// Somebody is shooting at him from further off than he will go: out of sight, then.
			if (AI->GetMoveStatus() == EPathFollowingStatus::Moving && Now - Since < 1.0) AI->StopMovement();
			if (bSee || Now - Since > 1.0) TakeCover(Him);
			break;
		}
		Me->SetRunning(true);
		if (AI->GetMoveStatus() != EPathFollowingStatus::Moving) AI->MoveToActor(&Him, 90.0f);
		break;

	case EDoing::Stand:
	case EDoing::Shift:
		if (Doing == EDoing::Shift && (AI->GetMoveStatus() != EPathFollowingStatus::Moving || Now - Since > 2.2)) { Do(EDoing::Stand); break; }
		if (RoundsLeft > 0) break;
		if (Now - LastSaw > Patience || Dist > Range() * 1.25f) { Do(EDoing::Close); break; }
		if (GetReloadProgress() >= 0.0f) break;
		if (Mag <= 0 || Bursts <= 0 || bHurt) { TakeCover(Him); break; }
		if (Now - LastClear > 0.8) { Step(Him); break; }
		if (!bMayFire || !bShot || Now < FMath::Max(NextBurst, ReactAt)) break;
		// He turns before he shoots.
		if ((Me->GetActorForwardVector() | (Him.GetActorLocation() - Me->GetActorLocation()).GetSafeNormal2D()) < 0.9) break;
		if (CountFiring(GetWorld()) >= MaxFiring)
		{
			// Somebody else has him. Find a better place meanwhile.
			if (Doing == EDoing::Stand && Now - Since > 1.5) Step(Him);
			break;
		}
		RoundsLeft = FMath::Min(Mag, Info.bAuto ? FMath::RandRange(3, 6) : Info.Pellets > 1 ? 1 : FMath::RandRange(2, 3));
		NextShot = FMath::Max(NextShot, Now);
		break;

	case EDoing::Hide:
		if (AI->GetMoveStatus() == EPathFollowingStatus::Moving && Now - Since < 4.5) break;
		Do(EDoing::Wait);
		Reload();
		break;

	case EDoing::Wait:
		if (GetReloadProgress() >= 0.0f) break;
		if (Now - Since > Patience || (bShot && Now - Since > 0.5)) Do(EDoing::Close);
		break;
	}

	// Run with the head down, shoot standing square.
	bAiming = (Doing == EDoing::Stand || Doing == EDoing::Shift) && Now - LastSaw < 3.0;
	UCharacterMovementComponent* Legs = Me->GetCharacterMovement();
	Legs->bOrientRotationToMovement = !bAiming;
	Legs->bUseControllerDesiredRotation = bAiming;
	if (bAiming) AI->SetFocus(&Him);
	else AI->ClearFocus(EAIFocusPriority::Gameplay);
}

/** A few steps to one side, still facing him. */
void URANDGunmanComponent::Step(const ARANDCharacter& Him)
{
	ARANDCharacter_NPC* Me = Self();
	AAIController* AI = Brain();
	const UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	Do(EDoing::Shift);
	if (Bursts <= 0) Bursts = 2;
	if (!Nav) return;
	const FVector To = (Him.GetActorLocation() - Me->GetActorLocation()).GetSafeNormal2D();
	const FVector Right(-To.Y, To.X, 0.0f);
	float Side = FMath::RandBool() ? 1.0f : -1.0f;
	for (int32 Try = 0; Try < 4; ++Try, Side = -Side)
	{
		FNavLocation Spot;
		const FVector Goal = Me->GetActorLocation() + Right * Side * FMath::FRandRange(220.0f, 480.0f) + To * FMath::FRandRange(-60.0f, 160.0f);
		if (!Nav->ProjectPointToNavigation(Goal, Spot, FVector(80.0f, 80.0f, 200.0f))) continue;
		Me->GetCharacterMovement()->MaxWalkSpeed = 230.0f;
		if (AI->MoveToLocation(Spot.Location, 40.0f) == EPathFollowingRequestResult::RequestSuccessful) return;
	}
}

void URANDGunmanComponent::TakeCover(const ARANDCharacter& Him)
{
	bHurt = false;
	FVector Spot;
	if (FindCover(Him, Spot))
	{
		Do(EDoing::Hide);
		Self()->SetRunning(true);
		if (Brain()->MoveToLocation(Spot, 45.0f) == EPathFollowingRequestResult::RequestSuccessful) return;
	}
	// Nothing to get behind: keep moving, then.
	if (Mag < RANDGuns::Info(Gun).Mag / 2 + 1) Reload();
	Step(Him);
}

/** The nearest place he can walk to with something solid between it and Andre. */
bool URANDGunmanComponent::FindCover(const ARANDCharacter& Him, FVector& Out) const
{
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!Nav) return false;
	const FVector Here = GetOwner()->GetActorLocation(), Threat = Him.GetActorLocation();
	FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	Solid.AddObjectTypesToQuery(ECC_Vehicle);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GunmanCover), false, GetOwner());
	Params.AddIgnoredActor(&Him);
	if (Him.GetVehicle()) Params.AddIgnoredActor(Him.GetVehicle());

	struct FSpot { FVector At; float Cost; };
	TArray<FSpot> Spots;
	const float Turn = FMath::FRandRange(0.0f, 45.0f);
	for (const float Away : { 180.0f, 380.0f, 650.0f, 1000.0f })
	{
		for (int32 i = 0; i < 10; ++i)
		{
			const FVector Goal = Here + FRotator(0.0f, Turn + i * 36.0f, 0.0f).Vector() * Away;
			FNavLocation Spot;
			if (!Nav->ProjectPointToNavigation(Goal, Spot, FVector(60.0f, 60.0f, 250.0f))) continue;
			if (FVector::Dist2D(Spot.Location, Threat) < 450.0) continue;
			if (!GetWorld()->LineTraceTestByObjectType(Threat + EyesUp, Spot.Location + FVector(0.0f, 0.0f, 105.0f), Solid, Params)) continue;
			// Head and all is better than just the chest.
			const bool bWhole = GetWorld()->LineTraceTestByObjectType(Threat + EyesUp, Spot.Location + FVector(0.0f, 0.0f, 165.0f), Solid, Params);
			float Cost = static_cast<float>(FVector::Dist2D(Spot.Location, Here)) + (bWhole ? 0.0f : 350.0f);
			for (const TWeakObjectPtr<URANDGunmanComponent>& Other : Everyone())
			{
				if (Other.IsValid() && Other != this && Other->GetWorld() == GetWorld() && FVector::Dist2D(Other->GetOwner()->GetActorLocation(), Spot.Location) < 160.0) Cost += 600.0f;
			}
			Spots.Add({ Spot.Location, Cost });
		}
	}
	Spots.Sort([](const FSpot& A, const FSpot& B) { return A.Cost < B.Cost; });
	for (int32 i = 0; i < FMath::Min(3, Spots.Num()); ++i)
	{
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Here, Spots[i].At, GetOwner());
		if (!Path || !Path->IsValid() || Path->IsPartial() || Path->GetPathLength() > 1700.0) continue;
		Out = Spots[i].At;
		return true;
	}
	return false;
}

void URANDGunmanComponent::Reload()
{
	if (Mag >= RANDGuns::Info(Gun).Mag || ReloadFrom >= 0.0) return;
	ReloadFrom = GetWorld()->GetTimeSeconds();
	RoundsLeft = 0;
	++Reloads;
	URANDAudio::Play(this, ERANDSound::GunReload, GetOwner()->GetActorLocation(), 0.7f);
}

void URANDGunmanComponent::Flinch()
{
	RoundsLeft = 0;
	NextBurst = FMath::Max(NextBurst, GetWorld()->GetTimeSeconds() + 0.45);
	if (FMath::FRand() < 0.6f) bHurt = true;
}

void URANDGunmanComponent::StandDown()
{
	if (!bOut) return;
	HideShot();
	bOut = bAiming = bHurt = false;
	RoundsLeft = 0;
	ReloadFrom = -1.0;
	Mag = RANDGuns::Info(Gun).Mag;
	GunMesh->SetVisibility(false);
	SetComponentTickEnabled(false);
	if (AAIController* AI = Brain())
	{
		AI->ClearFocus(EAIFocusPriority::Gameplay);
		AI->StopMovement();
	}
	Self()->GetCharacterMovement()->bOrientRotationToMovement = true;
	Self()->GetCharacterMovement()->bUseControllerDesiredRotation = false;
}

void URANDGunmanComponent::Finish()
{
	HideShot();
	bDone = true;
	bAiming = false;
	RoundsLeft = 0;
	ReloadFrom = -1.0;
	SetComponentTickEnabled(false);
}

void URANDGunmanComponent::HideShot()
{
	Flash->SetVisibility(false);
	for (UStaticMeshComponent* Part : Tracers) Part->SetVisibility(false);
	FlashUntil = 0.0;
}

void URANDGunmanComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const double Now = GetWorld()->GetTimeSeconds();
	const FRANDGunInfo& Info = RANDGuns::Info(Gun);
	if (FlashUntil > 0.0 && Now > FlashUntil) HideShot();
	if (ReloadFrom >= 0.0 && GetReloadProgress() >= 1.0f)
	{
		ReloadFrom = -1.0;
		Mag = Info.Mag;
		URANDAudio::Play(this, ERANDSound::GunReload, GetOwner()->GetActorLocation());
	}
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him) return;
	AimPitch = static_cast<float>((AimAt(*Him, false) - (GetOwner()->GetActorLocation() + ChestUp)).Rotation().Pitch);

	if (RoundsLeft <= 0 || Now < NextShot) return;
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	FVector Aim;
	if (Him->GetHealthComponent()->IsDead() || (HUD && HUD->IsInDialogue()) || !FindShot(*Him, Aim)) RoundsLeft = 0;
	else
	{
		FireRound(*Him);
		--RoundsLeft;
		--Mag;
		NextShot = Now + (Info.bAuto ? Info.Cooldown * 1.1f : FMath::Max(Info.Cooldown, 0.36f) * FMath::FRandRange(1.0f, 1.3f));
	}
	if (RoundsLeft > 0 && Mag > 0) return;
	RoundsLeft = 0;
	--Bursts;
	NextBurst = Now + FMath::FRandRange(0.8, 1.6);
}

void URANDGunmanComponent::FireRound(ARANDCharacter& Him)
{
	UWorld* World = GetWorld();
	const FRANDGunInfo& Info = RANDGuns::Info(Gun);
	ARANDCharacter_NPC* Me = Self();
	const bool bCop = Me->NPCType == ENPCType::Police;
	const FVector Chest = Me->GetActorLocation() + ChestUp;
	FVector Aim;
	FindShot(Him, Aim);
	const FVector Dir = (Aim - Chest).GetSafeNormal();
	// The pellets of a shotgun spread by themselves; the rest is his nerves.
	const FVector Way = FMath::VRandCone(Dir, FMath::DegreesToRadians(Spread(Him)));
	const FVector Barrel(0.0f, Info.Muzzle, Info.MuzzleUp);
	const FVector From = GunMesh->GetComponentTransform().TransformPosition(Barrel);
	++ShotsFired;

	URANDAudio::Play(this, Info.Sound, From, 1.15f);
	if (URANDGunAnim* Arms = Cast<URANDGunAnim>(Me->GetMesh()->GetAnimInstance())) Arms->Kick();
	HideShot();
	const float Size = FMath::FRandRange(0.08f, 0.12f) * (Info.Pellets > 1 ? 1.6f : 1.0f);
	Flash->SetRelativeLocation(Barrel + FVector(0.0f, 60.0f * Size, 0.0f));
	Flash->SetRelativeScale3D(FVector(Size, Size * 2.4f, Size));
	Flash->SetVisibility(true);
	FlashUntil = World->GetTimeSeconds() + 0.045;

	ARANDVehicle* Car = Him.GetVehicle();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(GunmanFire), true, Me);
	float Dealt = 0.0f;
	bool bNear = false, bClang = false;
	for (int32 i = 0; i < Info.Pellets; ++i)
	{
		const FVector Goes = Info.Pellets > 1 ? FMath::VRandCone(Way, FMath::DegreesToRadians(Info.HipSpread)) : Way;
		FHitResult Hit;
		const bool bHit = World->LineTraceSingleByChannel(Hit, Chest, Chest + Goes * 9000.0f, ECC_Pawn, Params);
		const FVector End = bHit ? FVector(Hit.ImpactPoint) : Chest + Goes * 9000.0f;
		if (Tracers.IsValidIndex(i))
		{
			const FVector Path = End - From;
			Tracers[i]->SetWorldLocationAndRotation(From + Path * 0.5f, Path.Rotation());
			Tracers[i]->SetWorldScale3D(FVector(Path.Size() / 100.0f, 0.014f, 0.014f));
			Tracers[i]->SetVisibility(true);
		}
		bNear |= FMath::PointDistToSegment(Him.GetActorLocation() + EyesUp, Chest, End) < 130.0;
		if (!bHit) continue;
		const float Damage = Info.Damage * HurtsHim;
		if (Hit.GetActor() == &Him) Dealt += Damage;
		else if (Car && Hit.GetActor() == Car)
		{
			// Most of it stops in the door.
			bClang = true;
			if (FMath::FRand() < 0.35f) Dealt += Damage * 0.6f;
		}
		else if (ARANDCharacter_NPC* Other = Cast<ARANDCharacter_NPC>(Hit.GetActor()))
		{
			// He does not shoot his own, but a bystander is a bystander.
			if (Other->NPCType == ENPCType::Civilian) UGameplayStatics::ApplyPointDamage(Other, Info.Damage * 0.5f, Goes, Hit, Me->GetController(), Me, UDamageType::StaticClass());
		}
		else Him.LeaveHole(Hit);
	}
	if (bClang) URANDAudio::Play(this, ERANDSound::Steel, Car->GetActorLocation(), 1.4f);
	Him.ShotAt(Me->GetActorLocation(), bCop, Dealt > 0.0f);
	if (Dealt > 0.0f)
	{
		++Hits;
		UGameplayStatics::ApplyDamage(&Him, Dealt, Me->GetController(), Me, UDamageType::StaticClass());
	}
	else if (bNear) URANDAudio::Play(this, ERANDSound::Whizz, FMath::FRandRange(0.5f, 0.9f));
	ARANDCharacter_NPC::AlertNearby(this, Chest, 1500.0f);
}

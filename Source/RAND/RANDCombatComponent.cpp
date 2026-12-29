// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDCombatComponent.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDHUD.h"
#include "RANDNPCAIController.h"
#include "RANDShootingRange.h"
#include "HealthComponent.h"
#include "WantedComponent.h"
#include "Engine/World.h"
#include "Engine/EngineTypes.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"

URANDCombatComponent::URANDCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics; // it may remove cars and people: never while the physics is using them
	for (int32 i = 0; i < RANDGuns::Num; ++i)
	{
		Mag[i] = RANDGuns::Info(static_cast<ERANDGun>(i)).Mag;
		Reserve[i] = OwnMag[i] = OwnReserve[i] = 0;
	}
}

// --- Carrying ---------------------------------------------------------------------

void URANDCombatComponent::SetArmed(bool bInArmed)
{
	if (!bInArmed)
	{
		Carried = 0;
		bOut = bTrigger = false;
		ReloadFrom = -1.0;
	}
	else if (!HasAny()) Give(ERANDGun::Pistol);
	else bOut = true;
}

void URANDCombatComponent::Give(ERANDGun Which)
{
	const FRANDGunInfo& Info = RANDGuns::Info(Which);
	const int32 At = static_cast<int32>(Which);
	if (Has(Which)) Reserve[At] += Info.AmmoRounds;
	else
	{
		Carried |= Bit(Which);
		Known |= Bit(Which);
		Mag[At] = Info.Mag;
		Reserve[At] = Info.AmmoRounds;
	}
	Select(Which);
}

void URANDCombatComponent::Select(ERANDGun Which)
{
	if (!Has(Which) || (bOut && Which == Gun)) return;
	Gun = Which;
	bOut = true;
	ReloadFrom = -1.0;
	QueuedUntil = 0.0;
	Bloom = 0.0f;
	bTrigger = false;
	if (const UWorld* World = GetWorld()) NextShot = FMath::Max(NextShot, World->GetTimeSeconds() + 0.35); // up from the hip
	URANDAudio::Play(this, ERANDSound::GunReload, 0.5f);
}

void URANDCombatComponent::Cycle(int32 Way)
{
	if (!HasAny()) return;
	if (!bOut) { Holster(); return; }
	for (int32 i = 1; i < RANDGuns::Num; ++i)
	{
		const ERANDGun Next = static_cast<ERANDGun>((Index() + (Way > 0 ? i : RANDGuns::Num - i)) % RANDGuns::Num);
		if (Has(Next)) { Select(Next); return; }
	}
}

void URANDCombatComponent::Holster()
{
	if (!HasAny()) return;
	if (bOut)
	{
		bOut = bTrigger = false;
		ReloadFrom = -1.0;
		return;
	}
	if (Has(Gun)) { Select(Gun); return; }
	for (int32 i = 0; i < RANDGuns::Num; ++i) if (Has(static_cast<ERANDGun>(i))) { Select(static_cast<ERANDGun>(i)); return; }
}

void URANDCombatComponent::Restock()
{
	for (int32 i = 0; i < RANDGuns::Num; ++i)
	{
		const ERANDGun Which = static_cast<ERANDGun>(i);
		if (!Has(Which)) continue;
		Mag[i] = RANDGuns::Info(Which).Mag;
		Reserve[i] = FMath::Max(Reserve[i], RANDGuns::Info(Which).AmmoRounds);
	}
}

void URANDCombatComponent::HouseRounds(bool bOn)
{
	if (bOn == bHouseRounds) return;
	bHouseRounds = bOn;
	ReloadFrom = -1.0;
	for (int32 i = 0; i < RANDGuns::Num; ++i)
	{
		if (bOn)
		{
			const FRANDGunInfo& Info = RANDGuns::Info(static_cast<ERANDGun>(i));
			OwnMag[i] = Mag[i];
			OwnReserve[i] = Reserve[i];
			Mag[i] = Info.Mag;
			Reserve[i] = Info.AmmoRounds * 4;
		}
		else
		{
			Mag[i] = OwnMag[i];
			Reserve[i] = OwnReserve[i];
		}
	}
}

void URANDCombatComponent::AddReserve(int32 Rounds)
{
	Reserve[Index()] = FMath::Max(0, Reserve[Index()] + Rounds);
}

void URANDCombatComponent::SaveState(int32& OutCarried, int32& OutKnown, int32& OutGun, bool& bOutOut, TArray<int32>& OutMags, TArray<int32>& OutReserves) const
{
	OutCarried = Carried;
	OutKnown = Known;
	OutGun = Index();
	bOutOut = bOut;
	OutMags = TArray<int32>(bHouseRounds ? OwnMag : Mag, RANDGuns::Num);
	OutReserves = TArray<int32>(bHouseRounds ? OwnReserve : Reserve, RANDGuns::Num);
}

void URANDCombatComponent::LoadState(int32 InCarried, int32 InKnown, int32 InGun, bool bInOut, const TArray<int32>& InMags, const TArray<int32>& InReserves)
{
	constexpr int32 All = (1 << RANDGuns::Num) - 1;
	Carried = static_cast<uint8>(InCarried & All);
	Known = static_cast<uint8>((InKnown | InCarried) & All);
	Gun = static_cast<ERANDGun>(FMath::Clamp(InGun, 0, RANDGuns::Num - 1));
	bOut = bInOut && Has(Gun);
	bTrigger = bHouseRounds = false;
	ReloadFrom = -1.0;
	for (int32 i = 0; i < RANDGuns::Num; ++i)
	{
		const int32 Full = RANDGuns::Info(static_cast<ERANDGun>(i)).Mag;
		Mag[i] = InMags.IsValidIndex(i) ? FMath::Clamp(InMags[i], 0, Full) : Full;
		Reserve[i] = InReserves.IsValidIndex(i) ? FMath::Max(0, InReserves[i]) : 0;
	}
}

void URANDCombatComponent::LoadPistol(bool bInArmed, int32 InMag, int32 InReserve)
{
	LoadState(bInArmed ? 1 : 0, 0, 0, bInArmed, { InMag }, { InReserve });
}

// --- Shooting -----------------------------------------------------------------------

bool URANDCombatComponent::MayShoot() const
{
	const ARANDCharacter* Shooter = Cast<ARANDCharacter>(GetOwner());
	if (!Shooter || !IsArmed() || Shooter->GetVehicle() || Shooter->GetHealthComponent()->IsDead()) return false;
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	return !HUD || !HUD->BlocksActions();
}

void URANDCombatComponent::SetTrigger(bool bDown)
{
	bTrigger = bDown && MayShoot();
	if (!bTrigger) return;
	// A click a moment too soon still counts.
	QueuedUntil = GetWorld()->GetTimeSeconds() + 0.18;
	if (GetWorld()->GetTimeSeconds() >= NextShot) Fire();
}

void URANDCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const double Now = GetWorld()->GetTimeSeconds();
	Bloom = FMath::Max(0.0f, Bloom - DeltaTime * (1.2f + Bloom * 2.5f));

	if (ReloadFrom >= 0.0)
	{
		const FRANDGunInfo& Info = RANDGuns::Info(Gun);
		if (Now - ReloadFrom >= Info.Reload)
		{
			const int32 Take = FMath::Min(Info.Mag - Mag[Index()], Reserve[Index()]);
			Mag[Index()] += Take;
			Reserve[Index()] -= Take;
			ReloadFrom = -1.0;
			URANDAudio::Play(this, ERANDSound::GunReload);
		}
		return;
	}
	if (!bTrigger && Now > QueuedUntil) return;
	if (!MayShoot()) { bTrigger = false; QueuedUntil = 0.0; return; }
	if (Now >= NextShot && ((bTrigger && RANDGuns::Info(Gun).bAuto) || Now <= QueuedUntil)) Fire();
}

float URANDCombatComponent::GetReloadProgress() const
{
	return ReloadFrom < 0.0 ? -1.0f : FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - ReloadFrom) / RANDGuns::Info(Gun).Reload, 0.0f, 1.0f);
}

float URANDCombatComponent::GetSinceHit() const { return static_cast<float>(GetWorld()->GetTimeSeconds() - LastHit); }

float URANDCombatComponent::GetSpread() const
{
	const FRANDGunInfo& Info = RANDGuns::Info(Gun);
	const ARANDCharacter* Shooter = Cast<ARANDCharacter>(GetOwner());
	const float Moving = Shooter ? FMath::Clamp(static_cast<float>(Shooter->GetVelocity().Size2D()) / 400.0f, 0.0f, 1.5f) : 0.0f;
	const bool bAimed = Shooter && Shooter->IsAimHeld();
	return (bAimed ? Info.AimSpread : Info.HipSpread) + Bloom + Moving * (bAimed ? 0.5f : 1.2f);
}

void URANDCombatComponent::Fire()
{
	UWorld* World = GetWorld();
	ARANDCharacter* Shooter = Cast<ARANDCharacter>(GetOwner());
	if (!World || !Shooter || !IsArmed() || ReloadFrom >= 0.0) return;
	const double Now = World->GetTimeSeconds();
	if (Now < NextShot) return;

	const FRANDGunInfo& Info = RANDGuns::Info(Gun);
	QueuedUntil = 0.0;
	if (Mag[Index()] <= 0)
	{
		URANDAudio::Play(this, ERANDSound::GunClick);
		NextShot = Now + 0.3;
		bTrigger = false;
		Reload();
		return;
	}
	NextShot = Now + Info.Cooldown;
	--Mag[Index()];
	++ShotsFired;

	// Aim from the camera, but only at what is in front of him: the camera hangs a few metres back.
	const FVector Chest = Shooter->GetActorLocation() + FVector(0.0f, 0.0f, 55.0f);
	FVector Eye = Chest;
	FVector Dir = Shooter->GetActorForwardVector();
	if (const APlayerController* PC = Cast<APlayerController>(Shooter->GetController()))
	{
		FRotator Look;
		PC->GetPlayerViewPoint(Eye, Look);
		Dir = Look.Vector();
		Eye += Dir * FMath::Max(0.0, FVector::DotProduct(Chest - Eye, Dir));
	}

	const float Spread = FMath::DegreesToRadians(GetSpread());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RANDFire), true, Shooter);
	bool bStruckSomeone = false, bBystander = false;
	UWantedComponent* Wanted = Shooter->GetWantedComponent();
	const float Before = Wanted ? Wanted->GetRawHeat(EAgency::SAPS) : 0.0f;
	const bool bRange = ARANDShootingRange::Covers(this, Shooter->GetActorLocation());
	for (int32 i = 0; i < Info.Pellets; ++i)
	{
		const FVector Way = FMath::VRandCone(Dir, Spread);
		FHitResult Hit;
		FVector End = Eye + Way * WeaponRange;
		bool bHit = World->LineTraceSingleByChannel(Hit, Eye, End, ECC_Pawn, Params);
		// Something between him and what the camera sees takes the round instead.
		const FVector Aim = bHit ? Hit.ImpactPoint : End;
		FHitResult Nearer;
		if (FVector::DistSquared(Chest, Aim) > FMath::Square(80.0) && World->LineTraceSingleByChannel(Nearer, Chest, Aim + (Aim - Chest).GetSafeNormal() * 3.0, ECC_Pawn, Params))
		{
			Hit = Nearer;
			bHit = true;
		}
		End = bHit ? FVector(Hit.ImpactPoint) : End;
		Shooter->ShowShot(End, bHit ? &Hit : nullptr, i == 0);

		AActor* Struck = bHit ? Hit.GetActor() : nullptr;
		if (!Struck) continue;
		float Damage = Info.Damage;
		if (ARANDCharacter_NPC* NPC = Cast<ARANDCharacter_NPC>(Struck))
		{
			bStruckSomeone = true;
			bBystander |= !NPC->IsHostile() && !NPC->GetHealthComponent()->IsDead(); // before it hurts: that may change his mind
			LastHit = Now;
			if (Hit.ImpactPoint.Z > NPC->GetActorLocation().Z + 58.0f) Damage *= 4.0f; // the head
			if (ARANDNPCAIController* AI = Cast<ARANDNPCAIController>(NPC->GetController())) AI->NotifyCrimeWitnessed();
		}
		const float Dealt = UGameplayStatics::ApplyPointDamage(Struck, Damage, Way, Hit, Shooter->GetController(), Shooter, UDamageType::StaticClass());
		if (Dealt > 0.0f && Struck->IsA<ARANDRangeTarget>()) LastHit = Now;
	}
	Bloom = FMath::Min(Bloom + Info.Bloom, 3.0f);
	Shooter->Recoil(Info.Kick);

	if (bRange && !bStruckSomeone) return; // that is what it is for
	// Nobody phones it in while both sides are at it, unless it is somebody else he hits; nor is a wounded officer counted twice.
	const bool bOfficer = Wanted && Wanted->GetRawHeat(EAgency::SAPS) > Before;
	const bool bReport = !bOfficer && (bBystander || !Shooter->IsUnderRivalFire());
	if (Wanted) Shooter->AnswerForViolence(Info.Heat, Before, !bBystander);
	if (Now - LastPing > 0.6)
	{
		LastPing = Now;
		NotifyNearbyWitnesses(Chest, bReport);
	}
}

void URANDCombatComponent::Reload()
{
	if (!IsArmed() || ReloadFrom >= 0.0 || Reserve[Index()] <= 0 || Mag[Index()] >= RANDGuns::Info(Gun).Mag) return;
	ReloadFrom = GetWorld()->GetTimeSeconds();
	QueuedUntil = 0.0;
	URANDAudio::Play(this, ERANDSound::GunReload, 0.7f);
}

void URANDCombatComponent::NotifyNearbyWitnesses(const FVector& ShotOrigin, bool bReport)
{
	UWorld* World = GetWorld();
	if (!World) return;
	TArray<AActor*> NPCs;
	UGameplayStatics::GetAllActorsOfClass(World, ARANDCharacter_NPC::StaticClass(), NPCs);
	int32 Reports = bReport ? 0 : 2;
	for (AActor* Actor : NPCs)
	{
		if (!Actor || FVector::Dist(Actor->GetActorLocation(), ShotOrigin) > WitnessPingRadius) continue;
		if (ARANDCharacter_NPC* NPC = Cast<ARANDCharacter_NPC>(Actor))
		{
			if (ARANDNPCAIController* AI = Cast<ARANDNPCAIController>(NPC->GetController()))
			{
				AI->NotifyCrimeWitnessed();
			}
			if (Reports < 2 && !NPC->IsHostile() && NPC->WitnessCrime(4.0f)) ++Reports;
		}
	}
}

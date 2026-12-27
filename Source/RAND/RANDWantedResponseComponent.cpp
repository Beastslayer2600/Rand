// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDWantedResponseComponent.h"
#include "BusinessManager.h"
#include "EngineUtils.h"
#include "HealthComponent.h"
#include "RANDHUD.h"
#include "RANDHome.h"
#include "RANDPhoneWidget.h"
#include "RANDUIStyle.h"
#include "TimeComponent.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDNPCAIController.h"
#include "WantedComponent.h"
#include "RANDLanguageTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "NavigationSystem.h"

URANDWantedResponseComponent::URANDWantedResponseComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URANDWantedResponseComponent::BeginPlay()
{
	Super::BeginPlay();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(PulseTimer, this,
			&URANDWantedResponseComponent::Pulse, 2.0f, true, 1.5f);
		World->GetTimerManager().SetTimer(ArrestTimer, this, &URANDWantedResponseComponent::CheckArrest, 0.25f, true);
	}
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		Clock->OnHourPassed.AddDynamic(this, &URANDWantedResponseComponent::HandleHourPassed);
	}
}

void URANDWantedResponseComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DespawnAll();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PulseTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void URANDWantedResponseComponent::BindToPlayer()
{
	if (ARANDCharacter* Player = ARANDCharacter::Get(this))
	{
		if (UWantedComponent* Wanted = Player->GetWantedComponent())
		{
			if (!Wanted->OnHeatChanged.IsAlreadyBound(this, &URANDWantedResponseComponent::HandleHeatChanged))
			{
				Wanted->OnHeatChanged.AddDynamic(this, &URANDWantedResponseComponent::HandleHeatChanged);
			}
		}
	}
}

void URANDWantedResponseComponent::Pulse()
{
	BindToPlayer();
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player || !Player->GetWantedComponent())
	{
		return;
	}

	const EHeatLevel Peak = Player->GetWantedComponent()->GetHeatLevel(EAgency::SAPS);
	int32 Desired = 0;
	switch (Peak)
	{
	case EHeatLevel::Wanted:  Desired = UnitsAtWanted;  break;
	case EHeatLevel::Manhunt: Desired = UnitsAtManhunt; break;
	case EHeatLevel::Burned:  Desired = UnitsAtBurned;  break;
	default: break;
	}
	// Behind his own walls they have nothing to do but go home.
	if (URANDHomeComponent::IsSafe(this)) Desired = 0;
	EnsureUnitCount(Desired);
}

void URANDWantedResponseComponent::HandleHeatChanged(EAgency, EHeatLevel, EHeatLevel)
{
	Pulse();
}

void URANDWantedResponseComponent::EnsureUnitCount(int32 Desired)
{
	ActiveUnits.RemoveAll([](const TObjectPtr<ARANDCharacter_NPC>& Unit) { return !IsValid(Unit); });
	while (ActiveUnits.Num() > Desired)
	{
		ARANDCharacter_NPC* Extra = ActiveUnits.Pop();
		if (IsValid(Extra)) Extra->WalkOff();
	}

	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player) return;

	while (ActiveUnits.Num() < Desired)
	{
		if (ARANDCharacter_NPC* Unit = SpawnUnit(Player->GetActorLocation(), Desired > UnitsAtWanted ? 2000.0f : 1200.0f))
		{
			// Long guns only once they have given up on taking him alive.
			if (Desired >= UnitsAtBurned) Unit->Carries = ActiveUnits.Num() % 3 == 0 ? ERANDGun::Rifle : ActiveUnits.Num() % 3 == 1 ? ERANDGun::Shotgun : ERANDGun::Pistol;
			ActiveUnits.Add(Unit);
		}
		else break;
	}
}

ARANDCharacter_NPC* URANDWantedResponseComponent::SpawnUnit(const FVector& Around, float Nearest)
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;

	// Reachable, not on top of him, round a corner or behind his back, and not all from the same side.
	FVector SpawnLoc = Around + FVector(SpawnRadius, 0.0f, 0.0f);
	FCollisionQueryParams NotHim(SCENE_QUERY_STAT(SpawnSeen), false, ARANDCharacter::Get(this));
	const APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0);
	float Best = -1.0f;
	if (UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(World))
	{
		for (int32 Try = 0; Try < 24; ++Try)
		{
			FNavLocation Result;
			if (!Nav->GetRandomReachablePointInRadius(Around, SpawnRadius * 2.0f, Result)) break;
			const FVector Spot = Result.Location + FVector(0.0f, 0.0f, 100.0f);
			if (FVector::Dist2D(Spot, Around) < Nearest) continue;
			const bool bSeen = Eye && ((Spot - Eye->GetCameraLocation()).GetSafeNormal() | Eye->GetCameraRotation().Vector()) > 0.5f
				&& !World->LineTraceTestByObjectType(Eye->GetCameraLocation(), Spot, FCollisionObjectQueryParams(ECC_WorldStatic), NotHim);
			float Score = bSeen ? 0.0f : 10.0f;
			float Apart = 2.0f;
			for (const ARANDCharacter_NPC* Other : ActiveUnits)
			{
				if (IsValid(Other)) Apart = FMath::Min(Apart, 1.0f - ((Other->GetActorLocation() - Around).GetSafeNormal2D() | (Spot - Around).GetSafeNormal2D()));
			}
			Score += Apart;
			if (Score > Best) { Best = Score; SpawnLoc = Spot; }
		}
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ARANDCharacter_NPC* Unit = World->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), SpawnLoc, FRotator::ZeroRotator, Params);
	if (!Unit) return nullptr;

	Unit->SetIdentity(TEXT("SAPS Constable"), ENPCType::Police, FMath::RandBool());
	Unit->LanguageGroup = ELanguageGroup::English;
	return Unit;
}

void URANDWantedResponseComponent::CheckArrest()
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player || Player->GetVehicle() || Player->GetHealthComponent()->IsDead() || URANDHomeComponent::IsSafe(this)
		|| Player->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) != EHeatLevel::Wanted)
	{
		HeldSeconds = 0.0f;
		return;
	}
	ARANDCharacter_NPC* Officer = nullptr;
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It && !Officer; ++It)
	{
		if (It->NPCType == ENPCType::Police && !It->IsLeaving() && !It->GetHealthComponent()->IsDead() && FVector::Dist(It->GetActorLocation(), Player->GetActorLocation()) < 180.0f) Officer = *It;
	}
	if (!Officer)
	{
		HeldSeconds = FMath::Max(0.0f, HeldSeconds - 0.25f);
		return;
	}
	if (HeldSeconds == 0.0f)
	{
		ARANDHUD::Say(this, Officer, TEXT("Hands! Let me see your hands!"));
		ARANDHUD::Notify(this, TEXT("You are being arrested. Get away from them."), RANDUI::Bad);
	}
	HeldSeconds += 0.25f;
	if (HeldSeconds >= 3.0f)
	{
		HeldSeconds = 0.0f;
		Player->Arrest();
	}
}

void URANDWantedResponseComponent::HandleHourPassed(int32, int32)
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this);
	if (!Player || !Phone) return;
	const EHeatLevel Hawks = Player->GetWantedComponent()->GetHeatLevel(EAgency::Hawks);
	if (Hawks < EHeatLevel::Manhunt) bHawksWarned = false;
	else if (!bHawksWarned)
	{
		bHawksWarned = true;
		Phone->ReceiveMessage(TEXT("Advocate Naidoo"), FText::FromString(TEXT("The Hawks are one signature away from you. If that bar fills up before we next close a matter, it's over. Go dark (F6) or let time pass quietly.")));
	}
	if (Hawks >= EHeatLevel::Manhunt && FMath::FRand() < 0.35f)
	{
		URANDBusinessManager* Biz = Player->GetBusinessManager();
		const bool bOpen = Biz->GetBusinesses().ContainsByPredicate([](const FRANDBusiness& B) { return B.bIsActive && B.BusinessType == ERANDBusinessType::Black; });
		if (bOpen && Biz->CloseFor(ERANDBusinessType::Black, 12) > 0)
		{
			ARANDHUD::Banner(this, TEXT("Raid"), TEXT("The Hawks sealed your store for 12 hours"), RANDUI::Bad);
		}
	}

	if (Player->GetWantedComponent()->GetHeatLevel(EAgency::Rivals) >= EHeatLevel::Wanted && !Player->GetVehicle() && !URANDHomeComponent::IsSafe(this) && FMath::FRand() < 0.4f)
	{
		SendEnforcers(Player->GetWantedComponent()->GetHeatLevel(EAgency::Rivals));
	}
}

void URANDWantedResponseComponent::SendEnforcers(EHeatLevel Level)
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player) return;
	static const ERANDGun Two[] = { ERANDGun::Pistol, ERANDGun::Pistol };
	static const ERANDGun Three[] = { ERANDGun::SMG, ERANDGun::Pistol, ERANDGun::Pistol };
	static const ERANDGun Four[] = { ERANDGun::Rifle, ERANDGun::SMG, ERANDGun::Shotgun, ERANDGun::Pistol };
	const TConstArrayView<ERANDGun> Guns = Level >= EHeatLevel::Burned ? TConstArrayView<ERANDGun>(Four) : Level == EHeatLevel::Manhunt ? TConstArrayView<ERANDGun>(Three) : TConstArrayView<ERANDGun>(Two);
	for (const ERANDGun Gun : Guns)
	{
		if (ARANDCharacter_NPC* Man = SpawnUnit(Player->GetActorLocation(), 2000.0f))
		{
			Man->SetIdentity(TEXT("Rank enforcer"), ENPCType::Criminal, false);
			Man->bHunter = true;
			Man->HuntUntil = GetWorld()->GetTimeSeconds() + 75.0;
			Man->Carries = Gun;
		}
	}
	const TCHAR* const Count = Guns.Num() == 2 ? TEXT("Two") : Guns.Num() == 3 ? TEXT("Three") : TEXT("Four");
	if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this))
	{
		Phone->ReceiveMessage(TEXT("Bra Mike"), FText::FromString(FString::Printf(TEXT("%s boys from the other rank just asked where you are. They have guns under those jackets. I said I don't know you."), Count)));
	}
	ARANDHUD::Notify(this, FString::Printf(TEXT("%s armed men from the other rank are looking for you."), Count), RANDUI::Bad);
}

void URANDWantedResponseComponent::Reset()
{
	DespawnAll();
	HeldSeconds = 0.0f;
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It)
	{
		if (It->bHunter) It->Destroy();
		else It->CalmDown();
	}
}

void URANDWantedResponseComponent::DespawnAll()
{
	for (ARANDCharacter_NPC* Unit : ActiveUnits)
	{
		if (IsValid(Unit)) Unit->Destroy();
	}
	ActiveUnits.Reset();
}

// Copyright Fortitudo Studio. All Rights Reserved.

#include "WantedComponent.h"
#include "RANDGameMode.h"
#include "RANDWeatherComponent.h"
#include "RANDCars.h"
#include "HealthComponent.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDVehicle.h"
#include "EngineUtils.h"

UWantedComponent::UWantedComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics; // it may remove cars and people: never while the physics is using them
	PrimaryComponentTick.TickInterval = 0.25f; // Decay runs at 4 Hz — no need for every frame.
}

void UWantedComponent::BeginPlay()
{
	Super::BeginPlay();

	for (int32 i = 0; i < AgencyCount; ++i)
	{
		RawHeat[i]    = 0.0f;
		DecayTimer[i] = 0.0f;
	}
}

void UWantedComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	for (int32 i = 0; i < AgencyCount; ++i)
	{
		if (RawHeat[i] <= 0.0f)
		{
			continue;
		}

		if (i != AgencyIndex(EAgency::SAPS))
		{
			const float PerHour = i == AgencyIndex(EAgency::Hawks) ? HawksDecayPerGameHour : RivalsDecayPerGameHour;
			ApplyHeat(static_cast<EAgency>(i), FMath::Max(0.0f, RawHeat[i] - PerHour / 60.0f * DeltaTime), false);
			continue;
		}

		if (IsChased())
		{
			TickChase(DeltaTime); // a chase does not cool down by itself: they have to lose him
			continue;
		}
		if (DecayTimer[i] > 0.0f)
		{
			DecayTimer[i] -= DeltaTime;
			continue;
		}
		const float NewRaw = FMath::Max(0.0f, RawHeat[i] - HeatDecayRate * DeltaTime);
		ApplyHeat(static_cast<EAgency>(i), NewRaw, /*bResetCooldown=*/false);
	}
}

// --- The chase ---------------------------------------------------------------

float UWantedComponent::GetHideNeeded() const
{
	switch (GetHeatLevel(EAgency::SAPS))
	{
	case EHeatLevel::Burned: return 60.0f;
	case EHeatLevel::Manhunt: return 45.0f;
	default:
	{
		// One glimpse from the far end of a street starts the count again, and on foot nobody gets far between two of them.
		const ARANDCharacter* Him = Cast<ARANDCharacter>(GetOwner());
		return Him && !Him->GetVehicle() ? 20.0f : 30.0f;
	}
	}
}

float UWantedComponent::GetSearchRadius() const
{
	switch (GetHeatLevel(EAgency::SAPS))
	{
	case EHeatLevel::Burned: return 34000.0f;
	case EHeatLevel::Manhunt: return 23000.0f;
	default: return 14500.0f;
	}
}

float UWantedComponent::SightRange() const
{
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	return GM && GM->GetWeatherComponent()->IsLoadShedding() ? 2000.0f : 3500.0f;
}

void UWantedComponent::CallIn()
{
	const ARANDCharacter* Him = Cast<ARANDCharacter>(GetOwner());
	if (!Him) return;
	Place();
	if (const ARANDVehicle* Car = Him->GetVehicle())
	{
		Look.Car = Car;
		Look.Model = Car->Model;
		Look.Paint = Car->PaintColor;
	}
	else Look.Outfit = Him->GetOutfit();
}

void UWantedComponent::Place()
{
	const ARANDCharacter* Him = Cast<ARANDCharacter>(GetOwner());
	if (!Him) return;
	const AActor* Body = Him->GetVehicle() ? static_cast<const AActor*>(Him->GetVehicle()) : Him;
	LastKnown = Body->GetActorLocation();
	LastWay = Body->GetVelocity();
}

bool UWantedComponent::SomebodyWatches() const
{
	const FVector At = GetOwner()->GetActorLocation();
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It)
	{
		if (It->NPCType != ENPCType::Police && !It->GetHealthComponent()->IsDead() && FVector::DistSquared(It->GetActorLocation(), At) < FMath::Square(5000.0)) return true;
	}
	return false;
}

void UWantedComponent::Report()
{
	LastSpotted = GetWorld()->GetTimeSeconds();
	HiddenFor = 0.0f;
	if (!IsChased())
	{
		bHunted = false;
		ChaseSince = LastSpotted;
	}
	CallIn();
}

void UWantedComponent::SetHunted()
{
	if (bHunted) return;
	bHunted = true;
	LastSpotted = GetWorld()->GetTimeSeconds();
}

void UWantedComponent::Spotted(const FVector& Where)
{
	bHunted = true;
	LastSpotted = GetWorld()->GetTimeSeconds();
	HiddenFor = 0.0f;
	CallIn();
	LastKnown = Where;
}

bool UWantedComponent::FitsDescription() const
{
	const ARANDCharacter* Him = Cast<ARANDCharacter>(GetOwner());
	if (!Him) return false;
	if (const ARANDVehicle* Car = Him->GetVehicle())
	{
		return Look.Model != INDEX_NONE && Car->Model == Look.Model && Car->PaintColor.Equals(Look.Paint, 0.02f);
	}
	return Look.Outfit == INDEX_NONE || Him->GetOutfit() == Look.Outfit;
}

bool UWantedComponent::IsRemembered() const { return !IsChased() && GetWorld()->GetTimeSeconds() < RememberUntil && (Look.Outfit != INDEX_NONE || Look.Model != INDEX_NONE); }

FString UWantedComponent::Describe() const
{
	const ARANDCharacter* Him = Cast<ARANDCharacter>(GetOwner());
	if (Him && Him->GetVehicle() && Look.Model != INDEX_NONE) return FString::Printf(TEXT("%s %s"), RANDCars::PaintName(Look.Paint), RANDCars::Info(Look.Model).Name);
	return FString::Printf(TEXT("Man on foot, %s"), *FString(ARANDCharacter::OutfitName(FMath::Max(0, Look.Outfit))).ToLower());
}

void UWantedComponent::TickChase(float DeltaTime)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const ARANDCharacter* Him = Cast<ARANDCharacter>(GetOwner());
	if (!Him) return;
	const ARANDVehicle* Car = Him->GetVehicle();
	const bool bFits = FitsDescription();
	if (!bHunted)
	{
		// People ring in with where he is going until the first car has him, as long as he looks like the one they were told about.
		// If none ever comes, he has got away all the same.
		if (bFits) Place();
		LastSpotted = Now;
		bHunted = Now - ChaseSince > 38.0;
		return;
	}
	// What one of them sees they all know, and which way he went round the next corner as well.
	if (Now - LastSpotted < 3.5)
	{
		if (bFits) Place();
		return;
	}
	// A car that races through town is looked at, and this is the one on the radio.
	Racing = Car && bFits && Car->GetSpeedKmh() > RacingKmh ? Racing + DeltaTime : FMath::Max(0.0f, Racing - DeltaTime);
	if (Racing > 4.0f && SomebodyWatches())
	{
		Racing = 0.0f;
		HiddenFor = FMath::Max(2.6f, HiddenFor - 15.0f);
		Place();
		OnCaller.Broadcast();
	}
	const bool bOutside = FVector::Dist2D(Him->GetActorLocation(), LastKnown) > GetSearchRadius();
	HiddenFor += DeltaTime * (bOutside ? 2.0f : 1.0f);
	if (HiddenFor < GetHideNeeded()) return;
	RememberUntil = Now + 360.0;
	HiddenFor = 0.0f;
	ApplyHeat(EAgency::SAPS, 20.0f, true);
	OnEscaped.Broadcast();
}

// --- Mutation ---------------------------------------------------------------

void UWantedComponent::AddHeat(EAgency Agency, float Amount)
{
	if (Amount <= 0.0f)
	{
		return;
	}
	const int32 Idx = AgencyIndex(Agency);
	const float NewRaw = FMath::Clamp(RawHeat[Idx] + Amount, 0.0f, 100.0f);
	// Whatever he did, somebody has just said where. First the description, then the alarm that reads it out.
	if (Agency == EAgency::SAPS && BucketHeat(NewRaw) >= EHeatLevel::Wanted) Report();
	ApplyHeat(Agency, NewRaw, /*bResetCooldown=*/true);
}

void UWantedComponent::SetHeat(EAgency Agency, float Amount)
{
	const float NewRaw = FMath::Clamp(Amount, 0.0f, 100.0f);
	const bool bRising = NewRaw > RawHeat[AgencyIndex(Agency)];
	if (Agency == EAgency::SAPS && !IsChased() && BucketHeat(NewRaw) >= EHeatLevel::Wanted) Report();
	ApplyHeat(Agency, NewRaw, bRising);
}

void UWantedComponent::ClearHeat(EAgency Agency)
{
	if (Agency == EAgency::SAPS)
	{
		// Paid for, or another life: they have nothing on him any more, not even a face.
		RememberUntil = -1000.0;
		HiddenFor = Racing = 0.0f;
		bHunted = false;
		Look = FLook();
	}
	ApplyHeat(Agency, 0.0f, /*bResetCooldown=*/false);
	DecayTimer[AgencyIndex(Agency)] = 0.0f;
}

void UWantedComponent::ClearAllHeat()
{
	for (int32 i = 0; i < AgencyCount; ++i)
	{
		ClearHeat(static_cast<EAgency>(i));
	}
}

// --- Queries ----------------------------------------------------------------

float UWantedComponent::GetRawHeat(EAgency Agency) const
{
	return RawHeat[AgencyIndex(Agency)];
}

EHeatLevel UWantedComponent::GetHeatLevel(EAgency Agency) const
{
	return BucketHeat(RawHeat[AgencyIndex(Agency)]);
}

EHeatLevel UWantedComponent::GetPeakHeatLevel() const
{
	EHeatLevel Peak = EHeatLevel::None;
	for (int32 i = 0; i < AgencyCount; ++i)
	{
		const EHeatLevel Level = BucketHeat(RawHeat[i]);
		if (static_cast<uint8>(Level) > static_cast<uint8>(Peak))
		{
			Peak = Level;
		}
	}
	return Peak;
}

// --- Private ----------------------------------------------------------------

EHeatLevel UWantedComponent::BucketHeat(float Raw)
{
	// Thresholds: 0, 1–24, 25–49, 50–74, 75–100
	if (Raw <= 0.0f)  return EHeatLevel::None;
	if (Raw <  25.0f) return EHeatLevel::Noticed;
	if (Raw <  50.0f) return EHeatLevel::Wanted;
	if (Raw <  75.0f) return EHeatLevel::Manhunt;
	return EHeatLevel::Burned;
}

void UWantedComponent::ApplyHeat(EAgency Agency, float NewRaw, bool bResetCooldown)
{
	const int32 Idx = AgencyIndex(Agency);
	const EHeatLevel OldLevel = BucketHeat(RawHeat[Idx]);
	const EHeatLevel NewLevel = BucketHeat(NewRaw);

	RawHeat[Idx] = NewRaw;

	if (bResetCooldown)
	{
		DecayTimer[Idx] = DecayCooldown;
	}

	if (OldLevel != NewLevel)
	{
		OnHeatChanged.Broadcast(Agency, OldLevel, NewLevel);
	}
}

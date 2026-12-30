// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDLampLights.h"
#include "RANDGameMode.h"
#include "RANDSkyComponent.h"
#include "RANDWeatherComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr int32 LampPool = 24;
	constexpr double LampSquare = 4000.0;
	/** Nobody misses a lamp's light beyond the first; from there to the second it fades in. */
	constexpr float LampFar = 9500.0f, LampNear = 7000.0f, LampCandela = 210.0f;
}

ARANDLampLights::ARANDLampLights()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.12f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ARANDLampLights::BeginPlay()
{
	Super::BeginPlay();
	for (int32 i = 0; i < Heads.Num(); ++i) Squares.FindOrAdd(FIntPoint(FMath::FloorToInt32(Heads[i].X / LampSquare), FMath::FloorToInt32(Heads[i].Y / LampSquare))).Add(i);
	for (int32 i = 0; i < LampPool; ++i)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetupAttachment(RootComponent);
		Light->IntensityUnits = ELightUnits::Candelas;
		Light->Intensity = 0.0f;
		Light->AttenuationRadius = 2700.0f;
		Light->LightColor = FColor(255, 206, 150);
		Light->CastShadows = false;
		Light->SetVisibility(false);
		Light->RegisterComponent();
		Lights.Add(Light);
		At.Add(INDEX_NONE);
	}
}

int32 ARANDLampLights::NumLit() const
{
	int32 Out = 0;
	for (const UPointLightComponent* Light : Lights) Out += Light && Light->IsVisible() && Light->Intensity > 1.0f;
	return Out;
}

void ARANDLampLights::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	const APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!GM || !Eye || Lights.IsEmpty()) return;
	const float Night = GM->GetWeatherComponent()->IsLoadShedding() ? 0.0f : FMath::SmoothStep(0.25f, 0.75f, GM->GetSky()->GetNight());
	const FVector From = Eye->GetCameraLocation();

	// The nearest lamps, near ones first.
	TArray<TPair<float, int32>> Want;
	if (Night > 0.01f)
	{
		const FIntPoint Mid(FMath::FloorToInt32(From.X / LampSquare), FMath::FloorToInt32(From.Y / LampSquare));
		const int32 Ring = FMath::CeilToInt32(LampFar / LampSquare);
		for (int32 x = -Ring; x <= Ring; ++x) for (int32 y = -Ring; y <= Ring; ++y)
		{
			const TArray<int32>* Here = Squares.Find(Mid + FIntPoint(x, y));
			if (!Here) continue;
			for (const int32 i : *Here)
			{
				const float Away = static_cast<float>(FVector::Dist(Heads[i], From));
				if (Away < LampFar) Want.Add({ Away, i });
			}
		}
		Want.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
		if (Want.Num() > LampPool) Want.SetNum(LampPool);
	}
	// Who is where he is wanted stays; the others move.
	TSet<int32> Taken;
	for (int32& Head : At)
	{
		if (Head != INDEX_NONE && !Want.ContainsByPredicate([Head](const TPair<float, int32>& W) { return W.Value == Head; })) Head = INDEX_NONE;
		if (Head != INDEX_NONE) Taken.Add(Head);
	}
	int32 Free = 0;
	for (const TPair<float, int32>& W : Want)
	{
		if (Taken.Contains(W.Value)) continue;
		while (Free < At.Num() && At[Free] != INDEX_NONE) ++Free;
		if (Free == At.Num()) break;
		At[Free] = W.Value;
		Lights[Free]->SetWorldLocation(Heads[W.Value]);
	}
	// With more lamps about than lights, the furthest of them must already be dark when it is swapped.
	const float Edge = Want.Num() == LampPool ? FMath::Min(LampFar, Want.Last().Key) : LampFar, Full = FMath::Min(LampNear, Edge * 0.75f);
	for (int32 i = 0; i < Lights.Num(); ++i)
	{
		const bool bOn = At[i] != INDEX_NONE;
		if (Lights[i]->IsVisible() != bOn) Lights[i]->SetVisibility(bOn);
		if (bOn) Lights[i]->SetIntensity(LampCandela * Night * (1.0f - FMath::SmoothStep(Full, Edge, static_cast<float>(FVector::Dist(Heads[At[i]], From)))));
	}
}

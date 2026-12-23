// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDSkyComponent.h"
#include "RANDGameMode.h"
#include "RANDWeatherComponent.h"
#include "TimeComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"

URANDSkyComponent::URANDSkyComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.25f;
}

URANDSkyComponent* URANDSkyComponent::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ARANDGameMode* GM = World ? World->GetAuthGameMode<ARANDGameMode>() : nullptr;
	return GM ? GM->GetSky() : nullptr;
}

void URANDSkyComponent::BeginPlay()
{
	Super::BeginPlay();
	City = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/RAND/Materials/MPC_City.MPC_City"));
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It) { Sun = *It; break; }
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It) { Dome = *It; break; }
	for (TActorIterator<APointLight> It(GetWorld()); It; ++It) StreetLights.Add(*It);
}

void URANDSkyComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	if (!Clock || !GM || !Sun.IsValid()) return;

	// Up in the east at six, over the north, down at half past six.
	const float Hour = Clock->GetCurrentHour() + Clock->GetCurrentMinute() / 60.0f;
	const float Arc = (Hour - 6.0f) / 12.5f * PI;
	const float Tilt = FMath::DegreesToRadians(62.0f);
	FVector Where(FMath::Cos(Arc), -FMath::Sin(Arc) * FMath::Cos(Tilt), FMath::Sin(Arc) * FMath::Sin(Tilt));
	const float Height = Where.Z; // sine of the sun's elevation
	Night = 1.0f - FMath::SmoothStep(-0.08f, 0.14f, Height);

	UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Sun->GetLightComponent());
	const bool bMoon = Height < -0.06f;
	if (bMoon) Where = FVector(0.45f, -0.5f, 0.74f);
	Light->SetWorldRotation((-Where).Rotation());
	Light->SetIntensity(bMoon ? 0.75f * FMath::Clamp((-Height - 0.06f) / 0.14f, 0.0f, 1.0f) : 6.0f * FMath::SmoothStep(-0.05f, 0.25f, Height));
	Light->SetTemperature(bMoon ? 11000.0f : FMath::Lerp(2700.0f, 5300.0f, FMath::Clamp(Height * 1.6f, 0.0f, 1.0f)));
	if (Dome.IsValid()) Dome->GetLightComponent()->SetIntensity(FMath::Lerp(2.6f, 3.4f, Night) + 4.0f * FMath::Max(0.0f, 1.0f - FMath::Abs(Height) / 0.25f)); // extra at dawn and dusk, when neither sun nor moon does much

	const bool bPower = !GM->GetWeatherComponent()->IsLoadShedding();
	if (City)
	{
		UKismetMaterialLibrary::SetScalarParameterValue(this, City, TEXT("Night"), Night);
		UKismetMaterialLibrary::SetScalarParameterValue(this, City, TEXT("Power"), bPower ? 1.0f : 0.0f);
	}
	const bool bWant = bPower && Night > 0.35f;
	if (bWant != bLightsOn)
	{
		bLightsOn = bWant;
		for (const TWeakObjectPtr<AActor>& Lamp : StreetLights) if (const APointLight* P = Cast<APointLight>(Lamp.Get())) P->GetLightComponent()->SetVisibility(bWant);
	}
}

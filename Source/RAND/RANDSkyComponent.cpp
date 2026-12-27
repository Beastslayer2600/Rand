// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDSkyComponent.h"
#include "RANDGameMode.h"
#include "RANDWeatherComponent.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "TimerManager.h"
#include "TimeComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"

namespace
{
	/** What a state of the weather looks like once it is there. */
	struct FSkyLook { float Cloud, Fall, Haze, Gloom; };
	FSkyLook SkyLookFor(EWeatherState State, float Hour)
	{
		switch (State)
		{
		case EWeatherState::Overcast: return { 0.74f, 0.0f, 0.026f, 0.35f };
		case EWeatherState::LightRain: return { 0.82f, 0.38f, 0.040f, 0.55f };
		case EWeatherState::HeavyRain: return { 0.94f, 0.85f, 0.062f, 0.80f };
		case EWeatherState::Thunderstorm: return { 1.0f, 1.0f, 0.078f, 1.0f };
		// A clear Highveld day builds its own clouds: nothing at eight, towers by three.
		default: return { 0.16f + 0.34f * FMath::SmoothStep(9.0f, 14.5f, Hour) - 0.18f * FMath::SmoothStep(17.5f, 21.0f, Hour), 0.0f, 0.020f, 0.0f };
		}
	}

	/** One hour of the day as a print: warmth, colour, contrast, and what happens to the light and the dark parts. */
	struct FHourLook { float Hour, Warmth, Colour, Contrast, Bias; FLinearColor High, Low; };
	const FHourLook HourLooks[] = {
		{ 0.0f, 6350.0f, 0.88f, 1.10f, 0.45f, FLinearColor(1.06f, 0.99f, 0.90f), FLinearColor(0.95f, 0.97f, 1.07f) },
		{ 4.8f, 6350.0f, 0.90f, 1.09f, 0.40f, FLinearColor(1.04f, 0.98f, 0.92f), FLinearColor(0.92f, 0.94f, 1.12f) },
		{ 6.3f, 7300.0f, 1.08f, 1.05f, 0.05f, FLinearColor(1.10f, 0.97f, 0.88f), FLinearColor(0.99f, 0.91f, 1.12f) },
		{ 8.5f, 6700.0f, 1.02f, 1.08f, 0.05f, FLinearColor(1.04f, 1.00f, 0.95f), FLinearColor(0.95f, 0.97f, 1.07f) },
		{ 12.0f, 6550.0f, 0.93f, 1.12f, 0.20f, FLinearColor(1.05f, 1.03f, 0.98f), FLinearColor(0.93f, 0.98f, 1.07f) },
		{ 15.0f, 6750.0f, 1.00f, 1.10f, 0.10f, FLinearColor(1.05f, 1.01f, 0.94f), FLinearColor(0.94f, 0.97f, 1.07f) },
		{ 17.0f, 6900.0f, 1.03f, 1.08f, 0.05f, FLinearColor(1.09f, 1.00f, 0.92f), FLinearColor(0.96f, 0.94f, 1.08f) },
		{ 18.4f, 7150.0f, 1.06f, 1.07f, 0.10f, FLinearColor(1.10f, 0.96f, 0.91f), FLinearColor(0.95f, 0.91f, 1.14f) },
		{ 20.0f, 6350.0f, 0.90f, 1.10f, 0.45f, FLinearColor(1.06f, 0.99f, 0.90f), FLinearColor(0.95f, 0.96f, 1.08f) },
		{ 24.0f, 6350.0f, 0.88f, 1.10f, 0.45f, FLinearColor(1.06f, 0.99f, 0.90f), FLinearColor(0.95f, 0.97f, 1.07f) } };
}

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
	for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It) { Fog = *It; break; }
	for (TActorIterator<ASkyAtmosphere> It(GetWorld()); It; ++It) { Atmosphere = It->GetComponent(); break; }
	for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It) if (It->bUnbound) { Grade = *It; break; }

	const auto Hang = [this](const TCHAR* Shape, const TCHAR* Skin, const FVector& Size) -> AActor*
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Shape);
		UMaterialInterface* Material = FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(FString(Skin))) ? LoadObject<UMaterialInterface>(nullptr, Skin) : nullptr;
		AStaticMeshActor* Out = Mesh && Material ? GetWorld()->SpawnActor<AStaticMeshActor>() : nullptr;
		if (!Out) return nullptr;
		UStaticMeshComponent* Body = Out->GetStaticMeshComponent();
		Body->SetMobility(EComponentMobility::Movable);
		Body->SetStaticMesh(Mesh);
		Body->SetMaterial(0, Material);
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Body->SetCanEverAffectNavigation(false);
		Body->SetCastShadow(false);
		Body->SetWorldScale3D(Size);
		return Out;
	};
	Vault = Hang(TEXT("/Engine/BasicShapes/Sphere.Sphere"), TEXT("/Game/RAND/City/Materials/M_Clouds.M_Clouds"), FVector(22000.0, 22000.0, 9000.0));
	Curtain = Hang(TEXT("/Engine/BasicShapes/Sphere.Sphere"), TEXT("/Game/RAND/City/Materials/M_Rain.M_Rain"), FVector(3.4));
	if (Curtain) Curtain->SetActorHiddenInGame(true);
}

void URANDSkyComponent::FollowWeather(float DeltaTime)
{
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	const URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
	if (!GM || !Clock) return;
	const float Hour = Clock->GetCurrentHour() + Clock->GetCurrentMinute() / 60.0f;
	const EWeatherState State = GM->GetWeatherComponent()->GetWeather();
	const FSkyLook Want = SkyLookFor(State, Hour);
	const float Step = bFirst ? 1.0f : FMath::Min(1.0f, DeltaTime / 9.0f);
	Cloud = FMath::Lerp(Cloud, Want.Cloud, Step);
	Gloom = FMath::Lerp(Gloom, Want.Gloom, Step);
	Haze = FMath::Lerp(Haze, Want.Haze, Step);
	Fall = FMath::Lerp(Fall, Want.Fall, Step);
	// Streets are wet at once and dry for an hour.
	Wet = FMath::Clamp(Wet + (Fall > 0.08f ? Fall * DeltaTime / 14.0f : -DeltaTime / 55.0f), 0.0f, 1.0f);
	if (bFirst) Wet = Fall > 0.08f ? 1.0f : 0.0f;
	bFirst = false;

	// No rain in the lounge.
	const APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0);
	bool bRoof = false;
	if (Eye && Fall > 0.02f)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(RoofOver), false, ARANDCharacter::Get(this));
		const FVector At = Eye->GetCameraLocation();
		bRoof = GetWorld()->LineTraceTestByObjectType(At, At + FVector(0.0, 0.0, 2600.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	}
	Rain = FMath::FInterpConstantTo(Rain, bRoof ? 0.0f : Fall, DeltaTime, 1.6f);
	if (Curtain && Eye)
	{
		const bool bShow = Rain > 0.02f;
		if (Curtain->IsHidden() == bShow)
		{
			Curtain->SetActorHiddenInGame(!bShow);
			Curtain->AttachToComponent(Eye->GetTransformComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			Curtain->GetRootComponent()->SetUsingAbsoluteRotation(true);
		}
	}
	if (AExponentialHeightFog* Air = Fog.Get()) Air->GetComponent()->SetFogDensity(Haze);
	if (State == EWeatherState::Thunderstorm && GetWorld()->GetTimeSeconds() > NextBolt)
	{
		if (NextBolt > 0.0) Bolt();
		NextBolt = GetWorld()->GetTimeSeconds() + FMath::FRandRange(6.0f, 19.0f);
	}
	GradeHour(Hour);
}

void URANDSkyComponent::Bolt()
{
	ASkyLight* Light = Dome.Get();
	if (!Light) return;
	const float Was = Light->GetLightComponent()->Intensity;
	Light->GetLightComponent()->SetIntensity(Was * 5.5f + 6.0f);
	GetWorld()->GetTimerManager().SetTimer(BoltTimer, FTimerDelegate::CreateWeakLambda(this, [this, Was]() { if (Dome.IsValid()) Dome->GetLightComponent()->SetIntensity(Was); }), 0.11f, false);
	FTimerHandle Later;
	GetWorld()->GetTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this]() { URANDAudio::Play(this, ERANDSound::Thunder); }), FMath::FRandRange(0.5f, 3.2f), false);
}

void URANDSkyComponent::GradeHour(float Hour)
{
	APostProcessVolume* Volume = Grade.Get();
	if (!Volume) return;
	int32 i = 0;
	while (i < UE_ARRAY_COUNT(HourLooks) - 2 && Hour >= HourLooks[i + 1].Hour) ++i;
	const FHourLook& A = HourLooks[i];
	const FHourLook& B = HourLooks[i + 1];
	const float T = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp((Hour - A.Hour) / (B.Hour - A.Hour), 0.0f, 1.0f));
	const auto Four = [](float V) { return FVector4(V, V, V, 1.0f); };
	const auto Mix = [T](const FLinearColor& X, const FLinearColor& Y) { const FLinearColor C = FMath::Lerp(X, Y, T); return FVector4(C.R, C.G, C.B, 1.0f); };
	FPostProcessSettings& S = Volume->Settings;
	S.bOverride_WhiteTemp = S.bOverride_ColorSaturation = S.bOverride_ColorContrast = S.bOverride_ColorGainHighlights = S.bOverride_ColorGainShadows = S.bOverride_AutoExposureBias = true;
	// A storm takes the colour out and leaves the purple in the shadows.
	S.WhiteTemp = FMath::Lerp(FMath::Lerp(A.Warmth, B.Warmth, T), 6050.0f, Gloom);
	S.ColorSaturation = Four(FMath::Lerp(A.Colour, B.Colour, T) * FMath::Lerp(1.0f, 0.80f, Gloom));
	S.ColorContrast = Four(FMath::Lerp(A.Contrast, B.Contrast, T));
	S.ColorGainHighlights = Mix(A.High, B.High);
	S.ColorGainShadows = Mix(A.Low, B.Low) * FMath::Lerp(1.0f, 0.97f, Gloom);
	S.AutoExposureBias = FMath::Lerp(A.Bias, B.Bias, T) - 0.55f * Gloom;
}

void URANDSkyComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	FollowWeather(DeltaTime);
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
	const float Lid = FMath::SmoothStep(0.55f, 0.95f, Cloud);
	const float Through = 1.0f - 0.94f * Lid; // of the sun, past the clouds
	// The light that does not come straight down comes from everywhere, and grey: the sky keeps
	// its brightness when the sun goes in, and loses its blue.
	if (USkyAtmosphereComponent* Blue = Atmosphere.Get()) Blue->SetSkyLuminanceFactor(FMath::Lerp(FLinearColor::White, FLinearColor(1.75f, 1.15f, 0.78f) * (FMath::Lerp(0.85f, 0.50f, Gloom) / Through), Lid));
	Light->SetIntensity((bMoon ? 0.75f * FMath::Clamp((-Height - 0.06f) / 0.14f, 0.0f, 1.0f) : 6.0f * FMath::SmoothStep(-0.05f, 0.25f, Height)) * Through);
	Light->SetTemperature(bMoon ? 11000.0f : FMath::Lerp(2700.0f, 5300.0f, FMath::Clamp(Height * 1.6f, 0.0f, 1.0f)));
	if (Dome.IsValid() && !GetWorld()->GetTimerManager().IsTimerActive(BoltTimer)) Dome->GetLightComponent()->SetIntensity(FMath::Lerp(2.6f, 4.1f, Night) + 4.0f * FMath::Max(0.0f, 1.0f - FMath::Abs(Height) / 0.25f)); // extra at dawn and dusk, when neither sun nor moon does much

	const bool bPower = !GM->GetWeatherComponent()->IsLoadShedding();
	if (City)
	{
		UKismetMaterialLibrary::SetScalarParameterValue(this, City, TEXT("Night"), Night);
		UKismetMaterialLibrary::SetScalarParameterValue(this, City, TEXT("Power"), bPower ? 1.0f : 0.0f);
		UKismetMaterialLibrary::SetScalarParameterValue(this, City, TEXT("Cloud"), Cloud);
		UKismetMaterialLibrary::SetScalarParameterValue(this, City, TEXT("Wet"), Wet);
		UKismetMaterialLibrary::SetScalarParameterValue(this, City, TEXT("Rain"), Rain);
		// What the clouds are lit by: the sun while it is up, red when it is low, and the blue of the sky from the other side.
		const float Up = FMath::SmoothStep(-0.10f, 0.22f, Height), Low = 1.0f - FMath::SmoothStep(0.05f, 0.42f, FMath::Abs(Height));
		const FLinearColor SunTint = FMath::Lerp(FLinearColor(1.0f, 0.95f, 0.86f), FLinearColor(1.0f, 0.42f, 0.20f), Low) * (Up * FMath::Lerp(1.0f, 0.22f, Gloom));
		const FLinearColor SkyTint = FMath::Lerp(FMath::Lerp(FLinearColor(0.30f, 0.42f, 0.62f), FLinearColor(0.42f, 0.26f, 0.38f), Low), FLinearColor(0.20f, 0.19f, 0.26f), Gloom) * FMath::Max(0.10f, Up);
		UKismetMaterialLibrary::SetVectorParameterValue(this, City, TEXT("Sun"), FLinearColor(Where.X, Where.Y, Where.Z, 0.0f));
		UKismetMaterialLibrary::SetVectorParameterValue(this, City, TEXT("SunTint"), SunTint);
		UKismetMaterialLibrary::SetVectorParameterValue(this, City, TEXT("SkyTint"), SkyTint);
	}
	const bool bWant = bPower && Night > 0.35f;
	if (bWant != bLightsOn)
	{
		bLightsOn = bWant;
		for (const TWeakObjectPtr<AActor>& Lamp : StreetLights) if (const APointLight* P = Cast<APointLight>(Lamp.Get())) P->GetLightComponent()->SetVisibility(bWant);
	}
}

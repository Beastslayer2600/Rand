// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDVehicle.h"
#include "RANDGarage.h"
#include "RANDTune.h"
#include "RANDEveryday.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "RANDVehicleWheels.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCrashSim.h"
#include "HealthComponent.h"
#include "WantedComponent.h"
#include "RANDRadioComponent.h"
#include "EconomyComponent.h"
#include "RANDAudio.h"
#include "RANDHUD.h"
#include "RANDSkyComponent.h"
#include "Components/SpotLightComponent.h"
#include "RANDOptions.h"
#include "RANDUIStyle.h"
#include "EngineUtils.h"

#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

namespace
{
	const FName WheelBones[] = { TEXT("Phys_Wheel_FL"), TEXT("Phys_Wheel_FR"), TEXT("Phys_Wheel_BL"), TEXT("Phys_Wheel_BR") };
	const FVector WheelSpots[] = { FVector(135, -90, 30), FVector(135, 90, 30), FVector(-129, -90, 30), FVector(-129, 90, 30) };
	// Half as much again as a road tyre, by request: it goes where it is pointed.
	constexpr float TyreGrip[] = { 2.75f, 2.75f, 3.05f, 3.05f };
	constexpr float LockedGrip = 1.44f; // the handbrake still breaks the tail loose
}

ARANDVehicle::ARANDVehicle(const FObjectInitializer& Init)
	: Super(Init.SetDefaultSubobjectClass<URANDWheels>(AWheeledVehiclePawn::VehicleMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Rig(TEXT("/Game/Vehicles/SportsCar/SKM_SportsCar.SKM_SportsCar"));
	static ConstructorHelpers::FClassFinder<UAnimInstance> RigAnim(TEXT("/Game/Vehicles/SportsCar/ABP_SportsCar"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BodyMesh(TEXT("/Game/Vehicles/SportsCar/SM_SportsCar.SM_SportsCar"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> GlassMesh(TEXT("/Game/Vehicles/SportsCar/SM_SportsCar_Glass.SM_SportsCar_Glass"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> WheelMesh(TEXT("/Game/Vehicles/SportsCar/SM_SportsCar_Wheel.SM_SportsCar_Wheel"));

	if (Rig.Succeeded()) GetMesh()->SetSkeletalMeshAsset(Rig.Object);
	if (RigAnim.Succeeded()) GetMesh()->SetAnimInstanceClass(RigAnim.Class);
	GetMesh()->SetSimulatePhysics(true);
	GetMesh()->SetCollisionProfileName(TEXT("Vehicle"));
	GetMesh()->SetGenerateOverlapEvents(true); // so Andre's interaction sphere sees it
	GetMesh()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); // people meet the Hull instead

	Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));
	Hull->SetupAttachment(GetMesh());
	Hull->SetRelativeLocation(FVector(12.0f, 0.0f, 58.0f));
	Hull->SetBoxExtent(FVector(228.0f, 104.0f, 54.0f));
	Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Hull->SetCollisionObjectType(ECC_Vehicle);
	Hull->SetCollisionResponseToAllChannels(ECR_Ignore);
	Hull->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Hull->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Hull->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	Hull->SetGenerateOverlapEvents(true);
	Hull->SetCanEverAffectNavigation(false);

	Crash = CreateDefaultSubobject<URANDCrashComponent>(TEXT("Crash"));

	Chassis = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chassis"));
	Chassis->SetupAttachment(GetMesh());
	Chassis->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (BodyMesh.Succeeded()) Chassis->SetStaticMesh(BodyMesh.Object);

	Glass = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Glass"));
	Glass->SetupAttachment(Chassis);
	Glass->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (GlassMesh.Succeeded()) Glass->SetStaticMesh(GlassMesh.Object);

	const TCHAR* Names[] = { TEXT("WheelFL"), TEXT("WheelFR"), TEXT("WheelBL"), TEXT("WheelBR") };
	for (int32 i = 0; i < 4; ++i)
	{
		UStaticMeshComponent* Wheel = CreateDefaultSubobject<UStaticMeshComponent>(Names[i]);
		Wheel->SetupAttachment(GetMesh(), WheelBones[i]);
		Wheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (WheelMesh.Succeeded()) Wheel->SetStaticMesh(WheelMesh.Object);
		WheelMeshes.Add(Wheel);
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetMesh());
	CameraBoom->SetRelativeLocation(FVector(0.0f, 0.0f, 95.0f)); // looks from the roof line, not from under the floor
	CameraBoom->TargetArmLength = 620.0f;
	CameraBoom->SocketOffset = FVector(0.0f, 0.0f, 75.0f);
	CameraBoom->ProbeChannel = ECC_Camera;
	CameraBoom->bInheritPitch = false;
	CameraBoom->bInheritRoll = false;
	CameraBoom->bEnableCameraRotationLag = true;
	CameraBoom->CameraRotationLagSpeed = 4.0f;

	ChaseCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ChaseCamera"));
	ChaseCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	ChaseCamera->SetRelativeRotation(FRotator(-8.0f, 0.0f, 0.0f));

	Headlights = CreateDefaultSubobject<USpotLightComponent>(TEXT("Headlights"));
	Headlights->SetupAttachment(GetMesh());
	Headlights->SetRelativeLocationAndRotation(FVector(225.0f, 0.0f, 70.0f), FRotator(-6.0f, 0.0f, 0.0f));
	Headlights->SetIntensityUnits(ELightUnits::Candelas);
	Headlights->SetIntensity(900.0f);
	Headlights->SetAttenuationRadius(4500.0f);
	Headlights->SetInnerConeAngle(18.0f);
	Headlights->SetOuterConeAngle(38.0f);
	Headlights->SetLightColor(FLinearColor(1.0f, 0.93f, 0.8f));
	Headlights->SetCastShadows(false);
	Headlights->SetVisibility(false);

	WantedComponent = CreateDefaultSubobject<UWantedComponent>(TEXT("WantedComponent"));
	RadioComponent = CreateDefaultSubobject<URANDRadioComponent>(TEXT("RadioComponent"));

	VehicleMappingContext = CreateDefaultSubobject<UInputMappingContext>(TEXT("VehicleMappingContext"));
	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = CreateDefaultSubobject<UInputAction>(Name);
		Action->ValueType = Type;
		return Action;
	};
	ThrottleAction = MakeAction(TEXT("IA_Throttle"), EInputActionValueType::Axis1D);
	BrakeAction = MakeAction(TEXT("IA_Brake"), EInputActionValueType::Axis1D);
	SteerAction = MakeAction(TEXT("IA_Steer"), EInputActionValueType::Axis1D);
	HandbrakeAction = MakeAction(TEXT("IA_Handbrake"), EInputActionValueType::Boolean);
	LookAction = MakeAction(TEXT("IA_CarLook"), EInputActionValueType::Axis1D);
	RepairAction = MakeAction(TEXT("IA_RepairCar"), EInputActionValueType::Boolean);
	ExitAction = MakeAction(TEXT("IA_ExitVehicle"), EInputActionValueType::Boolean);
	RadioAction = MakeAction(TEXT("IA_CycleRadio"), EInputActionValueType::Boolean);
	GarageAction = MakeAction(TEXT("IA_WorkOnCar"), EInputActionValueType::Boolean);
	BoostAction = MakeAction(TEXT("IA_Nitrous"), EInputActionValueType::Boolean);

	ConfigurePhysics();
}

UChaosWheeledVehicleMovementComponent* ARANDVehicle::Wheels() const
{
	return CastChecked<UChaosWheeledVehicleMovementComponent>(GetVehicleMovement());
}

void ARANDVehicle::ConfigurePhysics()
{
	UChaosWheeledVehicleMovementComponent* Move = Wheels();
	const RANDTune::FSpec Spec = RANDTune::Of(Model, Work, EngineStage);
	FullTorque = Spec.Torque;
	Blow = Spec.Blow;
	BlowFrom = Spec.BlowFrom;
	BlowFull = Spec.BlowFull;
	Lag = Spec.Lag;
	Fires = Spec.Beat;
	SteerShare = Spec.Steer;
	HandShare = Spec.Hands;
	FrontGrip = Spec.FrontGrip;
	RearGrip = Spec.RearGrip;
	FrontBrake = Spec.FrontBrake;
	RearBrake = Spec.RearBrake;
	BrakesAt = Work.Brakes;

	Move->ChassisHeight = 144.0f;
	Move->DragCoefficient = Spec.Drag;
	Move->DownforceCoefficient = Spec.Downforce;
	Move->bLegacyWheelFrictionPosition = true;

	static const TSubclassOf<UChaosVehicleWheel> Fronts[] = { URANDWheelFrontSoft::StaticClass(), URANDWheelFront::StaticClass(), URANDWheelFrontHeavy::StaticClass(), URANDWheelFrontHard::StaticClass() };
	static const TSubclassOf<UChaosVehicleWheel> Rears[] = { URANDWheelRearSoft::StaticClass(), URANDWheelRear::StaticClass(), URANDWheelRearHeavy::StaticClass(), URANDWheelRearHard::StaticClass() };
	Move->WheelSetups.SetNum(4);
	for (int32 i = 0; i < 4; ++i)
	{
		Move->WheelSetups[i].WheelClass = i < 2 ? Fronts[Spec.Springs] : Rears[Spec.Springs];
		Move->WheelSetups[i].BoneName = WheelBones[i];
		Move->WheelSetups[i].AdditionalOffset = FVector::ZeroVector;
	}

	// A real car's mass, balance and rotational inertia (the inertia factors undo
	// Chaos deriving it from the cabin box instead of the whole car).
	Move->Mass = Spec.Mass;
	Move->bEnableCenterOfMassOverride = true;
	Move->CenterOfMassOverride = FVector(Spec.Forward, 0.0f, Spec.High);
	Move->InertiaTensorScale = FVector(1.7f, 4.6f, 3.6f);

	Move->DifferentialSetup.DifferentialType = Spec.Drive == RANDTune::EDrive::Front ? EVehicleDifferential::FrontWheelDrive : Spec.Drive == RANDTune::EDrive::All ? EVehicleDifferential::AllWheelDrive : EVehicleDifferential::RearWheelDrive;
	Move->DifferentialSetup.FrontRearSplit = Spec.ToRear;

	Move->EngineSetup.MaxTorque = Spec.Torque;
	Move->EngineSetup.MaxRPM = Spec.Redline;
	Move->EngineSetup.EngineIdleRPM = 900.0f;
	Move->EngineSetup.EngineBrakeEffect = 0.25f;
	Move->EngineSetup.EngineRevUpMOI = 5.0f;
	Move->EngineSetup.EngineRevDownRate = 600.0f;
	FRichCurve* Torque = Move->EngineSetup.TorqueCurve.GetRichCurve();
	Torque->Reset();
	Torque->AddKey(0.0f, Spec.Curve[0]);
	Torque->AddKey(Spec.Redline * 0.357f, Spec.Curve[1]);
	Torque->AddKey(Spec.Redline * 0.643f, Spec.Curve[2]);
	Torque->AddKey(Spec.Redline, Spec.Curve[3]);

	Move->TransmissionSetup.bUseAutomaticGears = true;
	Move->TransmissionSetup.bUseAutoReverse = true;
	Move->TransmissionSetup.FinalRatio = Spec.Final;
	Move->TransmissionSetup.ChangeUpRPM = Spec.Redline * 0.857f;
	Move->TransmissionSetup.ChangeDownRPM = Spec.Redline * 0.286f;
	Move->TransmissionSetup.GearChangeTime = Spec.ChangeTime;
	Move->TransmissionSetup.TransmissionEfficiency = 0.9f;
	Move->TransmissionSetup.ForwardGearRatios = Spec.Gears;
	Move->TransmissionSetup.ReverseGearRatios = { 4.04f };

	Move->SteeringSetup.SteeringType = ESteeringType::Ackermann;
	Move->SteeringSetup.AngleRatio = 0.7f;
	// UpdateSteering decides the angle; Chaos would square it, delay it and cap it by speed again.
	FRichCurve* Steering = Move->SteeringSetup.SteeringCurve.GetRichCurve();
	Steering->Reset();
	Steering->AddKey(0.0f, 1.0f);
	Steering->AddKey(200.0f, 1.0f); // Chaos samples up to the last key, and never finishes if that is at 0
	Move->SteeringInputRate.InputCurveFunction = EInputFunctionType::LinearFunction;
	Move->SteeringInputRate.RiseRate = Move->SteeringInputRate.FallRate = 100.0f;
}

void ARANDVehicle::PreRegisterAllComponents()
{
	Super::PreRegisterAllComponents();
	// Chaos gets only the rigid cabin; everything outside it is the crumple zone.
	// In-memory change to Epic's physics asset, shared by every car.
	UPhysicsAsset* Physics = GetMesh()->GetPhysicsAsset();
	const USkeletalMesh* Rig = GetMesh()->GetSkeletalMeshAsset();
	if (!Physics || !Rig) return;
	const int32 Root = Physics->FindBodyIndex(Rig->GetRefSkeleton().GetBoneName(0));
	if (!Physics->SkeletalBodySetups.IsValidIndex(Root)) return;
	FKAggregateGeom& Shape = Physics->SkeletalBodySetups[Root]->AggGeom;
	const FBox& Cell = URANDCrashComponent::CabinCell;
	if (Shape.GetElementCount() == 1 && Shape.BoxElems.Num() == 1 && FMath::IsNearlyEqual(Shape.BoxElems[0].X, Cell.GetSize().X, 0.1f)) return;
	Shape.EmptyElements();
	FKBoxElem Cabin(Cell.GetSize().X, Cell.GetSize().Y, Cell.GetSize().Z);
	Cabin.Center = Cell.GetCenter();
	Shape.BoxElems.Add(Cabin);
	Physics->SkeletalBodySetups[Root]->InvalidatePhysicsData();
	Physics->SkeletalBodySetups[Root]->CreatePhysicsMeshes();
}

void ARANDVehicle::BecomeModel()
{
	Model = FMath::Clamp(Model, 0, RANDCars::Num - 1);
	UStaticMesh* Body = RANDCars::LoadMesh(Model);
	if (!Body) Model = 0;
	if (DisplayName == TEXT("car") && Model) DisplayName = GetInfo().Name;
	if (Model == 0) return;
	// One mesh with its glass in it, on the coupe's running gear.
	Chassis->EmptyOverrideMaterials();
	Chassis->SetStaticMesh(Body);
	Glass->SetStaticMesh(nullptr);
	const FBox Box = Body->GetBoundingBox();
	const FVector Centre = Box.GetCenter(), Half = Box.GetExtent();
	Hull->SetRelativeLocation(FVector(Centre.X, 0.0, 4.0 + (Box.Max.Z - 4.0) / 2.0));
	Hull->SetBoxExtent(FVector(Half.X - 7.0, Half.Y - 3.0, (Box.Max.Z - 4.0) / 2.0));
	Headlights->SetRelativeLocation(FVector(Box.Max.X - 12.0, 0.0, 70.0));
	if (Model == RANDCars::Police)
	{
		const auto Letter = [this](const TCHAR* Words, const FVector& At, float Yaw, float Size)
		{
			UTextRenderComponent* Text = NewObject<UTextRenderComponent>(this);
			Text->SetupAttachment(Chassis);
			Text->SetRelativeLocationAndRotation(At, FRotator(0.0f, Yaw, 0.0f));
			Text->SetHorizontalAlignment(EHTA_Center);
			Text->SetVerticalAlignment(EVRTA_TextCenter);
			Text->SetTextRenderColor(FColor(8, 28, 110));
			Text->SetWorldSize(Size);
			Text->SetText(FText::FromString(Words));
			Text->SetCullDistance(5500.0f);
			Text->RegisterComponent();
			Lettering.Add(Text);
		};
		Letter(TEXT("POLICE"), FVector(-42.0, 91.2, 55.0), 90.0f, 17.0f);
		Letter(TEXT("POLICE"), FVector(-42.0, -91.2, 55.0), -90.0f, 17.0f);
		Letter(TEXT("10111"), FVector(Box.Min.X - 0.5, 0.0, 79.0), 180.0f, 11.0f);
	}
	CameraBoom->SetRelativeLocation(FVector(0.0, 0.0, FMath::Max(95.0, Box.Max.Z * 0.72)));
	CameraBoom->TargetArmLength = 620.0f + FMath::Max(0.0f, static_cast<float>(Box.Max.Z) - 130.0f) * 1.2f;
	CameraRise = 75.0f + FMath::Max(0.0f, static_cast<float>(Box.Max.Z) - 130.0f) * 0.35f;
	// The components were registered as a coupe: make the physics again for this one.
	ConfigurePhysics();
	Wheels()->RecreatePhysicsState();
}

float ARANDVehicle::GetTorque() const { return FullTorque; }

void ARANDVehicle::Rebuild()
{
	ConfigurePhysics();
	Wheels()->RecreatePhysicsState();
	Wheels()->SetTargetGear(0, true); // the new gearbox is in neutral: say so, or it is never told to leave it
	Spool = 0.0f;
	ApplyMechanicalDamage();
	if (!IsOccupied()) SetParkedState(true);
}

float ARANDVehicle::GetSpool() const { return Blow > 0.0f ? Spool : -1.0f; }

void ARANDVehicle::UpdateTurbo(float DeltaSeconds)
{
	if (Blow <= 0.0f) return;
	// Exhaust drives it: nothing without revs and an open throttle, and it takes its time.
	const float Want = Wheels()->GetThrottleInput() > 0.1f ? FMath::Clamp((Wheels()->GetEngineRotationSpeed() - BlowFrom) / FMath::Max(1.0f, BlowFull - BlowFrom), 0.0f, 1.0f) : 0.0f;
	Spool = FMath::FInterpTo(Spool, Want, DeltaSeconds, 1.0f / FMath::Max(Want > Spool ? Lag : 0.18f, 0.03f));
	GiveTorque();
}

void ARANDVehicle::GiveTorque()
{
	const float Now = FullTorque * (1.0f + Blow * Spool) * EngineHealth * (bBoosting ? 1.75f : 1.0f) * (Fuel > 0.0f ? 1.0f : 0.16f);
	if (FMath::Abs(Now - Given) < 0.01f * FullTorque) return;
	Given = Now;
	Wheels()->SetMaxEngineTorque(Now);
}

void ARANDVehicle::SetPaint(const FLinearColor& Color)
{
	PaintColor = Color;
	for (int32 i = 0; i < Chassis->GetNumMaterials(); ++i)
	{
		UMaterialInstanceDynamic* Coat = Cast<UMaterialInstanceDynamic>(Chassis->GetMaterial(i));
		if (!Coat) Coat = Chassis->CreateAndSetMaterialInstanceDynamic(i);
		if (Coat) Coat->SetVectorParameterValue(TEXT("Paint Tint"), PaintColor);
	}
	for (UStaticMeshComponent* Part : Extras)
	{
		for (int32 i = 0; i < Part->GetNumMaterials(); ++i) if (UMaterialInstanceDynamic* Coat = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(i))) Coat->SetVectorParameterValue(TEXT("Paint Tint"), PaintColor);
	}
}

void ARANDVehicle::ForgetWork()
{
	EngineStage = TyreStage = 0;
	Work = FRANDCarWork();
	Fuel = 1.0f;
	SetPaint(PaintAtFirst);
	Rebuild();
	ApplyWork();
}

void ARANDVehicle::ApplyWork()
{
	const auto Coat = [](UStaticMeshComponent* Part, int32 Slot)
	{
		UMaterialInstanceDynamic* Out = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(Slot));
		return Out ? Out : Part->CreateAndSetMaterialInstanceDynamic(Slot);
	};
	const RANDGarage::FTone& Finish = RANDGarage::Finish(Work.Finish);
	const RANDGarage::FTone& Stripe = RANDGarage::Stripe(Work.Stripe);
	const RANDGarage::FTone& Tint = RANDGarage::Tint(Work.Tint);
	const auto Paint = [&](UStaticMeshComponent* Part, bool bBody)
	{
		for (int32 i = 0; i < Part->GetNumMaterials(); ++i)
		{
			const FString Slot = Part->GetMaterialSlotNames().IsValidIndex(i) ? Part->GetMaterialSlotNames()[i].ToString() : FString();
			UMaterialInstanceDynamic* Skin = Coat(Part, i);
			if (!Skin) continue;
			Skin->SetVectorParameterValue(TEXT("Paint Tint"), PaintColor);
			Skin->SetScalarParameterValue(TEXT("MetalPaintMetallic"), Work.Finish ? Finish.Metal : 0.6f); // the coupe's own name for it
			if (Slot == TEXT("Paint"))
			{
				Skin->SetScalarParameterValue(TEXT("Metal"), Finish.Metal);
				Skin->SetScalarParameterValue(TEXT("Roughness"), Finish.Rough);
				Skin->SetScalarParameterValue(TEXT("Stripe"), bBody && Work.Stripe > 0 ? 1.0f : 0.0f);
				Skin->SetVectorParameterValue(TEXT("Stripe Tint"), Stripe.Color);
			}
			else if (Slot == TEXT("Glass"))
			{
				Skin->SetVectorParameterValue(TEXT("Color"), Tint.Color);
				Skin->SetScalarParameterValue(TEXT("Metal"), Tint.Metal);
				Skin->SetScalarParameterValue(TEXT("Roughness"), Tint.Rough);
			}
		}
	};
	Paint(Chassis, true);

	for (UStaticMeshComponent* Wheel : WheelMeshes)
	{
		if (Work.Rims == 0)
		{
			if (Cast<UMaterialInstanceDynamic>(Wheel->GetMaterial(0))) Wheel->SetMaterial(0, nullptr);
			continue;
		}
		const RANDGarage::FTone& Rim = RANDGarage::Rims(Work.Rims);
		UMaterialInstanceDynamic* Skin = Coat(Wheel, 0);
		if (!Skin) continue;
		for (const TCHAR* Name : { TEXT("BaseColor1"), TEXT("BaseColor2") }) Skin->SetVectorParameterValue(Name, Rim.Color);
		for (const TCHAR* Name : { TEXT("Metallic1"), TEXT("Metallic2") }) Skin->SetScalarParameterValue(Name, Rim.Metal);
		for (const TCHAR* Name : { TEXT("Roughness1"), TEXT("Roughness2") }) Skin->SetScalarParameterValue(Name, Rim.Rough);
	}

	for (UStaticMeshComponent* Part : Extras) if (Part) Part->DestroyComponent();
	for (UTextRenderComponent* Text : Plates) if (Text) Text->DestroyComponent();
	Extras.Reset();
	Plates.Reset();
	const auto Fit = [&](const TCHAR* Name)
	{
		UStaticMesh* Mesh = RANDCars::LoadPart(Model, Name);
		if (!Mesh) return;
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
		Part->SetupAttachment(Chassis);
		Part->SetStaticMesh(Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->RegisterComponent();
		Extras.Add(Part);
		Paint(Part, false);
	};
	if (Work.Wing == 1) Fit(TEXT("Lip"));
	if (Work.Wing == 2) Fit(TEXT("Wing"));
	if (Work.bKit) Fit(TEXT("Kit"));
	if (Work.bScoop) Fit(TEXT("Scoop"));
	if (Work.Plate > 0)
	{
		// On the two plates of the body, whose places car_kit.py wrote down as a part of their own.
		if (const UStaticMesh* Where = RANDCars::LoadPart(Model, TEXT("Plates")))
		{
			const FBox Box = Where->GetBoundingBox();
			for (const bool bFront : { true, false })
			{
				UTextRenderComponent* Text = NewObject<UTextRenderComponent>(this);
				Text->SetupAttachment(Chassis);
				Text->SetRelativeLocationAndRotation(FVector(bFront ? Box.Max.X + 0.3 : Box.Min.X - 0.3, 0.0, bFront ? Box.Min.Z + 5.5 : Box.Max.Z - 5.5), FRotator(0.0f, bFront ? 0.0f : 180.0f, 0.0f));
				Text->SetHorizontalAlignment(EHTA_Center);
				Text->SetVerticalAlignment(EVRTA_TextCenter);
				Text->SetTextRenderColor(FColor(12, 14, 30));
				Text->SetWorldSize(FMath::Min(10.0f, 74.0f / FString(RANDGarage::Plate(Work.Plate)).Len()));
				Text->SetText(FText::FromString(RANDGarage::Plate(Work.Plate)));
				Text->SetCullDistance(3500.0f);
				Text->RegisterComponent();
				Plates.Add(Text);
			}
		}
	}

	if (Work.Neon > 0 && !Glow)
	{
		Glow = NewObject<UPointLightComponent>(this);
		Glow->SetupAttachment(Chassis);
		Glow->SetRelativeLocation(FVector(3.0, 0.0, 16.0));
		Glow->bUseInverseSquaredFalloff = false;
		Glow->LightFalloffExponent = 3.0f;
		Glow->SetAttenuationRadius(340.0f);
		Glow->SetCastShadows(false);
		Glow->MaxDrawDistance = 6000.0f;
		Glow->RegisterComponent();
	}
	if (Glow) Glow->SetLightColor(RANDGarage::Neon(Work.Neon).Color);
}

ARANDVehicle* ARANDVehicle::Create(UWorld* World, int32 Model, const FLinearColor& Paint, const FTransform& At)
{
	ARANDVehicle* Car = World ? World->SpawnActorDeferred<ARANDVehicle>(ARANDVehicle::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn) : nullptr;
	if (!Car) return nullptr;
	Car->Model = Model;
	Car->PaintColor = Paint;
	Car->FinishSpawning(At);
	return Car;
}

FRANDSavedCar ARANDVehicle::Describe() const
{
	FRANDSavedCar Out;
	Out.Model = Model;
	Out.Paint = PaintColor;
	Out.EngineStage = EngineStage;
	Out.TyreStage = TyreStage;
	Out.Work = Work;
	Out.Fuel = Fuel;
	Out.At = FTransform(FRotator(0.0f, GetActorRotation().Yaw, 0.0f), GetActorLocation());
	if (HasAnyFlags(RF_WasLoaded)) Out.MapName = GetFName();
	return Out;
}

ARANDVehicle* ARANDVehicle::Restore(UWorld* World, const FRANDSavedCar& Saved)
{
	const FTransform At(Saved.At.GetRotation(), Saved.At.GetLocation() + FVector(0.0, 0.0, 12.0));
	ARANDVehicle* Car = nullptr;
	if (!Saved.MapName.IsNone())
	{
		for (TActorIterator<ARANDVehicle> It(World); It && !Car; ++It) if (It->GetFName() == Saved.MapName && It->HasAnyFlags(RF_WasLoaded)) Car = *It;
	}
	if (Car)
	{
		Car->Crash->Repair();
		Car->PoseWheels();
		for (int32 i = 0; i < 4; ++i) Car->WheelMeshes[i]->SetRelativeTransform(Car->WheelRest[i]);
		Car->PlaceAt(At.GetLocation(), At.Rotator().Yaw);
		Car->SetPaint(Saved.Paint);
	}
	else Car = Create(World, Saved.Model, Saved.Paint, At);
	if (!Car) return nullptr;
	if (Saved.MapName.IsNone()) Car->PlaceAt(At.GetLocation(), At.Rotator().Yaw); // something may be standing there by now
	Car->EngineStage = FMath::Clamp(Saved.EngineStage, 0, MaxStage);
	Car->TyreStage = FMath::Clamp(Saved.TyreStage, 0, MaxStage);
	Car->Work = Saved.Work;
	Car->Fuel = FMath::Clamp(Saved.Fuel, 0.0f, 1.0f);
	Car->Rebuild();
	Car->ApplyWork();
	Car->Boost = Car->GetBoostFull();
	Car->bOwned = Car->bKept = true;
	return Car;
}

void ARANDVehicle::BeginPlay()
{
	Super::BeginPlay();
	bOwnedAtFirst = bOwned;
	PaintAtFirst = PaintColor;
	BecomeModel();
	ConfigureInputMappings();
	const FReferenceSkeleton& Rig = GetMesh()->GetSkeletalMeshAsset()->GetRefSkeleton();
	for (int32 i = 0; i < 4; ++i)
	{
		FTransform Bone;
		for (int32 b = Rig.FindBoneIndex(WheelBones[i]); b != INDEX_NONE; b = Rig.GetParentIndex(b)) Bone *= Rig.GetRefBonePose()[b];
		// One wheel mesh, rims outward: turned about for the left side.
		// Its hub is off centre, so slide it in along the axle until the tyre sits in the arch.
		const FQuat Unturn = Bone.GetRotation().Inverse();
		WheelRest[i] = FTransform(Unturn * FQuat(FRotator(0.0f, i % 2 == 0 ? 180.0f : 0.0f, 0.0f)), Unturn.RotateVector(FVector(0.0f, i % 2 == 0 ? 9.6f : -9.6f, 0.0f)));
		WheelMeshes[i]->SetRelativeTransform(WheelRest[i]);
	}
	for (int32 i = 0; i < Chassis->GetNumMaterials(); ++i) Chassis->CreateAndSetMaterialInstanceDynamic(i);
	SetPaint(PaintColor);
	if (Model) Crash->Initialise(GetMesh(), { Chassis });
	else Crash->Initialise(GetMesh(), { Chassis, Glass });
	Crash->OnCrash.AddUObject(this, &ARANDVehicle::HandleCrash);
	Crash->OnImpact.AddUObject(this, &ARANDVehicle::HandleImpact);
	ApplyTuning();
	SetParkedState(true);
}

void ARANDVehicle::ConfigureInputMappings()
{
	auto MapNegated = [this](UInputAction* Action, const FKey& Key)
	{
		VehicleMappingContext->MapKey(Action, Key).Modifiers.Add(NewObject<UInputModifierNegate>(this));
	};
	VehicleMappingContext->UnmapAll();
	VehicleMappingContext->MapKey(ThrottleAction, EKeys::W);
	VehicleMappingContext->MapKey(BrakeAction, EKeys::S);
	VehicleMappingContext->MapKey(SteerAction, EKeys::D);
	MapNegated(SteerAction, EKeys::A);
	VehicleMappingContext->MapKey(HandbrakeAction, EKeys::SpaceBar);
	VehicleMappingContext->MapKey(LookAction, EKeys::MouseX);
	VehicleMappingContext->MapKey(ExitAction, EKeys::F);
	VehicleMappingContext->MapKey(RadioAction, EKeys::R);
	VehicleMappingContext->MapKey(GarageAction, EKeys::T);
	VehicleMappingContext->MapKey(BoostAction, EKeys::LeftShift);
	VehicleMappingContext->MapKey(RepairAction, EKeys::BackSpace);
}

void ARANDVehicle::SetParkedState(bool bParked)
{
	UChaosWheeledVehicleMovementComponent* Move = Wheels();
	Move->SetThrottleInput(0.0f);
	Move->SetSteeringInput(0.0f);
	SteerInput = SteerWheel = Castor = 0.0f;
	Move->SetBrakeInput(0.0f);
	SetHandbrake(false);
	Move->SetHandbrakeInput(bParked);
	Move->SetParked(bParked);
}

float ARANDVehicle::GetEngineRpm() const { return EngineHealth > 0.02f ? FMath::Max(850.0f, Wheels()->GetEngineRotationSpeed()) : 0.0f; }
float ARANDVehicle::GetEngineLoad() const { return FMath::Clamp(Wheels()->GetThrottleInput(), 0.0f, 1.0f) * EngineHealth; }

bool ARANDVehicle::IsOnWheels() const
{
	// Not IsMovingOnGround(): Chaos vehicles never override it, so it is always false.
	int32 Down = 0;
	for (int32 i = 0; i < Wheels()->GetNumWheels(); ++i) Down += Wheels()->GetWheelState(i).bInContact;
	return Down >= 2;
}

float ARANDVehicle::GetTailSlide() const
{
	// At the rear axle: anywhere further forward swings sideways in a clean turn too.
	const FVector Tail = GetActorTransform().TransformPosition(FVector(WheelSpots[2].X, 0.0f, WheelSpots[2].Z));
	const FVector Local = GetActorTransform().InverseTransformVectorNoScale(GetMesh()->GetPhysicsLinearVelocityAtPoint(Tail));
	return Local.SizeSquared2D() > FMath::Square(100.0f) ? FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)) : 0.0f;
}

float ARANDVehicle::GetTyreSlip() const
{
	if (GetSpeedKmh() < 8.0f || !IsOnWheels()) return 0.0f;
	const float Slide = FMath::Abs(GetTailSlide());
	const float Sideways = FMath::Clamp((FMath::Min(Slide, 180.0f - Slide) - 5.0f) / 12.0f, 0.0f, 1.0f); // same thing in reverse
	const float Locked = Wheels()->GetHandbrakeInput() ? 0.8f : 0.0f;
	return FMath::Max(Sideways, Locked);
}

float ARANDVehicle::GetSpeedKmh() const
{
	return GetVelocity().Size() * 0.036f;
}

void ARANDVehicle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	PoseWheels();
	StrikePedestrians();
	LastVelocity = GetVelocity();
	UpdateBoost(DeltaSeconds);
	if (DriverCharacter) UpdateTurbo(DeltaSeconds);
	if (Extras.Num() + Plates.Num() > 0 && Crash->GetMaxCrush() > 30.0f)
	{
		// A bent car has lost its trimmings; the panel-beater puts them back.
		for (UStaticMeshComponent* Part : Extras) Part->SetVisibility(false);
		for (UTextRenderComponent* Text : Plates) Text->SetVisibility(false);
	}
	const URANDSkyComponent* Sky = URANDSkyComponent::Get(this);
	if (Glow) Glow->SetIntensity(Work.Neon > 0 && Sky ? 9.0f * FMath::Clamp(Sky->GetNight() * 1.4f, 0.0f, 1.0f) : 0.0f);
	const bool bLamps = IsOccupied() && Sky && Sky->GetNight() > 0.3f && Crash->GetDisplacement(FVector(225.0f, 0.0f, 60.0f)).Size() < 45.0f;
	if (Headlights->IsVisible() != bLamps) Headlights->SetVisibility(bLamps);
	// Letters do not bend with the panel they are on.
	if (Lettering.Num() > 0 && Crash->GetMaxCrush() > 14.0f)
	{
		for (UTextRenderComponent* Text : Lettering) Text->SetVisibility(false);
		Lettering.Reset();
	}
	if (Beacon && bSiren)
	{
		const float Beat = FMath::Frac(GetWorld()->GetTimeSeconds() * 1.9f);
		Beacon->SetIntensity(Beat < 0.12f || (Beat > 0.5f && Beat < 0.62f) ? 260.0f : 12.0f);
	}
	if (!IsOccupied()) return;

	UpdateSteering(DeltaSeconds);
	if (!DriverCharacter) return;

	// Speed opens the view up; an impact rattles it.
	Shake = FMath::FInterpTo(Shake, 0.0f, DeltaSeconds, 5.0f);
	const float Clock = GetWorld()->GetTimeSeconds();
	CameraBoom->SocketOffset = FVector(0.0f, FMath::Sin(Clock * 71.0f) * 26.0f * Shake, CameraRise + FMath::Sin(Clock * 53.0f + 1.0f) * 20.0f * Shake);
	ChaseCamera->SetRelativeRotation(FRotator(-8.0f, 0.0f, FMath::Sin(Clock * 47.0f) * 3.0f * Shake));
	ChaseCamera->SetFieldOfView(FMath::FInterpTo(ChaseCamera->FieldOfView, 88.0f + FMath::Min(GetSpeedKmh() * 0.12f, 18.0f) - Shake * 6.0f, DeltaSeconds, 6.0f));

	GetMesh()->SetAngularDamping(IsOnWheels() ? 0.0f : 3.0f);

	// Settle the camera back behind the car once the mouse has been still a while.
	if (GetWorld()->GetTimeSeconds() - LastLookTime > 1.5f)
	{
		const float Yaw = FMath::FInterpTo(FRotator::NormalizeAxis(CameraBoom->GetRelativeRotation().Yaw), 0.0f, DeltaSeconds, 2.0f);
		CameraBoom->SetRelativeRotation(FRotator(0.0f, Yaw, 0.0f));
	}

	// On its roof: flip it back after two seconds instead of stranding him.
	UpsideDownSeconds = GetMesh()->GetUpVector().Z < 0.2f ? UpsideDownSeconds + DeltaSeconds : 0.0f;
	if (UpsideDownSeconds > 2.0f)
	{
		UpsideDownSeconds = 0.0f;
		SetActorTransform(FTransform(FRotator(0.0f, GetActorRotation().Yaw, 0.0f), GetActorLocation() + FVector(0.0f, 0.0f, 80.0f)),
			false, nullptr, ETeleportType::TeleportPhysics);
		GetMesh()->SetPhysicsLinearVelocity(FVector::ZeroVector);
		GetMesh()->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	}
}

float ARANDVehicle::GetSteerLimit() const
{
	// A key is all or nothing, so full deflection means the most the front tyres can use at
	// this speed: the radius grip allows plus a few degrees of slip. More only scrubs.
	static const FVector2f Limits[] = { { 0, 35 }, { 20, 35 }, { 30, 31 }, { 50, 16 }, { 70, 10 }, { 100, 7 }, { 160, 4.8f } }; // km/h, degrees
	const float Speed = GetActorTransform().InverseTransformVectorNoScale(GetVelocity()).Size2D() * 0.036f;
	for (int32 i = 1; i < UE_ARRAY_COUNT(Limits); ++i)
	{
		if (Speed < Limits[i].X) return FMath::GetMappedRangeValueClamped(FVector2f(Limits[i - 1].X, Limits[i].X), FVector2f(Limits[i - 1].Y, Limits[i].Y), Speed);
	}
	return Limits[UE_ARRAY_COUNT(Limits) - 1].Y;
}

void ARANDVehicle::SetDriven(bool bNow)
{
	if (bDriven == bNow) return;
	bDriven = bNow;
	Wheels()->SetRequiresControllerForInputs(!bNow); // or the pedals of a car without a player in it do nothing
	SetParkedState(!bNow);
}

void ARANDVehicle::DriveBy(float InThrottle, float InBrake, float InStick, bool bInHandbrake)
{
	if (DriverCharacter) return;
	Wheels()->SetThrottleInput(InThrottle);
	Wheels()->SetBrakeInput(InBrake);
	SteerInput = InStick;
	SetHandbrake(bInHandbrake);
}

void ARANDVehicle::SetSiren(bool bOn)
{
	bSiren = bOn;
	for (int32 i = 0; i < Chassis->GetNumMaterials(); ++i)
	{
		if (UMaterialInstanceDynamic* Coat = Cast<UMaterialInstanceDynamic>(Chassis->GetMaterial(i))) Coat->SetScalarParameterValue(TEXT("Lit"), bOn ? 1.0f : 0.0f);
	}
	if (bOn && !Beacon)
	{
		Beacon = NewObject<UPointLightComponent>(this);
		Beacon->SetupAttachment(GetMesh());
		Beacon->SetRelativeLocation(FVector(-40.0, 0.0, 185.0));
		Beacon->SetIntensityUnits(ELightUnits::Candelas);
		Beacon->SetLightColor(FLinearColor(0.05f, 0.18f, 1.0f));
		Beacon->SetAttenuationRadius(1500.0f);
		Beacon->SetCastShadows(false);
		Beacon->RegisterComponent();
	}
	if (Beacon) Beacon->SetVisibility(bOn);
}

void ARANDVehicle::UpdateSteering(float DeltaSeconds)
{
	// Hands, not a switch: a quarter of a second to the stop, quicker back.
	const bool bUnwinding = SteerInput * SteerWheel < 0.0f || FMath::Abs(SteerInput) < 0.1f;
	SteerWheel = FMath::FInterpConstantTo(SteerWheel, SteerInput, DeltaSeconds, (bUnwinding ? 7.0f : 4.0f) * HandShare);

	const float Speed = GetActorTransform().InverseTransformVectorNoScale(GetVelocity()).Size2D() * 0.036f;
	const float Limit = FMath::Min(35.0f, GetSteerLimit() * SteerShare);

	// Sideways, the wheels have to point where the car is going, not where it is facing.
	// Hands off, castor pulls them there; steering into the slide adds to it; asking for
	// more turn overrules it. Eased in and out, so the wheels never snap.
	const float Slide = GetTailSlide();
	const float Beyond = FMath::Sign(Slide) * FMath::Max(FMath::Abs(Slide) - 2.0f, 0.0f);
	const float Into = SteerWheel * FMath::Sign(Slide); // 1: steering into it, -1: asking for more
	const float Wanted = 1.4f * Beyond * FMath::Clamp(1.0f + Into, 0.0f, 1.0f) // past straight ahead, so the nose follows
		* FMath::GetMappedRangeValueClamped(FVector2f(8.0f, 16.0f), FVector2f(0.0f, 1.0f), Speed)
		* FMath::GetMappedRangeValueClamped(FVector2f(75.0f, 100.0f), FVector2f(1.0f, 0.0f), FMath::Abs(Slide));
	Castor = FMath::FInterpConstantTo(Castor, FMath::Clamp(Wanted, -35.0f, 35.0f), DeltaSeconds, 250.0f);
	const float Angle = (SteerWheel + SteerPull) * Limit + Castor;
	Wheels()->SetSteeringInput(FMath::Clamp(Angle / 35.0f, -1.0f, 1.0f));
}

void ARANDVehicle::SetHandbrake(bool bOn)
{
	Wheels()->SetHandbrakeInput(bOn);
	if (bHandbrake == bOn) return;
	bHandbrake = bOn;
	ApplyGrip();
}

void ARANDVehicle::ApplyGrip()
{
	const float Rubber = GetInfo().Grip * (1.0f + 0.07f * TyreStage + 0.05f * Work.Springs);
	for (int32 i = 0; i < 4; ++i)
	{
		const float Bent = FMath::Clamp(WheelShift[i].Size() / 35.0f, 0.0f, 1.0f);
		Wheels()->SetWheelFrictionMultiplier(i, Rubber * (i < 2 ? FrontGrip : RearGrip) * (bHandbrake && i >= 2 ? LockedGrip : TyreGrip[i]) * (1.0f - 0.6f * Bent));
	}
}

// --- IInteractable ----------------------------------------------------------

FText ARANDVehicle::GetInteractionPrompt_Implementation() const
{
	return FText::FromString(FString::Printf(TEXT("[E]  %s %s"), bOwned ? TEXT("Drive") : TEXT("Steal the"), *DisplayName));
}

bool ARANDVehicle::CanInteract_Implementation(const AActor*) const { return !IsOccupied(); }

void ARANDVehicle::OnInteract_Implementation(AActor* Interactor)
{
	ARANDCharacter* Character = Cast<ARANDCharacter>(Interactor);
	APlayerController* PC = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (!PC || IsOccupied()) return;

	SetLifeSpan(0.0f); // whoever was coming to fetch it is too late
	DriverCharacter = Character;
	SavedController = PC;

	Character->SetDriving(this);
	if (!bOwned)
	{
		// Once he is in it, so that it is the car they are told to look for.
		bOwned = true; // His now, as far as he is concerned: getting back in is not a second theft.
		if (UWantedComponent* Heat = Character->GetWantedComponent()) Heat->AddHeat(EAgency::SAPS, TheftHeat);
	}
	PC->Possess(this);
	if (UEnhancedInputLocalPlayerSubsystem* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		// Above the on-foot contexts, so R is the radio in here and reload out there.
		Input->AddMappingContext(VehicleMappingContext, 5);
	}
	CameraBoom->SetRelativeRotation(FRotator::ZeroRotator);
	SetParkedState(false);
	RadioComponent->SetPlaying(true);
	URANDAudio::Play(this, ERANDSound::Door);
	ARANDHUD::Hint(this, TEXT("Drive"), TEXT("W S A D to drive, Space for the handbrake, F to get out. R changes the station."));
}

void ARANDVehicle::ExitVehicle()
{
	if (!DriverCharacter || !SavedController) return;

	APlayerController* PC = Cast<APlayerController>(SavedController);
	ARANDCharacter* Driver = DriverCharacter;
	RadioComponent->SetPlaying(false);
	URANDAudio::Play(this, ERANDSound::Door);
	bHeld = false;
	SetParkedState(true);
	if (UEnhancedInputLocalPlayerSubsystem* Input = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr)
	{
		Input->RemoveMappingContext(VehicleMappingContext);
	}

	// Driver's door first (right-hand drive), then the other side, then the roof.
	const FVector Base = GetActorLocation();
	const FVector Right = FRotationMatrix(FRotator(0.0f, GetActorRotation().Yaw, 0.0f)).GetUnitAxis(EAxis::Y);
	const FVector Spots[] = { Base + Right * 210.0f, Base - Right * 210.0f, Base + FVector(0.0f, 0.0f, 260.0f) };
	const float Yaw = GetActorRotation().Yaw;

	DriverCharacter = nullptr;
	SavedController = nullptr;
	bWantsBoost = false;
	Driver->SetDriving(nullptr);
	for (const FVector& Spot : Spots)
	{
		if (Driver->TeleportTo(Spot + FVector(0.0f, 0.0f, 110.0f), FRotator(0.0f, Yaw, 0.0f))) break;
	}
	if (PC)
	{
		PC->Possess(Driver);
		PC->SetControlRotation(FRotator(-10.0f, Yaw, 0.0f));
	}
}

// --- Input ------------------------------------------------------------------

void ARANDVehicle::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		for (const ETriggerEvent Event : { ETriggerEvent::Triggered, ETriggerEvent::Completed })
		{
			EIC->BindAction(ThrottleAction, Event, this, &ARANDVehicle::Throttle);
			EIC->BindAction(BrakeAction, Event, this, &ARANDVehicle::Brake);
			EIC->BindAction(SteerAction, Event, this, &ARANDVehicle::Steer);
		}
		EIC->BindAction(HandbrakeAction, ETriggerEvent::Started, this, &ARANDVehicle::HandbrakeOn);
		EIC->BindAction(HandbrakeAction, ETriggerEvent::Completed, this, &ARANDVehicle::HandbrakeOff);
		EIC->BindAction(LookAction, ETriggerEvent::Triggered, this, &ARANDVehicle::Look);
		EIC->BindAction(ExitAction, ETriggerEvent::Started, this, &ARANDVehicle::HandleExit);
		EIC->BindAction(RepairAction, ETriggerEvent::Started, this, &ARANDVehicle::HandleRepair);
		EIC->BindAction(RadioAction, ETriggerEvent::Started, this, &ARANDVehicle::HandleRadio);
		EIC->BindAction(GarageAction, ETriggerEvent::Started, this, &ARANDVehicle::HandleGarage);
		EIC->BindAction(BoostAction, ETriggerEvent::Started, this, &ARANDVehicle::BoostOn);
		EIC->BindAction(BoostAction, ETriggerEvent::Completed, this, &ARANDVehicle::BoostOff);
	}
}

void ARANDVehicle::Throttle(const FInputActionValue& Value) { Wheels()->SetThrottleInput(bHeld ? 0.0f : Value.Get<float>()); }
void ARANDVehicle::Brake(const FInputActionValue& Value) { Wheels()->SetBrakeInput(bHeld ? 0.0f : Value.Get<float>()); }
void ARANDVehicle::Steer(const FInputActionValue& Value) { SteerInput = bHeld ? 0.0f : Value.Get<float>(); }
void ARANDVehicle::HandbrakeOn(const FInputActionValue&) { SetHandbrake(true); }
void ARANDVehicle::HandbrakeOff(const FInputActionValue&) { SetHandbrake(bHeld); }

void ARANDVehicle::SetHeld(bool bOn)
{
	bHeld = bOn;
	Wheels()->SetThrottleInput(0.0f);
	Wheels()->SetBrakeInput(0.0f);
	SteerInput = 0.0f;
	SetHandbrake(bOn);
}
void ARANDVehicle::HandleRepair(const FInputActionValue&)
{
	URANDEconomyComponent* Econ = DriverCharacter ? DriverCharacter->GetEconomyComponent() : nullptr;
	if (GetSpeedKmh() > 5.0f || Crash->IsSimulating()) { ARANDHUD::Notify(this, TEXT("Stop the car before calling the panel-beater"), RANDUI::Bad); return; }
	if (!Econ || Crash->GetMaxCrush() < 0.5f) { ARANDHUD::Notify(this, TEXT("Nothing to fix"), RANDUI::Dim); return; }
	const float Bill = FMath::Min(GetRepairCost(), Econ->GetBalance());
	if (!Repair()) { ARANDHUD::Notify(this, TEXT("No room to work on it here"), RANDUI::Bad); return; }
	if (Bill > 0.0f) Econ->DeductFunds(Bill, TEXT("Panel-beater call-out"));
}

void ARANDVehicle::HandleExit(const FInputActionValue&)
{
	if (Crash->IsSimulating()) return; // not halfway through a wall
	const float Speed = GetSpeedKmh();
	const FVector Rolling = GetVelocity();
	ARANDCharacter* Driver = DriverCharacter;
	ExitVehicle();
	if (!Driver || Speed < 15.0f) return;
	Driver->LaunchCharacter(Rolling * 0.6f + FVector(0.0f, 0.0f, 120.0f), true, true);
	UGameplayStatics::ApplyDamage(Driver, (Speed - 10.0f) * 1.2f, nullptr, this, UDamageType::StaticClass());
}
void ARANDVehicle::HandleRadio(const FInputActionValue&) { RadioComponent->CycleStation(); }
void ARANDVehicle::HandleGarage(const FInputActionValue&)
{
	if (GetSpeedKmh() > 5.0f) { ARANDHUD::Notify(this, TEXT("Stop the car first"), RANDUI::Bad); return; }
	if (!RANDGarage::CanWorkHere(*this)) { ARANDHUD::Notify(this, TEXT("In one of your garages, or outside a workshop"), RANDUI::Dim); return; }
	RANDGarage::Open(*this);
}
void ARANDVehicle::BoostOn(const FInputActionValue&)
{
	bWantsBoost = true;
	if (Work.Nitrous == 0) ARANDHUD::Hint(this, TEXT("Nitrous"), TEXT("Shift is for nitrous. A garage can fit it."));
}
void ARANDVehicle::BoostOff(const FInputActionValue&) { bWantsBoost = false; }

void ARANDVehicle::UpdateBoost(float DeltaSeconds)
{
	const float Full = GetBoostFull();
	const bool bNow = bWantsBoost && DriverCharacter && Boost > 0.0f && Wheels()->GetThrottleInput() > 0.1f && IsOnWheels() && EngineHealth > 0.2f;
	Boost = FMath::Clamp(Boost + (bNow ? -DeltaSeconds : DeltaSeconds * Full / 25.0f), 0.0f, Full);
	if (Boost <= 0.0f) bWantsBoost = false; // he has to press again
	if (bNow == bBoosting) return;
	bBoosting = bNow;
	GiveTorque();
}

void ARANDVehicle::Look(const FInputActionValue& Value)
{
	LastLookTime = GetWorld()->GetTimeSeconds();
	CameraBoom->AddLocalRotation(FRotator(0.0f, Value.Get<float>() * 1.5f * FRANDOptions::Get().Sensitivity, 0.0f));
}

// --- Crashes ----------------------------------------------------------------

void ARANDVehicle::StrikePedestrians()
{
	const float Speed = LastVelocity.Size() * 0.036f;
	// Standing still and run into by somebody else, police as a rule: whoever he is pushed into is not on his account.
	if (Crash->IsShoved()) ShovedAt = GetWorld()->GetTimeSeconds();
	const bool bHis = DriverCharacter && (GetWorld()->GetTimeSeconds() - ShovedAt > 1.5 || Wheels()->GetThrottleInput() > 0.3f);
	if (Speed < 1.0f) return;
	TArray<FOverlapResult> Hits;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CarStrike), false, this);
	GetWorld()->OverlapMultiByObjectType(Hits, Hull->GetComponentLocation(), Hull->GetComponentQuat(),
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeBox(Hull->GetScaledBoxExtent() + FVector(12.0f)), Params);
	for (const FOverlapResult& Hit : Hits)
	{
		ARANDCharacter_NPC* Victim = Cast<ARANDCharacter_NPC>(Hit.GetActor());
		if (!Victim || !Victim->GetHealthComponent() || Victim->GetHealthComponent()->IsDead()) continue;
		// Only people in its path: brushing past a parked-in pedestrian is not a collision.
		if (((Victim->GetActorLocation() - GetActorLocation()) | LastVelocity) <= 0.0f) continue;
		if (Speed < 10.0f || Victim->GetHealthComponent()->bInvulnerable)
		{
			// A nudge, or someone the story needs: they jump clear of the bumper.
			const FVector Side = GetActorRightVector() * (((Victim->GetActorLocation() - GetActorLocation()) | GetActorRightVector()) >= 0.0 ? 1.0 : -1.0);
			Victim->Dodge(Side * FMath::Clamp(Speed * 16.0f, 220.0f, 520.0f));
			continue;
		}
		UWantedComponent* Heat = bHis ? DriverCharacter->GetWantedComponent() : nullptr;
		const float Before = Heat ? Heat->GetRawHeat(EAgency::SAPS) : 0.0f;
		const bool bEnemy = Victim->IsHostile();
		// About 40 km/h upward is usually fatal.
		if (!Victim->Strike(LastVelocity, (Speed - 5.0f) * 3.0f, bHis ? GetController() : nullptr, this)) continue;
		if (!bHis) continue;
		if (Heat) DriverCharacter->AnswerForViolence(20.0f, Before, bEnemy);
		ARANDCharacter_NPC::AlertNearby(this, Victim->GetActorLocation(), 1800.0f);
	}
}

void ARANDVehicle::HandleImpact(float G, FVector Direction)
{
	const float Hardness = FMath::Clamp(G / 30.0f, 0.0f, 1.0f);
	if (DriverCharacter)
	{
		Shake = FMath::Max(Shake, Hardness);
		if (G > 8.0f) if (ARANDHUD* HUD = ARANDHUD::Get(this)) HUD->Flash(Hardness * 0.8f);
	}
	URANDAudio::Play(this, ERANDSound::Crash, GetActorLocation(), FMath::Clamp(G / 22.0f, 0.15f, 1.3f));
	if (G < 10.0f) return;

	// Trim and glass, thrown on from the corner that was hit.
	UStaticMesh* Shard = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	const FVector From = GetActorLocation() - Direction * 190.0f + FVector(0.0f, 0.0f, 60.0f);
	for (int32 i = 0; i < 5; ++i)
	{
		AStaticMeshActor* Bit = GetWorld()->SpawnActor<AStaticMeshActor>(From + FMath::VRand() * 45.0f, FRotator(FMath::FRand() * 360.0f, FMath::FRand() * 360.0f, 0.0f));
		if (!Bit) continue;
		Bit->SetMobility(EComponentMobility::Movable);
		UStaticMeshComponent* Part = Bit->GetStaticMeshComponent();
		Part->SetStaticMesh(Shard);
		if (UMaterialInstanceDynamic* Skin = Part->CreateAndSetMaterialInstanceDynamicFromMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RAND/Materials/M_Flat.M_Flat"))))
		{
			Skin->SetVectorParameterValue(TEXT("Color"), i < 3 ? PaintColor : FLinearColor(0.05f, 0.05f, 0.05f));
		}
		Bit->SetActorScale3D(FVector(FMath::FRandRange(0.06f, 0.24f), FMath::FRandRange(0.04f, 0.14f), 0.015f));
		Part->SetCollisionProfileName(TEXT("PhysicsActor"));
		Part->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
		Part->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Part->SetSimulatePhysics(true);
		Part->SetMassOverrideInKg(NAME_None, 1.0f, true);
		Part->SetPhysicsLinearVelocity(LastVelocity * FMath::FRandRange(0.2f, 0.7f) + FMath::VRand() * 260.0f + FVector(0.0f, 0.0f, 220.0f));
		Part->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 700.0f);
		Bit->SetLifeSpan(9.0f);
	}
}

void ARANDVehicle::HandleCrash(float DeltaVKmh, float PeakG)
{
	ApplyMechanicalDamage();
	if (!DriverCharacter) return;
	if (DeltaVKmh > 25.0f) ARANDCharacter_NPC::AlertNearby(this, GetActorLocation(), 1800.0f);
	// Belts and bags: nothing below 45 km/h of speed change, about 30 at 100. One accident never takes more than
	// 60, so a man who sets out healthy walks away from it; a second one before he has seen to himself is another matter.
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - HurtAt > 5.0) HurtSoFar = 0.0f;
	HurtAt = Now;
	const float Hurt = FMath::Min(0.16f * FMath::Pow(FMath::Max(DeltaVKmh - 45.0f, 0.0f), 1.3f) * (1.0f - 0.2f * Work.Cage), 60.0f - HurtSoFar);
	HurtSoFar += FMath::Max(Hurt, 0.0f);
	if (Hurt > 0.5f) UGameplayStatics::ApplyDamage(DriverCharacter, Hurt, nullptr, this, UDamageType::StaticClass());
}

void ARANDVehicle::ApplyMechanicalDamage()
{
	UChaosWheeledVehicleMovementComponent* Move = Wheels();
	const float Radiator = Crash->GetDisplacement(FVector(215.0f, 0.0f, 50.0f)).Size();
	EngineHealth = 1.0f - FMath::Clamp((Radiator - 15.0f - 8.0f * Work.Cage) / 45.0f, 0.0f, 1.0f);
	FullTorque = RANDTune::Of(Model, Work, EngineStage).Torque;
	bBoosting = false;
	Given = -1.0f;
	GiveTorque();
	for (int32 i = 0; i < 4 && i < Move->Wheels.Num(); ++i)
	{
		const UChaosVehicleWheel* Was = Move->Wheels[i] ? Move->Wheels[i]->GetClass()->GetDefaultObject<UChaosVehicleWheel>() : nullptr;
		if (!Was) continue;
		Move->SetWheelMaxBrakeTorque(i, Was->MaxBrakeTorque * (i < 2 ? FrontBrake : RearBrake) * (1.0f + 0.18f * Work.Brakes) / (1.0f + 0.18f * BrakesAt));
	}

	for (int32 i = 0; i < 4; ++i)
	{
		WheelShift[i] = Crash->GetDisplacement(WheelSpots[i]).GetClampedToMaxSize(45.0f);
		const float Bent = WheelShift[i].Size();
		bWheelBent[i] = Bent > 18.0f;
		// Bodywork folded onto the tyre drags it.
		Move->SetTorqueCombineMethod(bWheelBent[i] ? ETorqueCombineMethod::Additive : ETorqueCombineMethod::None, i);
	}
	ApplyGrip();
	// One front wheel pushed back, or both shoved sideways, and it pulls to the side that was hit.
	const float Pull = FMath::Clamp((WheelShift[0].X - WheelShift[1].X) * 0.008f + (WheelShift[0].Y + WheelShift[1].Y) * 0.006f, -0.45f, 0.45f);
	SteerPull = Pull * FMath::Abs(Pull); // a light knock is a nuisance, a heavy one a fight
}

void ARANDVehicle::PoseWheels()
{
	if (Crash->GetMaxCrush() <= 0.0f) return;
	const FQuat Car = GetMesh()->GetComponentQuat();
	for (int32 i = 0; i < 4; ++i)
	{
		if (Crash->IsSimulating()) WheelShift[i] = Crash->GetDisplacement(WheelSpots[i]).GetClampedToMaxSize(45.0f);
		if (bWheelBent[i]) Wheels()->SetBrakeTorque((WheelShift[i].Size() - 18.0f) * 25.0f, i);
		if (WheelShift[i].IsNearlyZero(0.5f)) continue;
		// The bone spins, so work out the bent pose in car space and hand back a local one.
		const FTransform Bone = GetMesh()->GetSocketTransform(WheelBones[i]);
		const FQuat Bend = Car * FQuat(FRotator(0.0f, (WheelShift[i].X * (i % 2 ? 1 : -1)) * 0.5f, WheelShift[i].Y * 0.6f)) * Car.Inverse();
		const FQuat Hub = Bend * Bone.GetRotation();
		const FTransform Bent(Hub * WheelRest[i].GetRotation(), Bone.GetLocation() + Car.RotateVector(WheelShift[i]) + Hub.RotateVector(WheelRest[i].GetTranslation()));
		WheelMeshes[i]->SetRelativeTransform(Bent.GetRelativeTransform(Bone));
	}
}

bool ARANDVehicle::IsBent() const { return Crash->GetMaxCrush() > 1.5f || EngineHealth < 0.98f; }

float ARANDVehicle::GetRepairCost() const
{
	const URANDEveryday* Days = URANDEveryday::Get(this);
	return (1500.0f + Crash->GetMaxCrush() * 100.0f + (EngineHealth <= 0.0f ? 10000.0f : 0.0f)) * (bKept && Days && Days->IsInsured() ? 0.3f : 1.0f);
}

bool ARANDVehicle::FindRoomFor(FVector& OutLocation, int32 Tries, bool bWholeCars) const
{
	const FQuat Level(FRotator(0.0f, GetActorRotation().Yaw, 0.0f));
	FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
	Solid.AddObjectTypesToQuery(ECC_PhysicsBody);
	Solid.AddObjectTypesToQuery(ECC_Vehicle);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CarRoom), false, this);
	if (DriverCharacter) Params.AddIgnoredActor(DriverCharacter);
	for (int32 Try = 0; Try < Tries; ++Try)
	{
		// Here, then back a bit, forward a bit, back further...
		const float Along = (Try + 1) / 2 * 50.0f * (Try % 2 ? -1.0f : 1.0f);
		OutLocation = GetActorLocation() + Level.GetForwardVector() * Along;
		TArray<FOverlapResult> Hits;
		GetWorld()->OverlapMultiByObjectType(Hits, OutLocation + Level.RotateVector(FVector(12.0f, 0.0f, 85.0f)), Level, Solid, FCollisionShape::MakeBox(FVector(Model ? Hull->GetUnscaledBoxExtent().X + 14.0 : 245.0, 116.0, 42.0)), Params);
		if (!Hits.ContainsByPredicate([bWholeCars](const FOverlapResult& Hit)
		{
			return Hit.GetComponent() && ((bWholeCars && Cast<ARANDVehicle>(Hit.GetActor())) || Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Vehicle) == ECR_Block);
		})) return true;
	}
	return false;
}

void ARANDVehicle::PlaceAt(const FVector& Location, float Yaw)
{
	const auto Put = [this, Yaw](const FVector& At)
	{
		SetActorTransform(FTransform(FRotator(0.0f, Yaw, 0.0f), At), false, nullptr, ETeleportType::TeleportPhysics);
		GetMesh()->SetPhysicsLinearVelocity(FVector::ZeroVector);
		GetMesh()->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		LastVelocity = FVector::ZeroVector;
	};
	Put(Location);
	FVector Room;
	if (FindRoomFor(Room, 48, true) && !Room.Equals(Location, 1.0)) Put(Room);
}

bool ARANDVehicle::Repair()
{
	FVector Room;
	if (!FindRoomFor(Room)) return false;
	Crash->Repair();
	for (int32 i = 0; i < 4; ++i) WheelMeshes[i]->SetRelativeTransform(WheelRest[i]);
	ApplyMechanicalDamage(); // reads zero displacement: restores power, grip and tracking
	ApplyWork();
	SetActorTransform(FTransform(FRotator(0.0f, GetActorRotation().Yaw, 0.0f), Room + FVector(0.0f, 0.0f, 15.0f)),
		false, nullptr, ETeleportType::TeleportPhysics);
	GetMesh()->SetPhysicsLinearVelocity(FVector::ZeroVector);
	GetMesh()->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	return true;
}

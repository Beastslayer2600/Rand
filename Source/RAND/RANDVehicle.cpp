// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDVehicle.h"
#include "RANDVehicleWheels.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCrashSim.h"
#include "HealthComponent.h"
#include "WantedComponent.h"
#include "RANDRadioComponent.h"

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
	constexpr float EngineTorque = 420.0f;
	constexpr float TyreGrip[] = { 1.7f, 1.7f, 1.8f, 1.8f };
}

ARANDVehicle::ARANDVehicle()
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
		if (i % 2 == 0) Wheel->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
		WheelMeshes.Add(Wheel);
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetMesh());
	CameraBoom->TargetArmLength = 620.0f;
	CameraBoom->SocketOffset = FVector(0.0f, 0.0f, 170.0f);
	CameraBoom->ProbeChannel = ECC_Camera;
	CameraBoom->bInheritPitch = false;
	CameraBoom->bInheritRoll = false;
	CameraBoom->bEnableCameraRotationLag = true;
	CameraBoom->CameraRotationLagSpeed = 4.0f;

	ChaseCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ChaseCamera"));
	ChaseCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	ChaseCamera->SetRelativeRotation(FRotator(-8.0f, 0.0f, 0.0f));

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

	ConfigurePhysics();
}

UChaosWheeledVehicleMovementComponent* ARANDVehicle::Wheels() const
{
	return CastChecked<UChaosWheeledVehicleMovementComponent>(GetVehicleMovement());
}

void ARANDVehicle::ConfigurePhysics()
{
	UChaosWheeledVehicleMovementComponent* Move = Wheels();
	Move->ChassisHeight = 144.0f;
	Move->DragCoefficient = 0.31f;
	Move->bLegacyWheelFrictionPosition = true;

	Move->WheelSetups.SetNum(4);
	for (int32 i = 0; i < 4; ++i)
	{
		Move->WheelSetups[i].WheelClass = i < 2 ? URANDWheelFront::StaticClass() : URANDWheelRear::StaticClass();
		Move->WheelSetups[i].BoneName = WheelBones[i];
		Move->WheelSetups[i].AdditionalOffset = FVector::ZeroVector;
	}

	// A real coupe's mass, balance and rotational inertia (the inertia factors undo
	// Chaos deriving it from the cabin box instead of the whole car).
	Move->Mass = 1500.0f;
	Move->bEnableCenterOfMassOverride = true;
	Move->CenterOfMassOverride = FVector(5.0f, 0.0f, 42.0f);
	Move->InertiaTensorScale = FVector(1.7f, 4.6f, 3.6f);

	Move->EngineSetup.MaxTorque = EngineTorque;
	Move->EngineSetup.MaxRPM = 7000.0f;
	Move->EngineSetup.EngineIdleRPM = 900.0f;
	Move->EngineSetup.EngineBrakeEffect = 0.25f;
	Move->EngineSetup.EngineRevUpMOI = 5.0f;
	Move->EngineSetup.EngineRevDownRate = 600.0f;
	FRichCurve* Torque = Move->EngineSetup.TorqueCurve.GetRichCurve();
	Torque->Reset();
	Torque->AddKey(0.0f, 0.75f);
	Torque->AddKey(2500.0f, 0.95f);
	Torque->AddKey(4500.0f, 1.0f);
	Torque->AddKey(7000.0f, 0.75f);

	Move->TransmissionSetup.bUseAutomaticGears = true;
	Move->TransmissionSetup.bUseAutoReverse = true;
	Move->TransmissionSetup.FinalRatio = 2.81f;
	Move->TransmissionSetup.ChangeUpRPM = 6000.0f;
	Move->TransmissionSetup.ChangeDownRPM = 2000.0f;
	Move->TransmissionSetup.GearChangeTime = 0.2f;
	Move->TransmissionSetup.TransmissionEfficiency = 0.9f;
	Move->TransmissionSetup.ForwardGearRatios = { 4.25f, 2.52f, 1.66f, 1.22f, 1.0f };
	Move->TransmissionSetup.ReverseGearRatios = { 4.04f };

	Move->SteeringSetup.SteeringType = ESteeringType::Ackermann;
	Move->SteeringSetup.AngleRatio = 0.7f;
	FRichCurve* Steering = Move->SteeringSetup.SteeringCurve.GetRichCurve();
	Steering->Reset();
	// A key is all or nothing, so cap the wheel near the tyres' best slip angle for the speed.
	Steering->AddKey(0.0f, 1.0f);
	Steering->AddKey(20.0f, 0.85f);
	Steering->AddKey(40.0f, 0.5f);
	Steering->AddKey(60.0f, 0.35f);
	Steering->AddKey(100.0f, 0.2f);
	Steering->AddKey(160.0f, 0.14f);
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

void ARANDVehicle::BeginPlay()
{
	Super::BeginPlay();
	ConfigureInputMappings();
	for (int32 i = 0; i < Chassis->GetNumMaterials(); ++i)
	{
		if (UMaterialInstanceDynamic* Paint = Chassis->CreateAndSetMaterialInstanceDynamic(i))
		{
			Paint->SetVectorParameterValue(TEXT("Paint Tint"), PaintColor);
		}
	}
	Crash->Initialise(GetMesh(), { Chassis, Glass });
	Crash->OnCrash.AddUObject(this, &ARANDVehicle::HandleCrash);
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
	VehicleMappingContext->MapKey(RepairAction, EKeys::BackSpace);
}

void ARANDVehicle::SetParkedState(bool bParked)
{
	UChaosWheeledVehicleMovementComponent* Move = Wheels();
	Move->SetThrottleInput(0.0f);
	Move->SetSteeringInput(0.0f);
	SteerInput = SteerWheel = 0.0f;
	Move->SetBrakeInput(0.0f);
	Move->SetHandbrakeInput(bParked);
	Move->SetParked(bParked);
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
	if (!DriverCharacter) return;

	// Hands, not a switch: about a third of a second lock to lock, and bent suspension pulls.
	SteerWheel = FMath::FInterpConstantTo(SteerWheel, SteerInput, DeltaSeconds, FMath::Abs(SteerInput) < 0.1f ? 5.0f : 3.0f);
	Wheels()->SetSteeringInput(FMath::Clamp(SteerWheel + SteerPull, -1.0f, 1.0f));

	GetMesh()->SetAngularDamping(Wheels()->IsMovingOnGround() ? 0.0f : 3.0f);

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

	DriverCharacter = Character;
	SavedController = PC;

	if (!bOwned)
	{
		if (UWantedComponent* Heat = Character->GetWantedComponent()) Heat->AddHeat(EAgency::SAPS, TheftHeat);
		bOwned = true; // His now, as far as he is concerned: getting back in is not a second theft.
	}

	Character->SetDriving(this);
	PC->Possess(this);
	if (UEnhancedInputLocalPlayerSubsystem* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		// Above the on-foot contexts, so R is the radio in here and reload out there.
		Input->AddMappingContext(VehicleMappingContext, 5);
	}
	CameraBoom->SetRelativeRotation(FRotator::ZeroRotator);
	SetParkedState(false);
	RadioComponent->SetPlaying(true);
}

void ARANDVehicle::ExitVehicle()
{
	if (!DriverCharacter || !SavedController) return;

	APlayerController* PC = Cast<APlayerController>(SavedController);
	ARANDCharacter* Driver = DriverCharacter;
	RadioComponent->SetPlaying(false);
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
	}
}

void ARANDVehicle::Throttle(const FInputActionValue& Value) { Wheels()->SetThrottleInput(Value.Get<float>()); }
void ARANDVehicle::Brake(const FInputActionValue& Value) { Wheels()->SetBrakeInput(Value.Get<float>()); }
void ARANDVehicle::Steer(const FInputActionValue& Value) { SteerInput = Value.Get<float>(); }
void ARANDVehicle::HandbrakeOn(const FInputActionValue&) { Wheels()->SetHandbrakeInput(true); }
void ARANDVehicle::HandbrakeOff(const FInputActionValue&) { Wheels()->SetHandbrakeInput(false); }
void ARANDVehicle::HandleRepair(const FInputActionValue&) { Repair(); }
void ARANDVehicle::HandleExit(const FInputActionValue&) { ExitVehicle(); }
void ARANDVehicle::HandleRadio(const FInputActionValue&) { RadioComponent->CycleStation(); }

void ARANDVehicle::Look(const FInputActionValue& Value)
{
	LastLookTime = GetWorld()->GetTimeSeconds();
	CameraBoom->AddLocalRotation(FRotator(0.0f, Value.Get<float>() * 1.5f, 0.0f));
}

// --- Crashes ----------------------------------------------------------------

void ARANDVehicle::StrikePedestrians()
{
	const float Speed = LastVelocity.Size() * 0.036f;
	if (Speed < 10.0f) return;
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
		// About 40 km/h upward is usually fatal.
		if (!Victim->Strike(LastVelocity, (Speed - 5.0f) * 3.0f, GetController(), this)) continue;
		if (!DriverCharacter) continue;
		if (UWantedComponent* Heat = DriverCharacter->GetWantedComponent()) Heat->AddHeat(EAgency::SAPS, 20.0f);
	}
}

void ARANDVehicle::HandleCrash(float DeltaVKmh, float PeakG)
{
	ApplyMechanicalDamage();
	if (!DriverCharacter) return;
	// Belted driver: bruised past 25 km/h of speed change, unlikely to walk away past 90.
	const float Hurt = (DeltaVKmh - 25.0f) * 1.5f;
	if (Hurt > 0.0f) UGameplayStatics::ApplyDamage(DriverCharacter, Hurt, nullptr, this, UDamageType::StaticClass());
}

void ARANDVehicle::ApplyMechanicalDamage()
{
	UChaosWheeledVehicleMovementComponent* Move = Wheels();
	const float Radiator = Crash->GetDisplacement(FVector(215.0f, 0.0f, 50.0f)).Size();
	EngineHealth = 1.0f - FMath::Clamp((Radiator - 15.0f) / 45.0f, 0.0f, 1.0f);
	Move->SetMaxEngineTorque(EngineTorque * EngineHealth);

	for (int32 i = 0; i < 4; ++i)
	{
		WheelShift[i] = Crash->GetDisplacement(WheelSpots[i]).GetClampedToMaxSize(45.0f);
		const float Bent = WheelShift[i].Size();
		bWheelBent[i] = Bent > 18.0f;
		Move->SetWheelFrictionMultiplier(i, TyreGrip[i] * (1.0f - 0.6f * FMath::Clamp(Bent / 35.0f, 0.0f, 1.0f)));
		// Bodywork folded onto the tyre drags it.
		Move->SetTorqueCombineMethod(bWheelBent[i] ? ETorqueCombineMethod::Additive : ETorqueCombineMethod::None, i);
	}
	// One front wheel pushed back, or both shoved sideways, and it no longer tracks straight.
	SteerPull = FMath::Clamp((WheelShift[0].X - WheelShift[1].X) * -0.008f + (WheelShift[0].Y + WheelShift[1].Y) * 0.006f, -0.45f, 0.45f);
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
		const FQuat Factory(FRotator(0.0f, i % 2 == 0 ? 180.0f : 0.0f, 0.0f));
		const FQuat Bend = Car * FQuat(FRotator(0.0f, (WheelShift[i].X * (i % 2 ? 1 : -1)) * 0.5f, WheelShift[i].Y * 0.6f)) * Car.Inverse();
		const FTransform Bent(Bend * Bone.GetRotation() * Factory, Bone.GetLocation() + Car.RotateVector(WheelShift[i]));
		WheelMeshes[i]->SetRelativeTransform(Bent.GetRelativeTransform(Bone));
	}
}

void ARANDVehicle::Repair()
{
	Crash->Repair();
	for (int32 i = 0; i < 4; ++i)
	{
		WheelMeshes[i]->SetRelativeTransform(FTransform(FRotator(0.0f, i % 2 == 0 ? 180.0f : 0.0f, 0.0f)));
	}
	ApplyMechanicalDamage(); // reads zero displacement: restores power, grip and tracking
	SetActorTransform(FTransform(FRotator(0.0f, GetActorRotation().Yaw, 0.0f), GetActorLocation() + FVector(0.0f, 0.0f, 25.0f)),
		false, nullptr, ETeleportType::TeleportPhysics);
	GetMesh()->SetPhysicsLinearVelocity(FVector::ZeroVector);
	GetMesh()->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
}

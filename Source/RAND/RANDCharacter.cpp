// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDCharacter.h"
#include "RANDMissionManager.h"
#include "RANDCinema.h"
#include "RANDCharacter_NPC.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Animation/AnimInstance.h"
#include "GameFramework/SpringArmComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Engine/World.h"
#include "TimerManager.h"

#include "InteractionComponent.h"
#include "RANDAudio.h"
#include "RANDHUD.h"
#include "RANDMissionSteps.h"
#include "RANDOptions.h"
#include "RANDUIStyle.h"
#include "Animation/AnimInstance.h"
#include "HealthComponent.h"
#include "WantedComponent.h"
#include "EconomyComponent.h"
#include "BusinessManager.h"
#include "RANDCareerComponent.h"
#include "RANDReputationComponent.h"
#include "RANDCombatComponent.h"
#include "RANDGunAnim.h"
#include "Components/PointLightComponent.h"
#include "Misc/PackageName.h"
#include "RANDInventoryComponent.h"
#include "RANDSARSComponent.h"
#include "RANDTraffic.h"
#include "Engine/OverlapResult.h"
#include "RANDVehicle.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "InputModifiers.h"
#include "InputActionValue.h"

ARANDCharacter::ARANDCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(42.0f, 96.0f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.0f, 500.0f, 0.0f);
	Movement->MaxWalkSpeed = WalkSpeed;
	Movement->MinAnalogWalkSpeed = 20.0f;
	Movement->BrakingDecelerationWalking = 1500.0f;
	Movement->JumpZVelocity = 420.0f;
	Movement->AirControl = 0.2f;
	// Off a car he keeps its speed along the road, never its bounce or its spin.
	Movement->bImpartBaseVelocityZ = false;
	Movement->bImpartBaseAngularVelocity = false;
	// Caught inside a car he is pushed out a little at a time. The engine's five metres in one frame also became his speed, and sent him over a kilometre up.
	Movement->MaxDepenetrationWithGeometry = 60.0f;
	Movement->MaxDepenetrationWithPawn = 30.0f;

	GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -90.0f));
	GetMesh()->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	// Andre Venter, by Scripts/make_people.py; the mannequin until he has been imported.
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(ARANDCharacter_NPC::HasBody(TEXT("/Game/RAND/People/Meshes/SK_Business_Male_03"))
		? TEXT("/Game/RAND/People/Meshes/SK_Business_Male_03.SK_Business_Male_03") : TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	if (Body.Succeeded()) GetMesh()->SetSkeletalMeshAsset(Body.Object);

	// The template's walk, with our own layer for holding a gun (Scripts/make_weapons.py).
	static ConstructorHelpers::FClassFinder<UAnimInstance> LocomotionABP(FPackageName::DoesPackageExist(TEXT("/Game/RAND/Weapons/ABP_Gunman"))
		? TEXT("/Game/RAND/Weapons/ABP_Gunman.ABP_Gunman_C") : TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C"));
	if (LocomotionABP.Succeeded())
	{
		GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		GetMesh()->SetAnimInstanceClass(LocomotionABP.Class);
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Round(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	auto MakePart = [this](const TCHAR* Name, UStaticMesh* Shape, USceneComponent* Parent, bool bLoose)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Parent);
		Part->SetStaticMesh(Shape);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetVisibility(false);
		if (bLoose)
		{
			Part->SetUsingAbsoluteLocation(true);
			Part->SetUsingAbsoluteRotation(true);
			Part->SetUsingAbsoluteScale(true);
		}
		return Part;
	};
	GunMesh = MakePart(TEXT("GunMesh"), nullptr, GetMesh(), false);
	GunMesh->SetupAttachment(GetMesh(), TEXT("HandGrip_R"));
	GunMesh->SetCastShadow(true);
	Flash = MakePart(TEXT("Flash"), Ball.Object, GunMesh, false);
	Spark = MakePart(TEXT("Spark"), Ball.Object, RootComponent, true);
	for (int32 i = 0; i < 8; ++i) Tracers.Add(MakePart(*FString::Printf(TEXT("Tracer%d"), i), Cube.Object, RootComponent, true));
	for (int32 i = 0; i < 40; ++i)
	{
		Holes.Add(MakePart(*FString::Printf(TEXT("Hole%d"), i), Round.Object, RootComponent, true));
		Holes.Last()->SetCullDistance(3500.0f);
	}
	FlashLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlashLight"));
	FlashLight->SetupAttachment(GunMesh);
	FlashLight->SetIntensityUnits(ELightUnits::Candelas);
	FlashLight->SetIntensity(60.0f);
	FlashLight->SetAttenuationRadius(700.0f);
	FlashLight->SetLightColor(FLinearColor(1.0f, 0.62f, 0.28f));
	FlashLight->SetCastShadows(false);
	FlashLight->SetVisibility(false);

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 350.0f;
	CameraBoom->bUsePawnControlRotation = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	DefaultMappingContext = CreateDefaultSubobject<UInputMappingContext>(TEXT("DefaultMappingContext"));

	MoveAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Move"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;

	LookAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Look"));
	LookAction->ValueType = EInputActionValueType::Axis2D;

	JumpAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Jump"));
	JumpAction->ValueType = EInputActionValueType::Boolean;

	SprintAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Sprint"));
	SprintAction->ValueType = EInputActionValueType::Boolean;

	FireAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Fire"));
	FireAction->ValueType = EInputActionValueType::Boolean;

	AimAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Aim"));
	AimAction->ValueType = EInputActionValueType::Boolean;
	CycleAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Cycle"));
	CycleAction->ValueType = EInputActionValueType::Axis1D;
	HolsterAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Holster"));
	HolsterAction->ValueType = EInputActionValueType::Boolean;

	KitAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Kit"));
	KitAction->ValueType = EInputActionValueType::Boolean;

	InteractAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Interact"));
	InteractAction->ValueType = EInputActionValueType::Boolean;

	InteractionComponent = CreateDefaultSubobject<UInteractionComponent>(TEXT("InteractionComponent"));
	HealthComponent      = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
	HealthComponent->RegenPerSecond = 3.0f;
	WantedComponent      = CreateDefaultSubobject<UWantedComponent>(TEXT("WantedComponent"));
	EconomyComponent     = CreateDefaultSubobject<URANDEconomyComponent>(TEXT("EconomyComponent"));
	BusinessManager      = CreateDefaultSubobject<URANDBusinessManager>(TEXT("BusinessManager"));
	CareerComponent      = CreateDefaultSubobject<URANDCareerComponent>(TEXT("CareerComponent"));
	ReputationComponent  = CreateDefaultSubobject<URANDReputationComponent>(TEXT("ReputationComponent"));
	CombatComponent      = CreateDefaultSubobject<URANDCombatComponent>(TEXT("CombatComponent"));
	InventoryComponent   = CreateDefaultSubobject<URANDInventoryComponent>(TEXT("InventoryComponent"));
}

void ARANDCharacter::ConfigureInputMappings()
{
	if (!DefaultMappingContext) return;

	auto MakeNegate = [this]() { return NewObject<UInputModifierNegate>(this); };
	auto MakeSwizzleYXZ = [this]()
	{
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(this);
		Swizzle->Order = EInputAxisSwizzle::YXZ;
		return Swizzle;
	};

	{ FEnhancedActionKeyMapping& M = DefaultMappingContext->MapKey(MoveAction, EKeys::W); M.Modifiers.Add(MakeSwizzleYXZ()); }
	{ FEnhancedActionKeyMapping& M = DefaultMappingContext->MapKey(MoveAction, EKeys::S); M.Modifiers.Add(MakeNegate()); M.Modifiers.Add(MakeSwizzleYXZ()); }
	DefaultMappingContext->MapKey(MoveAction, EKeys::D);
	{ FEnhancedActionKeyMapping& M = DefaultMappingContext->MapKey(MoveAction, EKeys::A); M.Modifiers.Add(MakeNegate()); }
	DefaultMappingContext->MapKey(LookAction, EKeys::MouseX);
	{ FEnhancedActionKeyMapping& M = DefaultMappingContext->MapKey(LookAction, EKeys::MouseY); M.Modifiers.Add(MakeNegate()); M.Modifiers.Add(MakeSwizzleYXZ()); }
	DefaultMappingContext->MapKey(JumpAction, EKeys::SpaceBar);
	DefaultMappingContext->MapKey(SprintAction, EKeys::LeftShift);
	DefaultMappingContext->MapKey(FireAction, EKeys::LeftMouseButton);
	DefaultMappingContext->MapKey(InteractAction, EKeys::E);
	DefaultMappingContext->MapKey(AimAction, EKeys::RightMouseButton);
	DefaultMappingContext->MapKey(CycleAction, EKeys::MouseWheelAxis);
	DefaultMappingContext->MapKey(HolsterAction, EKeys::H);
	DefaultMappingContext->MapKey(KitAction, EKeys::G);
}

void ARANDCharacter::BeginPlay()
{
	Super::BeginPlay();
	RespawnLocation = GetActorLocation();

	if (UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RAND/Materials/M_Flat.M_Flat")))
	{
		UMaterialInstanceDynamic* Hot = UMaterialInstanceDynamic::Create(Flat, this);
		Hot->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.55f, 0.15f));
		Hot->SetScalarParameterValue(TEXT("Glow"), 30.0f);
		for (UStaticMeshComponent* Part : Tracers) Part->SetMaterial(0, Hot);
		Flash->SetMaterial(0, Hot);
		Spark->SetMaterial(0, Hot);
		UMaterialInstanceDynamic* Burnt = UMaterialInstanceDynamic::Create(Flat, this);
		Burnt->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.006f, 0.006f, 0.006f));
		for (UStaticMeshComponent* Part : Holes) Part->SetMaterial(0, Burnt);
	}
	for (int32 i = 0; i < RANDGuns::Num; ++i) GunModels.Add(RANDGuns::LoadMesh(static_cast<ERANDGun>(i)));
	ConfigureInputMappings();
	if (HealthComponent)
	{
		HealthComponent->OnDeath.AddDynamic(this, &ARANDCharacter::HandleDeath);
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(DefaultMappingContext, 0);
		}
	}
}

ARANDCharacter* ARANDCharacter::Get(const UObject* WorldContext)
{
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(WorldContext, 0);
	if (ARANDCharacter* OnFoot = Cast<ARANDCharacter>(Pawn)) return OnFoot;
	if (const ARANDVehicle* Car = Cast<ARANDVehicle>(Pawn)) return Car->GetDriver();
	return nullptr;
}

void ARANDCharacter::SetDriving(ARANDVehicle* Vehicle)
{
	DrivenVehicle = Vehicle;
	if (Vehicle) LastVehicle = Vehicle;
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	bSprinting = bAimHeld = false; // letting go of a key in the car never reaches him
	CombatComponent->SetTrigger(false);
	const bool bDriving = Vehicle != nullptr;
	GetMesh()->SetVisibility(!bDriving, true);
	HideShot(); // the flash hangs on the mesh, and would light up with it
	SetActorEnableCollision(!bDriving);
	GetCharacterMovement()->StopMovementImmediately();
	if (bDriving)
	{
		GetCharacterMovement()->DisableMovement();
		// Ride along, so heat, witnesses, the minimap and saves see where he really is.
		AttachToActor(Vehicle, FAttachmentTransformRules::KeepWorldTransform);
		SetActorRelativeLocation(FVector(0.0f, 0.0f, 100.0f));
	}
	else
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	}
}

void ARANDCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateStance(DeltaSeconds);
	StayDown();
	SqueezePast(DeltaSeconds);

	// Fell out of the world: put him back rather than ending the session.
	if (!DrivenVehicle && GetActorLocation().Z < -1000.0f && !IsInHall()) Respawn();
}

bool ARANDCharacter::IsInHall() const
{
	if (GetActorLocation().Z > -1000.0f) return false;
	const AActor* Seat = URANDMissionManager::FindPlace(this, TEXT("Place_Witness"));
	const FVector Off = Seat ? GetActorLocation() - Seat->GetActorLocation() : FVector(1.0e6);
	return Off.Size2D() < 2500.0 && FMath::Abs(Off.Z) < 250.0;
}

void ARANDCharacter::StayDown()
{
	if (DrivenVehicle || HealthComponent->IsDead()) return;
	constexpr double MostUp = 900.0, Highest = 20000.0; // the tallest roof is at 160 m
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (Movement->Velocity.Z > MostUp)
	{
		UE_LOG(LogTemp, Warning, TEXT("RAND: thrown up at %.0f cm/s from %s"), Movement->Velocity.Z, *GetActorLocation().ToCompactString());
		Movement->Velocity.Z = MostUp;
		++TimesThrown;
	}
	if (GetActorLocation().Z < Highest) return;
	++TimesThrown;
	UE_LOG(LogTemp, Warning, TEXT("RAND: found in the sky at %s"), *GetActorLocation().ToCompactString());
	FHitResult Ground;
	const FVector At = GetActorLocation();
	const bool bGround = GetWorld()->LineTraceSingleByObjectType(Ground, FVector(At.X, At.Y, Highest), FVector(At.X, At.Y, -500.0), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(RANDStayDown), false, this));
	if (!bGround || Ground.ImpactPoint.Z > 400.0 || !TeleportTo(Ground.ImpactPoint + FVector(0.0, 0.0, 110.0), GetActorRotation())) Respawn();
	Movement->StopMovementImmediately();
}

void ARANDCharacter::MoveBlockedBy(const FHitResult& Impact)
{
	Super::MoveBlockedBy(Impact);
	APawn* Who = Cast<ACharacter>(Impact.GetActor());
	if (!Who) return;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - PushedAt > 0.4) Pushed = 0.0f; // the pushing counts, not at whom: between two people he meets both
	InHisWay = Who;
	PushedAt = Now;
}

void ARANDCharacter::GetUnpinned(float DeltaSeconds)
{
	// The driver waits for him to go and he cannot: without this they would stand there for good.
	const FVector At = GetActorLocation();
	if (DrivenVehicle || GetCharacterMovement()->GetCurrentAcceleration().IsNearlyZero() || FVector::Dist2D(At, PinnedAt) > 25.0)
	{
		if (!GetCharacterMovement()->GetCurrentAcceleration().IsNearlyZero() || DrivenVehicle) { PinnedAt = At; PinnedFor = 0.0f; }
		return;
	}
	PinnedFor += DeltaSeconds;
	if (PinnedFor < 1.5f) return;
	PinnedFor = 0.5f;
	TArray<FOverlapResult> Touching;
	FCollisionResponseParams Meets;
	Meets.CollisionResponse = GetCapsuleComponent()->GetCollisionResponseToChannels();
	GetWorld()->OverlapMultiByChannel(Touching, At + FVector(0.0, 0.0, 12.0), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(46.0f, 88.0f), FCollisionQueryParams(SCENE_QUERY_STAT(RANDPinned), false, this), Meets);
	AActor* Car = nullptr;
	bool bWall = false;
	for (const FOverlapResult& One : Touching)
	{
		if (!One.bBlockingHit || !One.GetActor()) continue;
		if (One.GetActor()->IsA<ARANDTrafficCar>() || One.GetActor()->IsA<ARANDTaxi>()) Car = One.GetActor();
		else if (!One.GetActor()->IsA<APawn>()) bWall = true;
	}
	if (!Car || !bWall || Car->GetVelocity().Size2D() > 50.0) return;
	GetCapsuleComponent()->IgnoreActorWhenMoving(Car, true);
	Passing.AddUnique(Car);
}

void ARANDCharacter::SqueezePast(float DeltaSeconds)
{
	GetUnpinned(DeltaSeconds);
	for (int32 i = Passing.Num() - 1; i >= 0; --i)
	{
		AActor* Who = Passing[i].Get();
		FVector Near;
		if (Who && (Who->IsA<ACharacter>() ? FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) <= 140.0 : Who->ActorGetDistanceToCollision(GetActorLocation(), ECC_Pawn, Near) <= 48.0f)) continue;
		if (Who) GetCapsuleComponent()->IgnoreActorWhenMoving(Who, false);
		Passing.RemoveAtSwap(i);
	}
	if (!InHisWay.IsValid() || GetWorld()->GetTimeSeconds() - PushedAt > 0.2) return;
	Pushed += DeltaSeconds;
	if (Pushed < 0.6f) return;
	Pushed = 0.4f; // whoever stands behind the first is not as long in coming
	GetCapsuleComponent()->IgnoreActorWhenMoving(InHisWay.Get(), true);
	Passing.AddUnique(InHisWay);
	InHisWay.Reset();
}

bool ARANDCharacter::IsAimHeld() const { return bAimHeld && CombatComponent->IsArmed() && !DrivenVehicle && !HealthComponent->IsDead(); }

bool ARANDCharacter::IsAiming() const
{
	return IsAimHeld() || (CombatComponent->IsArmed() && !DrivenVehicle && !HealthComponent->IsDead() && GetWorld()->GetTimeSeconds() - LastShot < 1.2);
}

void ARANDCharacter::UpdateStance(float DeltaSeconds)
{
	const bool bOut = !DrivenVehicle && CombatComponent->IsArmed();
	const int32 Gun = bOut ? static_cast<int32>(CombatComponent->GetGun()) : -1;
	if (Gun != ShownGun)
	{
		ShownGun = Gun;
		if (Gun >= 0) GunMesh->SetStaticMesh(GunModels.IsValidIndex(Gun) ? GunModels[Gun] : nullptr);
		HideShot();
	}
	GunMesh->SetVisibility(bOut);
	if (DrivenVehicle) return;

	const ARANDHUD* HUD = ARANDHUD::Get(this);
	if (bAimHeld && HUD && HUD->BlocksActions()) bAimHeld = false;
	const bool bHeld = IsAimHeld(), bSquare = IsAiming();
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = !bSquare;
	Movement->bUseControllerDesiredRotation = bSquare;
	Movement->RotationRate.Yaw = bSquare ? 900.0f : 500.0f;
	Movement->MaxWalkSpeed = bHeld ? AimSpeed : bSprinting ? SprintSpeed : WalkSpeed;

	// Over his right shoulder with a gun out, and in close when he aims it.
	const float Zoom = bHeld ? RANDGuns::Info(CombatComponent->GetGun()).Zoom : 90.0f;
	CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, bHeld ? 165.0f : bOut ? 290.0f : 350.0f, DeltaSeconds, 12.0f);
	CameraBoom->SocketOffset = FMath::VInterpTo(CameraBoom->SocketOffset, bHeld ? FVector(0.0f, 58.0f, 52.0f) : bOut ? FVector(0.0f, 50.0f, 40.0f) : FVector::ZeroVector, DeltaSeconds, 12.0f);
	FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, Zoom, DeltaSeconds, 14.0f));
}

void ARANDCharacter::HandleDeath()
{
	if (DrivenVehicle) DrivenVehicle->ExitVehicle();
	if (EconomyComponent)
	{
		EconomyComponent->DeductFunds(FMath::Min(5000.0f, EconomyComponent->GetBalance()), TEXT("Hospital / fixer"));
	}
	// The docket is written up while he is on the ground: the street chase ends here.
	if (WantedComponent) WantedComponent->ClearHeat(EAgency::SAPS);
	LoseEverything();

	// Pulled from a car he starts in the air; lay him on the road, not above it.
	FHitResult Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DeathDrop), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Floor, GetActorLocation(), GetActorLocation() - FVector(0.0f, 0.0f, 600.0f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		SetActorLocation(Floor.ImpactPoint + FVector(0.0f, 0.0f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0f), false, nullptr, ETeleportType::TeleportPhysics);
	}
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	ARANDCharacter_NPC::Collapse(this, TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Back_01.MM_Death_Back_01"), FallTimer);
	GetWorldTimerManager().SetTimer(ReviveTimer, this, &ARANDCharacter::Respawn, 3.0f, false);
}

void ARANDCharacter::UseKit()
{
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	if (HealthComponent->IsDead() || (HUD && HUD->BlocksActions())) return;
	if (Kits <= 0) { ARANDHUD::Notify(this, TEXT("No first-aid kit. A pharmacy sells them."), RANDUI::Bad); return; }
	if (HealthComponent->GetHealth() >= HealthComponent->GetMaxHealth()) { ARANDHUD::Notify(this, TEXT("You are not hurt."), RANDUI::Dim); return; }
	--Kits;
	HealthComponent->Heal(60.0f);
	ARANDHUD::Notify(this, FString::Printf(TEXT("Patched up. %d left."), Kits), RANDUI::Good);
}

const TCHAR* ARANDCharacter::OutfitName(int32 Index)
{
	static const TCHAR* const Names[] = { TEXT("The charcoal suit"), TEXT("Navy, white shirt, red tie"), TEXT("Sand linen"), TEXT("Black on black, gold tie"), TEXT("Oxblood, black shirt") };
	static_assert(UE_ARRAY_COUNT(Names) == NumOutfits);
	return Names[FMath::Clamp(Index, 0, NumOutfits - 1)];
}

void ARANDCharacter::SetOutfit(int32 Index)
{
	Outfit = FMath::Clamp(Index, 0, NumOutfits - 1);
	const int32 Slot = GetMesh()->GetMaterialIndex(TEXT("body"));
	if (Slot == INDEX_NONE) return; // the mannequin
	UMaterialInterface* Cloth = nullptr;
	if (Outfit > 0)
	{
		// Scripts/make_outfits.py: c, d, e and f.
		const FString Name = FString::Printf(TEXT("MI_Business_Male_03_body_%c"), TEXT("cdef")[Outfit - 1]);
		if (const FString Path = TEXT("/Game/RAND/People/Materials/") + Name; FPackageName::DoesPackageExist(Path)) Cloth = LoadObject<UMaterialInterface>(nullptr, *(Path + TEXT(".") + Name));
	}
	GetMesh()->SetMaterial(Slot, Cloth); // null puts the mesh's own back
}

void ARANDCharacter::LoseEverything()
{
	if (ARANDHUD* HUD = ARANDHUD::Get(this)) HUD->DropDialogue();
	if (URANDMissionSteps* Steps = URANDMissionSteps::Get(this)) Steps->Caught();
}

void ARANDCharacter::Respawn()
{
	if (DrivenVehicle) DrivenVehicle->ExitVehicle();
	TeleportTo(RespawnLocation, GetActorRotation(), false, true);
	StandUp();
}

void ARANDCharacter::StandUp(bool bHeal)
{
	GetWorldTimerManager().ClearTimer(ReviveTimer);
	GetWorldTimerManager().ClearTimer(FallTimer);
	if (GetMesh()->IsSimulatingPhysics())
	{
		// A ragdoll comes loose from its owner: put the body back on him.
		GetMesh()->SetSimulatePhysics(false);
		GetMesh()->SetCollisionProfileName(TEXT("CharacterMesh"));
		GetMesh()->AttachToComponent(GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		GetMesh()->SetRelativeLocationAndRotation(GetBaseTranslationOffset(), GetBaseRotationOffset());
	}
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	if (GetMesh()->GetAnimationMode() != EAnimationMode::AnimationBlueprint) GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	if (bHeal && HealthComponent) HealthComponent->Revive();
}

void ARANDCharacter::Arrest()
{
	++TimesArrested;
	const float Fine = FMath::Min(10000.0f, EconomyComponent->GetBalance());
	EconomyComponent->DeductFunds(Fine, TEXT("Bail, Johannesburg Central"));
	const bool bHadGun = CombatComponent->HasAny();
	CombatComponent->SetArmed(false);
	InventoryComponent->RemoveItem(ERANDItem::Sidearm);
	WantedComponent->ClearHeat(EAgency::SAPS);
	LoseEverything();
	ARANDHUD::Banner(this, TEXT("Arrested"), bHadGun ? TEXT("Bail paid. They kept the guns.") : TEXT("Bail paid. They kept your belt."), RANDUI::Bad);
	Respawn();
}

void ARANDCharacter::HideShot()
{
	for (UStaticMeshComponent* Part : Tracers) Part->SetVisibility(false);
	Flash->SetVisibility(false);
	Spark->SetVisibility(false);
	FlashLight->SetVisibility(false);
}

void ARANDCharacter::ShowShot(const FVector& End, const FHitResult* Hit, bool bFirst)
{
	const FRANDGunInfo& Info = RANDGuns::Info(CombatComponent->GetGun());
	const FVector Barrel(0.0f, Info.Muzzle, Info.MuzzleUp);
	const FVector From = GunMesh->GetComponentTransform().TransformPosition(Barrel);
	if (bFirst)
	{
		LastShot = GetWorld()->GetTimeSeconds();
		HideShot();
		URANDAudio::Play(this, Info.Sound);
		if (URANDGunAnim* Arms = Cast<URANDGunAnim>(GetMesh()->GetAnimInstance())) Arms->Kick();
		const float Size = FMath::FRandRange(0.07f, 0.11f) * (Info.Pellets > 1 ? 1.6f : 1.0f);
		Flash->SetRelativeLocation(Barrel + FVector(0.0f, 60.0f * Size, 0.0f));
		Flash->SetRelativeScale3D(FVector(Size, Size * 2.4f, Size));
		Flash->SetVisibility(true);
		FlashLight->SetRelativeLocation(Barrel + FVector(0.0f, 15.0f, 0.0f));
		FlashLight->SetVisibility(true);
		GetWorldTimerManager().SetTimer(TracerTimer, this, &ARANDCharacter::HideShot, 0.045f, false);
	}

	UStaticMeshComponent* Tracer = Tracers[NextTracer++ % Tracers.Num()];
	const FVector Path = End - From;
	Tracer->SetWorldLocationAndRotation(From + Path * 0.5f, Path.Rotation());
	Tracer->SetWorldScale3D(FVector(Path.Size() / 100.0f, 0.012f, 0.012f));
	Tracer->SetVisibility(true);

	if (!Hit || (Hit->GetActor() && Hit->GetActor()->IsHidden())) return; // the edge of the world shows no marks
	Spark->SetWorldLocation(End);
	Spark->SetWorldScale3D(FVector(0.05f));
	Spark->SetVisibility(true);
	LeaveHole(*Hit);
}

void ARANDCharacter::LeaveHole(const FHitResult& Hit)
{
	if (Hit.GetActor() && Hit.GetActor()->IsHidden()) return;
	// A hole stays where it was made, so only in things that stay put.
	const UPrimitiveComponent* In = Hit.GetComponent();
	if (!In || In->Mobility != EComponentMobility::Static) return;
	UStaticMeshComponent* Hole = Holes[NextHole++ % Holes.Num()];
	Hole->SetWorldLocationAndRotation(Hit.ImpactPoint + Hit.ImpactNormal * 0.15f, FRotationMatrix::MakeFromZ(Hit.ImpactNormal).Rotator());
	Hole->SetWorldScale3D(FVector(0.028f, 0.028f, 0.002f));
	Hole->SetVisibility(true);
}

void ARANDCharacter::ShotAt(const FVector& From, bool bByPolice, bool bHit)
{
	if (!bByPolice) LastRivalFire = GetWorld()->GetTimeSeconds();
	if (ARANDHUD* HUD = ARANDHUD::Get(this); HUD && bHit) HUD->HitFrom(From);
}

bool ARANDCharacter::IsUnderRivalFire() const { return GetWorld()->GetTimeSeconds() - LastRivalFire < 8.0; }

void ARANDCharacter::AnswerForViolence(float Heat, float Before, bool bEnemy)
{
	/** As hot as SAPS get about a man defending himself. */
	constexpr float SelfDefenceCap = 45.0f;
	const float Raw = WantedComponent->GetRawHeat(EAgency::SAPS);
	if (Raw > Before) return; // he hurt one of their own, and that has been counted already
	if (!bEnemy || !IsUnderRivalFire()) WantedComponent->AddHeat(EAgency::SAPS, Heat);
	// Hitting back at people who are shooting at him: they will want a word, not a manhunt.
	else if (Raw < SelfDefenceCap) WantedComponent->AddHeat(EAgency::SAPS, FMath::Min(Heat * 0.12f, SelfDefenceCap - Raw));
}

void ARANDCharacter::Recoil(float Degrees)
{
	const float Up = Degrees * (IsAimHeld() ? 0.75f : 1.0f);
	if (!Controller) return;
	FRotator Look = Controller->GetControlRotation();
	Look.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch) + Up, -80.0f, 80.0f);
	Look.Yaw += FMath::FRandRange(-0.35f, 0.35f) * Up;
	Controller->SetControlRotation(Look);
}

void ARANDCharacter::HandleJump(const FInputActionValue&)
{
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	if (!HUD || !HUD->BlocksActions()) Jump();
}

void ARANDCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ARANDCharacter::Move);
		EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ARANDCharacter::Look);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ARANDCharacter::HandleJump);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &ARANDCharacter::StartSprint);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &ARANDCharacter::StopSprint);
		EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &ARANDCharacter::HandleInteract);
		EnhancedInput->BindAction(FireAction, ETriggerEvent::Started, this, &ARANDCharacter::HandleFire);
		EnhancedInput->BindAction(FireAction, ETriggerEvent::Completed, this, &ARANDCharacter::StopFire);
		EnhancedInput->BindAction(AimAction, ETriggerEvent::Started, this, &ARANDCharacter::StartAim);
		EnhancedInput->BindAction(AimAction, ETriggerEvent::Completed, this, &ARANDCharacter::StopAim);
		EnhancedInput->BindAction(CycleAction, ETriggerEvent::Triggered, this, &ARANDCharacter::HandleCycle);
		EnhancedInput->BindAction(HolsterAction, ETriggerEvent::Started, this, &ARANDCharacter::HandleHolster);
		EnhancedInput->BindAction(KitAction, ETriggerEvent::Started, this, &ARANDCharacter::UseKit);
	}
}

void ARANDCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (!Controller || Axis.IsNearlyZero()) return;
	const FRotator YawRotation(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y), Axis.X);
}

void ARANDCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (!Controller) return;
	const FRANDOptions& Options = FRANDOptions::Get();
	const float Turn = Options.Sensitivity * FollowCamera->FieldOfView / 90.0f; // as fast on the screen zoomed in as out
	AddControllerYawInput(Axis.X * Turn);
	AddControllerPitchInput(Axis.Y * Turn * (Options.bInvertY ? -1.0f : 1.0f));
}

void ARANDCharacter::StartSprint(const FInputActionValue&) { bSprinting = true; }
void ARANDCharacter::StopSprint(const FInputActionValue&) { bSprinting = false; }
void ARANDCharacter::HandleInteract(const FInputActionValue&) 
{
	if (URANDCinema* Film = URANDCinema::Get(this); Film && Film->IsPlaying())
	{
		Film->Skip();
		return;
	}
	if (InteractionComponent && !(HealthComponent && HealthComponent->IsDead())) InteractionComponent->TryInteract();
}

void ARANDCharacter::HandleFire(const FInputActionValue&)
{
	if (!CombatComponent->IsArmed()) return;
	CombatComponent->SetTrigger(true);
}

void ARANDCharacter::StopFire(const FInputActionValue&) { CombatComponent->SetTrigger(false); }

void ARANDCharacter::HandleCycle(const FInputActionValue& Value)
{
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	if ((HUD && HUD->BlocksActions()) || HealthComponent->IsDead()) return;
	CombatComponent->Cycle(Value.Get<float>() > 0.0f ? -1 : 1);
}

void ARANDCharacter::HandleHolster(const FInputActionValue&)
{
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	if ((HUD && HUD->BlocksActions()) || HealthComponent->IsDead()) return;
	CombatComponent->Holster();
}

// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDCharacter.h"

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
#include "HealthComponent.h"
#include "WantedComponent.h"
#include "EconomyComponent.h"
#include "BusinessManager.h"
#include "RANDCareerComponent.h"
#include "RANDReputationComponent.h"
#include "RANDCombatComponent.h"
#include "RANDInventoryComponent.h"
#include "RANDSARSComponent.h"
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
	PrimaryActorTick.TickInterval = 0.1f;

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

	GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -90.0f));
	GetMesh()->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> PlaceholderMesh(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	if (PlaceholderMesh.Succeeded())
	{
		GetMesh()->SetSkeletalMeshAsset(PlaceholderMesh.Object);
	}

	static ConstructorHelpers::FClassFinder<UAnimInstance> LocomotionABP(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C"));
	if (LocomotionABP.Succeeded())
	{
		GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		GetMesh()->SetAnimInstanceClass(LocomotionABP.Class);
	}

	SidearmMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SidearmMesh"));
	SidearmMesh->SetupAttachment(GetMesh(), TEXT("hand_r"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> GunMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (GunMesh.Succeeded()) SidearmMesh->SetStaticMesh(GunMesh.Object);
	SidearmMesh->SetRelativeLocation(FVector(-11.0f, 4.0f, 0.0f));
	SidearmMesh->SetRelativeScale3D(FVector(0.05f, 0.20f, 0.03f));
	SidearmMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SidearmMesh->SetVisibility(false);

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

	InteractAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Interact"));
	InteractAction->ValueType = EInputActionValueType::Boolean;

	GoDarkAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_GoDark"));
	GoDarkAction->ValueType = EInputActionValueType::Boolean;

	FileTaxesAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_FileTaxes"));
	FileTaxesAction->ValueType = EInputActionValueType::Boolean;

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
	DefaultMappingContext->MapKey(GoDarkAction, EKeys::F6);
	DefaultMappingContext->MapKey(FileTaxesAction, EKeys::F7);
}

void ARANDCharacter::BeginPlay()
{
	Super::BeginPlay();
	RespawnLocation = GetActorLocation();

	// Charcoal suit rather than bare mannequin.
	for (int32 i = 0; i < GetMesh()->GetNumMaterials(); ++i)
	{
		if (UMaterialInstanceDynamic* Suit = GetMesh()->CreateAndSetMaterialInstanceDynamic(i))
		{
			Suit->SetVectorParameterValue(TEXT("Paint Tint"), i == 0 ? FLinearColor(0.35f, 0.24f, 0.18f) : FLinearColor(0.03f, 0.035f, 0.05f));
			Suit->SetVectorParameterValue(TEXT("LogoTint"), FLinearColor(0.03f, 0.035f, 0.05f));
			Suit->SetScalarParameterValue(TEXT("MetalPaintMetallic"), 0.0f);
			Suit->SetScalarParameterValue(TEXT("MetalPaintRoughness"), 0.75f);
			Suit->SetScalarParameterValue(TEXT("EmissivePower"), 0.0f);
		}
	}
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
	const bool bDriving = Vehicle != nullptr;
	GetMesh()->SetVisibility(!bDriving, true);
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
	if (SidearmMesh) SidearmMesh->SetVisibility(!DrivenVehicle && CombatComponent && CombatComponent->IsArmed());

	// Fell out of the world: put him back rather than ending the session.
	if (!DrivenVehicle && GetActorLocation().Z < -1000.0f) Respawn();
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

	// Pulled from a car he starts in the air; lay him on the road, not above it.
	FHitResult Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DeathDrop), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Floor, GetActorLocation(), GetActorLocation() - FVector(0.0f, 0.0f, 600.0f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		SetActorLocation(Floor.ImpactPoint + FVector(0.0f, 0.0f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0f), false, nullptr, ETeleportType::TeleportPhysics);
	}
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	if (UAnimSequence* Fall = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Back_01.MM_Death_Back_01")))
	{
		GetMesh()->PlayAnimation(Fall, false);
	}
	GetWorldTimerManager().SetTimer(ReviveTimer, this, &ARANDCharacter::Respawn, 3.0f, false);
}

void ARANDCharacter::Respawn()
{
	if (DrivenVehicle) DrivenVehicle->ExitVehicle();
	TeleportTo(RespawnLocation, GetActorRotation(), false, true);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	if (HealthComponent) HealthComponent->Revive();
}

void ARANDCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ARANDCharacter::Move);
		EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ARANDCharacter::Look);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &ARANDCharacter::StartSprint);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &ARANDCharacter::StopSprint);
		EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &ARANDCharacter::HandleInteract);
		EnhancedInput->BindAction(FireAction, ETriggerEvent::Started, this, &ARANDCharacter::HandleFire);
		EnhancedInput->BindAction(GoDarkAction, ETriggerEvent::Started, this, &ARANDCharacter::HandleGoDark);
		EnhancedInput->BindAction(FileTaxesAction, ETriggerEvent::Started, this, &ARANDCharacter::HandleFileTaxes);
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
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(Axis.Y);
}

void ARANDCharacter::StartSprint(const FInputActionValue&) { GetCharacterMovement()->MaxWalkSpeed = SprintSpeed; }
void ARANDCharacter::StopSprint(const FInputActionValue&) { GetCharacterMovement()->MaxWalkSpeed = WalkSpeed; }
void ARANDCharacter::HandleInteract(const FInputActionValue&) 
{
	if (InteractionComponent && !(HealthComponent && HealthComponent->IsDead())) InteractionComponent->TryInteract();
}

void ARANDCharacter::HandleFire(const FInputActionValue&)
{
	if (!CombatComponent || !CombatComponent->IsArmed() || (HealthComponent && HealthComponent->IsDead())) return;
	if (Controller) SetActorRotation(FRotator(0.0f, Controller->GetControlRotation().Yaw, 0.0f));
	CombatComponent->Fire();
}
void ARANDCharacter::HandleGoDark(const FInputActionValue&) { if (CareerComponent) CareerComponent->GoDark(); }
void ARANDCharacter::HandleFileTaxes(const FInputActionValue&) { if (URANDSARSComponent* SARS = URANDSARSComponent::Get(this)) SARS->FileReturn(); }

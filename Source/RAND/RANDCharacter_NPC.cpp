// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDCharacter_NPC.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "RANDCharacter.h"
#include "DialogueComponent.h"
#include "HealthComponent.h"
#include "RANDDialogueBank.h"
#include "RANDNPCAIController.h"
#include "WantedComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RANDHUD.h"


ARANDCharacter_NPC::ARANDCharacter_NPC()
{
	PrimaryActorTick.bCanEverTick = false;

	DialogueComponent = CreateDefaultSubobject<URANDDialogueComponent>(TEXT("DialogueComponent"));
	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));

	AIControllerClass = ARANDNPCAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	// Passers-by do not shove the camera about.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -90.0f));
	GetMesh()->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> PlaceholderMesh(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> SecondMesh(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"));
	static ConstructorHelpers::FClassFinder<UAnimInstance> Locomotion(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
	MannyMesh = PlaceholderMesh.Object;
	QuinnMesh = SecondMesh.Object;
	if (MannyMesh) GetMesh()->SetSkeletalMeshAsset(MannyMesh);
	if (Locomotion.Succeeded()) GetMesh()->SetAnimInstanceClass(Locomotion.Class);
	GetMesh()->bEnableUpdateRateOptimizations = true;

	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.0f, 420.0f, 0.0f);
	Movement->MaxWalkSpeed = 165.0f;
	Movement->bUseRVOAvoidance = true;
	Movement->AvoidanceConsiderationRadius = 160.0f;
	// The walk blend reads acceleration, which path following only supplies when asked.
	Movement->GetNavMovementProperties()->bUseAccelerationForPaths = true;
}

void ARANDCharacter_NPC::BeginPlay()
{
	Super::BeginPlay();
	if (HealthComponent)
	{
		HealthComponent->OnDeath.AddDynamic(this, &ARANDCharacter_NPC::HandleDeath);
	}
	ApplyLook();
}

void ARANDCharacter_NPC::SetIdentity(const FString& InName, ENPCType InType, bool bFeminine)
{
	NPCName = InName;
	NPCType = InType;
	if (USkeletalMesh* Body = bFeminine ? QuinnMesh : MannyMesh) GetMesh()->SetSkeletalMeshAsset(Body);
	ApplyLook();
}

void ARANDCharacter_NPC::SetRunning(bool bRunning)
{
	GetCharacterMovement()->MaxWalkSpeed = bRunning ? 520.0f : 165.0f;
}

void ARANDCharacter_NPC::Swing()
{
	static const TCHAR* const Moves[] = { TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"),
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02.MM_Attack_02"), TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_03.MM_Attack_03") };
	UAnimSequence* Move = LoadObject<UAnimSequence>(nullptr, Moves[FMath::RandRange(0, 2)]);
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance(); Anim && Move) Anim->PlaySlotAnimationAsDynamicMontage(Move, TEXT("DefaultSlot"), 0.08f, 0.2f);
}

void ARANDCharacter_NPC::ApplyLook()
{
	// Material 0 is head and legs, material 1 the torso.
	static const FLinearColor Skins[] = {
		{ 0.10f, 0.055f, 0.035f }, { 0.16f, 0.09f, 0.055f }, { 0.24f, 0.14f, 0.09f }, { 0.36f, 0.25f, 0.19f } };
	static const FLinearColor Shirts[] = {
		{ 0.45f, 0.08f, 0.06f }, { 0.55f, 0.36f, 0.05f }, { 0.07f, 0.22f, 0.12f }, { 0.35f, 0.35f, 0.33f },
		{ 0.08f, 0.16f, 0.32f }, { 0.30f, 0.10f, 0.26f }, { 0.50f, 0.22f, 0.08f } };
	FLinearColor Skin = Skins[FMath::RandRange(0, UE_ARRAY_COUNT(Skins) - 1)];
	FLinearColor Shirt = Shirts[FMath::RandRange(0, UE_ARRAY_COUNT(Shirts) - 1)];
	switch (NPCType)
	{
	case ENPCType::Police:   Shirt = FLinearColor(0.01f, 0.05f, 0.30f); break;
	case ENPCType::Criminal: Shirt = FLinearColor(0.015f, 0.015f, 0.015f); break;
	case ENPCType::Official: Shirt = FLinearColor(0.62f, 0.60f, 0.55f); break;
	default: break;
	}
	for (int32 i = 0; i < GetMesh()->GetNumMaterials(); ++i)
	{
		GetMesh()->SetMaterial(i, nullptr); // drop the previous body's instance
		if (UMaterialInstanceDynamic* Look = GetMesh()->CreateAndSetMaterialInstanceDynamic(i))
		{
			Look->SetVectorParameterValue(TEXT("Paint Tint"), i == 0 ? Skin : Shirt);
			Look->SetVectorParameterValue(TEXT("LogoTint"), i == 0 ? Skin : Shirt);
			Look->SetScalarParameterValue(TEXT("MetalPaintMetallic"), 0.0f);
			Look->SetScalarParameterValue(TEXT("MetalPaintRoughness"), 0.8f);
			Look->SetScalarParameterValue(TEXT("EmissivePower"), 0.0f);
		}
	}
}

bool ARANDCharacter_NPC::Strike(const FVector& CarVelocity, float Damage, AController* Driver, AActor* CarActor)
{
	if (!HealthComponent || HealthComponent->IsDead() || HealthComponent->bInvulnerable) return false;
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastStrike < 1.0f) return false;
	LastStrike = Now;
	StrikeVelocity = CarVelocity + FVector(0.0f, 0.0f, CarVelocity.Size() * 0.25f);
	UGameplayStatics::ApplyDamage(this, Damage, Driver, CarActor, UDamageType::StaticClass());
	if (!HealthComponent->IsDead()) LaunchCharacter(StrikeVelocity * 0.6f, true, true);
	StrikeVelocity = FVector::ZeroVector;
	return true;
}

void ARANDCharacter_NPC::Dodge(const FVector& Push)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastStrike < 0.6f) return;
	LastStrike = Now;
	LaunchCharacter(Push + FVector(0.0f, 0.0f, 140.0f), true, true);
}

void ARANDCharacter_NPC::AlertNearby(const UObject* WorldContext, const FVector& Where, float Radius)
{
	for (TActorIterator<ARANDCharacter_NPC> It(WorldContext->GetWorld()); It; ++It)
	{
		if (FVector::DistSquared(It->GetActorLocation(), Where) > FMath::Square(Radius)) continue;
		if (ARANDNPCAIController* AI = Cast<ARANDNPCAIController>(It->GetController())) AI->NotifyCrimeWitnessed();
	}
}

void ARANDCharacter_NPC::HandleDeath()
{
	if (bHunter)
	{
		// One fewer to send.
		if (const ARANDCharacter* Andre = ARANDCharacter::Get(this)) Andre->GetWantedComponent()->SetHeat(EAgency::Rivals, FMath::Max(0.0f, Andre->GetWantedComponent()->GetRawHeat(EAgency::Rivals) - 10.0f));
	}
	if (AController* Brain = GetController())
	{
		Brain->UnPossess();
		Brain->SetLifeSpan(0.1f); // nothing else would ever clean it up
	}
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (!StrikeVelocity.IsZero())
	{
		GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
		GetMesh()->SetSimulatePhysics(true);
		GetMesh()->SetAllPhysicsLinearVelocity(StrikeVelocity);
	}
	else if (UAnimSequence* Fall = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Front_01.MM_Death_Front_01")))
	{
		GetMesh()->PlayAnimation(Fall, false);
	}
	SetLifeSpan(12.0f);
}


FText ARANDCharacter_NPC::GetInteractionPrompt_Implementation() const
{
	return FText::Format(NSLOCTEXT("RANDNPC", "TalkTo", "[E]  Talk to {0}"), FText::FromString(NPCName));
}

void ARANDCharacter_NPC::OnInteract_Implementation(AActor* Interactor)
{
	if (!DialogueComponent) return;
	if (Interactor)
	{
		const FVector To = Interactor->GetActorLocation() - GetActorLocation();
		SetActorRotation(FRotator(0.0f, To.Rotation().Yaw, 0.0f));
	}
	DialogueComponent->StartDialogue();
	if (ARANDHUD* HUD = ARANDHUD::Get(this)) HUD->ShowDialogue(DialogueComponent);
}

bool ARANDCharacter_NPC::CanInteract_Implementation(const AActor* /*Interactor*/) const
{
	return DialogueComponent && DialogueComponent->HasDialogue() && !DialogueComponent->IsDialogueActive()
		&& !(HealthComponent && HealthComponent->IsDead());
}

void ARANDCharacter_NPC::AssignLanguageFromDistrict(EDistrict District)
{
	LanguageGroup = URANDDialogueBank::Get()->PickLanguageForDistrict(District);
}

FText ARANDCharacter_NPC::GetReactionLine(ESituationType Situation) const
{
	return URANDDialogueBank::Get()->GetRandomLine(LanguageGroup, Situation);
}

bool ARANDCharacter_NPC::ReportCrime(EAgency Agency, float HeatAmount)
{
	if (HeatAmount <= 0.0f) return false;
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player) return false;
	const float DistSq = FVector::DistSquared(GetActorLocation(), Player->GetActorLocation());
	if (DistSq > FMath::Square(WitnessRadius)) return false;
	if (UWantedComponent* Heat = Player->GetWantedComponent())
	{
		Heat->AddHeat(Agency, HeatAmount);
		return true;
	}
	return false;
}

bool ARANDCharacter_NPC::WitnessCrime(float HeatAmount)
{
	return ReportCrime(GetDefaultReportingAgency(), HeatAmount);
}

EAgency ARANDCharacter_NPC::GetDefaultReportingAgency() const
{
	switch (NPCType)
	{
	case ENPCType::Police:   return EAgency::SAPS;
	case ENPCType::Official: return EAgency::Hawks;
	case ENPCType::Criminal: return EAgency::Rivals;
	case ENPCType::Contact:  return EAgency::Rivals;
	default:                 return EAgency::SAPS;
	}
}

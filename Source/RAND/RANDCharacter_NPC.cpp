// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDCharacter_NPC.h"
#include "RANDStreetLife.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "RANDCharacter.h"
#include "RANDGunman.h"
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
#include "RANDUIStyle.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"

namespace
{
	/** Who plays what. Made by Scripts/make_people.py from Microsoft's Rocketbox characters. Look "b" is the same body with other skin or clothes. */
	enum ERole { Street = 1, Office = 2, Rough = 4, Cop = 8 };
	const struct { const TCHAR* Mesh; const TCHAR* Look; bool bWoman; bool bWhite; int32 Roles; } Extras[] = {
		{ TEXT("Male_Adult_12"), TEXT(""), false, false, Street | Rough }, { TEXT("Male_Adult_12"), TEXT("b"), false, false, Street | Rough },
		{ TEXT("Male_Adult_18"), TEXT(""), false, false, Street | Rough }, { TEXT("Male_Adult_18"), TEXT("b"), false, false, Street | Rough },
		{ TEXT("Male_Adult_04"), TEXT(""), false, false, Street | Rough }, { TEXT("Male_Adult_04"), TEXT("b"), false, false, Street | Rough },
		{ TEXT("Male_Adult_17"), TEXT(""), false, false, Street }, { TEXT("Male_Adult_17"), TEXT("b"), false, false, Street | Rough },
		{ TEXT("Construction_Male_03"), TEXT(""), false, false, Street }, { TEXT("Construction_Male_03"), TEXT("b"), false, false, Street },
		{ TEXT("Construction_Male_08"), TEXT(""), false, true, Street },
		{ TEXT("Business_Male_05"), TEXT(""), false, false, Street | Office }, { TEXT("Business_Male_05"), TEXT("b"), false, false, Street | Office },
		{ TEXT("Business_Female_01"), TEXT(""), true, false, Street | Office }, { TEXT("Business_Female_01"), TEXT("b"), true, false, Street | Office },
		{ TEXT("Pilot_Female_02"), TEXT("b"), true, false, Cop },
		{ TEXT("Female_Party_02"), TEXT(""), true, false, Street }, { TEXT("Female_Party_02"), TEXT("b"), true, false, Street },
		{ TEXT("Female_Adult_11"), TEXT(""), true, false, Street }, { TEXT("Female_Adult_11"), TEXT("b"), true, false, Street },
		{ TEXT("Female_Adult_09"), TEXT(""), true, true, Street | Office },
		{ TEXT("Police_Male_01"), TEXT(""), false, true, Cop }, { TEXT("Police_Male_01"), TEXT("b"), false, false, Cop } };

	/** People in the story keep their face from one meeting to the next. */
	const struct { const TCHAR* Name; const TCHAR* Mesh; const TCHAR* Look; } Regulars[] = {
		{ TEXT("Thandi Mokoena"), TEXT("Business_Female_01"), TEXT("b") }, { TEXT("Sipho Dlamini"), TEXT("Business_Male_05"), TEXT("b") },
		{ TEXT("Advocate Naidoo"), TEXT("Business_Male_05"), TEXT("") }, { TEXT("Bra Mike"), TEXT("Male_Adult_12"), TEXT("") }, { TEXT("The agent"), TEXT("Male_Adult_17"), TEXT("") } };

	bool IsAfrikaansName(const FString& Name) { return Name == TEXT("Pieter") || Name == TEXT("Johan") || Name == TEXT("Annelie") || Name.Contains(TEXT("van Wyk")); }
}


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
	struct FBodies
	{
		TArray<FRANDBody> Found;
		FBodies()
		{
			ConstructorHelpers::FObjectFinder<USkeletalMesh> StandIn(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
			for (const auto& Extra : Extras)
			{
				FRANDBody& Body = Found.AddDefaulted_GetRef();
				const FString Path = FString::Printf(TEXT("/Game/RAND/People/Meshes/SK_%s"), Extra.Mesh);
				if (!ARANDCharacter_NPC::HasBody(Path))
				{
					Body.Mesh = StandIn.Object;
					continue;
				}
				Body.Mesh = ConstructorHelpers::FObjectFinder<USkeletalMesh>(*(Path + TEXT(".SK_") + Extra.Mesh)).Object;
				if (!Body.Mesh || !*Extra.Look) continue;
				for (const FSkeletalMaterial& Slot : Body.Mesh->GetMaterials())
				{
					const FString Name = FString::Printf(TEXT("MI_%s_%s_%s"), Extra.Mesh, *Slot.MaterialSlotName.ToString(), Extra.Look);
					const FString Where = TEXT("/Game/RAND/People/Materials/") + Name;
					Body.Look.Add(FPackageName::DoesPackageExist(Where) ? ConstructorHelpers::FObjectFinder<UMaterialInterface>(*(Where + TEXT(".") + Name)).Object.Get() : nullptr);
				}
			}
		}
	};
	static const FBodies Loaded;
	static ConstructorHelpers::FClassFinder<UAnimInstance> Locomotion(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
	Bodies = Loaded.Found;
	GetMesh()->SetSkeletalMeshAsset(Bodies[0].Mesh);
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
	Pace = FMath::FRandRange(135.0f, 195.0f);
	ApplyLook();
}

void ARANDCharacter_NPC::SetIdentity(const FString& InName, ENPCType InType, bool bInFeminine)
{
	NPCName = InName;
	NPCType = InType;
	bFeminine = bInFeminine;
	ApplyLook();
}

void ARANDCharacter_NPC::SetRunning(bool bRunning)
{
	GetCharacterMovement()->MaxWalkSpeed = bRunning ? 520.0f : Pace;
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
	const int32 Part = NPCType == ENPCType::Police ? Cop : NPCType == ENPCType::Criminal ? Rough : NPCType == ENPCType::Civilian ? Street : Office;
	TArray<int32> Fits;
	for (int32 i = 0; i < Bodies.Num(); ++i)
	{
		if (!(Extras[i].Roles & Part)) continue;
		const bool bAfrikaans = IsAfrikaansName(NPCName);
		if (Extras[i].bWoman != (bFeminine && !(bAfrikaans && Part == Cop))) continue; // no white policewoman among them
		if (Extras[i].bWhite != bAfrikaans) continue;
		Fits.Add(i);
	}
	if (Fits.Num() == 0) return;
	int32 Pick = Fits[FMath::RandHelper(Fits.Num())];
	for (const auto& Regular : Regulars)
	{
		if (NPCName != Regular.Name) continue;
		for (int32 i = 0; i < Bodies.Num(); ++i) if (!FCString::Strcmp(Extras[i].Mesh, Regular.Mesh) && !FCString::Strcmp(Extras[i].Look, Regular.Look)) Pick = i;
	}
	SetBody(Pick);
}

bool ARANDCharacter_NPC::HasBody(const FString& Package)
{
	return !FParse::Param(FCommandLine::Get(), TEXT("RemakingPeople")) && FPackageName::DoesPackageExist(Package);
}

void ARANDCharacter_NPC::GoLimp(USkeletalMeshComponent* Mesh)
{
	Mesh->SetCollisionProfileName(TEXT("Ragdoll"));
	Mesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Mesh->SetSimulatePhysics(true);
}

void ARANDCharacter_NPC::Collapse(ACharacter* Who, const TCHAR* Animation, FTimerHandle& Timer)
{
	UAnimSequence* Fall = LoadObject<UAnimSequence>(nullptr, Animation);
	if (!Fall) return GoLimp(Who->GetMesh());
	Who->GetMesh()->PlayAnimation(Fall, false);
	Who->GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(Who, [Who] { GoLimp(Who->GetMesh()); }), 0.8f * Fall->GetPlayLength(), false);
}

void ARANDCharacter_NPC::SetBody(int32 Index)
{
	GetMesh()->EmptyOverrideMaterials();
	if (!Bodies.IsValidIndex(Index)) return;
	GetMesh()->SetSkeletalMeshAsset(Bodies[Index].Mesh);
	for (int32 i = 0; i < Bodies[Index].Look.Num(); ++i) if (Bodies[Index].Look[i]) GetMesh()->SetMaterial(i, Bodies[Index].Look[i]);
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

bool ARANDCharacter_NPC::IsHostile() const
{
	return !HealthComponent->IsDead() && ((bHunter && !IsLeaving()) || GetWorld()->GetTimeSeconds() < AngryUntil);
}

void ARANDCharacter_NPC::Enrage(float Seconds)
{
	if (bFriend || NPCType != ENPCType::Criminal || HealthComponent->IsDead() || HealthComponent->bInvulnerable || DialogueComponent->HasDialogue()) return;
	const double Until = GetWorld()->GetTimeSeconds() + Seconds;
	if (bHunter)
	{
		HuntUntil = FMath::Max(HuntUntil, Until);
		if (IsLeaving()) Stay();
	}
	else AngryUntil = FMath::Max(AngryUntil, Until);
}

float ARANDCharacter_NPC::TakeDamage(float Damage, const FDamageEvent& Event, AController* By, AActor* With)
{
	const float Dealt = Super::TakeDamage(Damage, Event, By, With);
	if (Dealt <= 0.0f || !By || !By->IsPlayerController()) return Dealt;
	HurtAt = GetWorld()->GetTimeSeconds();
	if (Gunman) Gunman->Flinch();
	if (NPCType == ENPCType::Police)
	{
		// Hurting one of them is a manhunt, whatever it was before.
		if (const ARANDCharacter* Andre = ARANDCharacter::Get(this); Andre && !HealthComponent->bInvulnerable)
		{
			UWantedComponent* Heat = Andre->GetWantedComponent();
			Heat->SetHeat(EAgency::SAPS, FMath::Max(60.0f, Heat->GetRawHeat(EAgency::SAPS)));
			for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It)
			{
				if (It->NPCType == ENPCType::Police && FVector::DistSquared(It->GetActorLocation(), GetActorLocation()) < FMath::Square(2500.0f)) It->bRecalled = true;
			}
		}
	}
	else if (NPCType == ENPCType::Criminal)
	{
		// He has friends.
		for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It)
		{
			if (FVector::DistSquared(It->GetActorLocation(), GetActorLocation()) < FMath::Square(1800.0f)) It->Enrage(40.0f);
		}
	}
	return Dealt;
}

void ARANDCharacter_NPC::WalkOff()
{
	bRecalled = false;
	SetLifeSpan(180.0f);
	GetWorldTimerManager().SetTimer(LeaveTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		const ARANDCharacter* Player = ARANDCharacter::Get(this);
		if (bRecalled && !HealthComponent->IsDead() && Player && Player->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) >= EHeatLevel::Wanted)
		{
			SetLifeSpan(180.0f); // busy: home can wait
			return;
		}
		const float Away = Player ? FVector::Dist(Player->GetActorLocation(), GetActorLocation()) : MAX_flt;
		if (Away > 6000.0f || (Away > 2000.0f && !WasRecentlyRendered(1.0f))) Destroy();
	}), 1.0f, true);
}

void ARANDCharacter_NPC::Stay()
{
	SetLifeSpan(0.0f);
	GetWorldTimerManager().ClearTimer(LeaveTimer);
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
	if (Gunman) Gunman->Finish();
	if (AController* Brain = GetController())
	{
		Brain->UnPossess();
		Brain->SetLifeSpan(0.1f); // nothing else would ever clean it up
	}
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (!StrikeVelocity.IsZero())
	{
		GoLimp(GetMesh());
		GetMesh()->SetAllPhysicsLinearVelocity(StrikeVelocity);
	}
	else Collapse(this, TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Front_01.MM_Death_Front_01"), FallTimer);
	SetLifeSpan(12.0f);
}


FText ARANDCharacter_NPC::GetInteractionPrompt_Implementation() const
{
	if (const FRANDWares* Wares = Sells != INDEX_NONE ? URANDStreetLife::WaresOf(static_cast<ERANDSpot>(Sells)) : nullptr) return FText::FromString(Wares->Prompt);
	return FText::Format(NSLOCTEXT("RANDNPC", "TalkTo", "[E]  Talk to {0}"), FText::FromString(NPCName));
}

void ARANDCharacter_NPC::OnInteract_Implementation(AActor* Interactor)
{
	if (!DialogueComponent) return;
	if (ARANDCharacter* Buyer = Cast<ARANDCharacter>(Interactor); Buyer && Sells != INDEX_NONE)
	{
		URANDStreetLife::Buy(*this, *Buyer);
		return;
	}
	const ARANDCharacter* Player = Cast<ARANDCharacter>(Interactor);
	if (Player && Player->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) >= EHeatLevel::Wanted)
	{
		// He would be rooted to the spot while they close in.
		ARANDHUD::Notify(this, TEXT("Not with the police behind you. Lose them first."), RANDUI::Bad);
		return;
	}
	if (Player && Player->IsUnderRivalFire())
	{
		ARANDHUD::Notify(this, TEXT("Not while they are shooting at you."), RANDUI::Bad);
		return;
	}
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
	if (Sells != INDEX_NONE) return !(HealthComponent && HealthComponent->IsDead());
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

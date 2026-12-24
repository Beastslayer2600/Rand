// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDNPCAIController.h"
#include "RANDCharacter_NPC.h"
#include "RANDCharacter.h"
#include "RANDGunman.h"
#include "RANDHUD.h"
#include "HealthComponent.h"
#include "WantedComponent.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Vector.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Float.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Bool.h"
#include "DialogueComponent.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"

const FName ARANDNPCAIController::Key_HomeLocation     = FName(TEXT("HomeLocation"));
const FName ARANDNPCAIController::Key_PatrolRadius     = FName(TEXT("PatrolRadius"));
const FName ARANDNPCAIController::Key_PlayerNearby     = FName(TEXT("bPlayerNearby"));
const FName ARANDNPCAIController::Key_CrimeWitnessed   = FName(TEXT("bCrimeWitnessed"));
const FName ARANDNPCAIController::Key_DistanceToPlayer = FName(TEXT("DistanceToPlayer"));

ARANDNPCAIController::ARANDNPCAIController()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.2f;
}

void ARANDNPCAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (!InPawn) return;
	HomeLocation = InPawn->GetActorLocation();
	SetupBlackboard(HomeLocation);
	if (BehaviorTreeAsset)
	{
		bUsingCodeLogic = false;
		RunBehaviorTree(BehaviorTreeAsset);
	}
	else
	{
		bUsingCodeLogic = true;
		EnterIdle();
	}
}

void ARANDNPCAIController::OnUnPossess()
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(IdleTimer);
	Super::OnUnPossess();
}

void ARANDNPCAIController::SetupBlackboard(const FVector& Home)
{
	BlackboardAsset = NewObject<UBlackboardData>(this, TEXT("RANDBlackboardData"));
	auto AddKey = [this](FName Name, TSubclassOf<UBlackboardKeyType> KeyTypeClass)
	{
		FBlackboardEntry Entry;
		Entry.EntryName = Name;
		Entry.KeyType = NewObject<UBlackboardKeyType>(BlackboardAsset, KeyTypeClass);
		BlackboardAsset->Keys.Add(Entry);
	};
	AddKey(Key_HomeLocation, UBlackboardKeyType_Vector::StaticClass());
	AddKey(Key_PatrolRadius, UBlackboardKeyType_Float::StaticClass());
	AddKey(Key_PlayerNearby, UBlackboardKeyType_Bool::StaticClass());
	AddKey(Key_CrimeWitnessed, UBlackboardKeyType_Bool::StaticClass());
	AddKey(Key_DistanceToPlayer, UBlackboardKeyType_Float::StaticClass());
	UBlackboardComponent* BB = nullptr;
	UseBlackboard(BlackboardAsset, BB);
	BlackboardComp = BB;
	if (BlackboardComp)
	{
		BlackboardComp->SetValueAsVector(Key_HomeLocation, Home);
		BlackboardComp->SetValueAsFloat(Key_PatrolRadius, PatrolRadius);
		BlackboardComp->SetValueAsBool(Key_PlayerNearby, false);
		BlackboardComp->SetValueAsBool(Key_CrimeWitnessed, false);
		BlackboardComp->SetValueAsFloat(Key_DistanceToPlayer, FLT_MAX);
	}
}

void ARANDNPCAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateProximity();
	if (bUsingCodeLogic)
	{
		HandleCrimeReaction();
		UpdateWantedPursuit();
	}
}

void ARANDNPCAIController::UpdateProximity()
{
	APawn* Self = GetPawn();
	ACharacter* PlayerChar = ARANDCharacter::Get(this);
	if (!Self || !PlayerChar) return;
	const float Distance = FVector::Dist(Self->GetActorLocation(), PlayerChar->GetActorLocation());
	const bool bNearby = Distance <= GreetingRadius;
	if (BlackboardComp)
	{
		BlackboardComp->SetValueAsFloat(Key_DistanceToPlayer, Distance);
		BlackboardComp->SetValueAsBool(Key_PlayerNearby, bNearby);
	}
	if (!bUsingCodeLogic) return;
	if (State == EAIState::Pursue) return; // they are past greetings
	if (bNearby && !bGreetedCurrentApproach)
	{
		bGreetedCurrentApproach = true;
		if (ARANDCharacter_NPC* NPC = Cast<ARANDCharacter_NPC>(Self))
		{
			ShowLine(NPC->GetReactionLine(ESituationType::Greeting));
		}
	}
	else if (!bNearby)
	{
		bGreetedCurrentApproach = false;
	}
}

void ARANDNPCAIController::HandleCrimeReaction()
{
	// Nerves settle after a while, so the next shot frightens people again.
	if (bReactedToCrime && GetWorld()->GetTimeSeconds() - CrimeSeenTime > 20.0f)
	{
		bReactedToCrime = false;
		if (BlackboardComp) BlackboardComp->SetValueAsBool(Key_CrimeWitnessed, false);
	}
	if (bReactedToCrime || !BlackboardComp || !BlackboardComp->GetValueAsBool(Key_CrimeWitnessed)) return;
	ARANDCharacter_NPC* NPC = Cast<ARANDCharacter_NPC>(GetPawn());
	if (!NPC) return;
	bReactedToCrime = true;
	CrimeSeenTime = GetWorld()->GetTimeSeconds();
	if (State != EAIState::Pursue) ShowLine(NPC->GetReactionLine(ESituationType::CrimeWitnessed));
	if (NPC->NPCType == ENPCType::Civilian)
	{
		if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(IdleTimer);
		State = EAIState::Flee;
		SetRunning(true);

		// Away from Andre, not "home", which may well be where he is standing.
		FVector Away = HomeLocation;
		if (const ARANDCharacter* Player = ARANDCharacter::Get(this))
		{
			const FVector Dir = (NPC->GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D();
			Away = NPC->GetActorLocation() + Dir * 2500.0f;
		}
		FNavLocation Spot;
		UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
		if (Nav && Nav->ProjectPointToNavigation(Away, Spot, FVector(1500.0f, 1500.0f, 400.0f))) Away = Spot.Location;
		MoveToLocation(Away, 100.0f);
	}
}

void ARANDNPCAIController::SetRunning(bool bRunning)
{
	if (ARANDCharacter_NPC* NPC = Cast<ARANDCharacter_NPC>(GetPawn())) NPC->SetRunning(bRunning);
}

bool ARANDNPCAIController::CanSeePlayer(const APawn& Self, const AActor& Player) const
{
	const FVector Eyes = Self.GetPawnViewLocation();
	const FVector Him = Player.GetActorLocation() + FVector(0.0f, 0.0f, 50.0f);
	if (FVector::DistSquared(Eyes, Him) > FMath::Square(3500.0f)) return false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PoliceSight), false, &Self);
	Params.AddIgnoredActor(&Player); // the sphere he reaches for things with counts as solid to this kind of trace
	return !GetWorld()->LineTraceTestByObjectType(Eyes, Him, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
}

void ARANDNPCAIController::UpdateWantedPursuit()
{
	ARANDCharacter_NPC* NPC = Cast<ARANDCharacter_NPC>(GetPawn());
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!NPC || !Player || !Player->GetWantedComponent()) return;
	const bool bPolice = NPC->NPCType == ENPCType::Police;
	URANDGunmanComponent* Gunman = NPC->GetGunman();
	if (!bPolice && !NPC->IsHostile() && State != EAIState::Pursue) return;

	const bool bDead = Player->GetHealthComponent()->IsDead();
	if (!bPolice && NPC->IsHostile())
	{
		// Paid for the one job, or out of time: they go home.
		const bool bLost = !Gunman || Gunman->GetSinceSaw() > 3.0f;
		if (NPC->bHunter && (bDead || (bLost && GetWorld()->GetTimeSeconds() > NPC->HuntUntil))) NPC->WalkOff();
		if (bDead) NPC->CalmDown();
	}
	// Uniformed police answer to street heat; Hawks files are not a foot chase.
	const EHeatLevel Street = Player->GetWantedComponent()->GetHeatLevel(EAgency::SAPS);
	const bool bTooFar = NPC->Leash > 0.0f && FVector::Dist2D(HomeLocation, Player->GetActorLocation()) > NPC->Leash;
	const bool bAfterHim = !bDead && (!NPC->IsLeaving() || (bPolice && NPC->bRecalled)) && (bPolice ? Street >= EHeatLevel::Wanted : NPC->IsHostile());
	// At Wanted they want him in cuffs (URANDWantedResponseComponent). Past that, and for anyone who is not police, guns.
	const bool bShoot = bAfterHim && (!bPolice || Street >= EHeatLevel::Manhunt);
	if (Gunman && Gunman->IsOut() && !bShoot)
	{
		Gunman->StandDown();
		SetActorTickInterval(0.2f);
	}
	if (!bAfterHim)
	{
		if (State == EAIState::Pursue)
		{
			StopMovement();
			EnterIdle();
		}
		return;
	}
	const bool bNew = State != EAIState::Pursue;
	State = EAIState::Pursue;
	if (bNew)
	{
		// Whatever he was about to wander off to can wait.
		GetWorld()->GetTimerManager().ClearTimer(IdleTimer);
		StopMovement();
	}
	if (bPolice && CanSeePlayer(*NPC, *Player)) Player->GetWantedComponent()->Spotted();
	if (bShoot)
	{
		if (!Gunman) Gunman = URANDGunmanComponent::Arm(NPC, NPC->Carries);
		SetActorTickInterval(0.1f);
		const ARANDHUD* HUD = ARANDHUD::Get(this);
		Gunman->Fight(*Player, !HUD || !HUD->IsInDialogue(), !bTooFar); // he cannot move while he talks: let him finish
		return;
	}
	SetRunning(true);
	if (GetMoveStatus() != EPathFollowingStatus::Moving) MoveToActor(Player, 60.0f);
}

void ARANDNPCAIController::EnterIdle()
{
	State = EAIState::Idle;
	SetRunning(false);
	UWorld* World = GetWorld();
	if (!World) return;
	const float Wait = FMath::FRandRange(IdleMinSeconds, IdleMaxSeconds);
	World->GetTimerManager().SetTimer(IdleTimer, this, &ARANDNPCAIController::BeginPatrol, Wait, false);
}

void ARANDNPCAIController::BeginPatrol()
{
	// People with something to say stay where the objective marker says they are.
	const ARANDCharacter_NPC* NPC = Cast<ARANDCharacter_NPC>(GetPawn());
	if (NPC && NPC->GetDialogueComponent() && NPC->GetDialogueComponent()->HasDialogue())
	{
		EnterIdle();
		return;
	}
	State = EAIState::Patrol;
	GoToPatrolPoint();
}

void ARANDNPCAIController::GoToPatrolPoint()
{
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!Nav) { EnterIdle(); return; }
	FNavLocation Result;
	if (Nav->GetRandomReachablePointInRadius(HomeLocation, PatrolRadius, Result))
	{
		MoveToLocation(Result.Location, 50.0f);
	}
	else EnterIdle();
}

void ARANDNPCAIController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	Super::OnMoveCompleted(RequestID, Result);
	if (!bUsingCodeLogic) return;
	if (Result.HasFlag(FPathFollowingResultFlags::NewRequest)) return; // only making way for the next move
	if (State == EAIState::Pursue) return; // Tick re-issues the chase.
	EnterIdle();
}

void ARANDNPCAIController::NotifyCrimeWitnessed()
{
	if (BlackboardComp) BlackboardComp->SetValueAsBool(Key_CrimeWitnessed, true);
}

void ARANDNPCAIController::ShowLine(const FText& Line)
{
	APawn* Self = GetPawn();
	if (!Self || Line.IsEmpty()) return;
	ARANDHUD::Say(this, Self, Line.ToString());
}

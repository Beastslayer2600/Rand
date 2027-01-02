// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDNPCAIController.h"
#include "RANDRoads.h"
#include "RANDCharacter_NPC.h"
#include "RANDCharacter.h"
#include "RANDGunman.h"
#include "RANDHUD.h"
#include "RANDHome.h"
#include "RANDVehicle.h"
#include "GameFramework/CharacterMovementComponent.h"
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
	HomeFacing = InPawn->GetActorRotation();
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
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(IdleTimer);
		World->GetTimerManager().ClearTimer(TalkTimer);
	}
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
		HandleGunPointed();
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
		bTalking = false;
		LookAt(nullptr);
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
	const UWantedComponent* Heat = Player.FindComponentByClass<UWantedComponent>();
	const float Range = Heat ? Heat->SightRange() * (Heat->IsChased() && !Heat->FitsDescription() ? 0.25f : 1.0f) : 3500.0f;
	if (FVector::DistSquared(Eyes, Him) > FMath::Square(Range)) return false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PoliceSight), false, &Self);
	Params.AddIgnoredActor(&Player); // the sphere he reaches for things with counts as solid to this kind of trace
	return !GetWorld()->LineTraceTestByObjectType(Eyes, Him, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
}

FPathFollowingRequestResult ARANDNPCAIController::MoveTo(const FAIMoveRequest& Request, FNavPathSharedPtr* OutPath)
{
	const APawn* Man = GetPawn();
	const UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	FNavLocation On;
	if (!Man || FRANDRoads::TownAt(FVector2D(Man->GetActorLocation())) != ERANDTown::Highway || (Nav && Nav->ProjectPointToNavigation(Man->GetActorLocation(), On, FVector(200.0, 200.0, 250.0)))) return Super::MoveTo(Request, OutPath);
	FAIMoveRequest Straight(Request);
	Straight.SetUsePathfinding(false);
	Straight.SetProjectGoalLocation(false);
	return Super::MoveTo(Straight, OutPath);
}

void ARANDNPCAIController::UpdateWantedPursuit()
{
	ARANDCharacter_NPC* NPC = Cast<ARANDCharacter_NPC>(GetPawn());
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!NPC || !Player || !Player->GetWantedComponent()) return;
	const bool bPolice = NPC->NPCType == ENPCType::Police;
	URANDGunmanComponent* Gunman = NPC->GetGunman();
	if (AActor* Ride = NPC->Ride.Get())
	{
		// Back to the car, at the double. Nothing else matters until he is in it.
		if (Gunman && Gunman->IsOut()) Gunman->StandDown();
		if (!bBoarding) StopMovement();
		bBoarding = true;
		State = EAIState::Pursue;
		GetWorld()->GetTimerManager().ClearTimer(IdleTimer);
		SetRunning(true);
		if (GetMoveStatus() != EPathFollowingStatus::Moving) MoveToActor(Ride, 60.0f);
		return;
	}
	if (bBoarding)
	{
		bBoarding = false;
		StopMovement();
	}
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
	UWantedComponent* Heat = Player->GetWantedComponent();
	if (bPolice && !NPC->IsLeaving() && Heat->IsRemembered() && Heat->FitsDescription() && !bDead && FVector::DistSquared(NPC->GetActorLocation(), Player->GetActorLocation()) < FMath::Square(2000.0f) && CanSeePlayer(*NPC, *Player))
	{
		// He got away, but not in another suit or another car.
		Stare += GetActorTickInterval();
		if (Stare > 1.5f)
		{
			Stare = 0.0f;
			ARANDHUD::Say(this, NPC, TEXT("That's him! That's the one!"));
			Heat->AddHeat(EAgency::SAPS, 30.0f);
		}
	}
	else Stare = 0.0f;
	const EHeatLevel Street = Heat->GetHeatLevel(EAgency::SAPS);
	const bool bTooFar = NPC->Leash > 0.0f && FVector::Dist2D(HomeLocation, Player->GetActorLocation()) > NPC->Leash;
	const bool bAfterHim = !bDead && (!NPC->IsLeaving() || (bPolice && NPC->bRecalled)) && (bPolice ? Street >= EHeatLevel::Wanted : NPC->IsHostile())
		&& !URANDHomeComponent::IsHisGround(this, Player->GetActorLocation()); // nobody follows him in there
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
		bTalking = false;
		LookAt(nullptr);
		StopMovement();
	}
	if (bPolice)
	{
		if (CanSeePlayer(*NPC, *Player)) Heat->Spotted(Player->GetVehicle() ? Player->GetVehicle()->GetActorLocation() : Player->GetActorLocation());
		else if (!Heat->IsSeen())
		{
			// Nobody has him: to where he was, and then round about there.
			if (!bSearching) StopMovement();
			bSearching = true;
			if (Gunman && Gunman->IsOut()) Gunman->StandDown();
			SetRunning(true);
			if (GetMoveStatus() != EPathFollowingStatus::Moving)
			{
				FNavLocation Spot;
				UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
				const bool bThereNow = FVector::Dist2D(NPC->GetActorLocation(), Heat->GetLastKnown()) < 700.0;
				if (Nav && Nav->GetRandomReachablePointInRadius(bThereNow ? NPC->GetActorLocation() : Heat->GetLastKnown(), bThereNow ? 2600.0f : 400.0f, Spot)) MoveToLocation(Spot.Location, 120.0f);
			}
			return;
		}
	}
	if (bSearching)
	{
		bSearching = false;
		StopMovement();
	}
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
	// People with something to say stay where the objective marker says they are, and some have a post.
	const ARANDCharacter_NPC* NPC = Cast<ARANDCharacter_NPC>(GetPawn());
	if (NPC && NPC->bPosted && FVector::Dist2D(NPC->GetActorLocation(), HomeLocation) > 140.0)
	{
		// Ran from something. It is over: back to his post.
		State = EAIState::Patrol;
		LookAt(nullptr);
		if (MoveToLocation(HomeLocation, 25.0f) == EPathFollowingRequestResult::Failed) EnterIdle();
		return;
	}
	if (!NPC || NPC->bPosted || (NPC->GetDialogueComponent() && NPC->GetDialogueComponent()->HasDialogue()))
	{
		EnterIdle();
		return;
	}
	bTalking = false;
	LookAt(nullptr);
	State = EAIState::Patrol;
	if (NPC->Leash > 0.0f) { GoToPatrolPoint(); return; } // the yard is his whole beat
	Errand = RANDErrands::Next(*NPC, HomeLocation);
	Leg = Waited = 0;
	bThere = false;
	if (ARANDCharacter_NPC* Pal = Errand.Friend.Get())
	{
		if (ARANDNPCAIController* Other = Cast<ARANDNPCAIController>(Pal->GetController())) Other->WaitFor(Cast<ARANDCharacter_NPC>(GetPawn()), Errand.StayMax + 16.0f);
	}
	NextLeg();
}

void ARANDNPCAIController::NextLeg()
{
	if (!Errand.Legs.IsValidIndex(Leg)) { Arrive(); return; }
	if (Errand.Crosses[Leg] && Waited < 16 && !RANDErrands::IsClear(GetWorld(), GetPawn()->GetActorLocation(), Errand.Legs[Leg]))
	{
		// At the kerb until it has gone by, looking up the street for it.
		++Waited;
		if (Waited == 1) LookAt(&Errand.Legs[Leg]);
		GetWorld()->GetTimerManager().SetTimer(IdleTimer, this, &ARANDNPCAIController::NextLeg, 0.8f, false);
		return;
	}
	Waited = 0;
	LookAt(nullptr);
	FVector To = Errand.Legs[Leg];
	FNavLocation On;
	if (UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld()); Nav && Nav->ProjectPointToNavigation(To, On, FVector(260.0f, 260.0f, 250.0f))) To = On.Location;
	const bool bLast = Leg == Errand.Legs.Num() - 1;
	bAsking = true;
	const EPathFollowingRequestResult::Type Got = MoveToLocation(To, bLast ? 40.0f : 90.0f);
	bAsking = false;
	if (Got == EPathFollowingRequestResult::Failed) Stand(FMath::FRandRange(IdleMinSeconds, IdleMaxSeconds));
	else if (Got == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		// Not from in here: a string of corners he is standing on would call itself.
		++Leg;
		GetWorld()->GetTimerManager().SetTimer(IdleTimer, this, &ARANDNPCAIController::NextLeg, 0.05f, false);
	}
}

void ARANDNPCAIController::Arrive()
{
	bThere = true;
	++Done;
	const float Stay = FMath::FRandRange(Errand.StayMin, Errand.StayMax);
	if (Errand.Kind != ERANDErrand::Stroll) LookAt(&Errand.Face);
	if (Errand.Kind == ERANDErrand::Talk)
	{
		const ARANDCharacter_NPC* Pal = Errand.Friend.Get();
		if (Pal && FVector::Dist2D(Pal->GetActorLocation(), GetPawn()->GetActorLocation()) < 260.0)
		{
			const FVector Face = Pal->GetActorLocation();
			LookAt(&Face);
			bTalking = true;
			bAnswer = false;
			ChatLine = FMath::RandHelper(1000);
			SayToFriend();
		}
		else { Stand(1.5f); return; }
	}
	Stand(Stay);
}

void ARANDNPCAIController::Stand(float Seconds)
{
	State = EAIState::Idle;
	GetWorld()->GetTimerManager().SetTimer(IdleTimer, this, &ARANDNPCAIController::BeginPatrol, FMath::Max(0.1f, Seconds), false);
}

void ARANDNPCAIController::WaitFor(ARANDCharacter_NPC* Who, float Seconds)
{
	if (!Who || State == EAIState::Flee || State == EAIState::Pursue) return;
	StopMovement();
	Errand = FRANDErrand();
	Errand.Kind = ERANDErrand::Talk;
	Errand.Friend = Who;
	bThere = bTalking = true;
	const FVector Face = Who->GetActorLocation();
	LookAt(&Face);
	Stand(Seconds);
}

/** A line, his friend's answer, and after a while the next one. Only words he is near enough to overhear are said. */
void ARANDNPCAIController::SayToFriend()
{
	ARANDCharacter_NPC* Pal = Errand.Friend.Get();
	APawn* Self = GetPawn();
	const ARANDCharacter* Andre = ARANDCharacter::Get(this);
	if (!bTalking || State != EAIState::Idle || !Pal || !Self || !Andre || Pal->GetHealthComponent()->IsDead()) return;
	if (ARANDNPCAIController* Other = Cast<ARANDNPCAIController>(Pal->GetController()); Other && Other->State == EAIState::Idle)
	{
		const FVector Me = Self->GetActorLocation();
		Other->LookAt(&Me);
	}
	if (FVector::DistSquared(Andre->GetActorLocation(), Self->GetActorLocation()) < FMath::Square(900.0)) ARANDHUD::Say(this, bAnswer ? Pal : Self, RANDErrands::Chat(ChatLine, bAnswer));
	if (bAnswer) ++ChatLine;
	bAnswer = !bAnswer;
	GetWorld()->GetTimerManager().SetTimer(TalkTimer, this, &ARANDNPCAIController::SayToFriend, bAnswer ? 2.6f : 5.5f, false);
}

void ARANDNPCAIController::LookAt(const FVector* Where)
{
	const ACharacter* Self = Cast<ACharacter>(GetPawn());
	if (!Self) return;
	Self->GetCharacterMovement()->bOrientRotationToMovement = !Where;
	Self->GetCharacterMovement()->bUseControllerDesiredRotation = Where != nullptr;
	if (Where) SetFocalPoint(FVector(Where->X, Where->Y, Self->GetPawnViewLocation().Z));
	else ClearFocus(EAIFocusPriority::Gameplay);
}

/** A gun in the face needs no shot. */
void ARANDNPCAIController::HandleGunPointed()
{
	const ARANDCharacter_NPC* NPC = Cast<ARANDCharacter_NPC>(GetPawn());
	const ARANDCharacter* Andre = ARANDCharacter::Get(this);
	if (!NPC || !Andre || bReactedToCrime || State == EAIState::Flee || NPC->NPCType != ENPCType::Civilian || NPC->bPosted || !Andre->IsAimHeld() || NPC->GetDialogueComponent()->HasDialogue()) return;
	const FVector To = NPC->GetActorLocation() - Andre->GetActorLocation();
	if (To.SizeSquared() < FMath::Square(1100.0) && (To.GetSafeNormal() | Andre->GetBaseAimRotation().Vector()) > 0.985) NotifyCrimeWitnessed();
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
	if (!bUsingCodeLogic || bAsking) return;
	if (Result.HasFlag(FPathFollowingResultFlags::NewRequest)) return; // only making way for the next move
	if (State == EAIState::Pursue) return; // Tick re-issues the chase.
	const ARANDCharacter_NPC* NPC = Cast<ARANDCharacter_NPC>(GetPawn());
	if (NPC && NPC->bPosted && State == EAIState::Patrol)
	{
		const FVector Ahead = NPC->GetActorLocation() + HomeFacing.Vector() * 500.0;
		LookAt(&Ahead);
		EnterIdle();
		return;
	}
	if (State == EAIState::Patrol && NPC && NPC->Leash <= 0.0f && Result.IsSuccess())
	{
		++Leg;
		NextLeg();
		return;
	}
	if (State == EAIState::Idle && bThere) return; // stopped because somebody wants a word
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

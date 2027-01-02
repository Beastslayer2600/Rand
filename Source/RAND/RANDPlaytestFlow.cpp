// Copyright Fortitudo Studio. All Rights Reserved.

// The flow test: plays the story the way a person does, on foot and by car, with the real
// keys, at reading speed, and writes down where every second of every step went.

#include "RANDPlaytest.h"
#include "IInteractable.h"
#include "BusinessManager.h"
#include "RANDMenuWidget.h"
#include "RANDGameMode.h"
#include "RANDCampaignDirector.h"
#include "RANDSideHustleComponent.h"
#include "RANDSaveGameManager.h"
#include "RANDSaveGame.h"
#include "RANDStory.h"
#include "DialogueComponent.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "InteractionComponent.h"
#include "RANDCareerComponent.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDHUD.h"
#include "RANDMissionManager.h"
#include "RANDMissionSteps.h"
#include "RANDCinema.h"
#include "RANDNavigator.h"
#include "RANDPhoneWidget.h"
#include "RANDRoads.h"
#include "RANDTraffic.h"
#include "RANDVehicle.h"
#include "RANDWaypoint.h"
#include "WantedComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"

namespace
{
	constexpr float FlowLane = 330.0f;
	constexpr float FlowReadRate = 17.0f; // characters a second, an ordinary reader

	FVector2D FlowLeft(const FVector2D& D) { return FVector2D(D.Y, -D.X); }
}

void URANDPlaytest::Hold(const FKey& InKey, bool bDown)
{
	if (KeysDown.Contains(InKey) == bDown) return;
	if (bDown) KeysDown.Add(InKey); else KeysDown.Remove(InKey);
	Key(InKey, bDown);
}

void URANDPlaytest::LetGo()
{
	for (const FKey& K : TArray<FKey>(KeysDown.Array())) Hold(K, false);
}

/** The navigator's way there, in the left-hand lane. */
void URANDPlaytest::PlanDrive(const FVector& To)
{
	const FVector2D From(Car->GetActorLocation());
	TArray<FVector2D> Best = URANDNavigatorComponent::Plan(From, URANDNavigatorComponent::OnStreet(FVector2D(To)), FVector2D(Car->GetActorForwardVector()).GetSafeNormal());
	for (int32 i = Best.Num() - 1; i > 0; --i) if (Best[i].Equals(Best[i - 1], 10.0)) Best.RemoveAt(i);
	Route.Reset();
	RouteAt = 0.0f;
	for (int32 i = 0; i < Best.Num(); ++i)
	{
		const FVector2D In1 = i > 0 ? (Best[i] - Best[i - 1]).GetSafeNormal() : FVector2D::ZeroVector;
		const FVector2D Out1 = i + 1 < Best.Num() ? (Best[i + 1] - Best[i]).GetSafeNormal() : FVector2D::ZeroVector;
		const bool bStraight = In1.IsZero() || Out1.IsZero() || FMath::Abs(In1 | Out1) > 0.5;
		Route.Add(Best[i] + (bStraight ? FlowLeft(In1.IsZero() ? Out1 : In1) : FlowLeft(In1) + FlowLeft(Out1)) * FlowLane);
	}
	DriveGoal = To;
}

/** True once he has parked. */
bool URANDPlaytest::DriveTowards(const FVector& To, float Dt)
{
	if (Route.Num() < 2 || FVector::Dist2D(To, DriveGoal) > 300.0f) PlanDrive(To);
	if (Route.Num() < 2) return true;
	const FVector2D At(Car->GetActorLocation());
	const float Kmh = Car->GetSpeedKmh();
	const float Speed = FMath::Abs(Car->GetVelocity() | Car->GetActorForwardVector());

	// Where he is along the route, never going back.
	float Length = 0.0f, Now = RouteAt, Closest = FLT_MAX, NextCorner = FLT_MAX;
	TArray<float> Starts;
	for (int32 i = 1; i < Route.Num(); ++i)
	{
		const FVector2D Seg = Route[i] - Route[i - 1];
		const float L = Seg.Size();
		Starts.Add(Length);
		const float T = FMath::Clamp(((At - Route[i - 1]) | Seg) / FMath::Max(1.0f, L), 0.0f, L);
		const float D = FVector2D::Distance(At, Route[i - 1] + Seg.GetSafeNormal() * T);
		const float Along = Length + T;
		if (Along >= RouteAt - 100.0f && Along < RouteAt + 1500.0f && D < Closest) { Closest = D; Now = Along; }
		Length += L;
	}
	RouteAt = FMath::Max(RouteAt, Now);
	for (int32 i = 1; i < Starts.Num(); ++i) if (Starts[i] > RouteAt - 200.0f) { NextCorner = FMath::Max(0.0f, Starts[i] - RouteAt); break; }
	auto Point = [&](float D)
	{
		for (int32 i = 1; i < Route.Num(); ++i)
		{
			const float L = FVector2D::Distance(Route[i], Route[i - 1]);
			if (D <= L || i == Route.Num() - 1) return Route[i - 1] + (Route[i] - Route[i - 1]).GetSafeNormal() * D;
			D -= L;
		}
		return Route.Last();
	};

	const float Left = Length - RouteAt;
	const FVector Aim = Car->GetActorTransform().InverseTransformPosition(FVector(Point(RouteAt + FMath::Clamp(Speed * 0.55f, 480.0f, 1100.0f)), Car->GetActorLocation().Z));
	float Angle = FMath::RadiansToDegrees(FMath::Atan2(Aim.Y, Aim.X));

	// Somebody in front of the bonnet?
	const float Reach = 480.0f + Speed * 0.35f + Speed * Speed / 1300.0f;
	bool bBlocked = false;
	auto Look = [&](const AActor* Who, float Wide)
	{
		if (!Who || Who == Car.Get() || bBlocked) return;
		const FVector L = Car->GetActorTransform().InverseTransformPosition(Who->GetActorLocation());
		if (L.X > 100.0f && L.X < Reach + (Wide > 150.0f ? 200.0f : 0.0f) && FMath::Abs(L.Y) < Wide) { bBlocked = true; InTheWay = Who; }
	};
	for (TActorIterator<ARANDTrafficCar> It(GetWorld()); It; ++It) if (!It->bParked) Look(*It, 230.0f);
	for (TActorIterator<ARANDTaxi> It(GetWorld()); It; ++It) Look(*It, 240.0f);
	// A car parked at the kerb is not going to move: creep past it.
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (It->IsOccupied() || Total > CreepUntil) Look(*It, 200.0f);
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It) Look(*It, 150.0f);

	float Want = 48.0f;
	if (NextCorner < FLT_MAX) Want = FMath::Min(Want, 17.0f + FMath::Sqrt(FMath::Max(0.0f, NextCorner - 350.0f)) * 0.75f);
	if (FMath::Abs(Angle) > 25.0f) Want = FMath::Min(Want, 16.0f);
	Want = FMath::Min(Want, 8.0f + FMath::Sqrt(FMath::Max(0.0f, Left - 250.0f)) * 0.75f);
	const bool bThere = Left < 260.0f;
	if (bThere || bBlocked) Want = 0.0f;

	Creep = bBlocked && Kmh < 4.0f && InTheWay.IsValid() && InTheWay->IsA<ARANDVehicle>() ? Creep + Dt : 0.0f;
	if (Creep > 4.0f) { Creep = 0.0f; CreepUntil = Total + 6.0f; }
	// Any kind of getting nowhere counts, or a wreck he keeps nudging would hold him for ever.
	if (Kmh > 8.0f || bThere) Blocked = 0.0f; else if (Kmh < 4.0f) Blocked += Dt;
	if (bBlocked && Kmh < 4.0f) Flow.Held += Dt;

	// Pressing the pedal and going nowhere: back out with the wheel the other way.
	Wedged = !bBlocked && !bThere && Kmh < 3.0f && BackFor <= 0.0f ? Wedged + Dt : 0.0f;
	if (Wedged > 2.5f) { Wedged = 0.0f; BackFor = 1.6f; ++Flow.Stuck; }
	const bool bBack = BackFor > 0.0f;
	BackFor -= Dt;
	if (bBack) Angle = -Angle;

	// The keys are on or off, so a small correction is a short press.
	const float Turn = FMath::Clamp(Angle / 24.0f, -1.0f, 1.0f);
	const bool bPress = FMath::Abs(Turn) > FMath::Max(0.08f, FMath::Frac(Total * 7.0f));
	Hold(EKeys::D, bPress && Turn > 0.0f);
	Hold(EKeys::A, bPress && Turn < 0.0f);
	Hold(EKeys::W, !bBack && Kmh < Want - 2.0f);
	Hold(EKeys::S, bBack || (Kmh > Want + 5.0f && Kmh > 9.0f));
	Hold(EKeys::SpaceBar, !bBack && Want <= 0.0f && Kmh <= 12.0f);
	return bThere && Kmh < 4.0f;
}

void URANDPlaytest::RunFromPolice(float Dt)
{
	const ARANDCharacter* Andre = ARANDCharacter::Get(this);
	const FVector2D Me(Andre->GetActorLocation());
	if (FleeTo.IsZero() || Total > FleeUntil || FVector2D::Distance(FVector2D(FleeTo), Me) < 600.0)
	{
		TArray<FVector2D> Law;
		for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It) if (It->NPCType == ENPCType::Police && !It->GetHealthComponent()->IsDead()) Law.Add(FVector2D(It->GetActorLocation()));
		for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (It->Model == RANDCars::Police) Law.Add(FVector2D(It->GetActorLocation()));
		double Best = -MAX_dbl;
		for (const FRANDJunction& Corner : FRANDRoads::Get().Junctions)
		{
			const FVector2D Spot = Corner.At + FVector2D(750.0, 750.0);
			const double Far = FVector2D::Distance(Spot, Me);
			if (Far < 3000.0 || Far > 16000.0) continue;
			double Score = FMath::Min(Far, 9000.0) * 0.3;
			for (const FVector2D& One : Law)
			{
				if (FVector2D::Distance(One, Me) > 9000.0) continue;
				Score += FMath::Min(FVector2D::Distance(One, Spot), 9000.0) / FMath::Max(1, Law.Num());
				if (FMath::PointDistToSegment(FVector(One, 0.0), FVector(Me, 0.0), FVector(Spot, 0.0)) < FMath::Min(1200.0, FVector2D::Distance(One, Me) * 0.9)) Score -= 6000.0;
			}
			if (Score > Best) { Best = Score; FleeTo = FVector(Spot, Andre->GetActorLocation().Z); }
		}
		FleeUntil = Total + 9.0f;
	}
	WalkTowards(FleeTo, 300.0f, Dt);
}

/** Walks there with W and the mouse. True when he is within Near. */
bool URANDPlaytest::WalkTowards(const FVector& To, float Near, float Dt)
{
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector At = Andre->GetActorLocation();
	if (FVector::Dist2D(At, To) < Near) { LetGo(); return true; }

	if (Total > PathAt || FVector::Dist2D(To, PathGoal) > 150.0f)
	{
		PathAt = Total + 1.0f;
		PathGoal = To;
		Way.Reset();
		WayAt = 1;
		if (const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(this, At, To, Andre)) Way = Path->PathPoints;
	}
	while (Way.IsValidIndex(WayAt) && FVector::Dist2D(At, Way[WayAt]) < 90.0f) ++WayAt;
	const FVector Next = Way.IsValidIndex(WayAt) ? Way[WayAt] : To;
	const float Yaw = (Next - At).GetSafeNormal2D().Rotation().Yaw;
	const FRotator Now = PC->GetControlRotation();
	PC->SetControlRotation(FMath::RInterpConstantTo(FRotator(-8.0f, Now.Yaw, 0.0f), FRotator(-8.0f, Yaw, 0.0f), Dt, 260.0f));
	Hold(EKeys::W, FMath::Abs(FRotator::NormalizeAxis(Yaw - Now.Yaw)) < 60.0f);
	Hold(EKeys::LeftShift, FVector::Dist2D(At, To) > 500.0f);

	if (Total > StuckAt)
	{
		StuckAt = Total + 1.5f;
		if (KeysDown.Contains(EKeys::W) && FVector::Dist2D(At, StuckFrom) < 50.0f)
		{
			// First a hop to one side and the other; then along whatever it is, a parked car or a stall, until it ends.
			++Flow.Stuck;
			if (++StuckHere == 1) WedgedAt = At;
			if (StuckHere == 3 || StuckHere == 20)
			{
				TArray<FHitResult> Hits;
				const FVector Ahead = (Next - At).GetSafeNormal2D();
				GetWorld()->SweepMultiByChannel(Hits, At, At + Ahead * 90.0f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(38.0f, 84.0f), FCollisionQueryParams(SCENE_QUERY_STAT(RANDPlaytestStuck), false, Andre));
				Say(FString::Printf(TEXT("WEDGED at %s, %d points to go, next %s, stands on %s"), *At.ToCompactString(), Way.Num() - WayAt, *Next.ToCompactString(), Andre->GetMovementBase() ? *Andre->GetMovementBase()->GetReadableName() : TEXT("nothing")));
				for (const FHitResult& Hit : Hits) Say(FString::Printf(TEXT("WEDGED by %s %s at %s, %s%.0f cm off"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("-"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("-"), *Hit.ImpactPoint.ToCompactString(), Hit.bStartPenetrating ? TEXT("inside, ") : TEXT(""), Hit.Distance));
			}
			if (StuckHere == 3 || StuckHere == 20)
			{
				TArray<FOverlapResult> Touch;
				FCollisionResponseParams Meets;
				Meets.CollisionResponse = Andre->GetCapsuleComponent()->GetCollisionResponseToChannels();
				GetWorld()->OverlapMultiByChannel(Touch, At, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(46.0f, 92.0f), FCollisionQueryParams(SCENE_QUERY_STAT(RANDPlaytestTouch), false, Andre), Meets);
				for (const FOverlapResult& One : Touch) if (One.bBlockingHit) Say(FString::Printf(TEXT("WEDGED touching %s %s (%s), middle %s"), *GetNameSafe(One.GetActor()), *GetNameSafe(One.GetComponent()), One.GetActor() ? *One.GetActor()->GetClass()->GetName() : TEXT("-"), One.GetComponent() ? *One.GetComponent()->Bounds.Origin.ToCompactString() : TEXT("-")));
				Say(TEXT("WEDGED, he ") + Andre->DescribeWay());
			}
			if (StuckHere < 3) Tap(EKeys::SpaceBar);
			SideStep = Total + (StuckHere < 3 ? 0.6f : 2.6f);
			if (StuckHere < 4 || StuckHere % 3 == 0) bStepLeft = !bStepLeft;
		}
		else if (FVector::Dist2D(At, WedgedAt) > 400.0f) StuckHere = 0; // a step forward and back again is not getting anywhere
		StuckFrom = At;
	}
	Hold(EKeys::A, Total < SideStep && bStepLeft);
	Hold(EKeys::D, Total < SideStep && !bStepLeft);
	return false;
}

void URANDPlaytest::EndFlowStep(const FString& Mission, const FString& Objective)
{
	if (!Flow.Objective.IsEmpty() || Flow.Seconds > 0.5f)
	{
		FString Notes;
		auto Add = [&Notes](bool bIf, const FString& What) { if (bIf) Notes += (Notes.IsEmpty() ? TEXT("") : TEXT(", ")) + What; };
		Add(Flow.Nothing > 1.0f, FString::Printf(TEXT("nothing to do %.0f s"), Flow.Nothing));
		Add(Flow.Held > 3.0f, FString::Printf(TEXT("held up by traffic %.0f s"), Flow.Held));
		Add(Flow.Down > 0.0f, FString::Printf(TEXT("down %.0f s"), Flow.Down));
		Add(Flow.Arrests > 0, FString::Printf(TEXT("ARRESTED %d"), Flow.Arrests));
		Add(Flow.Hurt > 5.0f, FString::Printf(TEXT("lost %.0f health"), Flow.Hurt));
		Add(Flow.Stuck > 0, FString::Printf(TEXT("stuck %d"), Flow.Stuck));
		Add(Flow.Offers > 0, FString::Printf(TEXT("side offers %d"), Flow.Offers));
		Add(Flow.Unread > 12.0f, FString::Printf(TEXT("a message waited %.0f s"), Flow.Unread));
		Add(Flow.WrongPrompt > 1.0f, FString::Printf(TEXT("E meant something else %.0f s (%s)"), Flow.WrongPrompt, *Flow.WrongWho));
		Say(FString::Printf(TEXT("FLOW | %s | %s | %.0f m | %.0f s | walk %.0f | drive %.0f | talk %.0f | phone %.0f | flee %.0f | %d msgs | %s"),
			*Flow.Mission, Flow.Objective.IsEmpty() ? TEXT("(between missions)") : *Flow.Objective, Flow.Far / 100.0f, Flow.Seconds, Flow.Walk, Flow.Drive, Flow.Talk, Flow.Phone, Flow.Flee, Flow.Messages, *Notes));
		FlowSum.Walk += Flow.Walk; FlowSum.Drive += Flow.Drive; FlowSum.Talk += Flow.Talk; FlowSum.Phone += Flow.Phone; FlowSum.Flee += Flow.Flee;
		FlowSum.Nothing += Flow.Nothing; FlowSum.Seconds += Flow.Seconds; FlowSum.Held += Flow.Held; FlowSum.Down += Flow.Down; FlowSum.Arrests += Flow.Arrests; FlowSum.Offers += Flow.Offers; FlowSum.Stuck += Flow.Stuck;
	}
	Flow = FFlow();
	Flow.Mission = Mission;
	Flow.Objective = Objective;
	bNoCar = bCarWanted = bParked = false;
	Route.Reset();
	if (!Objective.IsEmpty() && Shot < 90) FlowSnapAt = Total + 1.0f;
}

void URANDPlaytest::PlayFlow()
{
	const float Dt = FApp::GetDeltaTime();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDHUD* HUD = ARANDHUD::Get(this);
	URANDMissionManager* Missions = URANDMissionManager::Get(this);
	URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this);
	const bool bClean = IsMode(TEXT("flowclean")), bOnFoot = IsMode(TEXT("flowfoot"));

	// One of the played parts by itself: in by way of a save, out when it is over.
	if (const bool bRank = IsMode(TEXT("rank")); bRank || IsMode(TEXT("tail")))
	{
		static bool bIn = false;
		if (!bIn)
		{
			URANDSaveGameManager* Saves = GetWorld()->GetAuthGameMode<ARANDGameMode>()->GetSaveManager();
			const FString Own = URANDSaveGame::GetSlotName();
			if (!Saves->SaveGame() && Total < 60.0f) return; // not before the game has settled
			bIn = true;
			URANDSaveGame* Save = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(Own, 0));
			if (!Save) { Check(false, TEXT("there is a save to start from")); Finish(); return; }
			Save->ActiveMission = bRank ? URANDCampaignDirector::Mission3ID : URANDCampaignDirector::Mission2ID;
			Save->bAcceptedBribe = true;
			FRANDBusiness Deal;
			Deal.BusinessName = RANDStory::Corridor;
			if (bRank) Save->OwnedBusinesses.Add(Deal);
			UGameplayStatics::SaveGameToSlot(Save, Own, 0);
			Saves->LoadGame(Own);
			return;
		}
		const int32 Lost = URANDMissionSteps::Get(this)->GetLosses();
		if (Andre->GetCareerComponent()->Knows(bRank ? TEXT("RankOver") : TEXT("NaidooGate")) || Total > 900.0f)
		{
			LetGo();
			Check(Lost < 3 && Total < 900.0f, FString::Printf(TEXT("%s: done after losing it %d times"), bRank ? TEXT("the rank") : TEXT("the tail"), Lost));
			Finish();
			return;
		}
	}

	FRANDMission Mission;
	FString Name, Objective;
	if (Missions->GetActiveMission(Mission))
	{
		Name = Mission.MissionName.ToString();
		const int32 Now = Mission.Objectives.IndexOfByPredicate([](const FRANDObjective& O) { return !O.bIsComplete; });
		if (Mission.Objectives.IsValidIndex(Now)) Objective = Mission.Objectives[Now].ObjectiveText.ToString();
	}
	if (Name != Flow.Mission || Objective != Flow.Objective) { LetGo(); EndFlowStep(Name, Objective); }

	static bool bHall = false;
	bHall |= Andre->IsInHall() && HUD->IsInDialogue();
	const bool bOver = Andre->GetCareerComponent()->GetEnding() != ERANDEnding::None;
	if (bOver || Total > 5400.0f)
	{
		if (Andre->GetCareerComponent()->Knows(TEXT("Heard"))) Check(bHall, TEXT("he sat in the Commission's hall and was asked"));
		LetGo();
		EndFlowStep(FString(), FString());
		if (!bClean) Check(Andre->GetCareerComponent()->Knows(TEXT("HeldTheRank")), TEXT("he held the rank"));
		Check(bOver, FString::Printf(TEXT("played to an ending: %s, %s"), *UEnum::GetDisplayValueAsText(Andre->GetCareerComponent()->GetEnding()).ToString(), *ARANDHUD::Rand(Andre->GetEconomyComponent()->GetBalance())));
		Say(FString::Printf(TEXT("FLOWSUM | %.1f min | walk %.0f | drive %.0f | talk %.0f | phone %.0f | flee %.0f | nothing %.0f | traffic %.0f | down %.0f | arrests %d | offers %d | stuck %d"),
			FlowSum.Seconds / 60.0f, FlowSum.Walk, FlowSum.Drive, FlowSum.Talk, FlowSum.Phone, FlowSum.Flee, FlowSum.Nothing, FlowSum.Held, FlowSum.Down, FlowSum.Arrests, FlowSum.Offers, FlowSum.Stuck));
		Step = 10; StepTime = 0.0f; bEntered = false;
		return;
	}

	Flow.Seconds += Dt;
	if (FlowSnapAt > 0.0f && Total > FlowSnapAt) { FlowSnapAt = 0.0f; Snap(TEXT("flow_") + FString(Name).Replace(TEXT(" "), TEXT("_"))); }
	AActor* Target = Missions->GetObjectiveTarget();
	if (Target && Flow.Far <= 0.0f) Flow.Far = FVector::Dist2D(Target->GetActorLocation(), Andre->GetActorLocation());

	// Nobody flies.
	static FVector WasDoing = FVector::ZeroVector;
	static FString WasOn;
	const FVector Doing = Andre->GetVelocity();
	if (!Andre->GetVehicle() && Doing.Size() > 2500.0 && WasDoing.Size() <= 2500.0)
	{
		Say(FString::Printf(TEXT("THROWN at %s: from %s to %s, stood on %s"), *Andre->GetActorLocation().ToCompactString(), *WasDoing.ToCompactString(), *Doing.ToCompactString(), *WasOn));
		for (TActorIterator<APawn> It(GetWorld()); It; ++It) if (*It != Andre && FVector::Dist(It->GetActorLocation(), Andre->GetActorLocation()) < 900.0) Say(FString::Printf(TEXT("THROWN near %s at %s doing %s"), *It->GetName(), *It->GetActorLocation().ToCompactString(), *It->GetVelocity().ToCompactString()));
	}
	WasDoing = Doing;
	WasOn = Andre->GetMovementBase() ? Andre->GetMovementBase()->GetReadableName() : FString(TEXT("nothing"));

	// What happened to him.
	const float Health = Andre->GetHealthComponent()->GetHealth();
	if (Health < LastHealth) Flow.Hurt += LastHealth - Health;
	LastHealth = Health;
	const float Heat = Andre->GetWantedComponent()->GetRawHeat(EAgency::SAPS);
	if (Heat <= 0.0f && LastHeat >= 20.0f && !Andre->GetHealthComponent()->IsDead()) ++Flow.Arrests; // it only drops to nothing at once when they take him
	LastHeat = Heat;
	if (Andre->GetHealthComponent()->IsDead()) { LetGo(); Flow.Down += Dt; return; }

	const TArray<FRANDMessage>& Messages = Phone->GetMessages();
	if (Messages.Num() > MessagesSeen) { Flow.Messages += Messages.Num() - MessagesSeen; MessagesSeen = Messages.Num(); BuzzAt = Total; }
	while (Arrived.Num() < Messages.Num()) Arrived.Add(Total);
	bool bReadingText = false;
	for (int32 i = MessagesRead; i < Messages.Num(); ++i)
	{
		if (!Messages[i].bIsRead) { bReadingText = true; Flow.Unread = FMath::Max(Flow.Unread, Total - Arrived[i]); }
		else if (i == MessagesRead) ++MessagesRead;
	}
	const FRANDMessage* Question = Messages.FindByPredicate([](const FRANDMessage& M) { return M.Options.Num() > 0 && !M.Options[0].ActionId.ToString().StartsWith(TEXT("Hustle")); });
	if (!Question) Question = Messages.FindByPredicate([](const FRANDMessage& M) { return M.Options.Num() > 0; });

	if (Flow.Seconds > 260.0f && Target && !bRescued)
	{
		Check(false, FString::Printf(TEXT("'%s' still not done after 260 s: %.0f m away, at %s"), *Objective, FVector::Dist2D(Target->GetActorLocation(), Andre->GetActorLocation()) / 100.0f, *Andre->GetActorLocation().ToCompactString()));
		if (Andre->GetVehicle()) Andre->GetVehicle()->ExitVehicle();
		Andre->TeleportTo(Target->GetActorLocation() - Target->GetActorForwardVector() * 130.0f + FVector(0.0f, 0.0f, 30.0f), FRotator::ZeroRotator, false, true);
		bRescued = true;
	}
	if (Flow.Seconds < 1.0f) bRescued = false;

	// Talking: read the line, then E.
	if (HUD->IsInDialogue())
	{
		LetGo();
		Flow.Talk += Dt;
		bool bPicks = false; // more than one answer: E does not choose for him
		for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It)
		{
			FRANDDialogueLine Line;
			if (!It->GetDialogueComponent()->IsDialogueActive() || !It->GetDialogueComponent()->GetCurrentLine(Line)) continue;
			const FString Words = Line.Line.ToString();
			bPicks = Line.Choices.Num() > 1;
			if (Words != Reading) { Reading = Words; ReadUntil = Total + 0.7f + Words.Len() / FlowReadRate; }
		}
		if (Total > ReadUntil) { Tap(bPicks ? (bClean ? EKeys::Two : EKeys::One) : EKeys::E); ReadUntil = Total + 1.0f; }
		return;
	}
	Reading.Reset();

	// The phone: read what is new, answer, put it away.
	const EHeatLevel Level = Andre->GetWantedComponent()->GetHeatLevel(EAgency::SAPS);
	const bool bFlee = Level >= EHeatLevel::Wanted;
	if (Phone->IsOpen())
	{
		LetGo();
		Flow.Phone += Dt;
		if (Total < ReadUntil) return;
		if (Question)
		{
			const FString Asked = Question->MessageText.ToString();
			if (Asked != LastQuestion) { LastQuestion = Asked; Pick = -1; ReadUntil = Total + 1.0f; return; }
			const bool bSide = Question->Options[0].ActionId.ToString().StartsWith(TEXT("Hustle"));
			if (bSide && Pick < 0) ++Flow.Offers;
			++Pick;
			const FKey Keys[] = { EKeys::One, EKeys::Two, EKeys::Three };
			Tap(Keys[(Pick + (bClean || bSide ? 1 : 0)) % Question->Options.Num()]);
			ReadUntil = Total + 1.5f;
			return;
		}
		Tap(EKeys::Tab);
		ReadUntil = Total + 0.5f;
		return;
	}
	// Plain texts are on screen as they come in; the phone only comes out to answer.
	const bool bUnread = Question != nullptr;
	if (bUnread && !bFlee && !Andre->GetVehicle() && Total > BuzzAt + 1.2f)
	{
		LetGo();
		int32 Chars = Question->MessageText.ToString().Len();
		Tap(EKeys::Tab);
		ReadUntil = Total + 1.0f + Chars / FlowReadRate;
		BuzzAt = Total;
		return;
	}

	if (URANDCinema* Film = URANDCinema::Get(this); Film && Film->IsPlaying())
	{
		LetGo(); // watches it
		Flow.Talk += Dt;
		return;
	}
	// Somebody with a gun out for him: stands and shoots back. Whether he can is the shootout test's business.
	ARANDCharacter_NPC* Foe = nullptr;
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It)
	{
		if (It->IsHostile() && !It->GetHealthComponent()->IsDead() && FVector::Dist(It->GetActorLocation(), Andre->GetActorLocation()) < 3800.0 && (!Foe || FVector::Dist(It->GetActorLocation(), Andre->GetActorLocation()) < FVector::Dist(Foe->GetActorLocation(), Andre->GetActorLocation()))) Foe = *It;
	}
	if (Foe && !Andre->GetVehicle())
	{
		LetGo();
		static float Patched = 0.0f;
		if (Andre->Kits > 0 && Andre->GetHealthComponent()->GetHealthPercent() < 0.45f && Total > Patched) { Patched = Total + 2.0f; Tap(EKeys::G); }
		if (Total > ShootAt)
		{
			ShootAt = Total + 1.6f;
			UGameplayStatics::ApplyDamage(Foe, 45.0f, Andre->GetController(), Andre, UDamageType::StaticClass());
		}
		return;
	}
	if (Objective.StartsWith(TEXT("Hold the rank")) && Target && FVector::Dist2D(Target->GetActorLocation(), Andre->GetActorLocation()) > 2500.0f) Target = URANDMissionManager::FindPlace(this, TEXT("Place_ParkStation"));
	if (Objective.StartsWith(TEXT("Follow the grey SUV")) && Target && Andre->GetVehicle())
	{
		// Forty-five metres behind him, not up his exhaust.
		Flow.Drive += Dt;
		Car = Andre->GetVehicle();
		const float Gap = FVector::Dist2D(Target->GetActorLocation(), Car->GetActorLocation());
		if (Gap > 4500.0f) DriveTowards(Target->GetActorLocation(), Dt);
		else { LetGo(); Hold(EKeys::SpaceBar, Gap < 3200.0f); }
		return;
	}
	const bool bMustDrive = Objective.StartsWith(TEXT("Get behind the wheel")) || Objective.StartsWith(TEXT("Wait in the car"));
	if (bMustDrive && Objective.StartsWith(TEXT("Get behind")) && Target && !Andre->GetVehicle()) { Car = Cast<ARANDVehicle>(Target); }

	// Blue lights: get away from them.
	FVector Goal = FVector::ZeroVector;
	if (bFlee)
	{
		Flow.Flee += Dt;
		if (FMath::FloorToInt32(Flow.Flee / 15.0f) != FMath::FloorToInt32((Flow.Flee - Dt) / 15.0f))
		{
			const UWantedComponent* Law = Andre->GetWantedComponent();
			float NearCar = 1.0e7f, NearMan = 1.0e7f;
			int32 Cars = 0, Men = 0;
			for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (It->Model == RANDCars::Police) { ++Cars; NearCar = FMath::Min(NearCar, static_cast<float>(FVector::Dist2D(It->GetActorLocation(), Andre->GetActorLocation()))); }
			for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It) if (It->NPCType == ENPCType::Police && !It->GetHealthComponent()->IsDead()) { ++Men; NearMan = FMath::Min(NearMan, static_cast<float>(FVector::Dist2D(It->GetActorLocation(), Andre->GetActorLocation()))); }
			Say(FString::Printf(TEXT("FLEE %.0f s: heat %.0f, hidden %.0f s, at %s, %.0f m to go; %d cars (%.0f m), %d on foot (%.0f m), stuck %d"), Flow.Flee, Law->GetRawHeat(EAgency::SAPS), Law->GetHiddenFor(), *Andre->GetActorLocation().ToCompactString(), FVector::Dist2D(FleeTo, Andre->GetActorLocation()) / 100.0f, Cars, NearCar / 100.0f, Men, NearMan / 100.0f, Flow.Stuck));
		}
		if (!Andre->GetVehicle()) { RunFromPolice(Dt); return; }
		if (FleeTo.IsZero() || Total > FleeUntil || FVector::Dist2D(FleeTo, Andre->GetActorLocation()) < 900.0f)
		{
			float Best = -1.0f;
			for (const TCHAR* Tag : { TEXT("Place_Office"), TEXT("Place_CityDeep"), TEXT("Place_Court"), TEXT("Place_Drop1"), TEXT("Place_Drop2"), TEXT("Place_Kiosk"), TEXT("Place_Braai") })
			{
				const AActor* Spot = URANDMissionManager::FindPlace(this, Tag);
				if (!Spot) continue;
				float Safe = FMath::Min(6000.0f, FVector::Dist2D(Spot->GetActorLocation(), Andre->GetActorLocation()));
				for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It) if (It->NPCType == ENPCType::Police) Safe = FMath::Min(Safe, FVector::Dist2D(It->GetActorLocation(), Spot->GetActorLocation()));
				if (Safe > Best) { Best = Safe; FleeTo = Spot->GetActorLocation(); }
			}
			FleeUntil = Total + 20.0f;
		}
		Goal = FleeTo;
	}
	else
	{
		FleeTo = FVector::ZeroVector;
		if (!Target)
		{
			LetGo();
			if (!bUnread && !bReadingText) Flow.Nothing += Dt;
			else if (Andre->GetVehicle()) Tap(EKeys::F); // stops to answer
			return;
		}
		Goal = Target->GetActorLocation();
	}

	// By car if it is worth fetching.
	if (ARANDVehicle* Driving = Andre->GetVehicle())
	{
		Flow.Drive += Dt;
		Car = Driving;
		const bool bDead = Driving->GetEngineHealth() <= 0.0f;
		if (Blocked > 20.0f || bDead) { bNoCar = true; Say(FString::Printf(TEXT("FLOW left the car on '%s': %s"), *Objective, bDead ? TEXT("engine dead") : TEXT("traffic never moved")));
			auto Where = [](const AActor* A) { return A ? FString::Printf(TEXT("%s at %.0f,%.0f facing %.0f doing %.0f"), *A->GetName(), A->GetActorLocation().X, A->GetActorLocation().Y, A->GetActorRotation().Yaw, A->GetVelocity().Size() * 0.036f) : FString(TEXT("nobody")); };
			Say(TEXT("JAM he is ") + Where(Driving) + TEXT(", behind ") + Where(InTheWay.Get()));
			for (TActorIterator<ARANDTraffic> It(GetWorld()); It; ++It) for (const FString& Line : It->Describe()) Say(TEXT("JAM ") + Line); }
		if (DriveTowards(Goal, Dt) && bMustDrive) { LetGo(); return; } // there, and he stays in it
		if (DriveTowards(Goal, Dt) || bNoCar)
		{
			Hold(EKeys::W, false);
			Hold(EKeys::SpaceBar, true);
			if (Driving->GetSpeedKmh() < 5.0f && Total > NextTap) { LetGo(); bParked = true; NextTap = Total + 1.0f; Blocked = 0.0f; Tap(EKeys::F); if (bFlee) Route.Reset(); }
		}
		return;
	}
	Flow.Walk += Dt;
	const float Away = FVector::Dist2D(Andre->GetActorLocation(), Goal);
	if (!Car.IsValid()) for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (It->bOwned) Car = *It;
	if ((bMustDrive || (!bOnFoot && !bNoCar && !bParked)) && Car.IsValid() && Car->GetEngineHealth() > 0.2f)
	{
		const float ToCar = FVector::Dist2D(Andre->GetActorLocation(), Car->GetActorLocation());
		if (!bCarWanted) bCarWanted = bMustDrive || (Away > 6000.0f && ToCar < Away * 0.6f && !bFlee);
		if (bCarWanted && !bMustDrive && (bFlee || Away < 3000.0f)) bCarWanted = false;
		if (bCarWanted)
		{
			const FVector Door = Car->GetActorLocation() + Car->GetActorRightVector() * 170.0f;
			if (Andre->GetInteractionComponent()->GetCurrentTarget() == Car.Get())
			{
				LetGo();
				if (Total > NextTap) { NextTap = Total + 1.0f; Route.Reset(); Tap(EKeys::E); }
			}
			else WalkTowards(Door, 40.0f, Dt);
			return;
		}
	}

	const AActor* InReach = Andre->GetInteractionComponent()->GetCurrentTarget();
	if (!bFlee && InReach == Target)
	{
		LetGo();
		if (Total > NextTap) { NextTap = Total + 1.0f; Tap(EKeys::E); }
		return;
	}
	if (!bFlee && Away < 200.0f && InReach) { Flow.WrongPrompt += Dt; Flow.WrongWho = InReach->GetClass()->GetName(); }
	WalkTowards(Goal, 60.0f, Dt);
}

/** The ways a mission can go wrong for him, one after the other. */
void URANDPlaytest::CaughtLab()
{
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDHUD* HUD = ARANDHUD::Get(this);
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	URANDSaveGameManager* Saves = GM->GetSaveManager();
	URANDMissionManager* Missions = URANDMissionManager::Get(this);
	URANDMissionSteps* Steps = URANDMissionSteps::Get(this);
	URANDSideHustleComponent* Jobs = URANDSideHustleComponent::Get(this);
	URANDCareerComponent* Career = Andre->GetCareerComponent();
	UWantedComponent* Heat = Andre->GetWantedComponent();
	const TArray<FRANDMessage>& Messages = HUD->GetPhoneWidget()->GetMessages();
	LabTime += FApp::GetDeltaTime();
	auto Go = [this]() { ++Lab; LabTime = 0.0f; };

	FRANDMission Mission;
	FString Objective;
	if (Missions->GetActiveMission(Mission))
	{
		const int32 Now = Mission.Objectives.IndexOfByPredicate([](const FRANDObjective& O) { return !O.bIsComplete; });
		if (Mission.Objectives.IsValidIndex(Now)) Objective = Mission.Objectives[Now].ObjectiveText.ToString();
	}
	auto Reach = [&]()
	{
		AActor* Target = Missions->GetObjectiveTarget();
		if (!Target) return;
		Andre->TeleportTo(Target->GetActorLocation() - Target->GetActorForwardVector() * 130.0f + FVector(0.0f, 0.0f, 30.0f), FRotator::ZeroRotator, false, true);
		if (Target->Implements<UInteractable>() && IInteractable::Execute_CanInteract(Target, Andre)) IInteractable::Execute_OnInteract(Target, Andre);
	};
	// Puts him in the middle of the story by way of a save, as a player would come back to it.
	auto LoadAt = [&](FName Story, int32 Side, bool bCarrying)
	{
		const FString Own = URANDSaveGame::GetSlotName();
		Saves->SaveGame();
		URANDSaveGame* Save = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(Own, 0));
		if (!Save) return;
		Save->ActiveMission = Story;
		Save->SideJob = Side;
		Save->bSideCarrying = bCarrying;
		FRANDBusiness Route;
		Route.BusinessName = RANDStory::Corridor;
		Route.PassiveIncomePerHour = 4200.0f;
		if (!RANDStory::Owns(Andre, RANDStory::Corridor)) Save->OwnedBusinesses.Add(Route);
		UGameplayStatics::SaveGameToSlot(Save, Own, 0);
		Saves->LoadGame(Own);
	};

	switch (Lab)
	{
	case 0:
		if (LabTime < 4.0f || !GM->GetCampaignDirector()->IsReady()) break;
		LoadAt(URANDCampaignDirector::Mission3ID, 1, true);
		Go();
		break;
	case 1: // paid for the route, saved, came back
		if (LabTime < 1.0f) break;
		Check(Mission.Objectives.Num() == 5 && Objective.Contains(TEXT("Get to the rank")), FString::Printf(TEXT("back in mission 3 with the route paid: straight to '%s'"), *Objective));
		Check(Jobs->GetRunning() == 1 && Jobs->IsCarrying() && Missions->GetSideTarget(), TEXT("the side job he was on is still on, and he still has the letter"));
		Lab = 20;
		LabTime = 0.0f;
		break;
	case 20: // the rank is held, which is another test's business; then the parcel
		if (Objective.Contains(TEXT("first parcel")) || LabTime > 40.0f)
		{
			Heat->SetHeat(EAgency::SAPS, 0.0f);
			Reach();
			Lab = 2;
			LabTime = 0.0f;
			break;
		}
		if (HUD->IsInDialogue()) HUD->ChooseOption(0);
		else if (!Steps->Pass()) Reach();
		break;
	case 2:
	case 4: // the police, twice: once they take him, once they put him down
	{
		if (LabTime < 1.0f) break;
		Check(Objective.Contains(TEXT("Lose the police")) && Heat->GetHeatLevel(EAgency::SAPS) >= EHeatLevel::Wanted, FString::Printf(TEXT("he has the parcel: '%s'"), *Objective));
		Jobs->ResetOffer(); // free for work, so only the chase can be the reason
		Check(!Jobs->OfferJob(), TEXT("nobody offers him work in the middle of a chase"));
		ARANDCharacter_NPC* Someone = nullptr;
		for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It && !Someone; ++It) if (It->NPCType == ENPCType::Civilian) Someone = *It;
		if (Someone) IInteractable::Execute_OnInteract(Someone, Andre);
		Check(Someone && !HUD->IsInDialogue(), TEXT("nobody chats to him with the police behind him"));
		if (Lab == 2) Andre->Arrest();
		else UGameplayStatics::ApplyDamage(Andre, 1000.0f, nullptr, nullptr, nullptr);
		MarkValue = 0.0f;
		Go();
		break;
	}
	case 3:
		if (LabTime < 1.0f) break;
		Check(Objective.Contains(TEXT("first parcel")) && Messages.ContainsByPredicate([](const FRANDMessage& M) { return M.MessageText.ToString().Contains(TEXT("They kept the parcel")); }),
			FString::Printf(TEXT("arrested: they kept it, and he has to '%s'"), *Objective));
		Reach();
		Go();
		break;
	case 5:
		if (Andre->GetHealthComponent()->IsDead()) MarkValue = LabTime; // give the mission a second once he is up
		if (LabTime < MarkValue + 1.0f && LabTime < 30.0f) break;
		Check(!Objective.Contains(TEXT("parcel")) && !Objective.Contains(TEXT("Lose")) && Messages.ContainsByPredicate([](const FRANDMessage& M) { return M.MessageText.ToString().Contains(TEXT("a boy who can run")); }),
			TEXT("caught a second time: somebody else goes, and the story moves on"));
		LoadAt(URANDCampaignDirector::Mission7ID, -1, false);
		Go();
		break;
	case 6: // mid-sentence
		if (LabTime < 1.0f) break;
		Heat->SetHeat(EAgency::SAPS, 0.0f);
		Reach();
		MarkValue = HUD->IsInDialogue() ? 1.0f : 0.0f;
		Heat->SetHeat(EAgency::SAPS, 30.0f);
		Andre->Arrest();
		Check(MarkValue > 0.0f && !HUD->IsInDialogue() && Objective.Contains(TEXT("Thandi")), TEXT("arrested in mid-conversation: it stops, and does not count"));
		Go();
		break;
	case 7:
		if (LabTime < 1.0f) break;
		if (Objective.Contains(TEXT("Thandi")) && LabTime < 20.0f)
		{
			if (!HUD->IsInDialogue()) Reach(); else HUD->AdvanceDialogue();
			break;
		}
		Check(Objective.Contains(TEXT("tax clearance")) && Steps->GetTimeLeft() > 150.0f && Steps->IsUrgent(), FString::Printf(TEXT("the clock is running: '%s', %.0f s"), *Objective, Steps->GetTimeLeft()));
		Steps->StartClock(1.0f);
		Go();
		break;
	case 8:
		if (LabTime < 7.0f) break;
		Check(!Steps->WasLate() && Steps->GetTimeLeft() > 150.0f && Objective.Contains(TEXT("tax clearance")), FString::Printf(TEXT("late once: she holds it open, from the start (%.0f s left)"), Steps->GetTimeLeft()));
		Steps->StartClock(1.0f);
		Go();
		break;
	case 9:
		if (LabTime > 7.0f && LabTime < 7.1f) Steps->StartClock(1.0f);
		if (LabTime < 11.0f) break;
		Check(Steps->WasLate() && Steps->GetTimeLeft() < 0.0f && Steps->GetMission() == URANDCampaignDirector::Mission7ID, FString::Printf(TEXT("late for the third time: somebody else gets it in, no clock any more ('%s')"), *Objective));
		Go();
		break;
	case 10:
		if (Steps->GetMission() == URANDCampaignDirector::Mission7ID && LabTime < 30.0f) { Reach(); break; }
		if (Steps->GetMission() == URANDCampaignDirector::Mission7ID) { Check(false, FString::Printf(TEXT("the mission ends, not stuck at '%s'"), *Objective)); }
		Check(Andre->GetEconomyComponent()->GetTransactionLog().ContainsByPredicate([](const FRANDTransaction& T) { return T.Source.Contains(TEXT("late stamp")) && (FMath::IsNearlyEqual(T.Amount, 105000.0f, 1.0f) || FMath::IsNearlyEqual(T.Amount, 390000.0f, 1.0f)); }),
			TEXT("and it costs him a quarter of the fee"));
		// The end of the road.
		Career->LoadState(Career->GetStage(), ERANDEnding::Destroyed);
		Career->bEndingShown = false;
		Check(!Saves->SaveGame() && !Saves->SaveGame(true), TEXT("they came for him: the last save from before that is safe"));
		HUD->ShowEnding(ERANDEnding::Destroyed);
		Check(!Saves->SaveGame(true), TEXT("also while he looks at the ending"));
		HUD->GetMenuWidget()->Close();
		Check(Saves->SaveGame(true), TEXT("once he plays on, it saves again"));
		Go();
		Step = 11;
		StepTime = 0.0f;
		break;
	default:
		break;
	}
}

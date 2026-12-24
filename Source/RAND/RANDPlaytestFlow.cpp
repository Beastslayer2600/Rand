// Copyright Fortitudo Studio. All Rights Reserved.

// The flow test: plays the story the way a person does, on foot and by car, with the real
// keys, at reading speed, and writes down where every second of every step went.

#include "RANDPlaytest.h"
#include "DialogueComponent.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "InteractionComponent.h"
#include "RANDCareerComponent.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDHUD.h"
#include "RANDMissionManager.h"
#include "RANDMissionSteps.h"
#include "RANDPhoneWidget.h"
#include "RANDTraffic.h"
#include "RANDVehicle.h"
#include "RANDWaypoint.h"
#include "WantedComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"

namespace
{
	const float FlowStreets[] = { -10800.0f, -3600.0f, 3600.0f, 10800.0f };
	constexpr float FlowLane = 330.0f;
	constexpr float FlowReadRate = 17.0f; // characters a second, an ordinary reader

	FVector2D FlowLeft(const FVector2D& D) { return FVector2D(D.Y, -D.X); }

	float FlowNearestStreet(float At)
	{
		float Best = FlowStreets[0];
		for (const float S : FlowStreets) if (FMath::Abs(S - At) < FMath::Abs(Best - At)) Best = S;
		return Best;
	}

	/** The closest point on a street. bAlongX: that street runs along X. */
	FVector2D FlowOnStreet(const FVector2D& P, bool& bAlongX)
	{
		const float SX = FlowNearestStreet(P.X), SY = FlowNearestStreet(P.Y);
		bAlongX = FMath::Abs(P.Y - SY) < FMath::Abs(P.X - SX);
		return bAlongX ? FVector2D(FMath::Clamp(P.X, -10800.0, 10800.0), SY) : FVector2D(SX, FMath::Clamp(P.Y, -10800.0, 10800.0));
	}

	/** The junctions at both ends of the block that point is on. */
	void FlowEnds(const FVector2D& P, bool bAlongX, FVector2D Out[2])
	{
		const float At = bAlongX ? P.X : P.Y;
		int32 i = 0;
		while (i < 2 && At > FlowStreets[i + 1]) ++i;
		for (int32 k = 0; k < 2; ++k) Out[k] = bAlongX ? FVector2D(FlowStreets[i + k], P.Y) : FVector2D(P.X, FlowStreets[i + k]);
	}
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

/** Shortest way round the streets, in the left-hand lane. */
void URANDPlaytest::PlanDrive(const FVector& To)
{
	const FVector2D From(Car->GetActorLocation());
	const FVector2D Facing = FVector2D(Car->GetActorForwardVector()).GetSafeNormal();
	bool bFromX, bToX;
	const FVector2D A = FlowOnStreet(From, bFromX), B = FlowOnStreet(FVector2D(To), bToX);
	TArray<FVector2D> Best;
	float BestCost = FLT_MAX;
	auto Try = [&](TArray<FVector2D> P)
	{
		for (int32 i = P.Num() - 1; i > 0; --i) if (P[i].Equals(P[i - 1], 10.0)) P.RemoveAt(i);
		if (P.Num() < 2) return;
		float Cost = 0.0f;
		for (int32 i = 1; i < P.Num(); ++i)
		{
			Cost += FVector2D::Distance(P[i], P[i - 1]);
			const FVector2D Way = (P[i] - P[i - 1]).GetSafeNormal();
			const FVector2D Before = i > 1 ? (P[i - 1] - P[i - 2]).GetSafeNormal() : Facing;
			if ((Way | Before) < -0.5) Cost += i > 1 ? 100000.0f : 4000.0f; // turning round in the road
		}
		if (Cost < BestCost) { BestCost = Cost; Best = P; }
	};
	if (bFromX == bToX && FMath::IsNearlyEqual(bFromX ? A.Y : A.X, bToX ? B.Y : B.X, 1.0)) Try({ A, B });
	FVector2D Out[2], In[2];
	FlowEnds(A, bFromX, Out);
	FlowEnds(B, bToX, In);
	for (const FVector2D& O : Out) for (const FVector2D& I : In)
	{
		Try({ A, O, FVector2D(O.X, I.Y), I, B });
		Try({ A, O, FVector2D(I.X, O.Y), I, B });
	}
	Route.Reset();
	RouteAt = 0.0f;
	for (int32 i = 0; i < Best.Num(); ++i)
	{
		const FVector2D In1 = i > 0 ? (Best[i] - Best[i - 1]).GetSafeNormal() : FVector2D::ZeroVector;
		const FVector2D Out1 = i + 1 < Best.Num() ? (Best[i + 1] - Best[i]).GetSafeNormal() : FVector2D::ZeroVector;
		const bool bStraight = In1.IsZero() || Out1.IsZero() || (In1 | Out1) > 0.5;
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
	for (TActorIterator<ARANDTrafficCar> It(GetWorld()); It; ++It) Look(*It, 230.0f);
	for (TActorIterator<ARANDTaxi> It(GetWorld()); It; ++It) Look(*It, 240.0f);
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) Look(*It, 220.0f);
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It) Look(*It, 150.0f);

	float Want = 48.0f;
	if (NextCorner < FLT_MAX) Want = FMath::Min(Want, 17.0f + FMath::Sqrt(FMath::Max(0.0f, NextCorner - 350.0f)) * 0.75f);
	if (FMath::Abs(Angle) > 25.0f) Want = FMath::Min(Want, 16.0f);
	Want = FMath::Min(Want, 8.0f + FMath::Sqrt(FMath::Max(0.0f, Left - 250.0f)) * 0.75f);
	const bool bThere = Left < 260.0f;
	if (bThere || bBlocked) Want = 0.0f;

	Blocked = bBlocked && Kmh < 4.0f ? Blocked + Dt : 0.0f;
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
			++Flow.Stuck;
			Tap(EKeys::SpaceBar);
			SideStep = Total + 0.6f;
			bStepLeft = !bStepLeft;
		}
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
		Add(Flow.Unread > 4.0f, FString::Printf(TEXT("message unread %.0f s"), Flow.Unread));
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

	FRANDMission Mission;
	FString Name, Objective;
	if (Missions->GetActiveMission(Mission))
	{
		Name = Mission.MissionName.ToString();
		const int32 Now = Mission.Objectives.IndexOfByPredicate([](const FRANDObjective& O) { return !O.bIsComplete; });
		if (Mission.Objectives.IsValidIndex(Now)) Objective = Mission.Objectives[Now].ObjectiveText.ToString();
	}
	if (Name != Flow.Mission || Objective != Flow.Objective) { LetGo(); EndFlowStep(Name, Objective); }

	const bool bOver = Andre->GetCareerComponent()->GetEnding() != ERANDEnding::None;
	if (bOver || Total > 3600.0f)
	{
		LetGo();
		EndFlowStep(FString(), FString());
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
	const FRANDMessage* Question = Messages.FindByPredicate([](const FRANDMessage& M) { return M.Options.Num() > 0; });

	if (Flow.Seconds > 200.0f && Target && !bRescued)
	{
		Check(false, FString::Printf(TEXT("'%s' still not done after 200 s: %.0f m away, at %s"), *Objective, FVector::Dist2D(Target->GetActorLocation(), Andre->GetActorLocation()) / 100.0f, *Andre->GetActorLocation().ToCompactString()));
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
		for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It)
		{
			FRANDDialogueLine Line;
			if (!It->GetDialogueComponent()->IsDialogueActive() || !It->GetDialogueComponent()->GetCurrentLine(Line)) continue;
			const FString Words = Line.Line.ToString();
			if (Words != Reading) { Reading = Words; ReadUntil = Total + 0.7f + Words.Len() / FlowReadRate; }
		}
		if (Total > ReadUntil) { Tap(EKeys::E); ReadUntil = Total + 1.0f; }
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
		MessagesRead = Messages.Num();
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
	const bool bUnread = MessagesRead < Messages.Num() || Question;
	if (bUnread) Flow.Unread += Dt;
	if (bUnread && !bFlee && !Andre->GetVehicle() && Total > BuzzAt + 1.2f)
	{
		LetGo();
		int32 Chars = 0;
		for (int32 i = MessagesRead; i < Messages.Num(); ++i) Chars += Messages[i].MessageText.ToString().Len();
		Tap(EKeys::Tab);
		ReadUntil = Total + 1.0f + Chars / FlowReadRate;
		BuzzAt = Total;
		return;
	}

	// Blue lights: get away from them.
	FVector Goal = FVector::ZeroVector;
	if (bFlee)
	{
		Flow.Flee += Dt;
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
			if (!bUnread) Flow.Nothing += Dt;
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
	if (!bOnFoot && !bNoCar && !bParked && Car.IsValid() && Car->GetEngineHealth() > 0.2f)
	{
		const float ToCar = FVector::Dist2D(Andre->GetActorLocation(), Car->GetActorLocation());
		if (!bCarWanted) bCarWanted = Away > 6000.0f && ToCar < Away * 0.6f && !bFlee;
		if (bCarWanted && (bFlee || Away < 3000.0f)) bCarWanted = false;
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

// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDMissionSteps.h"
#include "RANDWeatherComponent.h"
#include "DialogueComponent.h"
#include "HealthComponent.h"
#include "RANDAct3Director.h"
#include "RANDCampaignDirector.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDGameMode.h"
#include "RANDHUD.h"
#include "RANDMissionManager.h"
#include "RANDNPCAIController.h"
#include "RANDVehicle.h"
#include "RANDWantedResponseComponent.h"
#include "RANDPhoneWidget.h"
#include "RANDUIStyle.h"
#include "RANDWaypoint.h"
#include "WantedComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

FRANDStep FRANDStep::TalkTo(const FString& Text, const FString& Who, FName Place, const FString& Line)
{
	FRANDStep S; S.Kind = Talk; S.Text = Text; S.Who = Who; S.Place = Place; S.Line = Line; return S;
}
FRANDStep FRANDStep::Go(const FString& Text, FName Place, float Seconds, const FString& Who, const FString& LateText)
{
	FRANDStep S; S.Kind = GoTo; S.Text = Text; S.Place = Place; S.Seconds = Seconds; S.Who = Who; S.LateText = LateText; return S;
}
FRANDStep FRANDStep::Pick(const FString& Text, FName Place, const FString& Prompt)
{
	FRANDStep S; S.Kind = PickUp; S.Text = Text; S.Place = Place; S.Line = Prompt; return S;
}
FRANDStep FRANDStep::Ask(const FString& Text, TFunction<void()> Send)
{
	FRANDStep S; S.Kind = Phone; S.Text = Text; S.OnStart = MoveTemp(Send); return S;
}
FRANDStep FRANDStep::Hide(const FString& Who, const FString& CaughtText)
{
	FRANDStep S; S.Kind = LoseHeat; S.Text = TEXT("Lose the police: get out of their sight and stay out"); S.Who = Who; S.LateText = CaughtText; return S;
}

FRANDStep FRANDStep::Meet(const FString& Text, const FString& Who, FName Place, TArray<FRANDSaid> Scene, TFunction<void(FName)> OnAnswer)
{
	FRANDStep S; S.Kind = Talk; S.Text = Text; S.Who = Who; S.Place = Place; S.Scene = MoveTemp(Scene); S.OnAnswer = MoveTemp(OnAnswer); return S;
}
FRANDStep FRANDStep::Till(const FString& Text, TFunction<bool()> Done, TFunction<FString()> Failed, TFunction<AActor*()> Marker, TFunction<FString()> Note)
{
	FRANDStep S; S.Kind = Until; S.Text = Text; S.Done = MoveTemp(Done); S.Failed = MoveTemp(Failed); S.Marker = MoveTemp(Marker); S.Note = MoveTemp(Note); return S;
}

URANDMissionSteps::URANDMissionSteps()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f;
}

URANDMissionSteps* URANDMissionSteps::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ARANDGameMode* GM = World ? World->GetAuthGameMode<ARANDGameMode>() : nullptr;
	return GM ? GM->GetMissionSteps() : nullptr;
}

void URANDMissionSteps::Begin(FName MissionID, const FString& Name, TArray<FRANDStep> InSteps)
{
	URANDMissionManager* Missions = URANDMissionManager::Get(this);
	if (!Missions || InSteps.IsEmpty()) return;
	Cancel();
	Mission = MissionID;
	Steps = MoveTemp(InSteps);
	Current = 0;
	TimesLate = TimesCaught = TimesFailed = 0;
	bHelped = false;

	FRANDMission M;
	M.MissionID = MissionID;
	M.MissionName = FText::FromString(Name);
	for (const FRANDStep& S : Steps)
	{
		FRANDObjective O;
		O.ObjectiveText = FText::FromString(S.Text);
		M.Objectives.Add(O);
	}
	Missions->RegisterMission(M);
	Missions->StartMission(MissionID);
	StartStep();
}

void URANDMissionSteps::Append(const FRANDStep& Step)
{
	if (Current == INDEX_NONE) return;
	Steps.Add(Step);
	if (URANDMissionManager* Missions = URANDMissionManager::Get(this)) Missions->AddObjective(Mission, FText::FromString(Step.Text));
}

bool URANDMissionSteps::Pass()
{
	if (bRetrying || StepAge < 2.0f || !Steps.IsValidIndex(Current) || Steps[Current].Kind != FRANDStep::Until || (!Steps[Current].Marker && !Steps[Current].Failed)) return false;
	FinishStep();
	return true;
}

void URANDMissionSteps::Cancel()
{
	GetWorld()->GetTimerManager().ClearTimer(NextTimer);
	if (URANDMissionManager* Missions = URANDMissionManager::Get(this)) Missions->SetPending(NAME_None);
	GetWorld()->GetTimerManager().ClearTimer(RetryTimer);
	bRetrying = false;
	if (const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>(); GM && GM->GetWeatherComponent()) GM->GetWeatherComponent()->HoldPower(INDEX_NONE);
	StopClock();
	ClearProps();
	DropCast(INDEX_NONE);
	Current = INDEX_NONE;
	Mission = NAME_None;
	Steps.Reset();
}

void URANDMissionSteps::ClearProps()
{
	TimeLeft = -1.0f;
	StepAge = 0.0f;
	bCaught = false;
	Note.Reset();
	if (IsValid(Speaker))
	{
		// Said their piece: they go about their day.
		if (URANDDialogueComponent* Old = Speaker->GetDialogueComponent())
		{
			Old->Cancel();
			Old->DialogueLines.Reset();
		}
		Speaker->WalkOff();
	}
	Speaker = nullptr;
	if (IsValid(Point)) Point->Destroy();
	Point = nullptr;
}

void URANDMissionSteps::Keep(AActor* Thing)
{
	if (!Thing) return;
	Props.Add(Thing);
	PropStep.Add(Current);
}

void URANDMissionSteps::LetGo(AActor* Thing)
{
	const int32 i = Props.IndexOfByKey(Thing);
	if (i != INDEX_NONE)
	{
		Props.RemoveAt(i);
		PropStep.RemoveAt(i);
	}
	if (ARANDCharacter_NPC* One = Cast<ARANDCharacter_NPC>(Thing)) { One->CalmDown(); One->WalkOff(); }
	else if (Thing) Thing->SetLifeSpan(Thing->WasRecentlyRendered(1.0f) ? 45.0f : 2.0f);
}

void URANDMissionSteps::DropCast(int32 FromStep)
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	for (int32 i = Props.Num() - 1; i >= 0; --i)
	{
		if (PropStep[i] < FromStep) continue;
		AActor* Thing = Props[i].Get();
		Props.RemoveAt(i);
		PropStep.RemoveAt(i);
		// Never the seat from under him.
		if (Thing && !(Player && Player->GetVehicle() == Thing)) Thing->Destroy();
	}
}

TArray<TWeakObjectPtr<ARANDCharacter_NPC>> URANDMissionSteps::PlaceCrew(const FTransform& Where, TConstArrayView<FVector> Posts, TConstArrayView<ERANDGun> Guns, const TCHAR* Name, float Leash, bool bMen)
{
	TArray<TWeakObjectPtr<ARANDCharacter_NPC>> Out;
	for (int32 i = 0; i < Posts.Num(); ++i)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		const FVector Spot = Where.TransformPosition(Posts[i]);
		ARANDCharacter_NPC* Man = GetWorld()->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), FVector(Spot.X, Spot.Y, 114.0), FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f), Params);
		if (!Man) continue;
		Man->AssignLanguageFromDistrict(EDistrict::ParkStation);
		Man->SetIdentity(Name, ENPCType::Criminal, !bMen);
		if (Guns.Num() > 0) Man->Carries = Guns[i % Guns.Num()];
		Man->Leash = Leash;
		if (ARANDNPCAIController* AI = Cast<ARANDNPCAIController>(Man->GetController())) AI->PatrolRadius = 260.0f;
		Keep(Man);
		Out.Add(Man);
	}
	return Out;
}

int32 URANDMissionSteps::CountStanding(const TArray<TWeakObjectPtr<ARANDCharacter_NPC>>& Crew)
{
	int32 Out = 0;
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Crew) Out += One.IsValid() && !One->GetHealthComponent()->IsDead();
	return Out;
}

void URANDMissionSteps::StartStep()
{
	ClearProps();
	URANDMissionManager* Missions = URANDMissionManager::Get(this);
	UWorld* World = GetWorld();
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Missions || !World || !Player || !Steps.IsValidIndex(Current)) return;
	const FRANDStep Step = Steps[Current]; // by value: starting it may append
	Missions->SetObjectiveTarget(nullptr);

	if (Step.Kind == FRANDStep::Talk)
	{
		FTransform Where(FRotator::ZeroRotator, Player->GetActorLocation() + Player->GetActorForwardVector() * 450.0f);
		if (const AActor* Spot = URANDMissionManager::FindPlace(this, Step.Place)) Where = FTransform(Spot->GetActorRotation(), Spot->GetActorLocation());
		// Still standing there from last time: the same person carries on.
		Speaker = nullptr;
		for (TActorIterator<ARANDCharacter_NPC> It(World); It && !Speaker; ++It)
		{
			if (It->NPCName == Step.Who && !It->GetHealthComponent()->IsDead() && FVector::Dist2D(It->GetActorLocation(), Where.GetLocation()) < 1500.0f) Speaker = *It;
		}
		if (Speaker) Speaker->Stay();
		else
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			Speaker = World->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), Where, Params);
			if (!Speaker) return;
			Speaker->SetIdentity(Step.Who, ENPCType::Contact, Step.Who.StartsWith(TEXT("Thandi")));
			Speaker->GetHealthComponent()->bInvulnerable = true;
		}

		TArray<FString> Lines;
		Step.Line.ParseIntoArray(Lines, TEXT("|"));
		URANDDialogueComponent* Dialogue = Speaker->GetDialogueComponent();
		Dialogue->DialogueLines.Reset();
		for (int32 i = 0; i < Step.Scene.Num(); ++i)
		{
			const FRANDSaid& Said = Step.Scene[i];
			FRANDDialogueLine L;
			L.Speaker = Said.Who.IsEmpty() ? Step.Who : Said.Who;
			L.Line = FText::FromString(Said.Line);
			for (const FRANDSaid::FAnswer& Answer : Said.Answers)
			{
				FRANDDialogueChoice Choice;
				Choice.ChoiceText = FText::FromString(Answer.Words);
				Choice.NextLineIndex = Answer.Next;
				Choice.ActionId = Answer.Id;
				L.Choices.Add(Choice);
			}
			if (Said.Answers.IsEmpty() && i + 1 < Step.Scene.Num())
			{
				FRANDDialogueChoice Next;
				Next.ChoiceText = NSLOCTEXT("RANDMission", "GoOn", "Go on.");
				Next.NextLineIndex = i + 1;
				L.Choices.Add(Next);
			}
			Dialogue->DialogueLines.Add(L);
		}
		for (int32 i = 0; Step.Scene.IsEmpty() && i < Lines.Num(); ++i)
		{
			FRANDDialogueLine L;
			L.Speaker = Step.Who;
			L.Line = FText::FromString(Lines[i].TrimStartAndEnd());
			if (i + 1 < Lines.Num())
			{
				FRANDDialogueChoice Next;
				Next.ChoiceText = NSLOCTEXT("RANDMission", "GoOn", "Go on.");
				Next.NextLineIndex = i + 1;
				L.Choices.Add(Next);
			}
			Dialogue->DialogueLines.Add(L);
		}
		Dialogue->OnDialogueEnded.AddUniqueDynamic(this, &URANDMissionSteps::HandleTalkEnded);
		Dialogue->OnChoice.AddUniqueDynamic(this, &URANDMissionSteps::HandleAnswer);
		Missions->SetObjectiveTarget(Speaker);
	}
	else if (Step.Kind == FRANDStep::GoTo || Step.Kind == FRANDStep::PickUp)
	{
		Point = ARANDWaypoint::Place(this, Step.Place, Step.Kind == FRANDStep::PickUp ? Step.Line : FString(), RANDUI::Gold);
		if (Point) Point->OnReached.AddUObject(this, &URANDMissionSteps::FinishStep);
		if (Step.Seconds > 0.0f) TimeLeft = Step.Seconds;
		Missions->SetObjectiveTarget(Point);
	}
	if (Step.OnStart) Step.OnStart();
	if (Step.Kind == FRANDStep::LoseHeat)
	{
		ARANDHUD::Banner(this, TEXT("They saw you"), TEXT("Get out of their sight and stay out"), RANDUI::Bad);
		if (const ARANDGameMode* GM = World->GetAuthGameMode<ARANDGameMode>()) GM->GetWantedResponse()->Hurry(4.0f);
	}
}

bool URANDMissionSteps::IsUrgent() const
{
	return GetTimeLeft() > 0.0f || bRetrying || (Steps.IsValidIndex(Current) && (Steps[Current].Kind == FRANDStep::LoseHeat || Steps[Current].Kind == FRANDStep::Until));
}

void URANDMissionSteps::Fail(const FString& Why)
{
	URANDMissionManager* Missions = URANDMissionManager::Get(this);
	if (bRetrying || !Missions || !Steps.IsValidIndex(Current)) return;
	StopClock();
	UE_LOG(LogTemp, Display, TEXT("RAND: lost '%s' (%d): %s"), *Steps[Current].Text, TimesFailed + 1, *Why);
	++Losses;
	if (++TimesFailed >= 3)
	{
		// The story does not stop on one bad corner. It does cost him.
		bHelped = true;
		TimesFailed = 0;
		ARANDHUD::Banner(this, TEXT("Lost it"), TEXT("Somebody else sorts it out. It comes off your share."), RANDUI::Bad);
		FinishStep();
		return;
	}
	ARANDHUD::Banner(this, TEXT("Lost it"), Why, RANDUI::Bad);
	const int32 Back = FMath::Clamp(Steps[Current].RetryFrom == INDEX_NONE ? Current : Steps[Current].RetryFrom, 0, Current);
	bRetrying = true;
	Missions->SetObjectiveTarget(nullptr);
	GetWorld()->GetTimerManager().SetTimer(RetryTimer, FTimerDelegate::CreateWeakLambda(this, [this, Back]()
	{
		bRetrying = false;
		URANDMissionManager* Book = URANDMissionManager::Get(this);
		if (!Book || !Steps.IsValidIndex(Current)) return;
		ClearProps();
		DropCast(Back);
		while (Current > Back) Book->ReopenObjective(Mission, --Current);
		StartStep();
		if (ARANDHUD* HUD = ARANDHUD::Get(this)) HUD->AnnounceMission();
	}), 3.2f, false);
}

void URANDMissionSteps::HandleAnswer(FName Id)
{
	if (Id.IsNone() || !Steps.IsValidIndex(Current) || !Steps[Current].OnAnswer) return;
	const TFunction<void(FName)> Tell = Steps[Current].OnAnswer; // it may append, and that moves the steps
	Tell(Id);
}

void URANDMissionSteps::SayPart(const FRANDStep& Step, int32 Part) const
{
	TArray<FString> Parts;
	Step.LateText.ParseIntoArray(Parts, TEXT("|"));
	URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this);
	if (Phone && Parts.IsValidIndex(Part)) Phone->ReceiveMessage(Step.Who, FText::FromString(Parts[Part]));
}

void URANDMissionSteps::StartOver()
{
	// Once he fetches it again. Twice, and somebody else sorts it out: the story does not stop on a foot race.
	SayPart(Steps[Current], TimesCaught++);
	URANDMissionManager* Missions = URANDMissionManager::Get(this);
	if (TimesCaught > 1 || Current == 0 || !Missions) { FinishStep(); return; }
	--Current;
	Missions->ReopenObjective(Mission, Current);
	StartStep();
	if (ARANDHUD* HUD = ARANDHUD::Get(this)) HUD->AnnounceMission();
}

void URANDMissionSteps::HandleTalkEnded()
{
	if (Steps.IsValidIndex(Current) && Steps[Current].Kind == FRANDStep::Talk) FinishStep();
}

void URANDMissionSteps::Answered(FName MissionID)
{
	if (Mission == MissionID && Steps.IsValidIndex(Current) && Steps[Current].Kind == FRANDStep::Phone) FinishStep();
}

void URANDMissionSteps::FinishStep()
{
	URANDMissionManager* Missions = URANDMissionManager::Get(this);
	if (!Missions || !Steps.IsValidIndex(Current)) return;
	const int32 Done = Current;
	const FName ID = Mission;
	if (const TFunction<void()> After = Steps[Done].OnDone) After();
	if (Mission != ID || Current != Done) return; // it went on to something else by itself
	Point = nullptr; // hides and removes itself
	ClearProps();
	if (Steps.IsValidIndex(Done + 1)) { Current = Done + 1; Missions->CompleteObjective(ID, Done); StartStep(); return; }
	Current = INDEX_NONE;
	StopClock();
	// The cast goes home on its own feet.
	for (int32 i = Props.Num() - 1; i >= 0; --i) if (AActor* Thing = Props[i].Get()) LetGo(Thing);
	Props.Reset();
	PropStep.Reset();
	Missions->CompleteObjective(ID, Done); // finishes the mission, which may queue the next
}

void URANDMissionSteps::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Steps.IsValidIndex(Current) || bRetrying) return;
	StepAge += DeltaTime;
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	if (Clock > 0.0f && !(HUD && HUD->IsInDialogue()))
	{
		Clock -= DeltaTime;
		if (Clock <= 0.0f) { Clock = -1.0f; bClockOut = true; }
	}
	const FRANDStep Step = Steps[Current]; // by value: what it asks for may move the steps
	if (Step.Kind == FRANDStep::Until || Step.Failed)
	{
		if (const FString Why = Step.Failed ? Step.Failed() : FString(); !Why.IsEmpty()) { Fail(Why); return; }
		if (Step.Kind == FRANDStep::Until)
		{
			const ARANDCharacter* Him = ARANDCharacter::Get(this);
			if (bCaught)
			{
				// Down, or in cuffs. He wakes up somewhere else: from the top.
				if (Him && !Him->GetHealthComponent()->IsDead()) Fail(TEXT("They had you. Again."));
				return;
			}
			if (Step.Marker) if (URANDMissionManager* Missions = URANDMissionManager::Get(this)) Missions->SetObjectiveTarget(Step.Marker());
			Note = Step.Note ? Step.Note() : FString();
			if (Step.Done && Step.Done()) { FinishStep(); return; }
		}
	}
	if (Step.Kind == FRANDStep::LoseHeat)
	{
		const ARANDCharacter* Player = ARANDCharacter::Get(this);
		if (bCaught)
		{
			if (Player && !Player->GetHealthComponent()->IsDead()) StartOver();
			return;
		}
		if (StepAge > 3.0f && Player && Player->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) < EHeatLevel::Wanted) FinishStep();
	}
	else if (TimeLeft > 0.0f)
	{
		TimeLeft -= DeltaTime;
		if (TimeLeft > 0.0f) return;
		SayPart(Step, TimesLate++);
		TimeLeft = TimesLate < 2 ? 60.0f : -1.0f;
	}
}

void URANDMissionSteps::Then(FName NextMission, float Delay)
{
	URANDMissionManager* Missions = URANDMissionManager::Get(this);
	if (!Missions) return;
	Missions->SetPending(NextMission); // so a save in the gap knows where the story is
	GetWorld()->GetTimerManager().SetTimer(NextTimer, FTimerDelegate::CreateWeakLambda(this, [this, NextMission]()
	{
		const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
		if (GM && !GM->GetCampaignDirector()->ResumeMission(NextMission)) GM->GetAct3Director()->ResumeMission(NextMission);
	}), Delay, false);
}

// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDMissionSteps.h"
#include "DialogueComponent.h"
#include "HealthComponent.h"
#include "RANDAct3Director.h"
#include "RANDCampaignDirector.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDGameMode.h"
#include "RANDHUD.h"
#include "RANDMissionManager.h"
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

URANDMissionSteps::URANDMissionSteps()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics; // it may remove cars and people: never while the physics is using them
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
	TimesLate = TimesCaught = 0;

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

void URANDMissionSteps::Cancel()
{
	GetWorld()->GetTimerManager().ClearTimer(NextTimer);
	if (URANDMissionManager* Missions = URANDMissionManager::Get(this)) Missions->SetPending(NAME_None);
	ClearProps();
	Current = INDEX_NONE;
	Mission = NAME_None;
	Steps.Reset();
}

void URANDMissionSteps::ClearProps()
{
	TimeLeft = -1.0f;
	StepAge = 0.0f;
	bCaught = false;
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
		for (int32 i = 0; i < Lines.Num(); ++i)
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
		Missions->SetObjectiveTarget(Speaker);
	}
	else if (Step.Kind == FRANDStep::GoTo || Step.Kind == FRANDStep::PickUp)
	{
		Point = ARANDWaypoint::Place(this, Step.Place, Step.Kind == FRANDStep::PickUp ? Step.Line : FString(), RANDUI::Gold);
		if (Point) Point->OnReached.AddUObject(this, &URANDMissionSteps::FinishStep);
		if (Step.Seconds > 0.0f) TimeLeft = Step.Seconds;
		Missions->SetObjectiveTarget(Point);
	}
	else
	{
		if (Step.OnStart) Step.OnStart();
		if (Step.Kind == FRANDStep::LoseHeat) ARANDHUD::Banner(this, TEXT("They saw you"), TEXT("Get out of their sight and stay out"), RANDUI::Bad);
	}
}

bool URANDMissionSteps::IsUrgent() const { return TimeLeft > 0.0f || (Steps.IsValidIndex(Current) && Steps[Current].Kind == FRANDStep::LoseHeat); }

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
	Point = nullptr; // hides and removes itself
	ClearProps();
	if (Steps.IsValidIndex(Done + 1)) { Current = Done + 1; Missions->CompleteObjective(ID, Done); StartStep(); return; }
	Current = INDEX_NONE;
	Missions->CompleteObjective(ID, Done); // finishes the mission, which may queue the next
}

void URANDMissionSteps::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Steps.IsValidIndex(Current)) return;
	StepAge += DeltaTime;
	const FRANDStep& Step = Steps[Current];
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

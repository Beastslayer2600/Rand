// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDSideHustleComponent.h"
#include "EconomyComponent.h"
#include "RANDCareerComponent.h"
#include "RANDCharacter.h"
#include "RANDGameMode.h"
#include "RANDHUD.h"
#include "RANDMissionManager.h"
#include "RANDMissionSteps.h"
#include "RANDMission_Consultation.h"
#include "RANDCampaignDirector.h"
#include "RANDPhoneWidget.h"
#include "RANDSARSComponent.h"
#include "RANDUIStyle.h"
#include "RANDWaypoint.h"
#include "TimeComponent.h"
#include "WantedComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace
{
	struct FSideJob
	{
		const TCHAR* Sender;
		const TCHAR* Offer;
		const TCHAR* Accept;
		FName From;
		const TCHAR* Prompt;
		const TCHAR* Collect;
		FName To;
		const TCHAR* Deliver;
		float Pay;
		float Heat;
		EAgency Agency;
		const TCHAR* Ledger;
	};

	const FSideJob SideJobs[] = {
		{ TEXT("Unknown number"), TEXT("An envelope at the rank kiosk. Take it to Maboneng. R18k. No questions."), TEXT("Take the envelope"),
			TEXT("Place_Kiosk"), TEXT("Take the envelope"), TEXT("Side job: collect the envelope at the rank kiosk"),
			TEXT("Place_Drop2"), TEXT("Side job: take the envelope to Maboneng"), 18000.0f, 6.0f, EAgency::Hawks, TEXT("Envelope job") },
		{ TEXT("Sipho Dlamini"), TEXT("A contractor needs a facilitation letter fetched from chambers in Braamfontein and handed in at the print shop in Fordsburg. R14k. Clean."), TEXT("Take the letter over"),
			TEXT("Place_Court"), TEXT("Collect the letter"), TEXT("Side job: collect the letter at chambers"),
			TEXT("Place_Drop1"), TEXT("Side job: hand the letter in at Fordsburg"), 14000.0f, 0.0f, EAgency::SAPS, TEXT("Facilitation letter") },
		{ TEXT("Bra Mike"), TEXT("Package at the depot in City Deep for the Pretoria run. Bring it to the rank. R26k. Don't look inside."), TEXT("Move the package"),
			TEXT("Place_CityDeep"), TEXT("Take the package"), TEXT("Side job: collect the package at the depot"),
			TEXT("Place_ParkStation"), TEXT("Side job: bring the package to the rank"), 26000.0f, 8.0f, EAgency::Rivals, TEXT("Pretoria package") },
		{ TEXT("Unknown number"), TEXT("Somebody on the committee talks too much. Fetch his file in Fordsburg and leave it under Ponte. R38k."), TEXT("Handle it"),
			TEXT("Place_Drop1"), TEXT("Take the file"), TEXT("Side job: take the file in Fordsburg"),
			TEXT("Place_Ponte"), TEXT("Side job: leave the file under Ponte"), 38000.0f, 30.0f, EAgency::SAPS, TEXT("Committee silence") },
		{ TEXT("Unknown number"), TEXT("A laptop bag at a kitchen in Sandton, off the M1 at Katherine Street. Bring it to the lake in Centurion. R40k. It is a long drive, so nobody will look for it there."), TEXT("Fetch the laptop"),
			TEXT("Place_Sandton"), TEXT("Take the laptop bag"), TEXT("Side job: collect the laptop bag in Sandton"),
			TEXT("Place_Centurion"), TEXT("Side job: take the laptop bag to the lake in Centurion"), 40000.0f, 10.0f, EAgency::Hawks, TEXT("Laptop run") },
		{ TEXT("Bra Mike"), TEXT("A gearbox at the tyre place in South Street, Centurion. Half my rank stands still until it is here. R32k, and the petrol is yours."), TEXT("Fetch the gearbox"),
			TEXT("Place_SouthStreet"), TEXT("Load the gearbox"), TEXT("Side job: collect the gearbox in South Street, Centurion"),
			TEXT("Place_ParkStation"), TEXT("Side job: bring the gearbox to the rank"), 32000.0f, 0.0f, EAgency::Rivals, TEXT("Gearbox run") },
	};
}

URANDSideHustleComponent::URANDSideHustleComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

URANDSideHustleComponent* URANDSideHustleComponent::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ARANDGameMode* GM = World ? World->GetAuthGameMode<ARANDGameMode>() : nullptr;
	return GM ? GM->GetSideHustle() : nullptr;
}

void URANDSideHustleComponent::BeginPlay()
{
	Super::BeginPlay();
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this)) Clock->OnHourPassed.AddDynamic(this, &URANDSideHustleComponent::HandleHourPassed);
	BindPhone();
}

void URANDSideHustleComponent::BindPhone()
{
	if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this))
	{
		Phone->OnMessageOptionSelected.AddUniqueDynamic(this, &URANDSideHustleComponent::HandlePhoneOption);
	}
	else GetWorld()->GetTimerManager().SetTimer(BindTimer, this, &URANDSideHustleComponent::BindPhone, 0.5f, false);
}

void URANDSideHustleComponent::ResetOffer()
{
	Offered = Running = INDEX_NONE;
	bCarrying = false;
	HoursSinceOffer = 1;
	if (IsValid(Point)) Point->Destroy();
	Point = nullptr;
	if (URANDMissionManager* Missions = URANDMissionManager::Get(this)) Missions->SetSideTarget(nullptr);
}

void URANDSideHustleComponent::Resume(int32 Job, bool bInCarrying)
{
	if (Job < 0 || Job >= NumJobs()) return;
	Running = Job;
	bCarrying = bInCarrying;
	NextLeg();
}

void URANDSideHustleComponent::HandleHourPassed(int32, int32)
{
	if (Offered != INDEX_NONE || Running != INDEX_NONE) return;
	if (++HoursSinceOffer >= 3) OfferJob();
}

int32 URANDSideHustleComponent::NumJobs() { return static_cast<int32>(UE_ARRAY_COUNT(SideJobs)); }

bool URANDSideHustleComponent::KnowsMike(const UObject* Context)
{
	const URANDMissionManager* Missions = URANDMissionManager::Get(Context);
	const FName Story = Missions ? Missions->GetStoryPosition() : NAME_None;
	return Story != ARANDMission_Consultation::MissionID && Story != URANDCampaignDirector::Mission2ID && Story != URANDCampaignDirector::Mission3ID;
}

bool URANDSideHustleComponent::OfferJob(int32 Which)
{
	URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this);
	if (!Phone || Phone->HasPendingChoice()) return false; // the story is talking
	if (Which < 0)
	{
		// Not with the police behind him or a clock running. It keeps until the next hour.
		const URANDMissionSteps* Steps = URANDMissionSteps::Get(this);
		const ARANDCharacter* Player = ARANDCharacter::Get(this);
		if ((Steps && Steps->IsUrgent()) || (Player && Player->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) >= EHeatLevel::Wanted)) return false;
		const bool bKnowsMike = KnowsMike(this);
		do Which = FMath::RandRange(0, NumJobs() - 1); while (!bKnowsMike && FCString::Strcmp(SideJobs[Which].Sender, TEXT("Bra Mike")) == 0);
	}
	HoursSinceOffer = 0;
	Offered = FMath::Min(Which, NumJobs() - 1);

	FRANDMessageOption Yes, No;
	Yes.Label = FText::FromString(SideJobs[Offered].Accept);
	Yes.ActionId = TEXT("Hustle_Yes");
	No.Label = FText::FromString(TEXT("Not today"));
	No.ActionId = TEXT("Hustle_No");
	Phone->ReceiveMessageWithOptions(SideJobs[Offered].Sender, FText::FromString(SideJobs[Offered].Offer), { Yes, No });
	return true;
}

void URANDSideHustleComponent::HandlePhoneOption(FName ActionId)
{
	if (Offered == INDEX_NONE) return;
	if (ActionId == TEXT("Hustle_Yes"))
	{
		Running = Offered;
		Offered = INDEX_NONE;
		bCarrying = false;
		NextLeg();
	}
	else if (ActionId == TEXT("Hustle_No")) Offered = INDEX_NONE;
}

void URANDSideHustleComponent::NextLeg()
{
	const FSideJob& Job = SideJobs[Running];
	Point = ARANDWaypoint::Place(this, bCarrying ? Job.To : Job.From, bCarrying ? FString() : FString(Job.Prompt), RANDUI::Good);
	if (!Point) { ResetOffer(); return; }
	Point->OnReached.AddUObject(this, &URANDSideHustleComponent::Reached);
	if (URANDMissionManager* Missions = URANDMissionManager::Get(this)) Missions->SetSideTarget(Point);
	ARANDHUD::Notify(this, bCarrying ? Job.Deliver : Job.Collect, RANDUI::Good);
}

void URANDSideHustleComponent::Reached()
{
	if (Running == INDEX_NONE) return;
	const FSideJob& Job = SideJobs[Running];
	Point = nullptr;
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!bCarrying)
	{
		// The street sees him pick it up; the other files only learn of it once it is done.
		if (Player && Job.Agency == EAgency::SAPS && Job.Heat > 0.0f) Player->GetWantedComponent()->AddHeat(EAgency::SAPS, Job.Heat);
		bCarrying = true;
		NextLeg();
		return;
	}
	if (Player)
	{
		const URANDSARSComponent* SARS = URANDSARSComponent::Get(this);
		Player->GetEconomyComponent()->AddFunds(SARS ? SARS->Adjust(Job.Pay) : Job.Pay, Job.Ledger);
		if (Job.Heat > 0.0f && Job.Agency != EAgency::SAPS) Player->GetWantedComponent()->AddHeat(Job.Agency, Job.Heat);
	}
	ResetOffer();
}

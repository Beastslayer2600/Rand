// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDCampaignDirector.h"
#include "HealthComponent.h"
#include "RANDVehicle.h"
#include "RANDCinema.h"
#include "RANDSetPieces.h"
#include "TimeComponent.h"
#include "RANDAct3Director.h"
#include "RANDCombatComponent.h"
#include "RANDHUD.h"
#include "RANDInventoryComponent.h"
#include "RANDMissionManager.h"
#include "RANDMissionSteps.h"
#include "RANDMission_Consultation.h"
#include "RANDProperty.h"
#include "RANDReputationComponent.h"
#include "RANDSARSComponent.h"
#include "RANDStory.h"
#include "RANDUIStyle.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

using namespace RANDStory;

const FName URANDCampaignDirector::Mission2ID = TEXT("M2_SpecWriting");
const FName URANDCampaignDirector::Mission3ID = TEXT("M3_ParkStation");
const FName URANDCampaignDirector::Mission4ID = TEXT("M4_Braai");
const FName URANDCampaignDirector::Mission5ID = TEXT("M5_HawksAtTheDoor");
const FName URANDCampaignDirector::Mission6ID = TEXT("M6_CityDeep");
const FName URANDCampaignDirector::Mission7ID = TEXT("M7_FleetTender");
const FName URANDCampaignDirector::Mission8ID = TEXT("M8_NPA");

URANDCampaignDirector::URANDCampaignDirector()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URANDCampaignDirector::BeginPlay()
{
	Super::BeginPlay();
	GetWorld()->GetTimerManager().SetTimer(KickTimer, this, &URANDCampaignDirector::Kickoff, 1.0f, false);
}

void URANDCampaignDirector::Kickoff()
{
	ARANDHUD* HUD = ARANDHUD::Get(this);
	if (HUD) HUD->SetQuiet(true); // what he starts with is not news
	SeedStartingLife();
	if (HUD) HUD->SetQuiet(false);
	EnsureConsultationExists();
	BindPhone();
	if (URANDMissionManager* Missions = URANDMissionManager::Get(this))
	{
		Missions->OnMissionComplete.AddDynamic(this, &URANDCampaignDirector::HandleMissionComplete);
	}
}

void URANDCampaignDirector::SeedStartingLife()
{
	if (bSeeded) return;
	bSeeded = true;
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player) return;
	if (Player->GetEconomyComponent()->GetBalance() <= 0.0f)
	{
		Player->GetEconomyComponent()->AddFunds(125000.0f, TEXT("Operating capital, Venter Consulting & Procurement"));
		Inherit(false);
	}
	if (Player->GetBusinessManager()->GetBusinesses().Num() == 0)
	{
		Open(Player, TEXT("Venter Consulting & Procurement"), ERANDBusinessType::Legitimate, 850.0f, 0.0f);
	}
	Player->GetInventoryComponent()->AddItem(ERANDItem::TenderDossier);
}

void URANDCampaignDirector::Inherit(bool bTellHim)
{
	if (ARANDCharacter* Player = ARANDCharacter::Get(this)) Player->GetEconomyComponent()->AddFunds(Inheritance, TEXT("Estate late J.A. Venter"));
	if (bTellHim) Send(this, TEXT("Advocate Naidoo"), ARANDProperty::IsHis(this, TEXT("Highveld House"))
		? TEXT("Your oupa's estate has paid out. R400,000, and every cent of it clean. Do something with it he would have hated.")
		: TEXT("Your oupa's estate has paid out. R400,000, and every cent of it clean. Highveld House is still for sale: R350,000, south end of Loveday Street. He would have hated it. Buy it."));
}

float URANDCampaignDirector::Earned(const ARANDCharacter* Player)
{
	if (!Player) return 0.0f;
	float House = 0.0f;
	for (TActorIterator<ARANDProperty> It(Player->GetWorld()); It; ++It) if (It->bIsOwned && It->PropertyName == TEXT("Highveld House")) House = It->PurchasePrice;
	return FMath::Max(0.0f, Player->GetEconomyComponent()->GetBalance() + House - Inheritance);
}

void URANDCampaignDirector::EnsureConsultationExists()
{
	if (UGameplayStatics::GetActorOfClass(this, ARANDMission_Consultation::StaticClass())) return;
	if (const ARANDCharacter* Player = ARANDCharacter::Get(this))
	{
		GetWorld()->SpawnActor<ARANDMission_Consultation>(Player->GetActorLocation() + FVector(1200, 0, 0), FRotator::ZeroRotator);
	}
}

void URANDCampaignDirector::BindPhone()
{
	if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this))
	{
		Phone->OnMessageOptionSelected.AddUniqueDynamic(this, &URANDCampaignDirector::HandlePhoneOption);
	}
	else GetWorld()->GetTimerManager().SetTimer(MessageTimer, this, &URANDCampaignDirector::BindPhone, 0.5f, false);
}

bool URANDCampaignDirector::ResumeMission(FName MissionID)
{
	if (MissionID == Mission2ID) StartMission2();
	else if (MissionID == Mission3ID) StartMission3();
	else if (MissionID == Mission4ID) StartMission4();
	else if (MissionID == Mission5ID) StartMission5();
	else if (MissionID == Mission6ID) StartMission6();
	else if (MissionID == Mission7ID) StartMission7();
	else if (MissionID == Mission8ID) StartMission8();
	else return false;
	return true;
}

void URANDCampaignDirector::HandleMissionComplete(FName MissionID)
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	URANDMissionSteps* Steps = URANDMissionSteps::Get(this);
	if (!Player || !Steps) return;
	URANDReputationComponent* Rep = Player->GetReputationComponent();
	const URANDSARSComponent* SARS = URANDSARSComponent::Get(this);
	auto Earn = [&](float Amount, const TCHAR* Source)
	{
		const float Paid = SARS ? SARS->Adjust(Amount) : Amount;
		Player->GetEconomyComponent()->AddFunds(Paid, Source);
		if (Player->bAcceptedBribe) Player->GetCareerComponent()->Record(Source, Paid);
	};

	if (MissionID == ARANDMission_Consultation::MissionID)
	{
		Rep->AddStanding(ERANDContact::Thandi, Player->bAcceptedBribe ? 20.0f : 5.0f);
		Steps->Then(Mission2ID);
	}
	else if (MissionID == Mission2ID)
	{
		if (Player->bAcceptedBribe) Earn(460000.0f, TEXT("Tender: Tshwane clinic upgrade"));
		else Earn(88000.0f, TEXT("Facilitation fee: Tshwane roads"));
		Rep->AddStanding(Player->bAcceptedBribe ? ERANDContact::Thandi : ERANDContact::Sipho, 8.0f);
		Later(TEXT("Three weeks later"), TEXT("The municipality pays on day nineteen. Nobody can remember that happening before."), 21, 9, Mission3ID);
	}
	else if (MissionID == Mission3ID) Later(TEXT("Sunday"), TEXT("Even the taxis drive slower."), 3, 13, Mission4ID);
	else if (MissionID == Mission4ID)
	{
		Rep->AddStanding(ERANDContact::Sipho, 28.0f);
		Later(TEXT("Tuesday"), TEXT("Somebody at the DPCI has learnt to spell your name."), 2, 8, Mission5ID);
	}
	else if (MissionID == Mission5ID) FinishAct1();
	else if (MissionID == Mission6ID) Later(TEXT("Winter"), TEXT("Four months. The office gets a fern and a receptionist."), 120, 14, Mission7ID);
	else if (MissionID == Mission7ID)
	{
		{
			// Second in the box, or helped along: a quarter goes to whoever had to stir the pile.
			const bool bLess = Steps->WasLate() || Player->GetCareerComponent()->Knows(TEXT("BoxSecond"));
			Earn((Player->bAcceptedBribe ? 520000.0f : 140000.0f) * (bLess ? 0.75f : 1.0f), bLess ? TEXT("Municipal fleet, less a quarter for the late stamp") : TEXT("Municipal fleet facilitation"));
		}
		if (Player->bAcceptedBribe)
		{
			Hawks(Player, 14.0f);
			Player->GetCareerComponent()->AddDirt(1);
		}
		Rep->AddStanding(ERANDContact::Thandi, 12.0f);
		Later(TEXT("Six weeks later"), TEXT("Pretoria starts asking for paper."), 42, 10, Mission8ID);
	}
	else if (MissionID == Mission8ID)
	{
		if (bFoughtDocket) Hawks(Player, 22.0f);
		bFoughtDocket = false;
		FinishAct2();
	}
}

// --- Act 1 ------------------------------------------------------------------

void URANDCampaignDirector::StartMission2()
{
	// Thandi is done at the desk. If he took the money she is not done with him, and the first step picks her up where she stands.
	if (ARANDMission_Consultation* First = Cast<ARANDMission_Consultation>(
		UGameplayStatics::GetActorOfClass(this, ARANDMission_Consultation::StaticClass()))) First->Retire();

	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (Player && Player->bAcceptedBribe)
	{
		Player->GetCareerComponent()->SetStage(ERANDCareerStage::Player);
		Send(this, TEXT("Thandi Mokoena"), TEXT("Don't go yet. The next one is a R12m clinic upgrade. I can write the spec around your boy's plant."));
		URANDMissionSteps::Get(this)->Begin(Mission2ID, TEXT("Spec Writing"), {
			FRANDStep::TalkTo(TEXT("Talk to Thandi again, outside the office"), TEXT("Thandi Mokoena"), TEXT("Place_Office"),
				TEXT("Page nine. It asks for a crusher that only one yard in Gauteng owns.|But the chairman of my committee read page nine to somebody last week, before I had finished typing it. He drives a grey SUV and he leaves at half past, every day.|Stay behind him. I want to know whose gate he turns in at. And don't text this number from your real SIM.")) });
		for (const FRANDStep& Next : RANDSetPieces::Tail(this, 1)) URANDMissionSteps::Get(this)->Append(Next);
		URANDMissionSteps::Get(this)->Append(FRANDStep::Go(TEXT("Take the draft spec to the depot in City Deep"), TEXT("Place_CityDeep")));
	}
	else
	{
		Send(this, TEXT("Sipho Dlamini"), TEXT("There's another road package in Tshwane. Same 8%. No funny business. I'm one block up, outside the advocates."));
		URANDMissionSteps::Get(this)->Begin(Mission2ID, TEXT("Clean Work"), {
			FRANDStep::TalkTo(TEXT("Meet Sipho outside the advocates' chambers"), TEXT("Sipho Dlamini"), TEXT("Place_Court"),
				TEXT("You said no to her. I heard. Everybody heard.|Good. Here's a file with nothing hidden in it. It wants a stamp in Fordsburg and a signature in Maboneng, on the same day, because that is how they keep honest people busy. We stay clean, we stay small.")),
			FRANDStep::Pick(TEXT("Have the file stamped in Fordsburg"), TEXT("Place_Drop1"), TEXT("Have the file stamped")),
			FRANDStep::Pick(TEXT("Have it signed in Maboneng"), TEXT("Place_Drop2"), TEXT("Have the file signed")) });
	}
}

TArray<FRANDStep> URANDCampaignDirector::FirstParcel()
{
	FRANDStep Lose = FRANDStep::Hide(TEXT("Bra Mike"), TEXT("They let you go. They kept the parcel. There's another one, same corner. Don't get caught with this one.|Leave it. I'm sending a boy who can run."));
	Lose.OnStart = [this]()
	{
		if (ARANDCharacter* Andre = ARANDCharacter::Get(this)) Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 45.0f);
		Send(this, TEXT("Bra Mike"), TEXT("Somebody phoned it in. Get off the street. They get bored."));
	};
	return { FRANDStep::Pick(TEXT("Fetch the first parcel in Maboneng"), TEXT("Place_Drop2"), TEXT("Take the parcel")), Lose };
}

void URANDCampaignDirector::StartMission3()
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (Owns(Player, Corridor)) // paid, then reloaded: they have met
	{
		if (!Player->GetCareerComponent()->Knows(TEXT("HeldTheRank")) && !Player->GetCareerComponent()->Knows(TEXT("RankOver")))
		{
			URANDMissionSteps::Get(this)->Begin(Mission3ID, TEXT("Park Station"), RANDSetPieces::HoldTheRank(this, 0));
			for (const FRANDStep& Next : FirstParcel()) URANDMissionSteps::Get(this)->Append(Next);
			return;
		}
		Send(this, TEXT("Bra Mike"), TEXT("The first parcel is still waiting. Fetch it yourself, so the boys see your face."));
		URANDMissionSteps::Get(this)->Begin(Mission3ID, TEXT("Park Station"), FirstParcel());
		return;
	}
	Send(this, TEXT("Sipho Dlamini"), TEXT("If you want things to move between Joburg and Pretoria you talk to the rank. Ask for Bra Mike."));
	TArray<FRANDStep> Steps = { FRANDStep::TalkTo(TEXT("Find Bra Mike at the Park Station rank"), TEXT("Bra Mike"), TEXT("Place_ParkStation"),
		TEXT("You're the tender man. You're standing in the road like a tourist.|Everything between here and Pretoria sits on one of my seats. I'll send you a number. Look at it properly.")),
		FRANDStep::Ask(TEXT("Answer Bra Mike on your phone  [Tab]"), [this]()
		{
			Ask(this, TEXT("Bra Mike"), TEXT("R40k and you own a route: R4,200 an hour, and something in the cubby for bad days. Or stay a consultant and walk."),
				{ Reply(TEXT("Pay R40,000 for the route"), TEXT("M3_PayRank"), 40000.0f), Reply(TEXT("Walk away"), TEXT("M3_Walk")) });
		}) };
	URANDMissionSteps::Get(this)->Begin(Mission3ID, TEXT("Park Station"), Steps);
}

void URANDCampaignDirector::StartMission4()
{
	Send(this, TEXT("Sipho Dlamini"), TEXT("Sunday. The park. We don't talk tenders at the fire, we talk who we trust. Bring wors from the rank kiosk."));
	URANDMissionSteps::Get(this)->Begin(Mission4ID, TEXT("The Braai"), {
		FRANDStep::Pick(TEXT("Pick up the wors at the rank kiosk"), TEXT("Place_Kiosk"), TEXT("Take the wors and a bag of ice")),
		FRANDStep::TalkTo(TEXT("Take it to Sipho at the braai in the park"), TEXT("Sipho Dlamini"), TEXT("Place_Braai"),
			TEXT("You brought the good wors. Sit.|My father built roads for the province. Real ones, you can still drive on them. He died owing money to people who built nothing.|So. Now they know your face. The next time somebody phones about you, one of these men will phone me first.")) });
}

void URANDCampaignDirector::StartMission5()
{
	// A clean man's file has to be on the bar too, or Naidoo is selling him protection from nothing.
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (Player && Player->GetWantedComponent()->GetRawHeat(EAgency::Hawks) < 15.0f) Player->GetWantedComponent()->SetHeat(EAgency::Hawks, 15.0f);
	Send(this, TEXT("Advocate Naidoo"), TEXT("We haven't met. Your name is on a cover sheet at the Hawks. Come to my chambers, and walk the last block."));
	URANDMissionSteps::Get(this)->Begin(Mission5ID, TEXT("Hawks at the Door"), {
		FRANDStep::TalkTo(TEXT("Meet Advocate Naidoo at chambers"), TEXT("Advocate Naidoo"), TEXT("Place_Court"),
			TEXT("Meneer Venter. A file has a number before it has evidence. Yours has a number.|I can make it slow. I can't make it go away. I'll send you what slow costs.")),
		FRANDStep::Ask(TEXT("Answer Advocate Naidoo on your phone  [Tab]"), [this]()
		{
			const ARANDCharacter* Andre = ARANDCharacter::Get(this);
			const bool bGate = Andre && Andre->GetCareerComponent()->Knows(TEXT("NaidooGate"));
			Ask(this, TEXT("Advocate Naidoo"), TEXT("The DPCI opened a file. R120k and it waits for the recess. Or burn the number and disappear for a while. Or sit tight and hope."),
				{ bGate ? Reply(TEXT("I know who visits your gate. R60,000."), TEXT("M5_Gate"), 60000.0f) : Reply(TEXT("Pay R120,000 to stall it"), TEXT("M5_Lawyer"), 120000.0f),
				  Reply(TEXT("Go dark, R25,000"), TEXT("M5_Dark"), 25000.0f), Reply(TEXT("Sit tight"), TEXT("M5_Sit")) });
		}) });
}

void URANDCampaignDirector::CancelLater() { GetWorld()->GetTimerManager().ClearTimer(LaterTimer); }

void URANDCampaignDirector::Later(const FString& Title, const FString& Detail, int32 Days, int32 Hour, FName Next)
{
	if (URANDMissionManager* Missions = URANDMissionManager::Get(this)) Missions->SetPending(Next); // a save in between knows where the story is
	GetWorld()->GetTimerManager().SetTimer(LaterTimer, FTimerDelegate::CreateWeakLambda(this, [this, Title, Detail, Days, Hour, Next]()
	{
		const ARANDCharacter* Him = ARANDCharacter::Get(this);
		URANDCinema* Film = URANDCinema::Get(this);
		// Not in the middle of something: with the police behind him, on the ground or shopping, it waits.
		const ARANDHUD* HUD = ARANDHUD::Get(this);
		if (!Him || !Film || !HUD) return;
		if (Him->GetHealthComponent()->IsDead() || Him->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) >= EHeatLevel::Wanted || HUD->BlocksActions() || (Him->GetVehicle() && Him->GetVehicle()->GetSpeedKmh() > 25.0f))
		{
			Later(Title, Detail, Days, Hour, Next);
			return;
		}
		Film->Card(Title, Detail, [this, Days, Hour]()
		{
			if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this)) Clock->SkipTo(Days, Hour);
			if (const ARANDCharacter* Andre = ARANDCharacter::Get(this)) Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 0.0f);
		}, [this, Next]() { URANDMissionSteps::Get(this)->Then(Next, 0.6f); });
	}), 4.0f, false);
}

void URANDCampaignDirector::FinishAct1()
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	URANDCareerComponent* Career = Player->GetCareerComponent();
	if (HawksHaveHim(Player))
	{
		Send(this, TEXT("Advocate Naidoo"), TEXT("They're at Marshalltown. Don't come in. The city does not belong to you."));
		Career->ResolveEnding(ERANDEnding::Destroyed);
		return;
	}
	if (Player->bAcceptedBribe && Earned(Player) >= 200000.0f)
	{
		Career->SetStage(ERANDCareerStage::Operator);
		Send(this, TEXT("Thandi Mokoena"), TEXT("The committee is ours. Next year we don't bribe them. We appoint them."));
	}
	else
	{
		Career->SetStage(ERANDCareerStage::Player);
		Send(this, TEXT("Sipho Dlamini"), Career->GetDirt() == 0
			? TEXT("You didn't take the short road. The money is smaller. You still sleep.")
			: TEXT("You're in it now, my friend. Not deep. But your shoes are wet."));
	}
	Later(TEXT("Act two"), TEXT("The warehouse"), 30, 18, Mission6ID);
}

// --- Act 2 ------------------------------------------------------------------

void URANDCampaignDirector::StartMission6()
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	Send(this, TEXT("Bra Mike"), Player && Player->GetCareerComponent()->IsDark()
		? TEXT("New number, same Mike. There's a unit in City Deep you should see with your own eyes. Come quietly.")
		: TEXT("City Deep. There's a unit you should see with your own eyes. I'm outside."));
	TArray<FRANDStep> Steps = { FRANDStep::TalkTo(TEXT("Meet Bra Mike at the unit in City Deep"), TEXT("Bra Mike"), TEXT("Place_CityDeep"),
		TEXT("Bonded store. Customs sealed it, then customs forgot it.|Before you pay for a box you look inside a box. Three of them. The old owner still has four men walking about in there, and they are not paid to ask questions.|The lights go at eight. Load shedding, on time for once. Be inside when they do.")) };
	// Loaded after he had settled the beds: they are settled.
	const URANDCareerComponent* Ledger = Player ? Player->GetCareerComponent() : nullptr;
	if (!Ledger || (!Ledger->Knows(TEXT("SoldBeds")) && !Ledger->Knows(TEXT("SentBeds")))) for (const FRANDStep& Next : RANDSetPieces::StockTake(this, 1)) Steps.Add(Next);
	if (!Owns(Player, Yard))
	{
		Steps.Add(FRANDStep::Ask(TEXT("Decide on the warehouse on your phone  [Tab]"), [this]()
		{
			Ask(this, TEXT("Bra Mike"), TEXT("R200k. R9,800 an hour, and the Hawks will smell it. You own the boxes that leave Pretoria. Or stay a passenger."),
				{ Reply(TEXT("Buy the warehouse, R200,000"), TEXT("M6_Buy"), 200000.0f), Reply(TEXT("Stay a passenger"), TEXT("M6_Skip")) });
		}));
	}
	URANDMissionSteps::Get(this)->Begin(Mission6ID, TEXT("City Deep"), Steps);
}

void URANDCampaignDirector::StartMission7()
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	const bool bGrey = Player && Player->bAcceptedBribe;
	Send(this, TEXT("Thandi Mokoena"), bGrey
		? TEXT("Tshwane is replacing eighty bakkies. I can write the engine spec around one supplier. Come.")
		: TEXT("Tshwane is replacing eighty bakkies. An honest bid needs an honest facilitator. I laughed too. Come."));
	URANDMissionSteps::Get(this)->Begin(Mission7ID, TEXT("Municipal Fleet"), {
		FRANDStep::TalkTo(TEXT("Talk to Thandi about the fleet tender"), TEXT("Thandi Mokoena"), TEXT("Place_Office"), bGrey
			? TEXT("The fleet is yours if the paper looks boring. Boring is expensive.|Yours is missing two pages. A tax clearance, that's Braamfontein. A certified copy, that's Fordsburg. Then the box, round the corner from here, and the box closes at four.|The orange bakkie that just left is the other bidder. He is missing the same two pages.")
			: TEXT("Your bid is honest and it is two pages short, which is how we lose the honest ones.|Tax clearance, Braamfontein. Certified copy, Fordsburg. Then the box, round the corner from here. It closes at four.|The orange bakkie that just left is the other bidder. He is short the same two pages. Run, Meneer Venter.")) });
	for (const FRANDStep& Next : RANDSetPieces::BoxCloses(this, 1)) URANDMissionSteps::Get(this)->Append(Next);
}

void URANDCampaignDirector::StartMission8()
{
	bFoughtDocket = false;
	Send(this, TEXT("Advocate Naidoo"), TEXT("Pretoria wants a preservation order. Chambers. Now, please."));
	URANDMissionSteps::Get(this)->Begin(Mission8ID, TEXT("The Docket"), {
		FRANDStep::TalkTo(TEXT("Meet Advocate Naidoo at chambers"), TEXT("Advocate Naidoo"), TEXT("Place_Court"),
			TEXT("If they get the order they freeze everything with your name near it. The cars. The rent. The coffee machine.|There is a price for the docket to miss the roll. And there is the other way, which is to fight. I'll put it in writing, because I'm a fool.")),
		FRANDStep::Ask(TEXT("Answer Advocate Naidoo on your phone  [Tab]"), [this]()
		{
			// Fighting puts 22 on the Hawks' bar once it is over. If that is the end of him, he should hear it first.
			const ARANDCharacter* Andre = ARANDCharacter::Get(this);
			const bool bFatal = Andre && Andre->GetWantedComponent()->GetRawHeat(EAgency::Hawks) + 22.0f >= 73.0f;
			Ask(this, TEXT("Advocate Naidoo"), bFatal
				? TEXT("R250k buys time. Or we fight it, and you fetch the blue file before they seal it. But your file is thick. If we fight today they take you with it. Go dark first (F6), then answer me.")
				: TEXT("R250k buys time. Or we fight it, and you fetch the blue file before they seal it."),
				{ Reply(TEXT("Pay R250,000 to bury it"), TEXT("M8_Pay"), 250000.0f), Reply(TEXT("Fight it"), TEXT("M8_Fight")) });
		}) });
}

void URANDCampaignDirector::FinishAct2()
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (HawksHaveHim(Player))
	{
		Send(this, TEXT("Advocate Naidoo"), Owns(Player, Yard) ? TEXT("Preservation order granted. The warehouse is a crime scene.")
			: TEXT("Preservation order granted. They froze everything with your name near it. Don't go home."));
		Player->GetCareerComponent()->ResolveEnding(ERANDEnding::Destroyed);
		return;
	}
	if (Owns(Player, Yard))
	{
		Player->GetCareerComponent()->SetStage(ERANDCareerStage::Untouchable);
		Send(this, TEXT("Thandi Mokoena"), TEXT("You don't bid anymore. You decide who bids."));
	}
	else Send(this, TEXT("Sipho Dlamini"), TEXT("Still standing. Still small enough to leave. That's not nothing."));
	Later(TEXT("Act three"), TEXT("The view from the top"), 60, 17, URANDAct3Director::Mission9ID);
}

// --- Answers ----------------------------------------------------------------

void URANDCampaignDirector::HandlePhoneOption(FName ActionId)
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	URANDMissionSteps* Steps = URANDMissionSteps::Get(this);
	if (!Player || !Steps) return;
	URANDCareerComponent* Career = Player->GetCareerComponent();

	if (ActionId == TEXT("M3_PayRank") && Pay(Player, 40000.0f, TEXT("Park Station, rank seat")))
	{
		Open(Player, Corridor, ERANDBusinessType::Grey, 4200.0f, 1.5f);
		Player->GetCombatComponent()->Give(ERANDGun::Pistol);
		Player->GetInventoryComponent()->AddItem(ERANDItem::Sidearm);
		Player->GetInventoryComponent()->AddItem(ERANDItem::BurnerPhone);
		Player->GetReputationComponent()->AddStanding(ERANDContact::RankMarshal, 40.0f);
		Player->GetWantedComponent()->AddHeat(EAgency::Rivals, 12.0f);
		Career->AddDirt(1);
		Send(this, TEXT("Bra Mike"), TEXT("You're on the board. There's a piece in the cubby if the corridor gets ugly. It gets ugly today: Highveld Long Distance heard I sold a seat, and they want the whole bench."));
		const int32 First = Steps->GetCurrent() + 1;
		for (const FRANDStep& Next : RANDSetPieces::HoldTheRank(this, First)) Steps->Append(Next);
		for (const FRANDStep& Next : FirstParcel()) Steps->Append(Next);
		Steps->Answered(Mission3ID);
	}
	else if (ActionId == TEXT("M3_Walk"))
	{
		Send(this, TEXT("Bra Mike"), TEXT("Wise. Or small. We'll see which."));
		Steps->Answered(Mission3ID);
	}
	else if (ActionId == TEXT("M5_Lawyer") && Pay(Player, 120000.0f, TEXT("Advocate Naidoo, stall the NPA")))
	{
		Hawks(Player, -35.0f);
		Career->AddDirt(1);
		Player->GetReputationComponent()->AddStanding(ERANDContact::Lawyer, 25.0f);
		Send(this, TEXT("Advocate Naidoo"), TEXT("The docket will sit on a desk in Pretoria until after the recess."));
		Steps->Answered(Mission5ID);
	}
	else if (ActionId == TEXT("M5_Gate") && Pay(Player, 60000.0f, TEXT("Advocate Naidoo, stall the NPA")))
	{
		Hawks(Player, -35.0f);
		Career->AddDirt(1);
		Player->GetReputationComponent()->AddStanding(ERANDContact::Lawyer, 10.0f);
		Send(this, TEXT("Advocate Naidoo"), TEXT("A grey SUV. You have good eyes, Meneer Venter, and a bad habit of using them. Half, then. We will not speak of my gate again."));
		Steps->Answered(Mission5ID);
	}
	else if (ActionId == TEXT("M5_Dark"))
	{
		Career->GoDark(); // already dark counts too
		Steps->Answered(Mission5ID);
	}
	else if (ActionId == TEXT("M5_Sit"))
	{
		if (Player->bAcceptedBribe) Hawks(Player, 15.0f); // a clean file just stays open
		Send(this, TEXT("Advocate Naidoo"), TEXT("Then sit very still."));
		Steps->Answered(Mission5ID);
	}
	else if (ActionId == TEXT("M6_Buy") && Pay(Player, 200000.0f, TEXT("City Deep warehouse")))
	{
		Open(Player, Yard, ERANDBusinessType::Black, 9800.0f, 3.0f);
		Player->GetInventoryComponent()->AddItem(ERANDItem::WarehouseKey);
		Hawks(Player, 10.0f);
		Career->AddDirt(2);
		Send(this, TEXT("Bra Mike"), TEXT("Keys are in the lockbox. Don't keep a book."));
		Steps->Answered(Mission6ID);
	}
	else if (ActionId == TEXT("M6_SellBeds"))
	{
		Player->GetEconomyComponent()->AddFunds(90000.0f, TEXT("Clinic beds"));
		Career->Record(TEXT("Clinic beds"), 90000.0f);
		Career->AddDirt(2);
		Career->Learn(TEXT("SoldBeds"));
		Player->GetReputationComponent()->AddStanding(ERANDContact::RankMarshal, 10.0f);
		Send(this, TEXT("Bra Mike"), TEXT("He'll fetch them before the sun is up. Don't drive past the clinic for a while. It looks at you."));
		Steps->Answered(Mission6ID);
	}
	else if (ActionId == TEXT("M6_SendBeds"))
	{
		Career->Learn(TEXT("SentBeds"));
		Player->GetReputationComponent()->AddStanding(ERANDContact::Sipho, 15.0f);
		Player->GetReputationComponent()->AddStanding(ERANDContact::RankMarshal, -10.0f);
		Send(this, TEXT("Bra Mike"), TEXT("A truck for free. My mother will be proud and my accountant will cry. Fine."));
		Steps->Answered(Mission6ID);
	}
	else if (ActionId == TEXT("M6_Skip"))
	{
		Send(this, TEXT("Bra Mike"), TEXT("Passenger it is."));
		Steps->Answered(Mission6ID);
	}
	else if (ActionId == TEXT("M8_Pay") && Pay(Player, 250000.0f, TEXT("NPA preservation stall")))
	{
		Hawks(Player, -40.0f);
		Career->AddDirt(1);
		Send(this, TEXT("Advocate Naidoo"), TEXT("The order will miss the roll. For now."));
		Steps->Answered(Mission8ID);
	}
	else if (ActionId == TEXT("M8_Fight"))
	{
		bFoughtDocket = true;
		Send(this, TEXT("Advocate Naidoo"), TEXT("Then we fight it in open court, and they will use your name. The blue file is in Maboneng. The man guarding it is on a smoke break. I paid for the cigarettes."));
		Steps->Append(FRANDStep::Pick(TEXT("Get the blue file before they seal it"), TEXT("Place_Drop2"), TEXT("Take the blue file")));
		FRANDStep Lose = FRANDStep::Hide(TEXT("Advocate Naidoo"), TEXT("They put it back where you found it, with a new guard and the same habits. Go again.|Leave it. A clerk owes me a copy. I didn't want to use that favour."));
		Lose.OnStart = [this]()
		{
			if (ARANDCharacter* Andre = ARANDCharacter::Get(this)) Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 60.0f);
			Send(this, TEXT("Advocate Naidoo"), TEXT("They have your description. Off the street until they stop looking. These ones won't ask for your hands."));
		};
		Steps->Append(Lose);
		Steps->Answered(Mission8ID);
	}
}

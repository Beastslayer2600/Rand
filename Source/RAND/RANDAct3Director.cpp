// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDAct3Director.h"
#include "RANDCampaignDirector.h"
#include "RANDMissionManager.h"
#include "RANDMissionSteps.h"
#include "RANDGameMode.h"
#include "RANDSetPieces.h"
#include "RANDStory.h"
#include "Engine/World.h"
#include "TimerManager.h"

using namespace RANDStory;

const FName URANDAct3Director::Mission9ID  = TEXT("M9_Ponte");
const FName URANDAct3Director::Mission10ID = TEXT("M10_Interpol");
const FName URANDAct3Director::Mission11ID = TEXT("M11_Cabinet");

URANDAct3Director::URANDAct3Director()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URANDAct3Director::BeginPlay()
{
	Super::BeginPlay();
	if (URANDMissionManager* Missions = URANDMissionManager::Get(this))
	{
		Missions->OnMissionComplete.AddDynamic(this, &URANDAct3Director::HandleMissionComplete);
	}
	Bind();
}

void URANDAct3Director::Bind()
{
	if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this))
	{
		Phone->OnMessageOptionSelected.AddUniqueDynamic(this, &URANDAct3Director::HandlePhoneOption);
	}
	else GetWorld()->GetTimerManager().SetTimer(BindTimer, this, &URANDAct3Director::Bind, 0.5f, false);
}

void URANDAct3Director::HandleMissionComplete(FName MissionID)
{
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	URANDCampaignDirector* First = GM ? GM->GetCampaignDirector() : nullptr;
	if (MissionID == Mission9ID && First) First->Later(TEXT("Spring"), TEXT("The jacarandas come out. So does a letter from Lyon."), 45, 9, Mission10ID);
	else if (MissionID == Mission10ID) URANDMissionSteps::Get(this)->Then(Mission11ID, 6.0f);
	else if (MissionID == Mission11ID) Finish();
}

bool URANDAct3Director::ResumeMission(FName MissionID)
{
	if (MissionID == Mission9ID) StartMission9();
	else if (MissionID == Mission10ID) StartMission10();
	else if (MissionID == Mission11ID) StartMission11();
	else return false;
	return true;
}

void URANDAct3Director::StartMission9()
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	Send(this, TEXT("Unknown number"), TEXT("You should see your city from above once. The square under Ponte. My agent has an umbrella."));
	TArray<FRANDStep> Steps = { FRANDStep::TalkTo(TEXT("Meet the agent on the square below Ponte"), TEXT("The agent"), TEXT("Place_Ponte"),
		TEXT("Fifty-four floors. The middle is a hole, so they say everyone in it is living around something.|One whole floor. No name on the bell. Come up. It sells itself.")), RANDSetPieces::FromTheRoof(this) };
	if (!Owns(Player, PonteFloor))
	{
		Steps.Add(FRANDStep::Ask(TEXT("Take or refuse the Berea floor on your phone  [Tab]"), [this]()
		{
			Ask(this, TEXT("Unknown number"), TEXT("R350k for the floor. R15,000 an hour from people who don't ask for receipts."),
				{ Reply(TEXT("Buy the floor, R350,000"), TEXT("M9_Buy"), 350000.0f), Reply(TEXT("Leave Berea alone"), TEXT("M9_Skip")) });
		}));
	}
	URANDMissionSteps::Get(this)->Begin(Mission9ID, TEXT("Ponte"), Steps);
}

void URANDAct3Director::StartMission10()
{
	Send(this, TEXT("Advocate Naidoo"), TEXT("Lyon asked Pretoria for a file. A copy fell off a desk. It is lying where I can't be seen picking it up."));
	URANDMissionSteps::Get(this)->Begin(Mission10ID, TEXT("Red Notice"), {
		FRANDStep::Pick(TEXT("Collect Naidoo's envelope in Fordsburg"), TEXT("Place_Drop1"), TEXT("Take the envelope")),
		FRANDStep::TalkTo(TEXT("Bring it to Naidoo at chambers"), TEXT("Advocate Naidoo"), TEXT("Place_Court"),
			TEXT("They spelled your name right. That is how you know it's serious.|I'll send you the figure. Read the second option twice.")),
		FRANDStep::Ask(TEXT("Answer Advocate Naidoo on your phone  [Tab]"), [this]()
		{
			Ask(this, TEXT("Advocate Naidoo"), TEXT("I can lose Interpol's request for R300k. Or we let it land."),
				{ Reply(TEXT("Pay R300,000 to lose it"), TEXT("M10_Pay"), 300000.0f), Reply(TEXT("Let it land"), TEXT("M10_Land")) });
		}) });
}

void URANDAct3Director::StartMission11()
{
	bTold = false;
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	const bool bInvited = Player && (Player->GetCareerComponent()->GetDirt() >= 2 || Owns(Player, Yard));
	TArray<FRANDStep> Steps;
	if (!Player || !Player->GetCareerComponent()->Knows(TEXT("Heard"))) Steps = RANDSetPieces::Hearing(this, 0);
	Steps.Append({
		FRANDStep::TalkTo(TEXT("Meet Thandi at the office"), TEXT("Thandi Mokoena"), TEXT("Place_Office"), bInvited
			? TEXT("There is a seat on the procurement council. You don't apply. You are appointed.|Think about who you were when you walked in here the first time. Then answer me on the phone, where I can't see your face.")
			: TEXT("There was a seat on the procurement council. They asked me about you. I told them you don't owe anybody anything.|They said that's a problem. I think it's the nicest thing I've ever said in this building.")),
		FRANDStep::Ask(TEXT("Answer Thandi on your phone  [Tab]"), [this, bInvited]()
		{
			if (bInvited)
			{
				Ask(this, TEXT("Thandi Mokoena"), TEXT("The seat, Andre. Or you stay a contractor and we were never friends."),
					{ Reply(TEXT("Take the seat"), TEXT("M11_Seat")), Reply(TEXT("Walk away from the table"), TEXT("M11_Walk")) });
			}
			else
			{
				Ask(this, TEXT("Thandi Mokoena"), TEXT("So what will you do with everything you've seen?"),
					{ Reply(TEXT("Give it all to the Public Protector"), TEXT("M11_Tell")), Reply(TEXT("Go home"), TEXT("M11_Home")) });
			}
		}) });
	URANDMissionSteps::Get(this)->Begin(Mission11ID, TEXT("Cabinet"), Steps);
}

void URANDAct3Director::Finish()
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	URANDCareerComponent* Career = Player->GetCareerComponent();
	const bool bSeat = Career->GetStage() == ERANDCareerStage::TheCityIsYours;
	if (HawksHaveHim(Player))
	{
		Send(this, TEXT("Advocate Naidoo"), TEXT("Red notice. Don't use your name."));
		Career->ResolveEnding(ERANDEnding::Destroyed);
	}
	else if (bSeat && Career->GetDirt() >= 6)
	{
		Send(this, TEXT("Thandi Mokoena"), TEXT("The city is a spreadsheet. Your name is the header."));
		Career->ResolveEnding(ERANDEnding::StateCapture);
	}
	else if (bSeat)
	{
		Send(this, TEXT("Thandi Mokoena"), TEXT("They think you're one of them. You might even be. Tuesday, nine o'clock."));
		Career->ResolveEnding(ERANDEnding::InsideMan);
	}
	else if (Career->GetDirt() <= 1)
	{
		// Nobody with a dirt count this low was offered the seat.
		Send(this, TEXT("Sipho Dlamini"), bTold ? TEXT("They read your name on the radio. My mother asked if I know you. I said yes, before she finished asking.")
			: TEXT("They never offered you the building. That's how I knew you'd be fine. Come eat."));
		Career->ResolveEnding(ERANDEnding::Legitimate);
	}
	else
	{
		Send(this, TEXT("Bra Mike"), URANDCampaignDirector::Earned(Player) >= URANDCareerComponent::RichZAR
			? TEXT("Nobody leaves with a full bag. You left with a full bag. Don't come back to count it.")
			: TEXT("You left. That's all you left with. Some people don't even get that."));
		Career->ResolveEnding(ERANDEnding::RichOut);
	}
}

void URANDAct3Director::HandlePhoneOption(FName ActionId)
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	URANDMissionSteps* Steps = URANDMissionSteps::Get(this);
	if (!Player || !Steps) return;

	if (ActionId == TEXT("M9_Buy") && Pay(Player, 350000.0f, TEXT("Ponte floor")))
	{
		Open(Player, PonteFloor, ERANDBusinessType::Grey, 15000.0f, 2.0f);
		Player->GetCareerComponent()->AddDirt(1);
		Send(this, TEXT("Unknown number"), TEXT("The lift only stops if we let it."));
		Steps->Answered(Mission9ID);
	}
	else if (ActionId == TEXT("M9_Skip"))
	{
		Send(this, TEXT("Unknown number"), TEXT("Then don't look up when you drive past."));
		Steps->Answered(Mission9ID);
	}
	else if (ActionId == TEXT("M10_Pay") && Pay(Player, 300000.0f, TEXT("Interpol request")))
	{
		Hawks(Player, -25.0f);
		Player->GetCareerComponent()->AddDirt(1);
		Send(this, TEXT("Advocate Naidoo"), TEXT("Lyon will get a blank page. For a while."));
		Steps->Answered(Mission10ID);
	}
	else if (ActionId == TEXT("M10_Land"))
	{
		// Interpol wants the man it has a case against.
		Hawks(Player, Player->GetCareerComponent()->GetDirt() >= 2 ? 20.0f : 5.0f);
		Send(this, TEXT("Advocate Naidoo"), TEXT("Then we wait for the knock."));
		Steps->Answered(Mission10ID);
	}
	else if (ActionId == TEXT("M11_Seat"))
	{
		Player->GetCareerComponent()->SetStage(ERANDCareerStage::TheCityIsYours);
		Send(this, TEXT("Thandi Mokoena"), TEXT("You don't bid. You appoint. Welcome to the table."));
		Steps->Answered(Mission11ID);
	}
	else if (ActionId == TEXT("M11_Walk"))
	{
		Send(this, TEXT("Thandi Mokoena"), TEXT("Then stay hungry. The table does not wait."));
		Steps->Answered(Mission11ID);
	}
	else if (ActionId == TEXT("M11_Home"))
	{
		Send(this, TEXT("Thandi Mokoena"), TEXT("Good. One of us should."));
		Steps->Answered(Mission11ID);
	}
	else if (ActionId == TEXT("M11_Tell"))
	{
		bTold = true;
		Send(this, TEXT("Thandi Mokoena"), TEXT("Leave my name out of it. ...No. Put it in."));
		Steps->Answered(Mission11ID);
	}
}

// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDStreetLife.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDCrowd.h"
#include "RANDGameMode.h"
#include "RANDHUD.h"
#include "RANDNews.h"
#include "RANDUIStyle.h"
#include "RANDVehicle.h"
#include "TimeComponent.h"
#include "WantedComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/TextRenderComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
	constexpr double SpotNear = 8000.0, SpotGone = 11000.0, SpotSeen = 5200.0, BoardNear = 3600.0;
	constexpr int32 MostThere = 9, MostBoards = 8;

	const FRANDWares StreetWares[] = {
		{ TEXT("[E]  Five naartjies, R10"), TEXT("Sweet ones, boss."), 10.0f, 12.0f, 0.0f, 0.0f },
		{ TEXT("[E]  Cold drink and a packet of chips, R25"), TEXT("Something for the road."), 25.0f, 16.0f, 0.0f, 0.0f },
		{ TEXT("[E]  A SIM card in nobody's name, R250"), TEXT("You never bought it here."), 250.0f, 0.0f, 0.0f, 5.0f },
		{ TEXT("[E]  Cut and shave, R50"), TEXT("Now even your mother won't know you."), 50.0f, 0.0f, 12.0f, 0.0f },
		{ TEXT("[E]  Mielie off the coals, R15"), TEXT("Careful, it's hot."), 15.0f, 18.0f, 0.0f, 0.0f } };
}

ARANDSpots::ARANDSpots()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void ARANDSpots::Add(ERANDSpot Kind, FVector At, float Yaw)
{
	Kinds.Add(Kind);
	Places.Add(At);
	Yaws.Add(Yaw);
	MarkPackageDirty();
}

URANDStreetLife::URANDStreetLife()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics; // it may remove cars and people: never while the physics is using them
	PrimaryComponentTick.TickInterval = 0.5f;
}

void URANDStreetLife::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<ARANDSpots> It(GetWorld()); It; ++It) { Spots = *It; break; }
	if (!Spots)
	{
		UE_LOG(LogTemp, Warning, TEXT("URANDStreetLife: no ARANDSpots on this map, so no hawkers and no headlines."));
		return;
	}
	for (int32 i = 0; i < MostBoards; ++i)
	{
		UTextRenderComponent* Text = NewObject<UTextRenderComponent>(Spots);
		Text->SetupAttachment(Spots->GetRootComponent());
		Text->SetHorizontalAlignment(EHTA_Center);
		Text->SetVerticalAlignment(EVRTA_TextCenter);
		Text->SetWorldSize(7.2f);
		Text->SetTextRenderColor(FColor(18, 16, 16));
		Text->SetVisibility(false);
		Text->RegisterComponent();
		Words.Add(Text);
		OnBoard.Add(INDEX_NONE);
	}
}

const FRANDWares* URANDStreetLife::WaresOf(ERANDSpot Kind)
{
	const int32 Index = static_cast<int32>(Kind);
	return Index < UE_ARRAY_COUNT(StreetWares) ? &StreetWares[Index] : nullptr;
}

FString URANDStreetLife::WhyNot(ERANDSpot Kind, const ARANDCharacter& Him)
{
	const FRANDWares* Wares = WaresOf(Kind);
	if (!Wares || (Wares->StreetHeat <= 0.0f && Wares->PaperHeat <= 0.0f)) return FString();
	const UWantedComponent* Heat = Him.GetWantedComponent();
	if (Heat->GetHeatLevel(EAgency::SAPS) >= EHeatLevel::Wanted) return TEXT("Not with them on your heels.");
	if (Heat->GetRawHeat(Wares->StreetHeat > 0.0f ? EAgency::SAPS : EAgency::Hawks) <= 0.0f) return Wares->StreetHeat > 0.0f ? TEXT("Nobody has a description of you.") : TEXT("Nobody is listening to you.");
	const ARANDGameMode* GM = Him.GetWorld()->GetAuthGameMode<ARANDGameMode>();
	const URANDTimeComponent* Clock = URANDTimeComponent::Get(&Him);
	const URANDStreetLife* Life = GM ? GM->GetStreetLife() : nullptr;
	return Life && Clock && Life->BoughtOn[static_cast<int32>(Kind)] == Clock->GetCurrentDay() ? TEXT("Come back tomorrow.") : TEXT("");
}

void URANDStreetLife::Buy(ARANDCharacter_NPC& Seller, ARANDCharacter& Him)
{
	const FRANDWares* Wares = WaresOf(static_cast<ERANDSpot>(Seller.Sells));
	if (!Wares) return;
	if (const FString No = WhyNot(static_cast<ERANDSpot>(Seller.Sells), Him); !No.IsEmpty())
	{
		ARANDHUD::Say(&Seller, &Seller, No);
		return;
	}
	UHealthComponent* Health = Him.GetHealthComponent();
	UWantedComponent* Heat = Him.GetWantedComponent();
	if (Wares->Heals > 0.0f && Health->GetHealth() >= Health->GetMaxHealth())
	{
		ARANDHUD::Notify(&Seller, TEXT("You are not hungry."), RANDUI::Dim);
		return;
	}
	if (!Him.GetEconomyComponent()->DeductFunds(Wares->Price, TEXT("Street trade")))
	{
		ARANDHUD::Notify(&Seller, TEXT("Not even that much on you."), RANDUI::Bad);
		return;
	}
	const ARANDGameMode* GM = Him.GetWorld()->GetAuthGameMode<ARANDGameMode>();
	if (const URANDTimeComponent* Clock = URANDTimeComponent::Get(&Him); Clock && GM && GM->GetStreetLife()) GM->GetStreetLife()->BoughtOn[Seller.Sells] = Clock->GetCurrentDay();
	if (Wares->Heals > 0.0f) Health->Heal(Wares->Heals);
	if (Wares->StreetHeat > 0.0f) Heat->SetHeat(EAgency::SAPS, Heat->GetRawHeat(EAgency::SAPS) - Wares->StreetHeat);
	if (Wares->PaperHeat > 0.0f) Heat->SetHeat(EAgency::Hawks, Heat->GetRawHeat(EAgency::Hawks) - Wares->PaperHeat);
	URANDAudio::Play(&Seller, ERANDSound::Cash, 0.6f);
	ARANDHUD::Say(&Seller, &Seller, Wares->Thanks);
}

int32 URANDStreetLife::CountPeople() const
{
	int32 Out = 0;
	for (const auto& One : There) Out += One.Value.IsValid();
	return Out;
}

bool URANDStreetLife::FindNearest(ERANDSpot Kind, const FVector& To, FVector& OutAt, float& OutYaw) const
{
	double Best = 1.0e12;
	for (int32 i = 0; Spots && i < Spots->Kinds.Num(); ++i)
	{
		const double Away = FVector::Dist2D(Spots->Places[i], To);
		if (Spots->Kinds[i] != Kind || Away >= Best) continue;
		Best = Away;
		OutAt = Spots->Places[i];
		OutYaw = Spots->Yaws[i];
	}
	return Best < 1.0e12;
}

void URANDStreetLife::WatchPeople(const FVector& Him, bool bArrived)
{
	const URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
	const int32 Hour = Clock ? Clock->GetCurrentHour() : 12;
	const bool bTrading = Hour >= 6 && Hour < 19;

	for (auto It = There.CreateIterator(); It; ++It)
	{
		ARANDCharacter_NPC* One = It.Value().Get();
		if (!One) { It.RemoveCurrent(); continue; }
		const double Away = FVector::Dist2D(One->GetActorLocation(), Him);
		// Packed up for the night, or ran from a shot: the place is free again once nobody is looking.
		const bool bHome = (!bTrading && Spots->Kinds[It.Key()] != ERANDSpot::Guard) || FVector::Dist2D(One->GetActorLocation(), Spots->Places[It.Key()]) > 600.0;
		if (Away < SpotGone && !(bHome && !One->WasRecentlyRendered(1.0f))) continue;
		One->Destroy();
		It.RemoveCurrent();
	}

	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Look = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().Vector() : FVector::ForwardVector;
	int32 Next = INDEX_NONE;
	double Nearest = SpotNear;
	for (int32 i = 0; i < Spots->Kinds.Num(); ++i)
	{
		if (Spots->Kinds[i] == ERANDSpot::Board || There.Contains(i) || (!bTrading && Spots->Kinds[i] != ERANDSpot::Guard)) continue;
		const FVector To = Spots->Places[i] - Him;
		const double Away = To.Size2D();
		// Nobody appears out of thin air in front of him.
		if (Away >= Nearest || (!bArrived && Away < SpotSeen && (Look.GetSafeNormal2D() | To.GetSafeNormal2D()) > 0.4)) continue;
		Nearest = Away;
		Next = i;
	}
	if (Next == INDEX_NONE) return;
	if (There.Num() >= MostThere)
	{
		// Somebody a good deal further off, where he is not looking, packs up for this one.
		int32 Last = INDEX_NONE;
		double Furthest = Nearest + 1500.0;
		for (const auto& One : There)
		{
			const double Away = One.Value.IsValid() && !One.Value->WasRecentlyRendered(1.0f) ? FVector::Dist2D(One.Value->GetActorLocation(), Him) : 0.0;
			if (Away > Furthest) { Furthest = Away; Last = One.Key; }
		}
		if (Last == INDEX_NONE) return;
		There[Last]->Destroy();
		There.Remove(Last);
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARANDCharacter_NPC* One = GetWorld()->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), Spots->Places[Next] + FVector(0.0, 0.0, 96.0), FRotator(0.0f, Spots->Yaws[Next], 0.0f), Params);
	if (!One) return;
	const ERANDSpot Kind = Spots->Kinds[Next];
	const bool bWoman = Kind == ERANDSpot::Hair || Kind == ERANDSpot::Fruit ? true : Kind == ERANDSpot::Guard || Kind == ERANDSpot::Phones ? false : Next % 2 == 0;
	static const TCHAR* const Names[] = { TEXT("Mama Dikeledi"), TEXT("The sweet seller"), TEXT("Bra Phones"), TEXT("Sis Grace"), TEXT("The mielie lady"), TEXT("Somebody waiting"), TEXT("Guard") };
	One->AssignLanguageFromDistrict(URANDCrowd::DistrictOf(URANDCity::AreaAt(FVector2D(Spots->Places[Next]))));
	One->SetIdentity(Names[static_cast<int32>(Kind)], Kind == ERANDSpot::Guard ? ENPCType::Official : ENPCType::Civilian, Kind == ERANDSpot::Mielies || bWoman);
	One->bPosted = true;
	One->Sells = WaresOf(Kind) ? static_cast<int32>(Kind) : INDEX_NONE;
	There.Add(Next, One);
}

void URANDStreetLife::WatchBoards(const FVector& Him)
{
	TArray<TPair<double, int32>> Near;
	for (int32 i = 0; i < Spots->Kinds.Num(); ++i)
	{
		const double Away = Spots->Kinds[i] == ERANDSpot::Board ? FVector::Dist2D(Spots->Places[i], Him) : 1.0e9;
		if (Away < BoardNear) Near.Add({ Away, i });
	}
	Near.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	Near.SetNum(FMath::Min(Near.Num(), Words.Num()));
	// Boards that keep their words keep their component; the free ones go to the new boards.
	for (int32 w = 0; w < Words.Num(); ++w)
	{
		if (Near.ContainsByPredicate([&](const TPair<double, int32>& N) { return N.Value == OnBoard[w]; })) continue;
		OnBoard[w] = INDEX_NONE;
		Words[w]->SetVisibility(false);
	}
	for (const TPair<double, int32>& N : Near)
	{
		if (OnBoard.Contains(N.Value)) continue;
		const int32 w = OnBoard.Find(INDEX_NONE);
		if (w == INDEX_NONE) return;
		OnBoard[w] = N.Value;
		Words[w]->SetText(FText::FromString(RANDNews::Poster(this, N.Value)));
		Words[w]->SetWorldLocationAndRotation(Spots->Places[N.Value], FRotator(0.0f, Spots->Yaws[N.Value], 0.0f));
		Words[w]->SetVisibility(true);
	}
}

void URANDStreetLife::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ARANDCharacter* Andre = ARANDCharacter::Get(this);
	if (!Andre || !Spots) return;
	const FVector Him = Andre->GetVehicle() ? Andre->GetVehicle()->GetActorLocation() : Andre->GetActorLocation();
	const bool bArrived = FVector::Dist2D(Him, Was) > 6000.0;
	Was = Him;
	for (int32 i = 0; i < (bArrived ? MostThere : 1); ++i) WatchPeople(Him, bArrived);
	WatchBoards(Him);
}

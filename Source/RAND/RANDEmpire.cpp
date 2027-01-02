// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDEmpire.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDCombatComponent.h"
#include "RANDEveryday.h"
#include "RANDCareerComponent.h"
#include "RANDSaveGameManager.h"
#include "RANDGameMode.h"
#include "RANDHome.h"
#include "RANDHUD.h"
#include "RANDMissionManager.h"
#include "RANDMissionSteps.h"
#include "RANDNavigator.h"
#include "RANDNPCAIController.h"
#include "RANDPhoneWidget.h"
#include "RANDProperty.h"
#include "RANDRoads.h"
#include "RANDShopWidget.h"
#include "RANDUIStyle.h"
#include "RANDVehicle.h"
#include "RANDWaypoint.h"
#include "TimeComponent.h"
#include "WantedComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	struct FTurf { ERANDArea Area; float Income; int32 Owner, Men; };
	const FTurf Turfs[URANDEmpire::Num] = {
		{ ERANDArea::Braamfontein, 6000.0f, -1, 2 }, { ERANDArea::Marshalltown, 8000.0f, 1, 3 }, { ERANDArea::Maboneng, 7000.0f, 2, 3 },
		{ ERANDArea::Fordsburg, 7500.0f, 1, 4 }, { ERANDArea::Hillbrow, 9000.0f, 2, 5 }, { ERANDArea::CityDeep, 11000.0f, 1, 6 },
		{ ERANDArea::Parktown, 12000.0f, 3, 5 }, { ERANDArea::Centurion, 15000.0f, 3, 7 }, { ERANDArea::Sandton, 22000.0f, 3, 9 } };
	constexpr int32 Crews = 3;
	constexpr float SeeThem = 9000.0f, ForgetThem = 13000.0f, FightLeash = 9000.0f;
	/** As many as stand on a corner at once; the rest come when one falls. */
	constexpr int32 AtOnce = 5;
	const TCHAR* const Ranks[] = { TEXT("Nobody"), TEXT("Street boss"), TEXT("Big man"), TEXT("Kingpin"), TEXT("King of Egoli") };
	int32 RankFor(int32 Count) { return Count >= URANDEmpire::Num ? 4 : Count >= 6 ? 3 : Count >= 3 ? 2 : Count >= 1 ? 1 : 0; }
}

URANDEmpire::URANDEmpire()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.2f;
	PrimaryComponentTick.TickGroup = TG_PrePhysics; // people come and go in here
	Page = MakeShared<int32>(-1);
}

URANDEmpire* URANDEmpire::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ARANDGameMode* GM = World ? World->GetAuthGameMode<ARANDGameMode>() : nullptr;
	return GM ? GM->GetEmpire() : nullptr;
}

const TCHAR* URANDEmpire::CrewName(int32 Owner)
{
	static const TCHAR* const Names[] = { TEXT("Nobody"), TEXT("You"), TEXT("Highveld Long Distance"), TEXT("The Hillbrow Eleven"), TEXT("The Northern Ring") };
	return Names[FMath::Clamp(Owner + 1, 0, 4)];
}

FString URANDEmpire::NameOf(int32 Turf) { return URANDCity::AreaName(Turfs[Turf].Area); }
float URANDEmpire::IncomeOf(int32 Turf) { return Turfs[Turf].Income; }
ARANDCharacter* URANDEmpire::Him() const { return ARANDCharacter::Get(this); }

int32 URANDEmpire::Hours() const
{
	const URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
	return Clock ? Clock->GetCurrentDay() * 24 + Clock->GetCurrentHour() : 0;
}

int32 URANDEmpire::CountOf(int32 Owner) const
{
	int32 Out = 0;
	for (const int32 One : State.Owner) Out += One == Owner;
	return Out;
}

float URANDEmpire::GetDailyProfit() const
{
	float Out = 0.0f;
	for (int32 i = 0; i < State.Owner.Num(); ++i) if (State.Owner[i] == 0) Out += Turfs[i].Income - Wage * State.Men[i];
	return Out;
}

void URANDEmpire::Begin()
{
	State = FRANDEmpireState();
	for (const FTurf& One : Turfs)
	{
		State.Owner.Add(One.Owner);
		State.Men.Add(One.Men);
		State.Walls.Add(0);
	}
	State.Truce.Init(0, Crews + 1);
}

void URANDEmpire::Load(const FRANDEmpireState& In)
{
	SendThemHome();
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Foes) if (One.IsValid()) One->Destroy();
	Foes.Reset();
	Fight = EFight::None;
	FightAt = INDEX_NONE;
	ToCome = 0;
	if (In.Owner.Num() == Num && In.Men.Num() == Num && In.Walls.Num() == Num && In.Truce.Num() == Crews + 1) State = In;
	else Begin();
}

void URANDEmpire::BeginPlay()
{
	Super::BeginPlay();
	Begin();
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this)) Clock->OnHourPassed.AddDynamic(this, &URANDEmpire::HandleHourPassed);
}

void URANDEmpire::FindCorners()
{
	// The crossing nearest to the middle of each part of town, and beside it a clear piece of pavement.
	const FRANDRoads& Net = FRANDRoads::Get();
	TArray<FVector> Taken;
	for (const TCHAR* Tag : { TEXT("Place_Office"), TEXT("Place_CityDeep"), TEXT("Place_Court"), TEXT("Place_Drop1"), TEXT("Place_Drop2"), TEXT("Place_Kiosk"), TEXT("Place_Braai"), TEXT("Place_ParkStation") })
	{
		if (const AActor* Spot = URANDMissionManager::FindPlace(this, Tag)) Taken.Add(Spot->GetActorLocation());
	}
	Corners.Init(FVector::ZeroVector, Num);
	for (int32 t = 0; t < Num; ++t)
	{
		TArray<FVector2D> At;
		FVector2D Middle = FVector2D::ZeroVector;
		for (const FRANDJunction& J : Net.Junctions) if (J.Roads.Num() >= 3 && URANDCity::AreaAt(J.At) == Turfs[t].Area) { At.Add(J.At); Middle += J.At; }
		if (At.Num() == 0) continue;
		Middle /= At.Num();
		At.Sort([&Middle](const FVector2D& A, const FVector2D& B) { return FVector2D::DistSquared(A, Middle) < FVector2D::DistSquared(B, Middle); });
		for (int32 j = 0; j < At.Num() && Corners[t].IsZero(); ++j)
		{
			if (Taken.ContainsByPredicate([&](const FVector& One) { return FVector2D::Distance(FVector2D(One), At[j]) < 3500.0; })) continue;
			for (int32 k = 0; k < 48 && Corners[t].IsZero(); ++k)
			{
				const FVector2D Spot = At[j] + FVector2D(1150.0 + 220.0 * (k / 16), 0.0).GetRotated(22.5 * (k % 16) + 45.0);
				FVector2D On;
				const int32 Road = Net.Nearest(Spot, &On, nullptr, 6000.0);
				if (Road != INDEX_NONE && FVector2D::Distance(On, Spot) < Net.Roads[Road].Half + 120.0) continue;
				FHitResult Ground;
				if (!GetWorld()->LineTraceSingleByObjectType(Ground, FVector(Spot, 6000.0), FVector(Spot, -400.0), FCollisionObjectQueryParams(ECC_WorldStatic)) || Ground.ImpactPoint.Z > 60.0) continue;
				if (GetWorld()->OverlapAnyTestByObjectType(Ground.ImpactPoint + FVector(0.0, 0.0, 190.0), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(160.0f))) continue;
				Corners[t] = Ground.ImpactPoint;
			}
		}
		if (Corners[t].IsZero()) UE_LOG(LogTemp, Warning, TEXT("URANDEmpire: no corner for %s."), *NameOf(t));
	}
}

// --- The corner ------------------------------------------------------------------

void URANDEmpire::SendThemHome()
{
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Standing) if (One.IsValid()) One->Destroy();
	Standing.Reset();
	if (IsValid(Flag)) Flag->Destroy();
	Flag = nullptr;
	Near = INDEX_NONE;
}

void URANDEmpire::StandThere(int32 Turf)
{
	SendThemHome();
	Near = Turf;
	const bool bHis = State.Owner[Turf] == 0;
	static const ERANDGun Guns[] = { ERANDGun::Pistol, ERANDGun::Pistol, ERANDGun::SMG, ERANDGun::Shotgun, ERANDGun::Rifle };
	const int32 Count = FMath::Min(State.Men[Turf], AtOnce);
	for (int32 i = 0; i < Count; ++i)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		const FVector At = Corners[Turf] + FVector(FMath::FRandRange(170.0, 330.0), 0.0, 100.0).RotateAngleAxis(360.0 / Count * i + 20.0, FVector::UpVector);
		ARANDCharacter_NPC* Man = GetWorld()->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), At, (Corners[Turf] - At).Rotation(), Params);
		if (!Man) continue;
		Man->AssignLanguageFromDistrict(EDistrict::Hillbrow);
		Man->SetIdentity(bHis ? TEXT("Your man") : State.Owner[Turf] < 0 ? TEXT("Corner boy") : FString(CrewName(State.Owner[Turf])), ENPCType::Criminal, false);
		Man->Carries = Guns[i % UE_ARRAY_COUNT(Guns)];
		Man->Leash = FightLeash;
		Man->bFriend = bHis;
		if (ARANDNPCAIController* AI = Cast<ARANDNPCAIController>(Man->GetController())) AI->PatrolRadius = 240.0f;
		Standing.Add(Man);
	}
	Flag = ARANDWaypoint::PlaceAt(this, FTransform(Corners[Turf] + FVector(0.0, 0.0, 20.0)), bHis ? TEXT("Talk to your men") : FString::Printf(TEXT("Challenge them for %s"), *NameOf(Turf)), bHis ? RANDUI::Good : RANDUI::Bad);
	if (Flag) Flag->OnReached.AddWeakLambda(this, [this, Turf, bHis]()
	{
		Flag = nullptr;
		if (bHis)
		{
			*Page = Turf;
			OpenBook();
			Near = INDEX_NONE; // the flag stands there again in a moment
		}
		else Challenge(Turf);
	});
}

int32 URANDEmpire::CountFoes() const
{
	int32 Out = 0;
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Foes) Out += One.IsValid() && !One->GetHealthComponent()->IsDead();
	return Out;
}

void URANDEmpire::SpawnFoes(int32 Count, const FVector& At, float Ring, bool bHunt)
{
	static const ERANDGun Guns[] = { ERANDGun::Pistol, ERANDGun::Pistol, ERANDGun::SMG, ERANDGun::Shotgun, ERANDGun::Pistol, ERANDGun::Rifle };
	const ARANDCharacter* Andre = Him();
	for (int32 i = 0; i < Count; ++i)
	{
		FVector Spot = At;
		for (int32 Try = 0; Try < 12; ++Try)
		{
			const FVector2D Flat = URANDNavigatorComponent::OnStreet(FVector2D(At) + FVector2D(Ring, 0.0).GetRotated(FMath::FRandRange(0.0, 360.0)));
			Spot = FVector(Flat + FVector2D(FMath::FRandRange(-250.0, 250.0), FMath::FRandRange(-250.0, 250.0)), At.Z + 100.0);
			if (!Andre || FVector::Dist2D(Spot, Andre->GetActorLocation()) > 1800.0) break;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		ARANDCharacter_NPC* Man = GetWorld()->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), Spot, FRotator::ZeroRotator, Params);
		if (!Man) continue;
		Man->AssignLanguageFromDistrict(EDistrict::Hillbrow);
		Man->SetIdentity(CrewName(bHunt ? State.RaidBy : State.Owner[FightAt]), ENPCType::Criminal, false);
		Man->Carries = Guns[FMath::RandHelper(UE_ARRAY_COUNT(Guns))];
		Man->bHunter = bHunt;
		Man->HuntUntil = GetWorld()->GetTimeSeconds() + 240.0;
		Man->Leash = bHunt ? 0.0f : FightLeash;
		Man->Enrage(8.0f);
		Foes.Add(Man);
	}
}

void URANDEmpire::Challenge(int32 Turf)
{
	if (Fight != EFight::None || !State.Owner.IsValidIndex(Turf) || State.Owner[Turf] == 0) return;
	if (Near != Turf) StandThere(Turf);
	if (IsValid(Flag)) Flag->Destroy();
	Flag = nullptr;
	Fight = EFight::Taking;
	FightAt = Turf;
	Away = 0.0f;
	Foes = MoveTemp(Standing);
	Standing.Reset();
	ToCome = FMath::Max(0, State.Men[Turf] + State.Walls[Turf] - Foes.Num());
	NextWave = 0.0f;
	if (State.Owner[Turf] > 0) State.Truce[State.Owner[Turf]] = 0;
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Foes) if (One.IsValid()) { ARANDHUD::Say(this, One.Get(), TEXT("Your corner? Yours? Shoot him!")); break; }
	ARANDHUD::Banner(this, FString::Printf(TEXT("War for %s"), *NameOf(Turf)), FString::Printf(TEXT("%d of them. Nobody left standing, and it is yours."), CountFoes() + ToCome), RANDUI::Bad);
}

void URANDEmpire::TickFight(float DeltaTime)
{
	ARANDCharacter* Andre = Him();
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Andre) return;
	if (Andre->GetHealthComponent()->IsDead()) { Lost(TEXT("You went down.")); return; }
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Foes) if (One.IsValid() && !One->GetHealthComponent()->IsDead()) One->Enrage(8.0f);

	Away = FVector::Dist2D(Andre->GetActorLocation(), Corners[FightAt]) > FightLeash ? Away + DeltaTime : 0.0f;
	if (Away > 12.0f) { Lost(TEXT("You left the corner to them.")); return; }

	const int32 Up = CountFoes();
	if (ToCome > 0 && Up <= 2 && Now > NextWave)
	{
		const int32 Coming = FMath::Min(ToCome, AtOnce - Up);
		ToCome -= Coming;
		NextWave = Now + 6.0;
		SpawnFoes(Coming, Corners[FightAt], 3600.0f, Fight == EFight::Holding);
		ARANDHUD::Notify(this, FString::Printf(TEXT("%d more round the corner."), Coming), RANDUI::Bad);
		return;
	}
	// His men shoot as well: the more of them, the sooner one of the others goes down.
	if (Fight == EFight::Holding && State.Men[FightAt] > 0 && Now > NextHelp)
	{
		NextHelp = Now + FMath::Clamp(26.0f - 1.6f * State.Men[FightAt] - 2.0f * State.Walls[FightAt], 7.0f, 26.0f);
		for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Foes)
		{
			if (!One.IsValid() || One->GetHealthComponent()->IsDead() || FVector::Dist2D(One->GetActorLocation(), Corners[FightAt]) > 3000.0) continue;
			UGameplayStatics::ApplyDamage(One.Get(), 1000.0f, nullptr, nullptr, UDamageType::StaticClass());
			URANDAudio::Play(this, ERANDSound::GunSmall, Corners[FightAt]);
			break;
		}
	}
	if (ToCome == 0 && CountFoes() == 0) Won();
}

void URANDEmpire::Won()
{
	const int32 At = FightAt;
	const bool bTook = Fight == EFight::Taking;
	Fight = EFight::None;
	FightAt = INDEX_NONE;
	Foes.Reset(); // they lie where they fell
	Near = INDEX_NONE; // whoever holds it now stands there again
	if (bTook) { Take(At); return; }
	State.RaidOn = INDEX_NONE;
	const float Prize = 1500.0f * State.RaidMen;
	if (ARANDCharacter* Andre = Him()) Andre->GetEconomyComponent()->AddFunds(Prize, FString::Printf(TEXT("Held %s"), *NameOf(At)));
	ARANDHUD::Banner(this, FString::Printf(TEXT("%s holds"), *NameOf(At)), FString::Printf(TEXT("They left %s behind. Your men saw you stand there."), *ARANDHUD::Rand(Prize)), RANDUI::Gold);
}

void URANDEmpire::Lost(const TCHAR* Why)
{
	const int32 At = FightAt;
	const bool bTaking = Fight == EFight::Taking;
	const int32 Left = CountFoes() + ToCome;
	Fight = EFight::None;
	FightAt = INDEX_NONE;
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Foes) if (One.IsValid() && !One->GetHealthComponent()->IsDead()) { One->CalmDown(); One->WalkOff(); }
	Foes.Reset();
	ToCome = 0;
	SendThemHome();
	if (bTaking)
	{
		State.Men[At] = FMath::Clamp(Left, 1, FMath::Max(1, State.Men[At])); // whoever fell stays down: the next try is easier
		ARANDHUD::Banner(this, FString::Printf(TEXT("%s is still theirs"), *NameOf(At)), FString::Printf(TEXT("%s %d of them are left."), Why, State.Men[At]), RANDUI::Bad);
		return;
	}
	State.RaidMen = FMath::Max(1, Left);
	SettleRaid();
}

void URANDEmpire::Take(int32 Turf)
{
	State.Owner[Turf] = 0;
	State.Men[Turf] = 1;
	State.Walls[Turf] = FMath::Max(0, State.Walls[Turf] - 1);
	URANDAudio::Play(this, ERANDSound::Cash);
	ARANDHUD::Banner(this, FString::Printf(TEXT("%s is yours"), *NameOf(Turf)), FString::Printf(TEXT("%s a day. Hire men before somebody notices there is only one.  [J]"), *ARANDHUD::Rand(Turfs[Turf].Income)), RANDUI::Gold);
	Near = INDEX_NONE;
	CheckRank();
}

void URANDEmpire::CheckRank()
{
	const int32 Now = RankFor(CountOf(0));
	if (Now > State.Rank)
	{
		static const TCHAR* const Lines[] = { TEXT(""), TEXT("Somebody on that corner greets you by name now."), TEXT("Three parts of town. The crews are having meetings about you."),
			TEXT("Most of the city. Politicians return your calls."), TEXT("Every corner from City Deep to Centurion. There is nobody left to ask.") };
		const float Gift[] = { 0.0f, 10000.0f, 50000.0f, 200000.0f, 1000000.0f };
		if (ARANDCharacter* Andre = Him()) Andre->GetEconomyComponent()->AddFunds(Gift[Now], FString::Printf(TEXT("Respect: %s"), Ranks[Now]));
		ARANDHUD::Banner(this, Ranks[Now], Lines[Now], RANDUI::Gold);
	}
	State.Rank = FMath::Max(State.Rank, Now);
}

// --- The days ----------------------------------------------------------------------

void URANDEmpire::Text(const FString& Words) const
{
	if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this)) Phone->ReceiveMessage(TEXT("The street"), FText::FromString(Words));
}

void URANDEmpire::HandleHourPassed(int32 Day, int32 Hour)
{
	// At six, or at the first hour after it when a save was made in between.
	if (Hour >= 6 && Day > State.PaidDay)
	{
		State.PaidDay = Day;
		NewDay(Day);
	}
	if (State.RaidOn != INDEX_NONE && Fight == EFight::None && Hours() >= State.RaidAt)
	{
		const ARANDCharacter* Andre = Him();
		if (Andre && !Andre->GetHealthComponent()->IsDead() && Corners.IsValidIndex(State.RaidOn) && FVector::Dist2D(Andre->GetActorLocation(), Corners[State.RaidOn]) < FightLeash)
		{
			SendThemHome();
			Fight = EFight::Holding;
			FightAt = State.RaidOn;
			StandThere(FightAt);
			if (IsValid(Flag)) Flag->Destroy();
			Flag = nullptr;
			Away = NextWave = 0.0f;
			NextHelp = GetWorld()->GetTimeSeconds() + 15.0f;
			ToCome = State.RaidMen;
			ARANDHUD::Banner(this, FString::Printf(TEXT("They are here for %s"), *NameOf(FightAt)), FString::Printf(TEXT("%d from %s. Stay on the corner."), State.RaidMen, CrewName(State.RaidBy)), RANDUI::Bad);
		}
		else SettleRaid();
	}
}

void URANDEmpire::SettleRaid()
{
	const int32 At = State.RaidOn;
	if (At == INDEX_NONE) return;
	State.RaidOn = INDEX_NONE;
	if (State.Owner[At] != 0) return;
	const float Mine = State.Men[At] * (1.0f + 0.3f * State.Walls[At]) * FMath::FRandRange(0.8f, 1.25f), Theirs = State.RaidMen * FMath::FRandRange(0.8f, 1.25f);
	if (Mine >= Theirs)
	{
		const int32 Fell = FMath::Min(State.Men[At] - 1, FMath::RoundToInt32(State.Men[At] * 0.5f * Theirs / FMath::Max(Mine, 0.1f)));
		State.Men[At] -= FMath::Max(0, Fell);
		Text(FString::Printf(TEXT("%s came for %s. Your men held it. You lost %d, %d are left."), CrewName(State.RaidBy), *NameOf(At), FMath::Max(0, Fell), State.Men[At]));
		ARANDHUD::Notify(this, FString::Printf(TEXT("Your men held %s."), *NameOf(At)), RANDUI::Good);
		return;
	}
	State.Owner[At] = State.RaidBy;
	State.Men[At] = FMath::Max(2, FMath::RoundToInt32(State.RaidMen * (1.0f - 0.5f * Mine / FMath::Max(Theirs, 0.1f))));
	if (Near == At) SendThemHome();
	Text(FString::Printf(TEXT("%s is gone. %s has %d men on your corner."), *NameOf(At), CrewName(State.RaidBy), State.Men[At]));
	ARANDHUD::Banner(this, FString::Printf(TEXT("You lost %s"), *NameOf(At)), FString::Printf(TEXT("%s holds it now."), CrewName(State.RaidBy)), RANDUI::Bad);
}

void URANDEmpire::StartRaid(int32 Turf, int32 Crew, int32 Strength, int32 AtHour)
{
	State.RaidOn = Turf;
	State.RaidBy = Crew;
	State.RaidMen = Strength;
	State.RaidAt = AtHour;
	Text(FString::Printf(TEXT("%s is coming for %s at %02d:00, %d of them. You have %d there. Hire more [J] or be there yourself."), CrewName(Crew), *NameOf(Turf), AtHour % 24, Strength, State.Men[Turf]));
	ARANDHUD::Notify(this, FString::Printf(TEXT("%s is coming for %s at %02d:00."), CrewName(Crew), *NameOf(Turf), AtHour % 24), RANDUI::Bad);
}

void URANDEmpire::NewDay(int32 Day)
{
	ARANDCharacter* Andre = Him();
	if (!Andre) return;
	if (CountOf(0) > 0)
	{
		const float Profit = GetDailyProfit();
		if (Profit > 0.0f) Andre->GetEconomyComponent()->AddFunds(Profit, TEXT("The city, one day"));
		else if (Profit < 0.0f && !Andre->GetEconomyComponent()->DeductFunds(-Profit, TEXT("Wages")))
		{
			for (int32 i = 0; i < Num; ++i) if (State.Owner[i] == 0 && State.Men[i] > 1) --State.Men[i];
			Text(TEXT("No wages this morning. Some of the men did not come back."));
		}
		ARANDHUD::Notify(this, FString::Printf(TEXT("%d parts of town: %s after wages."), CountOf(0), *ARANDHUD::Rand(Profit)), Profit >= 0.0f ? RANDUI::Gold : RANDUI::Bad);
	}
	// They hire too, until a corner is full.
	for (int32 i = 0; i < Num; ++i)
	{
		if (State.Owner[i] > 0 && State.Men[i] < 10 && !(Fight != EFight::None && FightAt == i) && FMath::FRand() < 0.45f) ++State.Men[i];
	}
	// And they fight each other, whether he looks or not.
	if (FMath::FRand() < 0.30f)
	{
		const int32 By = FMath::RandRange(1, Crews), On = FMath::RandHelper(Num);
		if (CountOf(By) > 0 && State.Owner[On] != 0 && State.Owner[On] != By && On != Near)
		{
			const int32 Was = State.Owner[On], Strength = FMath::RandRange(3, 7);
			if (Strength > State.Men[On])
			{
				State.Owner[On] = By;
				State.Men[On] = Strength - State.Men[On] + 1;
				Text(FString::Printf(TEXT("%s took %s from %s last night."), CrewName(By), *NameOf(On), Was < 0 ? TEXT("the corner boys") : CrewName(Was)));
			}
			else State.Men[On] = FMath::Max(1, State.Men[On] - 2);
		}
	}
	// What is his they want back: more often the more he has.
	if (State.RaidOn == INDEX_NONE && CountOf(0) > 0 && FMath::FRand() < 0.25f + 0.05f * CountOf(0))
	{
		TArray<int32> Angry;
		for (int32 c = 1; c <= Crews; ++c) if (CountOf(c) > 0 && State.Truce[c] < Day) Angry.Add(c);
		int32 Weakest = INDEX_NONE;
		for (int32 i = 0; i < Num; ++i) if (State.Owner[i] == 0 && (Weakest == INDEX_NONE || State.Men[i] + 2 * State.Walls[i] < State.Men[Weakest] + 2 * State.Walls[Weakest])) Weakest = i;
		if (Angry.Num() > 0 && Weakest != INDEX_NONE)
		{
			StartRaid(Weakest, Angry[FMath::RandHelper(Angry.Num())], FMath::Clamp(FMath::RandRange(2, 4) + CountOf(0) / 2, 2, 9), Day * 24 + FMath::RandRange(12, 20));
		}
	}
}

// --- The book ------------------------------------------------------------------------

bool URANDEmpire::Hire(int32 Turf, FString& Said)
{
	ARANDCharacter* Andre = Him();
	if (!Andre || State.Owner[Turf] != 0) { Said = TEXT("That is not your corner."); return false; }
	if (State.Men[Turf] >= MostMen) { Said = TEXT("There is no room for more."); return false; }
	++State.Men[Turf];
	Said = FString::Printf(TEXT("%d men in %s."), State.Men[Turf], *NameOf(Turf));
	return true;
}

bool URANDEmpire::Fortify(int32 Turf, FString& Said)
{
	if (State.Owner[Turf] != 0 || State.Walls[Turf] >= 3) { Said = TEXT("Nothing more to be done there."); return false; }
	++State.Walls[Turf];
	Said = FString::Printf(TEXT("Steel doors and lookouts: %d of 3."), State.Walls[Turf]);
	return true;
}

bool URANDEmpire::BuyTruce(int32 Crew, FString& Said)
{
	const URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
	if (!Clock || Crew < 1 || Crew > Crews) return false;
	State.Truce[Crew] = Clock->GetCurrentDay() + 5;
	if (State.RaidOn != INDEX_NONE && State.RaidBy == Crew && Fight != EFight::Holding) State.RaidOn = INDEX_NONE;
	Said = FString::Printf(TEXT("%s will leave you alone for five days."), CrewName(Crew));
	return true;
}

void URANDEmpire::Fill(TArray<FRANDOffer>& Out)
{
	const TWeakObjectPtr<URANDEmpire> Me(this);
	const TSharedPtr<int32> Turn = Page;
	const auto Row = [&Out](const FString& Name, const FString& Detail, float Price, const FString& Blocked, TFunction<bool(FString&)> Take)
	{
		FRANDOffer& One = Out.AddDefaulted_GetRef();
		One.Name = Name;
		One.Detail = Detail;
		One.Price = Price;
		One.Blocked = Blocked;
		One.Take = MoveTemp(Take);
	};
	const auto Lead = [Me](const FVector& To, const FString& Name) { return [Me, To, Name](FString& Said)
	{
		URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(Me.Get());
		if (!Navigator) return false;
		Navigator->SetWaypoint(To, Name);
		Said = FString::Printf(TEXT("The way to %s is on your map."), *Name);
		return true;
	}; };
	if (*Page == -2)
	{
		Row(TEXT("< The whole city"), FString(), 0.0f, FString(), [Turn](FString&) { *Turn = -1; return true; });
		if (URANDEveryday* Days = URANDEveryday::Get(this)) Days->Fill(Out);
		return;
	}
	if (*Page >= 0 && *Page < Num)
	{
		const int32 t = *Page;
		const int32 Owner = State.Owner[t];
		Row(TEXT("< The whole city"), FString(), 0.0f, FString(), [Turn](FString&) { *Turn = -1; return true; });
		Row(TEXT("Show me the way >"), FString::Printf(TEXT("%s, %d men, defences %d of 3. Pays %s a day."), CrewName(Owner), State.Men[t], State.Walls[t], *ARANDHUD::Rand(Turfs[t].Income)), 0.0f, FString(), Lead(Corners.IsValidIndex(t) ? Corners[t] : FVector::ZeroVector, NameOf(t)));
		if (Owner == 0)
		{
			Row(TEXT("Hire a man"), FString::Printf(TEXT("%d there now. Each costs %s a day."), State.Men[t], *ARANDHUD::Rand(Wage)), ManPrice, State.Men[t] >= MostMen ? FString(TEXT("Full")) : FString(), [Me, t](FString& Said) { return Me.IsValid() && Me->Hire(t, Said); });
			Row(TEXT("Steel doors and lookouts"), TEXT("Every step makes your men a third harder to beat."), WallPrice(State.Walls[t]), State.Walls[t] >= 3 ? FString(TEXT("Done")) : FString(), [Me, t](FString& Said) { return Me.IsValid() && Me->Fortify(t, Said); });
		}
		else if (Owner > 0)
		{
			const URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
			const bool bQuiet = Clock && State.Truce[Owner] > Clock->GetCurrentDay();
			Row(FString::Printf(TEXT("Five days' peace with %s"), CrewName(Owner)), TEXT("They stay off your corners. Unless you start it."), TrucePrice(CountOf(0)), bQuiet ? FString(TEXT("Signed")) : FString(), [Me, Owner](FString& Said) { return Me.IsValid() && Me->BuyTruce(Owner, Said); });
		}
		return;
	}
	Row(TEXT("Services >"), TEXT("A ride, your car brought to you, petrol, insurance, fines."), 0.0f, FString(), [Turn](FString&) { *Turn = -2; return true; });
	for (int32 i = 0; i < Num; ++i)
	{
		const bool bComing = State.RaidOn == i;
		Row(NameOf(i) + TEXT(" >"), FString::Printf(TEXT("%s, %d men, %s a day%s"), CrewName(State.Owner[i]), State.Men[i], *ARANDHUD::Rand(Turfs[i].Income), bComing ? *FString::Printf(TEXT(". THEY COME AT %02d:00"), State.RaidAt % 24) : TEXT("")), 0.0f, FString(),
			[Turn, i](FString&) { *Turn = i; return true; });
	}
	if (const ARANDCharacter* Andre = Him(); Andre && Andre->GetCareerComponent()->GetEnding() != ERANDEnding::None)
	{
		Row(TEXT("Live the story again"), TEXT("From the first morning, with the new missions. Your money, cars, houses, guns and city stay yours; the rank, the depot and Ponte are still to be won. The game as it is now is kept: the title screen takes you back to it."), 0.0f, FString(), [Me](FString& Said)
		{
			ARANDHUD* HUD = ARANDHUD::Get(Me.Get());
			if (!Me.IsValid() || !HUD) return false;
			if (!HUD->Confirm(TEXT("StoryAgain"), TEXT("Once more to begin the story again."))) { Said = TEXT("Once more to begin the story again."); return false; }
			const ARANDGameMode* GM = Me->GetWorld()->GetAuthGameMode<ARANDGameMode>();
			return GM && GM->GetSaveManager()->StoryAgain(Said);
		});
	}
	for (TActorIterator<ARANDProperty> It(GetWorld()); It; ++It)
	{
		if (!It->bPlot) continue;
		Row(It->bIsOwned ? TEXT("Your own house: show me the way >") : TEXT("Build your own house: show me the way >"), It->bIsOwned ? FString(TEXT("The plans stand inside the gate, on the left. Press E there.")) : FString::Printf(TEXT("An empty plot in Parktown, %s. Buy it at the gate; the plans are inside, on the left."), *ARANDHUD::Rand(It->PurchasePrice)),
			0.0f, FString(), Lead(It->GetDoor(), TEXT("your plot")));
	}
}

void URANDEmpire::OpenBook()
{
	const ARANDCharacter* Andre = Him();
	if (!Andre || Andre->GetHealthComponent()->IsDead()) return;
	if (Near == INDEX_NONE || State.Owner[Near] != 0) *Page = -1;
	const float Profit = GetDailyProfit();
	URANDShopWidget::Show(this, FString::Printf(TEXT("%s: %d of %d"), Ranks[RankFor(CountOf(0))], CountOf(0), Num), CountOf(0) > 0 ? FString::Printf(TEXT("Your city pays %s a day after wages."), *ARANDHUD::Rand(Profit)) : FString(TEXT("Pick a corner, go there, challenge whoever holds it. What you take pays you every morning at six.")),
		[Me = TWeakObjectPtr<URANDEmpire>(this)](TArray<FRANDOffer>& Out) { if (Me.IsValid()) Me->Fill(Out); });
}

void URANDEmpire::AddPlaces(TArray<FRANDPlace>& Out) const
{
	for (int32 i = 0; i < Corners.Num(); ++i)
	{
		if (Corners[i].IsZero()) continue;
		FRANDPlace& P = Out.AddDefaulted_GetRef();
		P.Kind = State.Owner[i] == 0 ? ERANDPlace::Ours : ERANDPlace::Theirs;
		P.Name = State.Owner[i] == 0 ? FString::Printf(TEXT("%s (yours)"), *NameOf(i)) : FString::Printf(TEXT("%s corner"), *NameOf(i));
		P.Detail = FString::Printf(TEXT("%s, %d men. %s a day."), CrewName(State.Owner[i]), State.Men[i], *ARANDHUD::Rand(Turfs[i].Income));
		P.At = Corners[i];
	}
}

void URANDEmpire::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ARANDCharacter* Andre = Him();
	if (!Andre || GetWorld()->GetTimeSeconds() < 1.0) return;
	if (Corners.Num() == 0) FindCorners();
	if (Fight != EFight::None) { TickFight(DeltaTime); return; }

	const FVector At = Andre->GetActorLocation();
	if (Near != INDEX_NONE)
	{
		if (FVector::Dist2D(At, Corners[Near]) > ForgetThem) SendThemHome();
		else if (State.Owner[Near] != 0)
		{
			// Somebody who starts shooting has said enough.
			for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Standing)
			{
				if (One.IsValid() && (One->IsHostile() || One->GetHealthComponent()->IsDead())) { Challenge(Near); break; }
			}
		}
		return;
	}
	for (int32 i = 0; i < Corners.Num(); ++i)
	{
		if (Corners[i].IsZero() || FVector::Dist2D(At, Corners[i]) > SeeThem) continue;
		StandThere(i);
		if (State.Owner[i] != 0) ARANDHUD::Hint(this, TEXT("Empire"), TEXT("This corner belongs to somebody. Take it and it pays you every day.  [J] shows the whole city"));
		break;
	}
	if (!State.bToldPlot && GetWorld()->GetTimeSeconds() > 45.0 && !URANDHomeComponent::IsSafe(this))
	{
		const URANDMissionSteps* Steps = URANDMissionSteps::Get(this);
		for (TActorIterator<ARANDProperty> It(GetWorld()); It && !(Steps && Steps->IsUrgent()); ++It)
		{
			if (!It->bPlot || It->bIsOwned || !Andre->GetEconomyComponent()->CanAfford(It->PurchasePrice)) continue;
			State.bToldPlot = true;
			Text(FString::Printf(TEXT("There is an empty plot in Parktown for %s, and you can pay for it. Build what you like on it. Press J and choose 'Build your own house' for the way."), *ARANDHUD::Rand(It->PurchasePrice)));
			break;
		}
	}
}

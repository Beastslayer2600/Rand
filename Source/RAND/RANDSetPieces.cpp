// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDSetPieces.h"
#include "HealthComponent.h"
#include "RANDCars.h"
#include "RANDCareerComponent.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCinema.h"
#include "RANDCombatComponent.h"
#include "RANDDriver.h"
#include "RANDGameMode.h"
#include "RANDHUD.h"
#include "RANDMissionManager.h"
#include "RANDNavigator.h"
#include "RANDReputationComponent.h"
#include "RANDStory.h"
#include "RANDUIStyle.h"
#include "RANDVehicle.h"
#include "RANDWantedResponseComponent.h"
#include "RANDWaypoint.h"
#include "RANDWeatherComponent.h"
#include "TimeComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

using namespace RANDStory;

namespace
{
	using FContext = TWeakObjectPtr<const UObject>;
	/** How often the steps ask (URANDMissionSteps). */
	constexpr float AskEvery = 0.1f;

	ARANDCharacter* HimIn(const FContext& Ctx) { return ARANDCharacter::Get(Ctx.Get()); }
	FVector BodyOfHim(const ARANDCharacter& Him) { return Him.GetVehicle() ? Him.GetVehicle()->GetActorLocation() : Him.GetActorLocation(); }

	FVector PlaceAt(const FContext& Ctx, const TCHAR* Tag)
	{
		const AActor* Spot = URANDMissionManager::FindPlace(Ctx.Get(), Tag);
		return Spot ? Spot->GetActorLocation() : FVector::ZeroVector;
	}

	FVector2D StreetAt(const FContext& Ctx, const TCHAR* Tag) { return URANDNavigatorComponent::OnStreet(FVector2D(PlaceAt(Ctx, Tag))); }

	/** Any car he can drive off in: his own if it is near, else whatever stands closest. */
	AActor* NearestCar(const FContext& Ctx)
	{
		const ARANDCharacter* Him = HimIn(Ctx);
		if (!Him) return nullptr;
		ARANDVehicle* Best = nullptr;
		double Nearest = 1.0e12;
		for (TActorIterator<ARANDVehicle> It(Him->GetWorld()); It; ++It)
		{
			if (It->IsOccupied() || It->GetEngineHealth() < 0.2f) continue;
			const double Away = FVector::Dist2D(It->GetActorLocation(), Him->GetActorLocation()) - (It->bOwned ? 6000.0 : 0.0);
			if (Away < Nearest) { Nearest = Away; Best = *It; }
		}
		return Best;
	}

	FRANDStep GetACar(const FContext& Ctx, const TCHAR* Text)
	{
		return FRANDStep::Till(Text, [Ctx]() { const ARANDCharacter* Him = HimIn(Ctx); return Him && Him->GetVehicle(); }, nullptr, [Ctx]() { return NearestCar(Ctx); },
			[Ctx]() { return FString(NearestCar(Ctx) ? TEXT("Any car will do") : TEXT("Find a car, any car")); });
	}
}

// --- The tail -----------------------------------------------------------------

TArray<FRANDStep> RANDSetPieces::Tail(const UObject* InCtx, int32 First)
{
	struct FTail
	{
		TWeakObjectPtr<URANDTrip> Trip;
		float Far = 0.0f, Close = 0.0f, Talk = 0.0f;
		int32 Said = 0;
	};
	const FContext Ctx = InCtx;
	const TSharedRef<FTail> T = MakeShared<FTail>();
	const FVector Kerb(-1900.0, -3930.0, 0.0);

	TArray<FRANDStep> Out;
	Out.Add(GetACar(Ctx, TEXT("Get behind the wheel")));
	Out.Add(FRANDStep::Till(TEXT("Wait in the car outside the municipal office"),
		[Ctx, Kerb]() { const ARANDCharacter* Him = HimIn(Ctx); return Him && Him->GetVehicle() && FVector::Dist2D(BodyOfHim(*Him), Kerb) < 6000.0 && Him->GetVehicle()->GetSpeedKmh() < 45.0f; }, nullptr,
		[Ctx]() -> AActor* { return URANDMissionManager::FindPlace(Ctx.Get(), TEXT("Place_Office")); },
		[Ctx]() { const ARANDCharacter* Him = HimIn(Ctx); return FString(Him && !Him->GetVehicle() ? TEXT("In a car") : TEXT("")); }));

	FRANDStep Follow = FRANDStep::Till(TEXT("Follow the grey SUV. Don't let him see you."),
		[T]() { return T->Trip.IsValid() && T->Trip->IsThere(); },
		[T, Ctx]() -> FString
		{
			const ARANDCharacter* Him = HimIn(Ctx);
			const URANDTrip* Trip = T->Trip.Get();
			if (!Him || !Trip || !Trip->GetCar()) return TEXT("He is gone.");
			if (Trip->IsBeaten()) return TEXT("He is not going anywhere interesting now.");
			const double Away = FVector::Dist2D(BodyOfHim(*Him), Trip->GetCar()->GetActorLocation());
			T->Trip->SetPace(Away > 8500.0 ? 12.0f : Away > 6500.0 ? 24.0f : 41.0f, false); // nobody hurries home to a lunch he is early for
			T->Far = Away > 17000.0 ? T->Far + AskEvery : FMath::Max(0.0f, T->Far - AskEvery * 2.0f);
			// In his mirror, that is: meeting him when he comes back the other way is nobody following him.
			const bool bBehind = ((BodyOfHim(*Him) - Trip->GetCar()->GetActorLocation()).GetSafeNormal2D() | Trip->GetCar()->GetActorForwardVector()) < -0.3;
			T->Close = Away < 1250.0 && !Trip->IsWaiting() && !Trip->IsHeld() && Trip->GetCar()->GetSpeedKmh() > 8.0f && bBehind ? T->Close + AskEvery : FMath::Max(0.0f, T->Close - AskEvery * 0.5f);
			if (T->Far > 20.0f) return TEXT("He got away. Stay closer to him.");
			if (T->Close > 4.5f) return TEXT("He saw you in his mirror. Give him room.");
			return FString();
		},
		[T]() -> AActor* { return T->Trip.IsValid() ? T->Trip->GetCar() : nullptr; },
		[T, Ctx]() -> FString
		{
			const ARANDCharacter* Him = HimIn(Ctx);
			const URANDTrip* Trip = T->Trip.Get();
			if (!Him || !Trip || !Trip->GetCar()) return FString();
			T->Talk += AskEvery;
			if (T->Said == 0 && Trip->IsWaiting())
			{
				T->Said = 1;
				Send(Ctx.Get(), TEXT("Thandi Mokoena"), TEXT("Is he at the car place? He told his wife the money is for a church roof."));
			}
			const int32 Metres = FMath::RoundToInt32(FVector::Dist2D(BodyOfHim(*Him), Trip->GetCar()->GetActorLocation()) / 100.0);
			if (T->Close > 0.8f) return FString::Printf(TEXT("%d m. Too close!"), Metres);
			if (T->Far > 0.0f) return FString::Printf(TEXT("%d m. He is getting away!"), Metres);
			return Trip->IsWaiting() ? FString::Printf(TEXT("%d m. He has stopped. Wait."), Metres) : FString::Printf(TEXT("%d m behind him"), Metres);
		});
	Follow.OnStart = [T, Ctx, Kerb]()
	{
		T->Far = T->Close = 0.0f;
		URANDMissionSteps* Steps = URANDMissionSteps::Get(Ctx.Get());
		TArray<URANDTrip::FStop> Stops;
		Stops.Add({ FVector2D(-18000.0, -1500.0), 11.0f });      // Ferreira Exotics: he pays cash
		Stops.Add({ FVector2D(-25200.0, -21800.0), 0.0f });      // and home is not where he goes next
		T->Trip = URANDTrip::Send(Ctx->GetWorld(), RANDCars::SUV, FLinearColor(0.10f, 0.105f, 0.11f), FTransform(FRotator::ZeroRotator, Kerb + FVector(3300.0, 0.0, 45.0)), Stops, 41.0f);
		if (Steps && T->Trip.IsValid()) Steps->Keep(T->Trip->GetCar());
	};
	Follow.OnDone = [Ctx]()
	{
		if (const ARANDCharacter* Him = HimIn(Ctx)) Him->GetCareerComponent()->Learn(TEXT("NaidooGate"));
		ARANDHUD::Banner(Ctx.Get(), TEXT("P. Naidoo SC"), TEXT("That is what the brass plate at the gate says. He never drove this way before the tender."), RANDUI::Gold);
	};
	Follow.RetryFrom = First; // he may be on foot by then
	Out.Add(Follow);
	return Out;
}

// --- The rank -------------------------------------------------------------------

TArray<FRANDStep> RANDSetPieces::HoldTheRank(const UObject* InCtx, int32 First)
{
	struct FRank
	{
		int32 Wave = 0;
		float Next = 6.0f, Away = 0.0f;
		bool bWon = false;
		TArray<TWeakObjectPtr<ARANDCharacter_NPC>> Men;
	};
	const FContext Ctx = InCtx;
	const TSharedRef<FRank> R = MakeShared<FRank>();
	constexpr int32 Waves = 3;

	TArray<FRANDStep> Out;
	Out.Add(FRANDStep::Go(TEXT("Get to the rank before they do"), TEXT("Place_ParkStation")));
	const TSharedRef<int32> Tries = MakeShared<int32>(0); // every time they get him, fewer of them come back
	FRANDStep Stand = FRANDStep::Till(TEXT("Hold the rank"),
		[R, Tries, Ctx]()
		{
			const int32 Up = URANDMissionSteps::CountStanding(R->Men);
			// Mike pays the station commander on Fridays: nobody hears a shot at the rank today.
			if (const ARANDCharacter* Him = HimIn(Ctx); Him && Him->GetWantedComponent()->GetRawHeat(EAgency::SAPS) > 36.0f) Him->GetWantedComponent()->SetHeat(EAgency::SAPS, 36.0f);
			if (Up > 0) return false;
			if (R->Wave >= Waves) { R->bWon = true; return true; }
			R->Next -= AskEvery;
			if (R->Next > 0.0f) return false;
			const ARANDGameMode* GM = Ctx->GetWorld()->GetAuthGameMode<ARANDGameMode>();
			URANDMissionSteps* Steps = URANDMissionSteps::Get(Ctx.Get());
			static const EHeatLevel Sizes[] = { EHeatLevel::Wanted, EHeatLevel::Manhunt, EHeatLevel::Burned };
			if (!GM || !Steps) return false;
			R->Men = GM->GetWantedResponse()->SendCrew(Sizes[FMath::Clamp(R->Wave + 1 - *Tries, 0, 2)], PlaceAt(Ctx, TEXT("Place_ParkStation")), 240.0f);
			for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : R->Men) Steps->Keep(One.Get());
			++R->Wave;
			R->Next = 9.0f;
			// Mike keeps them coming: every wave is a fresh start for him, not for them.
			if (ARANDCharacter* Him = HimIn(Ctx)) { Him->Kits = ARANDCharacter::MaxKits; Him->GetCombatComponent()->Restock(); }
			ARANDHUD::Banner(Ctx.Get(), FString::Printf(TEXT("Wave %d of %d"), R->Wave, Waves), R->Wave == 1 ? TEXT("Get behind something and let them come") : R->Wave == 2 ? TEXT("These ones brought more than pistols") : TEXT("The last of them"), RANDUI::Bad);
			return false;
		},
		[R, Ctx]() -> FString
		{
			const ARANDCharacter* Him = HimIn(Ctx);
			if (!Him) return FString();
			R->Away = FVector::Dist2D(BodyOfHim(*Him), PlaceAt(Ctx, TEXT("Place_ParkStation"))) > 7000.0 ? R->Away + AskEvery : 0.0f;
			return R->Away > 10.0f ? TEXT("You left the queue to them.") : FString();
		},
		[R, Ctx]() -> AActor*
		{
			const ARANDCharacter* Him = HimIn(Ctx);
			ARANDCharacter_NPC* Nearest = nullptr;
			for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : R->Men)
			{
				if (One.IsValid() && Him && !One->GetHealthComponent()->IsDead() && (!Nearest || FVector::Dist(One->GetActorLocation(), Him->GetActorLocation()) < FVector::Dist(Nearest->GetActorLocation(), Him->GetActorLocation()))) Nearest = One.Get();
			}
			return Nearest ? static_cast<AActor*>(Nearest) : URANDMissionManager::FindPlace(Ctx.Get(), TEXT("Place_ParkStation"));
		},
		[R]() -> FString
		{
			if (R->Away > 0.0f) return FString::Printf(TEXT("Back to the rank! %d"), FMath::CeilToInt32(10.0f - R->Away));
			const int32 Up = URANDMissionSteps::CountStanding(R->Men);
			if (Up > 0) return FString::Printf(TEXT("Wave %d of %d, %d left"), R->Wave, Waves, Up);
			return R->Wave == 0 ? TEXT("They are coming") : R->Wave < Waves ? FString::Printf(TEXT("More in %d"), FMath::Max(1, FMath::CeilToInt32(R->Next))) : FString();
		});
	Stand.OnStart = [R, Tries, Ctx]()
	{
		*R = FRank();
		++*Tries;
		if (ARANDCharacter* Him = HimIn(Ctx))
		{
			Him->Kits = ARANDCharacter::MaxKits;
			Him->GetCombatComponent()->Restock();
		}
		Send(Ctx.Get(), TEXT("Bra Mike"), TEXT("They want my queue. There are three kits under the counter, G puts one on you. Stand behind the pillars and don't let them count my seats."));
	};
	Stand.OnDone = [R, Ctx]()
	{
		const ARANDCharacter* Him = HimIn(Ctx);
		if (Him) Him->GetCareerComponent()->Learn(TEXT("RankOver")); // also when the story moved on without him
		if (Him && R->bWon)
		{
			Him->GetReputationComponent()->AddStanding(ERANDContact::RankMarshal, 15.0f);
			Him->GetCareerComponent()->Learn(TEXT("HeldTheRank"));
		}
	};
	Stand.RetryFrom = First;
	Out.Add(Stand);
	Out.Add(FRANDStep::Meet(TEXT("Find Bra Mike"), TEXT("Bra Mike"), TEXT("Place_ParkStation"),
		{ { TEXT(""), TEXT("Look at this place. Forty years of paint and they had to hit the one wall I just did."), {} },
		  { TEXT(""), TEXT("Somebody opened the back gate for them. Somebody with a key. You were standing here. Who was it?"),
			{ { TEXT("Your own queue marshal. I saw his phone light up."), 2, TEXT("Marshal_Tell") }, { TEXT("I was busy not getting shot, Mike."), 3, TEXT("Marshal_Keep") } } },
		  { TEXT(""), TEXT("Lucky. Eleven years. ...Go fetch the first parcel. I need to go and have a short conversation."), { { TEXT("I'm sorry, Mike."), INDEX_NONE, NAME_None } } },
		  { TEXT(""), TEXT("Hm. You saw something. You'll tell me when it suits you. That's how I know you belong here."), { { TEXT("Where's this parcel?"), INDEX_NONE, NAME_None } } } },
		[Ctx](FName Id)
		{
			const ARANDCharacter* Him = HimIn(Ctx);
			if (!Him) return;
			Him->GetCareerComponent()->Learn(Id);
			Him->GetReputationComponent()->AddStanding(ERANDContact::RankMarshal, Id == TEXT("Marshal_Tell") ? 25.0f : 0.0f);
			if (Id == TEXT("Marshal_Keep")) Send(Ctx.Get(), TEXT("Unknown number"), TEXT("You saw me and you said nothing. I have two children. When the other rank moves, you hear it from me first. L."));
		}));
	return Out;
}

// --- The depot ------------------------------------------------------------------

TArray<FRANDStep> RANDSetPieces::StockTake(const UObject* InCtx, int32 First)
{
	struct FDepot
	{
		int32 Open = 0;
		float Notice = 0.0f, Fresh = 0.0f;
		bool bAlarm = false, bLit = false;
		TArray<TWeakObjectPtr<ARANDCharacter_NPC>> Men;
		TArray<TWeakObjectPtr<ARANDWaypoint>> Doors;
	};
	const FContext Ctx = InCtx;
	const TSharedRef<FDepot> D = MakeShared<FDepot>();

	TArray<FRANDStep> Out;
	Out.Add(FRANDStep::Go(TEXT("Go in by the north gate of the depot"), TEXT("Place_CityDeep")));
	FRANDStep Look = FRANDStep::Till(TEXT("Open three containers. Quietly."),
		[D, Ctx]()
		{
			ARANDCharacter* Him = HimIn(Ctx);
			if (!Him) return false;
			// Do they see him? In the dark not far, and only what is in front of them. Running carries.
			const bool bRuns = Him->GetVelocity().Size2D() > 350.0;
			const double See = D->bLit ? 2300.0 : 1250.0, Hear = Him->GetVehicle() ? 2600.0 : bRuns ? 750.0 : 260.0;
			float Worst = 0.0f;
			for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : D->Men)
			{
				if (D->bAlarm || !One.IsValid() || One->GetHealthComponent()->IsDead()) continue;
				const FVector To = BodyOfHim(*Him) - One->GetActorLocation();
				const double Away = To.Size2D();
				FCollisionQueryParams Params(SCENE_QUERY_STAT(GuardSees), false, One.Get());
				Params.AddIgnoredActor(Him);
				const bool bSees = Away < See && (To.GetSafeNormal2D() | One->GetActorForwardVector()) > 0.35 && !Him->GetWorld()->LineTraceTestByObjectType(One->GetPawnViewLocation(), Him->GetActorLocation() + FVector(0.0, 0.0, 40.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
				if (bSees) Worst = FMath::Max(Worst, static_cast<float>(1.0 - Away / See) * 1.6f + 0.35f);
				else if (Away < Hear) Worst = FMath::Max(Worst, 0.7f);
				if (One->IsHostile()) Worst = 100.0f; // he has been shot at: no need to look
			}
			D->Notice = FMath::Clamp(D->Notice + (Worst > 0.0f ? Worst * AskEvery : -0.25f * AskEvery), 0.0f, 1.0f);
			if (D->Notice >= 1.0f && !D->bAlarm)
			{
				D->bAlarm = true;
				bool bSaid = false;
				for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : D->Men)
				{
					if (!One.IsValid() || One->GetHealthComponent()->IsDead()) continue;
					if (!bSaid) ARANDHUD::Say(Him, One.Get(), TEXT("Hey! Who's there? HEY!"));
					bSaid = true;
				}
			}
			if (D->bAlarm)
			{
				D->Fresh -= AskEvery;
				if (D->Fresh <= 0.0f)
				{
					D->Fresh = 6.0f;
					for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : D->Men) if (One.IsValid()) One->Enrage(8.0f);
				}
			}
			if (D->Open == 2 && !D->bLit)
			{
				// Of all the evenings to keep a promise.
				D->bLit = true;
				const ARANDGameMode* GM = Him->GetWorld()->GetAuthGameMode<ARANDGameMode>();
				GM->GetWeatherComponent()->HoldPower(1);
				Send(Ctx.Get(), TEXT("City Power"), TEXT("Load shedding is suspended until further notice. Enjoy your evening."));
			}
			return D->Open >= 3;
		}, nullptr,
		[D, Ctx]() -> AActor*
		{
			const ARANDCharacter* Him = HimIn(Ctx);
			ARANDWaypoint* Best = nullptr;
			for (const TWeakObjectPtr<ARANDWaypoint>& One : D->Doors)
			{
				if (One.IsValid() && !One->IsHidden() && Him && (!Best || FVector::Dist(One->GetActorLocation(), Him->GetActorLocation()) < FVector::Dist(Best->GetActorLocation(), Him->GetActorLocation()))) Best = One.Get();
			}
			return Best;
		},
		[D]() -> FString
		{
			return FString::Printf(TEXT("%d of 3 open. %s"), D->Open, D->bAlarm ? TEXT("They know you are here.") : D->Notice > 0.35f ? TEXT("Somebody is looking your way!") : D->bLit ? TEXT("The lights are on.") : TEXT("Nobody has seen you. Walk, don't run."));
		});
	Look.OnStart = [D, Ctx]()
	{
		*D = FDepot();
		URANDMissionSteps* Steps = URANDMissionSteps::Get(Ctx.Get());
		const ARANDGameMode* GM = Ctx->GetWorld()->GetAuthGameMode<ARANDGameMode>();
		if (!Steps || !GM) return;
		GM->GetWeatherComponent()->HoldPower(0);
		static const ERANDGun Guns[] = { ERANDGun::Pistol, ERANDGun::Shotgun, ERANDGun::Pistol, ERANDGun::SMG };
		static const FVector Posts[] = { FVector(-27000.0, 29095.0, 0.0), FVector(-25600.0, 30415.0, 0.0), FVector(-31300.0, 30415.0, 0.0), FVector(-22600.0, 31735.0, 0.0) };
		D->Men = Steps->PlaceCrew(FTransform::Identity, Posts, Guns, TEXT("Night watchman"), 5200.0f);
		static const FVector Doors[] = { FVector(-24900.0, 28800.0, 120.0), FVector(-29900.0, 30120.0, 120.0), FVector(-21150.0, 31440.0, 120.0) };
		for (const FVector& At : Doors)
		{
			ARANDWaypoint* Door = ARANDWaypoint::PlaceAt(Ctx.Get(), FTransform(At), TEXT("Break the seal and look"), RANDUI::Gold);
			if (!Door) continue;
			Steps->Keep(Door);
			D->Doors.Add(Door);
			Door->OnReached.AddWeakLambda(Door, [D, Ctx]()
			{
				++D->Open;
				static const TCHAR* const Inside[] = { TEXT("Tyres. All of them flat."), TEXT("Eleven hundred school desks, invoiced twice."), TEXT("Hospital beds. Fridges. All of it still in plastic, with your tender number on the side.") };
				ARANDHUD::Notify(Ctx.Get(), Inside[FMath::Clamp(D->Open - 1, 0, 2)], RANDUI::Gold);
			});
		}
	};
	Look.OnDone = [Ctx]()
	{
		if (const ARANDGameMode* GM = Ctx->GetWorld()->GetAuthGameMode<ARANDGameMode>()) GM->GetWeatherComponent()->HoldPower(INDEX_NONE);
	};
	Look.RetryFrom = First;
	Out.Add(Look);
	Out.Add(FRANDStep::Ask(TEXT("Answer Bra Mike on your phone  [Tab]"), [Ctx]()
	{
		const ARANDCharacter* Him = HimIn(Ctx);
		Ask(Ctx.Get(), TEXT("Bra Mike"), Him && Him->bAcceptedBribe
			? TEXT("That's your clinic, my friend. The beds never left the depot. I know a man who pays R90,000 for the lot. Or a truck takes them to Hillbrow and somebody sleeps in one.")
			: TEXT("Beds for a clinic that was paid for and never opened. I know a man who pays R90,000 for the lot. Or a truck takes them to Hillbrow and somebody sleeps in one."),
			{ Reply(TEXT("Sell them, R90,000"), TEXT("M6_SellBeds")), Reply(TEXT("Send them to Hillbrow"), TEXT("M6_SendBeds")) });
	}));
	Out.Add(FRANDStep::Go(TEXT("Get out of the depot"), TEXT("Place_CityDeep")));
	return Out;
}

// --- The box ---------------------------------------------------------------------

TArray<FRANDStep> RANDSetPieces::BoxCloses(const UObject* InCtx, int32 First)
{
	struct FRace
	{
		TWeakObjectPtr<URANDTrip> Rival;
		bool bRammed = false;
		double NearAt = -100.0;
	};
	const FContext Ctx = InCtx;
	const TSharedRef<FRace> R = MakeShared<FRace>();
	const auto Late = [Ctx]() -> FString
	{
		const URANDMissionSteps* Steps = URANDMissionSteps::Get(Ctx.Get());
		return Steps && Steps->IsClockOut() ? TEXT("The box is closed. She can hold it open once more, from the start.") : FString();
	};
	const auto Watch = [R, Ctx]() -> FString
	{
		const URANDTrip* Rival = R->Rival.Get();
		if (!Rival) return FString();
		const double Now = Ctx->GetWorld()->GetTimeSeconds();
		const ARANDCharacter* Andre = HimIn(Ctx);
		if (Andre && Rival->GetCar() && FVector::Dist(BodyOfHim(*Andre), Rival->GetCar()->GetActorLocation()) < 900.0) R->NearAt = Now;
		if (Rival->IsBeaten())
		{
			if (!R->bRammed)
			{
				R->bRammed = true;
				// Only if he was there when it happened. Traffic takes people out too.
				const bool bHis = Now - R->NearAt < 14.0;
				if (bHis && Andre) Andre->GetCareerComponent()->AddDirt(1);
				if (bHis) Send(Ctx.Get(), TEXT("Thandi Mokoena"), TEXT("Somebody just phoned to say the other bidder had an accident. Don't tell me anything. Drive."));
			}
			return TEXT("The other bidder is out of it");
		}
		if (Rival->IsThere()) return TEXT("The other bidder is at the box");
		return FString::Printf(TEXT("The other bidder: %.0f m to go"), Rival->GetLeft());
	};

	FRANDStep Tax = FRANDStep::Pick(TEXT("Fetch the tax clearance in Braamfontein"), TEXT("Place_Revenue"), TEXT("Take the tax clearance"));
	Tax.OnStart = [R, Ctx]()
	{
		URANDMissionSteps* Steps = URANDMissionSteps::Get(Ctx.Get());
		if (!Steps) return;
		*R = FRace();
		Steps->StartClock(185.0f);
		TArray<URANDTrip::FStop> Stops;
		Stops.Add({ StreetAt(Ctx, TEXT("Place_Revenue")), 13.0f });
		Stops.Add({ StreetAt(Ctx, TEXT("Place_Drop1")), 16.0f });
		Stops.Add({ StreetAt(Ctx, TEXT("Place_TenderBox")), 0.0f });
		R->Rival = URANDTrip::Send(Ctx->GetWorld(), RANDCars::Bakkie, FLinearColor(0.60f, 0.16f, 0.0f), FTransform(FRotator(0.0f, -90.0f, 0.0f), FVector(3270.0, -1500.0, 45.0)), Stops, 47.0f, true);
		if (R->Rival.IsValid()) Steps->Keep(R->Rival->GetCar());
	};
	Tax.Failed = Late;
	Tax.Note = Watch;
	Tax.RetryFrom = First;
	FRANDStep Stamp = FRANDStep::Pick(TEXT("Have the certificate stamped in Fordsburg"), TEXT("Place_Drop1"), TEXT("Have it stamped"));
	Stamp.Failed = Late;
	Stamp.Note = Watch;
	Stamp.RetryFrom = First;
	FRANDStep Box = FRANDStep::Pick(TEXT("Put the bid in the box before it closes"), TEXT("Place_TenderBox"), TEXT("Drop the bid in the box"));
	Box.Failed = Late;
	Box.Note = Watch;
	Box.RetryFrom = First;
	Box.OnDone = [R, Ctx]()
	{
		URANDMissionSteps* Steps = URANDMissionSteps::Get(Ctx.Get());
		const float Left = Steps ? Steps->GetTimeLeft() : 0.0f;
		if (Steps) Steps->StopClock();
		const ARANDCharacter* Him = HimIn(Ctx);
		const bool bBeaten = R->Rival.IsValid() && R->Rival->IsThere();
		if (Him) Him->GetCareerComponent()->Learn(bBeaten ? TEXT("BoxSecond") : TEXT("BoxFirst"));
		ARANDHUD::Banner(Ctx.Get(), bBeaten ? TEXT("In the box") : TEXT("First in the box"), bBeaten ? TEXT("Under somebody else's envelope. Thandi will have to stir the pile.") : FString::Printf(TEXT("%d seconds before it closed"), FMath::RoundToInt32(FMath::Max(0.0f, Left))), RANDUI::Gold);
	};
	return { Tax, Stamp, Box };
}

// --- The roof ---------------------------------------------------------------------

FRANDStep RANDSetPieces::FromTheRoof(const UObject* InCtx)
{
	const FContext Ctx = InCtx;
	const TSharedRef<bool> Seen = MakeShared<bool>(false);
	FRANDStep Look = FRANDStep::Till(TEXT("Ride the lift to the top"), [Seen]() { return *Seen; });
	Look.OnStart = [Ctx, Seen]()
	{
		*Seen = false;
		URANDCinema* Film = URANDCinema::Get(Ctx.Get());
		if (!Film) { *Seen = true; return; }
		const FVector Roof(29800.0, 0.0, 18400.0);
		TArray<FRANDShot> Shots;
		Shots.Add({ FVector(23000.0, 5200.0, 900.0), Roof - FVector(0.0, 0.0, 9000.0), FVector(22600.0, 6400.0, 2600.0), Roof, 5.0f, TEXT("The agent"), TEXT("Fifty-four floors. The lift stops where I tell it to."), 70.0f });
		Shots.Add({ Roof + FVector(-3300.0, -900.0, 300.0), FVector(0.0, 0.0, 1500.0), Roof + FVector(-3300.0, 900.0, 500.0), FVector(-6000.0, -9000.0, 800.0), 7.5f, TEXT("The agent"), TEXT("There. Your office is the small light next to the big one. The rank. The depot. All of it fits behind your thumb."), 62.0f });
		Shots.Add({ Roof + FVector(-600.0, -3300.0, 500.0), FVector(2000.0, -26000.0, 600.0), Roof + FVector(600.0, -3300.0, 700.0), FVector(14000.0, -30000.0, 600.0), 7.0f, TEXT("The agent"), TEXT("That side is Parktown. They built those houses to look down on this one. Now everybody up here looks down on them."), 62.0f });
		Film->Play(MoveTemp(Shots), [Seen]() { *Seen = true; });
	};
	return Look;
}

// --- The Commission ----------------------------------------------------------------

TArray<FRANDStep> RANDSetPieces::Hearing(const UObject* InCtx, int32 First)
{
	struct FHearing
	{
		int32 Truths = 0, Lies = 0, Blanks = 0, Broken = 0;
	};
	const FContext Ctx = InCtx;
	const TSharedRef<FHearing> H = MakeShared<FHearing>();
	ARANDCharacter* Him = HimIn(Ctx);
	TArray<FRANDStep> Out;
	if (!Him) return Out;

	/** What can be asked: the words in his ledger, the question, and who has to keep quiet for a lie to hold. */
	struct FAsk { const TCHAR* Ledger; const TCHAR* Question; ERANDContact Knows; };
	static const FAsk Asks[] = {
		{ TEXT("Tender Bribe"), TEXT("Day %d. Eighty-five thousand rand reached your account. The reference reads 'Tender Bribe'. Mr Venter, who types that?"), ERANDContact::Thandi },
		{ TEXT("Tender: Tshwane clinic upgrade"), TEXT("Day %d. %s for a clinic in Hillbrow. The Commission drove past it on the way here. What did the public buy?"), ERANDContact::Thandi },
		{ TEXT("Park Station, rank seat"), TEXT("Day %d. %s for a seat at a taxi rank. You do not own a taxi. What were you sitting on?"), ERANDContact::RankMarshal },
		{ TEXT("Advocate Naidoo, stall the NPA"), TEXT("Day %d. %s, and I read from your own ledger: 'stall the NPA'. Was that legal advice?"), ERANDContact::Lawyer },
		{ TEXT("City Deep warehouse"), TEXT("Day %d. %s for a bonded store that customs had sealed. Who gave you the key?"), ERANDContact::RankMarshal },
		{ TEXT("Clinic beds"), TEXT("Day %d. %s for hospital beds that belong to the province. Do you remember the buyer's name?"), ERANDContact::RankMarshal },
		{ TEXT("NPA preservation stall"), TEXT("Day %d. %s. A preservation order misses the roll the same afternoon. A coincidence, Mr Venter?"), ERANDContact::Lawyer },
		{ TEXT("Ponte floor"), TEXT("Day %d. %s for a floor nobody is allowed to visit. What is kept there?"), ERANDContact::RankMarshal },
		{ TEXT("Interpol request"), TEXT("Day %d. %s. And Interpol's letter is a blank page. Explain the page."), ERANDContact::Lawyer } };

	TArray<FRANDSaid> Scene;
	Scene.Add({ TEXT("The Chairperson"), TEXT("State your name for the record."), { { TEXT("Andre Venter."), 1, NAME_None } } });
	TArray<const FAsk*> Put;
	for (const FAsk& One : Asks)
	{
		const FRANDEvidence* Page = Him->GetCareerComponent()->GetEvidence().FindByPredicate([&One](const FRANDEvidence& E) { return E.Source == One.Ledger; });
		if (!Page || Put.Num() >= 4) continue;
		Put.Add(&One);
		const FString Money = ARANDHUD::Rand(Page->Amount);
		const int32 Next = Scene.Num() + 1;
		const FString Index = FString::FromInt(Put.Num() - 1);
		Scene.Add({ TEXT("Evidence leader"), FString::Format(*FString(One.Question).Replace(TEXT("%d"), TEXT("{0}")).Replace(TEXT("%s"), TEXT("{1}")), { Page->Day, Money }),
			{ { TEXT("It was what it looks like. I paid it."), Next, FName(TEXT("Truth_") + Index) }, { TEXT("A consultancy fee. My books are in order."), Next, FName(TEXT("Lie_") + Index) }, { TEXT("I don't recall."), Next, FName(TEXT("Blank_") + Index) } } });
	}
	if (Put.IsEmpty())
	{
		Scene.Add({ TEXT("Evidence leader"), TEXT("Chairperson, we have been through Mr Venter's ledger twice. We found the parking tickets."), {} });
		Scene.Add({ TEXT("The Chairperson"), TEXT("Then the Commission thanks you for the shortest morning it has had. You may tell us what you saw instead, Mr Venter. Take your time."), { { TEXT("I'll start with a tender box."), INDEX_NONE, TEXT("Clean") } } });
	}
	else Scene.Add({ TEXT("The Chairperson"), TEXT("The Commission will compare that with what the others said. They were all very helpful, Mr Venter. People are, in that chair."), { { TEXT("Am I excused?"), INDEX_NONE, TEXT("Rise") } } });

	FRANDStep Sit = FRANDStep::Meet(TEXT("Answer the Commission"), TEXT("Evidence leader"), TEXT("Place_Hearing"), MoveTemp(Scene), [H, Ctx, Put](FName Id)
	{
		const ARANDCharacter* Andre = HimIn(Ctx);
		if (!Andre) return;
		FString Kind, Which;
		if (!Id.ToString().Split(TEXT("_"), &Kind, &Which)) return;
		const int32 i = FCString::Atoi(*Which);
		if (Kind == TEXT("Truth")) ++H->Truths;
		else if (Kind == TEXT("Blank")) ++H->Blanks;
		else
		{
			++H->Lies;
			// It holds if whoever knows better likes him enough to have forgotten too.
			if (Put.IsValidIndex(i) && Andre->GetReputationComponent()->GetStanding(Put[i]->Knows) < 35.0f) ++H->Broken;
		}
	});
	Sit.OnDone = [H, Ctx]()
	{
		const ARANDCharacter* Andre = HimIn(Ctx);
		if (!Andre) return;
		URANDCareerComponent* Career = Andre->GetCareerComponent();
		Hawks(Andre, H->Broken * 14.0f + FMath::Max(0, H->Blanks - 1) * 6.0f + H->Truths * 3.0f - (H->Lies - H->Broken) * 8.0f);
		Career->Learn(TEXT("Heard"));
		if (H->Truths >= 2) Career->Learn(TEXT("Testified"));
		if (H->Broken > 0) Career->Learn(TEXT("Perjured"));
		ARANDHUD::Banner(Ctx.Get(), TEXT("You may step down"), H->Broken > 1 ? TEXT("Two of your friends told it differently. It will be in the report.") : H->Broken == 1 ? TEXT("One of your friends told it differently. It will be in the report.")
			: H->Truths >= 2 ? TEXT("Nobody in the room had heard that before. You could hear them writing.") : H->Lies > 0 ? TEXT("Your friends remembered it the same way. This time.") : TEXT("The transcript has a great many pauses in it."), H->Broken > 0 ? RANDUI::Bad : RANDUI::Gold);
	};

	// Revived or arrested in the middle of it he is back in the street, and they call him again.
	Sit.Failed = [Ctx]() -> FString
	{
		const ARANDCharacter* Andre = HimIn(Ctx);
		return Andre && !Andre->GetHealthComponent()->IsDead() && !Andre->IsInHall() ? FString(TEXT("The Commission is waiting. They call your name again.")) : FString();
	};
	Sit.RetryFrom = First;

	// Behind a black card he goes from wherever he is to the witness table, and back into the street afterwards.
	const auto Move = [Ctx](const TCHAR* Tag)
	{
		ARANDCharacter* Andre = HimIn(Ctx);
		const AActor* Spot = URANDMissionManager::FindPlace(Ctx.Get(), Tag);
		if (!Andre || !Spot) return;
		if (Andre->GetVehicle()) Andre->GetVehicle()->ExitVehicle();
		Andre->TeleportTo(Spot->GetActorLocation(), Spot->GetActorRotation(), false, true);
		if (APlayerController* PC = Andre->GetWorld()->GetFirstPlayerController()) PC->SetControlRotation(FRotator(-6.0f, Spot->GetActorRotation().Yaw, 0.0f));
	};
	const TSharedRef<bool> Seated = MakeShared<bool>(false), Free = MakeShared<bool>(false);
	FRANDStep Called = FRANDStep::Till(TEXT("You have been called"), [Seated]() { return *Seated; });
	Called.OnStart = [Ctx, Move, Seated]()
	{
		URANDCinema* Film = URANDCinema::Get(Ctx.Get());
		*Seated = false;
		if (!Film) return;
		Film->Card(TEXT("The Commission of Inquiry"), TEXT("Day 212 of the hearings. Today's witness is you."), [Ctx, Move]()
		{
			if (URANDTimeComponent* Clock = URANDTimeComponent::Get(Ctx.Get())) Clock->SkipTo(14, 10);
			Move(TEXT("Place_Witness"));
			URANDMissionSteps* Steps = URANDMissionSteps::Get(Ctx.Get());
			const FVector Seat = PlaceAt(Ctx, TEXT("Place_Witness"));
			if (!Steps || Seat.IsZero()) return;
			/** The chair, and the people who came to listen. */
			static const struct { const TCHAR* Who; double X, Y; float Yaw; bool bWoman; ENPCType Kind; } Sitters[] = {
				{ TEXT("The Chairperson"), -690.0, 0.0, 0.0f, true, ENPCType::Official }, { TEXT("Registrar"), -470.0, 330.0, -20.0f, false, ENPCType::Official },
				{ TEXT("Journalist"), 330.0, -220.0, 180.0f, true, ENPCType::Civilian }, { TEXT("Journalist"), 330.0, 60.0, 180.0f, false, ENPCType::Civilian }, { TEXT("A man in a grey suit"), 480.0, 240.0, 180.0f, false, ENPCType::Civilian } };
			for (const auto& One : Sitters)
			{
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				ARANDCharacter_NPC* Body = Ctx->GetWorld()->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), Seat + FVector(One.X, One.Y, One.X < -600.0 ? 40.0 : 0.0), FRotator(0.0f, One.Yaw, 0.0f), Params);
				if (!Body) continue;
				Body->SetIdentity(One.Who, One.Kind, One.bWoman);
				Body->bPosted = true;
				Body->GetHealthComponent()->bInvulnerable = true;
				Steps->Keep(Body);
			}
		}, [Seated]() { *Seated = true; }, 4.6f);
	};
	Out.Add(Called);
	Out.Add(Sit);
	FRANDStep Leave = FRANDStep::Till(TEXT("You are excused"), [Free]() { return *Free; });
	Leave.OnStart = [Ctx, Move, Free]()
	{
		URANDCinema* Film = URANDCinema::Get(Ctx.Get());
		*Free = false;
		if (Film) Film->Card(TEXT("That afternoon"), TEXT("Nobody offers to carry your bag."), [Ctx, Move]()
		{
			if (URANDTimeComponent* Clock = URANDTimeComponent::Get(Ctx.Get())) Clock->SkipTo(0, 15);
			Move(TEXT("Place_Office"));
		}, [Free]() { *Free = true; }, 4.0f);
	};
	Out.Add(Leave);
	return Out;
}

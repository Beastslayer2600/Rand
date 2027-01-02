// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDGarage.h"
#include "RANDTune.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDHome.h"
#include "RANDHUD.h"
#include "RANDShop.h"
#include "RANDShopWidget.h"
#include "RANDVehicle.h"
#include "WantedComponent.h"
#include "EngineUtils.h"

namespace
{
	using RANDGarage::FTone;

	// The colour of a finish does not count: the paint brings its own.
	const FTone Finishes[] = { { TEXT("Gloss"), FLinearColor::White, 0.35f, 0.24f }, { TEXT("Matt"), FLinearColor::White, 0.0f, 0.72f }, { TEXT("Metallic"), FLinearColor::White, 0.75f, 0.28f }, { TEXT("Satin"), FLinearColor::White, 0.45f, 0.46f }, { TEXT("Mirror"), FLinearColor::White, 1.0f, 0.07f } };
	const FTone StripeTones[] = { { TEXT("No stripes"), FLinearColor::Black, 0.0f, 0.0f }, { TEXT("White stripes"), FLinearColor(0.72f, 0.72f, 0.70f), 0.0f, 0.3f }, { TEXT("Black stripes"), FLinearColor(0.01f, 0.01f, 0.012f), 0.0f, 0.3f }, { TEXT("Gold stripes"), FLinearColor(0.70f, 0.40f, 0.08f), 0.9f, 0.3f }, { TEXT("Red stripes"), FLinearColor(0.50f, 0.012f, 0.01f), 0.0f, 0.3f }, { TEXT("Blue stripes"), FLinearColor(0.02f, 0.10f, 0.45f), 0.0f, 0.3f } };
	const FTone RimTones[] = { { TEXT("Factory rims"), FLinearColor::Black, 0.0f, 0.0f }, { TEXT("Gold rims"), FLinearColor(0.78f, 0.45f, 0.10f), 1.0f, 0.22f }, { TEXT("Black rims"), FLinearColor(0.008f, 0.008f, 0.010f), 0.6f, 0.30f }, { TEXT("Chrome rims"), FLinearColor(0.80f, 0.80f, 0.82f), 1.0f, 0.06f }, { TEXT("White rims"), FLinearColor(0.74f, 0.74f, 0.72f), 0.0f, 0.35f }, { TEXT("Red rims"), FLinearColor(0.48f, 0.01f, 0.01f), 0.4f, 0.28f }, { TEXT("Bronze rims"), FLinearColor(0.30f, 0.14f, 0.05f), 1.0f, 0.34f } };
	const FTone GlassTones[] = { { TEXT("Factory glass"), FLinearColor(0.012f, 0.016f, 0.020f), 0.0f, 0.05f }, { TEXT("Limousine black"), FLinearColor(0.001f, 0.001f, 0.001f), 0.0f, 0.10f }, { TEXT("Gold mirror"), FLinearColor(0.62f, 0.34f, 0.06f), 1.0f, 0.06f }, { TEXT("Blue mirror"), FLinearColor(0.05f, 0.16f, 0.50f), 1.0f, 0.06f } };
	const FTone NeonTones[] = { { TEXT("No light underneath"), FLinearColor::Black, 0.0f, 0.0f }, { TEXT("Gold light underneath"), FLinearColor(1.0f, 0.55f, 0.10f), 0.0f, 0.0f }, { TEXT("Blue light underneath"), FLinearColor(0.08f, 0.25f, 1.0f), 0.0f, 0.0f }, { TEXT("Red light underneath"), FLinearColor(1.0f, 0.04f, 0.03f), 0.0f, 0.0f }, { TEXT("Green light underneath"), FLinearColor(0.08f, 1.0f, 0.18f), 0.0f, 0.0f }, { TEXT("Purple light underneath"), FLinearColor(0.55f, 0.08f, 1.0f), 0.0f, 0.0f }, { TEXT("White light underneath"), FLinearColor(0.9f, 0.95f, 1.0f), 0.0f, 0.0f } };
	// Made up, like every other name in the game.
	const TCHAR* const PlateWords[] = { TEXT(""), TEXT("EGOLI GP"), TEXT("RAND 1 GP"), TEXT("VENTER GP"), TEXT("TENDER GP"), TEXT("BAAS GP"), TEXT("LEKKER GP"), TEXT("NO ESKOM GP"), TEXT("M1 KING GP") };

	struct FSpray { const TCHAR* Name; FLinearColor Color; };
	const FSpray Sprays[] = { { TEXT("white"), FLinearColor(0.62f, 0.62f, 0.60f) }, { TEXT("black"), FLinearColor(0.012f, 0.012f, 0.016f) }, { TEXT("silver"), FLinearColor(0.34f, 0.35f, 0.36f) }, { TEXT("gunmetal"), FLinearColor(0.07f, 0.075f, 0.085f) },
		{ TEXT("red"), FLinearColor(0.42f, 0.02f, 0.015f) }, { TEXT("wine"), FLinearColor(0.12f, 0.008f, 0.018f) }, { TEXT("midnight blue"), FLinearColor(0.012f, 0.035f, 0.16f) }, { TEXT("sky blue"), FLinearColor(0.10f, 0.30f, 0.52f) }, { TEXT("teal"), FLinearColor(0.01f, 0.18f, 0.18f) },
		{ TEXT("bottle green"), FLinearColor(0.008f, 0.055f, 0.030f) }, { TEXT("lime"), FLinearColor(0.24f, 0.50f, 0.02f) }, { TEXT("yellow"), FLinearColor(0.62f, 0.44f, 0.01f) }, { TEXT("orange"), FLinearColor(0.60f, 0.16f, 0.0f) }, { TEXT("gold"), FLinearColor(0.42f, 0.27f, 0.06f) },
		{ TEXT("bronze"), FLinearColor(0.20f, 0.09f, 0.03f) }, { TEXT("jacaranda"), FLinearColor(0.20f, 0.10f, 0.42f) }, { TEXT("pink"), FLinearColor(0.60f, 0.10f, 0.24f) }, { TEXT("sand"), FLinearColor(0.40f, 0.31f, 0.18f) } };

	constexpr float EnginePrices[] = { 35000.0f, 60000.0f, 95000.0f }, TyrePrices[] = { 12000.0f, 22000.0f, 38000.0f }, BrakePrices[] = { 9000.0f, 17000.0f, 29000.0f };
	constexpr float SpringPrices[] = { 11000.0f, 19000.0f, 32000.0f }, CagePrices[] = { 16000.0f, 28000.0f, 45000.0f }, NitrousPrices[] = { 18000.0f, 30000.0f, 48000.0f };
	constexpr float SprayPrice = 4500.0f;

	template <int32 N> const FTone& Pick(const FTone (&From)[N], int32 Index) { return From[FMath::Clamp(Index, 0, N - 1)]; }

	const ARANDShop* WorkshopNear(const ARANDVehicle& Car)
	{
		for (TActorIterator<ARANDShop> It(Car.GetWorld()); It; ++It)
		{
			if (It->Kind == ERANDShopKind::Workshop && FVector::Dist2D(It->GetActorLocation(), Car.GetActorLocation()) < 3200.0) return *It;
		}
		return nullptr;
	}
}

const RANDGarage::FTone& RANDGarage::Finish(int32 Index) { return Pick(Finishes, Index); }
const RANDGarage::FTone& RANDGarage::Stripe(int32 Index) { return Pick(StripeTones, Index); }
const RANDGarage::FTone& RANDGarage::Rims(int32 Index) { return Pick(RimTones, Index); }
const RANDGarage::FTone& RANDGarage::Tint(int32 Index) { return Pick(GlassTones, Index); }
const RANDGarage::FTone& RANDGarage::Neon(int32 Index) { return Pick(NeonTones, Index); }
const TCHAR* RANDGarage::Plate(int32 Index) { return PlateWords[FMath::Clamp(Index, 0, static_cast<int32>(UE_ARRAY_COUNT(PlateWords)) - 1)]; }

bool RANDGarage::CanWorkHere(const ARANDVehicle& Car)
{
	const URANDHomeComponent* Home = URANDHomeComponent::Get(&Car);
	return (Home && Home->InGarage(Car.GetActorLocation())) || WorkshopNear(Car);
}

void RANDGarage::Open(ARANDVehicle& Car, int32 First)
{
	const URANDHomeComponent* Home = URANDHomeComponent::Get(&Car);
	const bool bHome = Home && Home->InGarage(Car.GetActorLocation());
	URANDShopWidget::Show(&Car, FString::Printf(TEXT("%s: %s"), Car.GetInfo().Title, *RANDTune::Sheet(Car)), bHome && Home->Has(ERANDUpgrade::Workshop) ? TEXT("Your own workshop: a quarter off everything.") : TEXT("Engine, handling and looks. Look at the car while you choose."),
		[Which = TWeakObjectPtr<ARANDVehicle>(&Car), Page = MakeShared<int32>(First)](TArray<FRANDOffer>& Out) { if (Which.IsValid()) Fill(*Which, Page, Out); });
}

void RANDGarage::DressEgoli(ARANDVehicle& Car)
{
	Car.Work.Finish = 2;
	Car.Work.Stripe = 3;
	Car.Work.Rims = 1;
	Car.Work.Tint = 1;
	Car.Work.Plate = 1;
	Car.SetPaint(FLinearColor(0.006f, 0.030f, 0.024f));
	Car.ApplyWork();
}

void RANDGarage::Fill(ARANDVehicle& Car, const TSharedRef<int32>& Page, TArray<FRANDOffer>& Out)
{
	ARANDCharacter* Him = ARANDCharacter::Get(&Car);
	if (!Him) return;
	const URANDHomeComponent* Home = URANDHomeComponent::Get(&Car);
	const float Off = Home && Home->Has(ERANDUpgrade::Workshop) && Home->InGarage(Car.GetActorLocation()) ? 0.75f : 1.0f;
	const TWeakObjectPtr<ARANDVehicle> Which(&Car);
	const auto Add = [&Out, Off](const FString& Name, const FString& Detail, float Price, const FString& Blocked, TFunction<bool(FString&)> Take)
	{
		FRANDOffer& One = Out.AddDefaulted_GetRef();
		One.Name = Name;
		One.Detail = Detail;
		One.Price = Price * Off;
		One.Blocked = Blocked;
		One.Take = MoveTemp(Take);
	};
	const auto Lead = [&Add, &Page](const TCHAR* Name, const TCHAR* Detail, int32 To) { Add(Name, Detail, 0.0f, TEXT(""), [Page, To](FString&) { *Page = To; return true; }); };
	// One of a list: the row says so when it is what the car has.
	const auto Choose = [&Add, Which](const FString& Name, const FString& Detail, float Price, int32 FRANDCarWork::* What, int32 Value, const TCHAR* Words)
	{
		Add(Name, Detail, Value == 0 ? 0.0f : Price, Which->Work.*What == Value ? TEXT("As it is") : TEXT(""), [Which, What, Value, Words](FString& Said)
		{
			if (!Which.IsValid()) return false;
			Which->Work.*What = Value;
			Which->ApplyWork();
			if (What == &FRANDCarWork::Wing) Which->Rebuild(); // it presses on the back wheels
			Said = Words;
			return true;
		});
	};

	if (*Page != Front) Lead(TEXT("< Back"), TEXT("To the rest of the list."), Front);
	if (*Page == Front)
	{
		Add(FString::Printf(TEXT("Straighten the %s"), *Car.DisplayName), TEXT("Panels, glass, wheels and whatever is left of the engine."), Car.IsBent() ? FMath::Max(300.0f, Car.GetRepairCost()) : 0.0f, Car.IsBent() ? TEXT("") : TEXT("Nothing bent"),
			[Which](FString& Said) { const bool bDone = Which.IsValid() && Which->Repair(); Said = bDone ? TEXT("Straight as the day it was made.") : TEXT("No room to work on it where it stands."); return bDone; });
		Lead(TEXT("Under the bonnet >"), TEXT("Other motors, turbos, pistons, exhaust."), Bonnet);
		Lead(TEXT("Gears, drive and weight >"), TEXT("Gearboxes, which wheels do the work, and what to throw out."), Driveline);
		Lead(TEXT("Setup >"), TEXT("Gearing, balance, brakes and springs, by the turn of a spanner. Free."), Setup);
		Lead(TEXT("Paint >"), TEXT("Eighteen colours, five finishes, racing stripes."), Paint);
		Lead(TEXT("Body >"), TEXT("Wings, skirts, a bonnet scoop, and your own number plate."), Trim);
		Lead(TEXT("Wheels, glass and lights >"), TEXT("Rims, tinted glass, and light under the car."), Wheels);
		const auto Stage = [&](const TCHAR* Name, const TCHAR* Line, int32 Now, const float* Prices, const TCHAR* Words, TFunction<void(ARANDVehicle&)> Fit)
		{
			const bool bMost = Now >= ARANDVehicle::MaxStage;
			Add(FString::Printf(TEXT("%s, stage %d"), Name, FMath::Min(Now + 1, ARANDVehicle::MaxStage)), Line, bMost ? 0.0f : Prices[Now], bMost ? TEXT("As good as it gets") : TEXT(""), [Which, Words, Fit](FString& Said)
			{
				if (!Which.IsValid()) return false;
				Fit(*Which);
				Which->ApplyTuning();
				Said = Words;
				return true;
			});
		};
		Stage(TEXT("Engine"), TEXT("18% more pull with every stage."), Car.EngineStage, EnginePrices, TEXT("You'll hear the difference. So will they."), [](ARANDVehicle& One) { ++One.EngineStage; });
		Stage(TEXT("Nitrous"), TEXT("Hold Shift: three quarters more pull, for 3, 4.5 or 6 seconds. It fills itself again."), Car.Work.Nitrous, NitrousPrices, TEXT("Shift, and hold on. Not in a corner."), [](ARANDVehicle& One) { ++One.Work.Nitrous; });
		Stage(TEXT("Tyres"), TEXT("7% more grip with every stage."), Car.TyreStage, TyrePrices, TEXT("Warm them up before you trust them."), [](ARANDVehicle& One) { ++One.TyreStage; });
		Stage(TEXT("Brakes"), TEXT("18% more bite with every stage."), Car.Work.Brakes, BrakePrices, TEXT("Mind who is behind you."), [](ARANDVehicle& One) { ++One.Work.Brakes; });
		Stage(TEXT("Suspension"), TEXT("Set up for corners: 5% more grip with every stage, on top of the tyres."), Car.Work.Springs, SpringPrices, TEXT("You'll feel the potholes now."), [](ARANDVehicle& One) { ++One.Work.Springs; });
		Stage(TEXT("Roll cage"), TEXT("A crash hurts 20% less with every stage, and the engine lives longer."), Car.Work.Cage, CagePrices, TEXT("Ugly, and worth it."), [](ARANDVehicle& One) { ++One.Work.Cage; });
	}
	else if (*Page == Bonnet) RANDTune::FillEngine(Car, Add);
	else if (*Page == Driveline) RANDTune::FillDriveline(Car, Add);
	else if (*Page == Setup) RANDTune::FillSetup(Car, Add);
	else if (*Page == Paint)
	{
		for (int32 i = 0; i < UE_ARRAY_COUNT(Finishes); ++i) Choose(FString::Printf(TEXT("Finish: %s"), *FString(Finishes[i].Name).ToLower()), TEXT("How the paint takes the light."), 7500.0f, &FRANDCarWork::Finish, i, TEXT("Walk round it once."));
		if (Car.Model != RANDCars::Coupe) for (int32 i = 0; i < UE_ARRAY_COUNT(StripeTones); ++i) Choose(StripeTones[i].Name, TEXT("Two, from nose to tail."), 6000.0f, &FRANDCarWork::Stripe, i, TEXT("Straight to the millimetre."));
		for (const FSpray& Spray : Sprays)
		{
			const FLinearColor Color = Spray.Color;
			Add(FString::Printf(TEXT("Respray: %s"), Spray.Name), TEXT("New paint, new plates. The police were looking for the old ones."), SprayPrice, Car.PaintColor.Equals(Color, 0.004f) ? TEXT("As it is") : TEXT(""), [Which, Him, Color](FString& Said)
			{
				if (!Which.IsValid()) return false;
				Which->SetPaint(Color);
				UWantedComponent* Wanted = Him->GetWantedComponent();
				if (Wanted->GetRawHeat(EAgency::SAPS) > 0.0f) Wanted->SetHeat(EAgency::SAPS, Wanted->GetRawHeat(EAgency::SAPS) - 25.0f);
				Said = TEXT("Still wet. Don't lean on it.");
				return true;
			});
		}
	}
	else if (*Page == Trim)
	{
		static const TCHAR* const Wings[] = { TEXT("No wing"), TEXT("Lip on the boot"), TEXT("Tall wing") };
		for (int32 i = 0; i < 3; ++i) Choose(Wings[i], i ? TEXT("Bolted through, not glued.") : TEXT("The way it came."), i == 1 ? 8000.0f : 16000.0f, &FRANDCarWork::Wing, i, TEXT("Nobody will miss you now."));
		const auto Fitted = [&](const TCHAR* Name, const TCHAR* Detail, float Price, bool FRANDCarWork::* What)
		{
			const bool bHas = Car.Work.*What;
			Add(bHas ? FString::Printf(TEXT("Take off: %s"), *FString(Name).ToLower()) : FString(Name), Detail, bHas ? 0.0f : Price, TEXT(""), [Which, What](FString& Said)
			{
				if (!Which.IsValid()) return false;
				Which->Work.*What = !(Which->Work.*What);
				Which->ApplyWork();
				Which->Rebuild();
				Said = Which->Work.*What ? TEXT("Fits like it was always there.") : TEXT("Off.");
				return true;
			});
		};
		Fitted(TEXT("Splitter and skirts"), TEXT("Lower at the nose, along the sills and under the tail."), 21000.0f, &FRANDCarWork::bKit);
		Fitted(TEXT("Bonnet scoop"), TEXT("More air, or at least it looks like it."), 7000.0f, &FRANDCarWork::bScoop);
		for (int32 i = 0; i < UE_ARRAY_COUNT(PlateWords); ++i) Choose(i ? FString::Printf(TEXT("Number plate: %s"), PlateWords[i]) : FString(TEXT("Ordinary number plate")), TEXT("Front and back."), 2500.0f, &FRANDCarWork::Plate, i, TEXT("Screwed on. It's even registered."));
	}
	else
	{
		for (int32 i = 0; i < UE_ARRAY_COUNT(RimTones); ++i) Choose(RimTones[i].Name, TEXT("All four."), 12000.0f, &FRANDCarWork::Rims, i, TEXT("Don't park them in Hillbrow."));
		if (Car.Model != RANDCars::Coupe) for (int32 i = 0; i < UE_ARRAY_COUNT(GlassTones); ++i) Choose(GlassTones[i].Name, TEXT("Every window."), 5500.0f, &FRANDCarWork::Tint, i, TEXT("Now you see them first."));
		for (int32 i = 0; i < UE_ARRAY_COUNT(NeonTones); ++i) Choose(NeonTones[i].Name, TEXT("Shows after dark."), 9000.0f, &FRANDCarWork::Neon, i, TEXT("Wait for tonight."));
	}
}

// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDTune.h"
#include "RANDCars.h"
#include "RANDShopWidget.h"
#include "RANDVehicle.h"

namespace
{
	using namespace RANDTune;
	using EDrive = RANDTune::EDrive;

	/** From the factory. What is not in here (pull, weight, grip, height) is in RANDCars. */
	struct FMake
	{
		EDrive Drive; float ToRear, Redline; float Curve[4]; float Final; int32 Gears;
		float Drag, Downforce, Steer, Hands, FrontGrip, RearGrip, Brakes; int32 Springs; float Beat, Engine; // Engine: where it sits, cm ahead of the middle
	};
	const FMake Makes[RANDCars::Num] = {
		/* Coupe      */ { EDrive::Rear,  0.50f, 7000.0f, { 0.75f, 0.95f, 1.00f, 0.75f }, 2.81f, 0, 0.31f, 0.30f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1, 3.0f, 130.0f },
		/* Hatch      */ { EDrive::Front, 0.50f, 6700.0f, { 0.70f, 0.90f, 1.00f, 0.82f }, 3.45f, 0, 0.33f, 0.20f, 1.10f, 1.20f, 1.00f, 1.05f, 0.90f, 0, 2.0f, 145.0f },
		/* Sedan      */ { EDrive::Front, 0.50f, 6200.0f, { 0.80f, 0.97f, 1.00f, 0.72f }, 3.10f, 0, 0.30f, 0.20f, 0.95f, 0.90f, 0.98f, 1.04f, 0.92f, 1, 2.0f, 145.0f },
		/* Classic    */ { EDrive::Rear,  0.50f, 5200.0f, { 0.92f, 1.00f, 0.92f, 0.55f }, 2.95f, 1, 0.44f, 0.05f, 0.90f, 0.72f, 1.03f, 0.90f, 0.42f, 0, 3.0f, 130.0f },
		/* Bakkie     */ { EDrive::Rear,  0.50f, 4500.0f, { 0.86f, 1.00f, 0.80f, 0.42f }, 3.30f, 0, 0.44f, 0.05f, 0.84f, 0.76f, 0.94f, 0.84f, 0.82f, 2, 2.0f, 140.0f },
		/* DoubleCab  */ { EDrive::All,   0.60f, 4500.0f, { 0.80f, 1.00f, 0.86f, 0.50f }, 3.30f, 0, 0.44f, 0.05f, 0.86f, 0.80f, 1.00f, 1.00f, 0.85f, 2, 2.0f, 140.0f },
		/* SUV        */ { EDrive::All,   0.55f, 6000.0f, { 0.80f, 1.00f, 0.96f, 0.68f }, 3.15f, 2, 0.38f, 0.10f, 0.90f, 0.85f, 0.99f, 1.02f, 0.92f, 2, 3.0f, 135.0f },
		/* Offroader  */ { EDrive::All,   0.50f, 4700.0f, { 0.92f, 1.00f, 0.84f, 0.50f }, 4.35f, 0, 0.60f, 0.00f, 0.86f, 0.66f, 0.95f, 0.93f, 0.70f, 2, 3.0f, 130.0f },
		/* Minibus    */ { EDrive::Rear,  0.50f, 5100.0f, { 0.82f, 1.00f, 0.92f, 0.60f }, 3.60f, 0, 0.46f, 0.00f, 0.84f, 0.75f, 0.91f, 0.99f, 0.80f, 2, 2.0f, 90.0f },
		/* Van        */ { EDrive::Front, 0.50f, 4600.0f, { 0.80f, 1.00f, 0.84f, 0.50f }, 3.35f, 0, 0.43f, 0.00f, 0.86f, 0.80f, 0.98f, 1.04f, 0.82f, 2, 2.0f, 150.0f },
		/* Supercar   */ { EDrive::Rear,  0.50f, 8700.0f, { 0.62f, 0.84f, 1.00f, 0.90f }, 3.25f, 2, 0.33f, 0.90f, 1.08f, 1.20f, 1.00f, 1.05f, 1.30f, 3, 5.0f, -90.0f },
		/* Police     */ { EDrive::Rear,  0.50f, 7000.0f, { 0.75f, 0.95f, 1.00f, 0.75f }, 2.81f, 0, 0.31f, 0.30f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1, 3.0f, 130.0f },
		/* Egoli      */ { EDrive::All,   0.72f, 8200.0f, { 0.74f, 0.94f, 1.00f, 0.86f }, 3.10f, 2, 0.32f, 0.85f, 1.10f, 1.20f, 1.02f, 1.03f, 1.35f, 3, 4.0f, -80.0f } };

	/** Whole gearboxes: as it came (five), an old four, six for a fast car, then what the workshop sells. */
	struct FGearbox { const TCHAR* Name; const TCHAR* Line; TArray<float> Gears; float Time, Price; };
	const TArray<FGearbox>& Boxes()
	{
		static const TArray<FGearbox> All = {
			{ TEXT("Factory gearbox"), TEXT("The one it was born with."), { 4.25f, 2.52f, 1.66f, 1.22f, 1.0f }, 0.20f, 0.0f },
			{ TEXT("Old four-speed"), TEXT(""), { 3.90f, 2.20f, 1.42f, 1.0f }, 0.38f, 0.0f },
			{ TEXT("Six-speed"), TEXT(""), { 4.00f, 2.55f, 1.82f, 1.40f, 1.12f, 0.90f }, 0.14f, 0.0f },
			{ TEXT("Close-ratio five-speed"), TEXT("Short steps: always in the thick of it, less at the top."), { 3.60f, 2.48f, 1.85f, 1.45f, 1.18f }, 0.16f, 42000.0f },
			{ TEXT("Long six-speed"), TEXT("An overdrive for the highway: more speed at the same revs."), { 4.10f, 2.45f, 1.68f, 1.25f, 0.98f, 0.76f }, 0.18f, 48000.0f },
			{ TEXT("Sequential racing box"), TEXT("Six close gears, straight cut, changed in a twentieth of a second."), { 3.55f, 2.55f, 1.95f, 1.55f, 1.26f, 1.04f }, 0.05f, 165000.0f } };
		return All;
	}
	constexpr int32 FirstForSale = 3;

	struct FEngine { const TCHAR* Name; const TCHAR* Line; float Torque, Redline; float Curve[4]; float Kilos, Beat, Price; int32 Size; float Blow, From, Full, Lag; };
	/** Size: 1 goes into anything, 2 not under a small bonnet, 3 wants a big car or one built for it. */
	const FEngine Engines[] = {
		{ TEXT("Factory engine"), TEXT("Back to the one it was born with."), 0.0f, 0.0f, { 0, 0, 0, 0 }, 0.0f, 0.0f, 15000.0f, 1, 0, 0, 1, 0 },
		{ TEXT("1.6 four, high revving"), TEXT("Nothing below five thousand, everything above it. 105 kg."), 205.0f, 8600.0f, { 0.52f, 0.78f, 1.00f, 0.95f }, 105.0f, 2.0f, 38000.0f, 1, 0, 0, 1, 0 },
		{ TEXT("2.0 turbo four"), TEXT("What every fast hatchback has. 145 kg."), 270.0f, 6900.0f, { 0.72f, 1.00f, 1.00f, 0.72f }, 145.0f, 2.0f, 78000.0f, 1, 0.38f, 1700.0f, 2900.0f, 0.30f },
		{ TEXT("3.0 straight six"), TEXT("Smooth, long, and it sings. 180 kg."), 370.0f, 7300.0f, { 0.76f, 0.94f, 1.00f, 0.84f }, 180.0f, 3.0f, 92000.0f, 2, 0, 0, 1, 0 },
		{ TEXT("3.0 twin-turbo six"), TEXT("The one tuners fight over. 215 kg."), 400.0f, 7200.0f, { 0.74f, 0.96f, 1.00f, 0.80f }, 215.0f, 3.0f, 210000.0f, 2, 0.48f, 2000.0f, 3400.0f, 0.45f },
		{ TEXT("3.0 turbodiesel V6"), TEXT("Pulls a house down, runs out of breath early. 235 kg."), 420.0f, 4700.0f, { 0.80f, 1.00f, 0.84f, 0.46f }, 235.0f, 3.0f, 105000.0f, 2, 0.52f, 1300.0f, 2000.0f, 0.40f },
		{ TEXT("5.0 V8"), TEXT("No tricks. 205 kg of noise."), 560.0f, 7100.0f, { 0.78f, 0.95f, 1.00f, 0.82f }, 205.0f, 4.0f, 165000.0f, 2, 0, 0, 1, 0 },
		{ TEXT("5.2 V10"), TEXT("Out of something that hit a wall in Sandton. 210 kg."), 600.0f, 8700.0f, { 0.64f, 0.86f, 1.00f, 0.92f }, 210.0f, 5.0f, 480000.0f, 3, 0, 0, 1, 0 },
		{ TEXT("6.2 V8, supercharged"), TEXT("The blower screams, the tyres give up. 265 kg."), 640.0f, 6600.0f, { 0.84f, 1.00f, 0.98f, 0.80f }, 265.0f, 4.0f, 360000.0f, 3, 0.36f, 700.0f, 1500.0f, 0.04f } };

	struct FTurbo { const TCHAR* Name; const TCHAR* Line; float Blow, From, Full, Lag, Kilos, Price; bool bForged; };
	const FTurbo Turbos[] = {
		{ TEXT("No turbo"), TEXT("It breathes for itself."), 0, 0, 1, 0, 0, 0, false },
		{ TEXT("Small turbo"), TEXT("22% more, early, and hardly any wait."), 0.22f, 0.22f, 0.40f, 0.25f, 12.0f, 36000.0f, false },
		{ TEXT("Big single turbo"), TEXT("60% more. First nothing, then all of it at once."), 0.60f, 0.44f, 0.72f, 0.95f, 20.0f, 88000.0f, true },
		{ TEXT("Twin turbos"), TEXT("42% more through the middle of the revs."), 0.42f, 0.28f, 0.52f, 0.50f, 26.0f, 112000.0f, true },
		{ TEXT("Supercharger"), TEXT("32% more from the first touch of the pedal. Heavy."), 0.32f, 0.10f, 0.22f, 0.04f, 34.0f, 98000.0f, false } };

	int32 Room(int32 Model)
	{
		switch (Model)
		{
		case RANDCars::Hatch: case RANDCars::Minibus: return 1;
		case RANDCars::Sedan: case RANDCars::Van: return 2;
		default: return 3;
		}
	}
	float StockKilos(const FRANDCarInfo& Info) { return 60.0f + 0.30f * Info.Torque; }
	float CurveAt(const FSpec& Spec, float Share)
	{
		const float At[] = { 0.0f, 0.357f, 0.643f, 1.0f };
		for (int32 i = 1; i < 4; ++i) if (Share <= At[i]) return FMath::Lerp(Spec.Curve[i - 1], Spec.Curve[i], (Share - At[i - 1]) / (At[i] - At[i - 1]));
		return Spec.Curve[3];
	}
	float BlowAt(const FSpec& Spec, float Rpm) { return Spec.Blow * FMath::Clamp((Rpm - Spec.BlowFrom) / FMath::Max(1.0f, Spec.BlowFull - Spec.BlowFrom), 0.0f, 1.0f); }
	FString Kg(float Value) { return FText::AsNumber(FMath::RoundToInt32(Value)).ToString(); }
}

RANDTune::FSpec RANDTune::Of(int32 Model, const FRANDCarWork& Work, int32 EngineStage)
{
	Model = FMath::Clamp(Model, 0, RANDCars::Num - 1);
	const FMake& Make = Makes[Model];
	const FRANDCarInfo& Info = RANDCars::Info(Model);
	const FEngine& Engine = Engines[FMath::Clamp(Work.Swap, 0, static_cast<int32>(UE_ARRAY_COUNT(Engines)) - 1)];
	const FTurbo& Turbo = Turbos[FMath::Clamp(Work.Turbo, 0, static_cast<int32>(UE_ARRAY_COUNT(Turbos)) - 1)];
	const bool bSwapped = Engine.Torque > 0.0f;

	FSpec Out;
	Out.Drive = Work.Drive > 0 ? static_cast<EDrive>(FMath::Min(Work.Drive - 1, 2)) : Make.Drive;
	Out.ToRear = Make.Drive == EDrive::All ? Make.ToRear : 0.6f;
	Out.Redline = bSwapped ? Engine.Redline : Make.Redline;
	for (int32 i = 0; i < 4; ++i) Out.Curve[i] = bSwapped ? Engine.Curve[i] : Make.Curve[i];
	Out.Beat = bSwapped ? Engine.Beat : Make.Beat;
	Out.Torque = (bSwapped ? Engine.Torque : Info.Torque) * (1.0f + 0.18f * EngineStage) * (Work.bExhaust ? 1.05f : 1.0f);
	if (Work.bForged) Out.Redline *= 1.06f;

	Out.Blow = Engine.Blow;
	Out.BlowFrom = Engine.From;
	Out.BlowFull = Engine.Full;
	Out.Lag = Engine.Lag;
	if (Turbo.Blow > 0.0f)
	{
		Out.Blow = Turbo.Blow;
		Out.BlowFrom = Turbo.From * Out.Redline;
		Out.BlowFull = Turbo.Full * Out.Redline;
		Out.Lag = Turbo.Lag;
	}

	// An engine that turns slower wants a longer axle, and the workshop knows that.
	Out.Final = Make.Final * (bSwapped ? FMath::Clamp(Out.Redline / Make.Redline, 0.72f, 1.35f) : 1.0f) * (1.0f + 0.08f * FMath::Clamp(Work.TuneGearing, -2, 2));
	const FGearbox& Box = Boxes()[Work.Gearbox > 0 ? FMath::Clamp(FirstForSale + Work.Gearbox - 1, 0, Boxes().Num() - 1) : Make.Gears];
	Out.Gears = Box.Gears;
	Out.ChangeTime = Box.Time;

	const float Engineward = (bSwapped ? Engine.Kilos - StockKilos(Info) : 0.0f) + Turbo.Kilos;
	static const float Saved[] = { 0.0f, 0.045f, 0.10f };
	Out.Mass = Info.Mass * (1.0f - Saved[FMath::Clamp(Work.Light, 0, 2)]) + Engineward + (Out.Drive == EDrive::All && Make.Drive != EDrive::All ? 65.0f : 0.0f);
	Out.Forward = 5.0f + Engineward * (Make.Engine / Out.Mass) * 1.6f;
	Out.High = Info.Balance - 1.5f * FMath::Clamp(Work.TuneSprings, 0, 1);

	static const float WingPress[] = { 0.0f, 0.15f, 0.55f };
	const int32 Wing = FMath::Clamp(Work.Wing, 0, 2);
	Out.Downforce = Make.Downforce + WingPress[Wing] + (Work.bKit ? 0.20f : 0.0f);
	Out.Drag = Make.Drag + (Wing == 2 ? 0.035f : 0.0f);
	Out.Steer = Make.Steer;
	Out.Hands = Make.Hands;
	// More at one end is less at the other: nothing here is for free.
	const float Bias = 0.045f * FMath::Clamp(Work.TuneBalance, -2, 2);
	Out.FrontGrip = Make.FrontGrip * (1.0f - Bias);
	Out.RearGrip = Make.RearGrip * (1.0f + Bias) * (Wing == 2 ? 1.02f : 1.0f);
	const float Front = 0.10f * FMath::Clamp(Work.TuneBrakes, -2, 2);
	Out.FrontBrake = Make.Brakes * (1.0f + 0.18f * Work.Brakes) * (1.0f + Front);
	Out.RearBrake = Make.Brakes * (1.0f + 0.18f * Work.Brakes) * (1.0f - 1.5f * Front);
	Out.Springs = FMath::Clamp(Make.Springs + FMath::Clamp(Work.TuneSprings, -1, 1), Info.Mass > 1600.0f ? 2 : 0, 3);
	return Out;
}

float RANDTune::Kilowatts(const FSpec& Spec)
{
	float Most = 0.0f;
	for (float Share = 0.2f; Share <= 1.0f; Share += 0.02f)
	{
		const float Rpm = Share * Spec.Redline;
		Most = FMath::Max(Most, Spec.Torque * CurveAt(Spec, Share) * (1.0f + BlowAt(Spec, Rpm)) * Rpm / 9549.0f);
	}
	return Most;
}

const TCHAR* RANDTune::DriveName(EDrive Drive) { return Drive == EDrive::Front ? TEXT("front wheels") : Drive == EDrive::All ? TEXT("all four wheels") : TEXT("rear wheels"); }
const TCHAR* RANDTune::EngineName(int32 Swap) { return Engines[FMath::Clamp(Swap, 0, static_cast<int32>(UE_ARRAY_COUNT(Engines)) - 1)].Name; }

FString RANDTune::Sheet(const ARANDVehicle& Car)
{
	const FSpec Spec = Of(Car.Model, Car.Work, Car.EngineStage);
	return FString::Printf(TEXT("%.0f kW, %.0f Nm, %s kg, %s"), Kilowatts(Spec), Spec.Torque * (1.0f + Spec.Blow), *Kg(Spec.Mass), DriveName(Spec.Drive));
}

namespace
{
	/** What it would be with one thing changed, for the price list. */
	FString Would(const ARANDVehicle& Car, TFunctionRef<void(FRANDCarWork&, int32&)> Change)
	{
		FRANDCarWork Work = Car.Work;
		int32 Stage = Car.EngineStage;
		const FSpec Now = Of(Car.Model, Work, Stage);
		Change(Work, Stage);
		const FSpec Then = Of(Car.Model, Work, Stage);
		return FString::Printf(TEXT(" %.0f kW now, %.0f kW then."), Kilowatts(Now), Kilowatts(Then));
	}

	TFunction<bool(FString&)> Fit(ARANDVehicle& Car, const TCHAR* Words, TFunction<void(ARANDVehicle&)> Change)
	{
		return [Which = TWeakObjectPtr<ARANDVehicle>(&Car), Words, Change = MoveTemp(Change)](FString& Said)
		{
			if (!Which.IsValid()) return false;
			Change(*Which);
			Which->Rebuild();
			Said = FString::Printf(TEXT("%s  %s."), Words, *RANDTune::Sheet(*Which));
			return true;
		};
	}
}

void RANDTune::FillEngine(ARANDVehicle& Car, FAdd Add)
{
	const FRANDCarWork& Work = Car.Work;
	const bool bBlown = Engines[FMath::Clamp(Work.Swap, 0, static_cast<int32>(UE_ARRAY_COUNT(Engines)) - 1)].Blow > 0.0f;
	Add(Work.bForged ? TEXT("Forged pistons and rods: fitted") : TEXT("Forged pistons and rods"), TEXT("6% more revs, and the only thing that survives a big turbo."), Work.bForged ? 0.0f : 58000.0f, Work.bForged ? TEXT("As it is") : TEXT(""),
		Fit(Car, TEXT("You could drop it off Ponte."), [](ARANDVehicle& One) { One.Work.bForged = true; }));
	Add(Work.bExhaust ? TEXT("Free-flow exhaust: fitted") : TEXT("Free-flow exhaust"), TEXT("5% more pull, and no more secrets."), Work.bExhaust ? 0.0f : 14000.0f, Work.bExhaust ? TEXT("As it is") : TEXT(""),
		Fit(Car, TEXT("The neighbours know."), [](ARANDVehicle& One) { One.Work.bExhaust = true; }));
	for (int32 i = 0; i < UE_ARRAY_COUNT(Turbos); ++i)
	{
		const FTurbo& One = Turbos[i];
		const FString Why = Work.Turbo == i ? TEXT("As it is") : i > 0 && bBlown ? TEXT("This engine has its own") : One.bForged && !Work.bForged ? TEXT("Needs forged pistons") : TEXT("");
		Add(One.Name, FString(One.Line) + (Work.Turbo == i ? FString() : Would(Car, [i](FRANDCarWork& W, int32&) { W.Turbo = i; })), One.Price, Why, Fit(Car, i ? TEXT("Give it time to spin up.") : TEXT("Quiet again."), [i](ARANDVehicle& C) { C.Work.Turbo = i; }));
	}
	for (int32 i = 0; i < UE_ARRAY_COUNT(Engines); ++i)
	{
		const FEngine& One = Engines[i];
		const FString Why = Work.Swap == i ? TEXT("As it is") : One.Size > Room(Car.Model) ? TEXT("Does not fit under there") : TEXT("");
		// Stages, pistons and turbo belong to the engine that comes out.
		Add(i ? FString::Printf(TEXT("Swap in: %s"), One.Name) : FString(One.Name), FString(One.Line) + (Work.Swap == i ? FString() : TEXT(" Stages, pistons and turbo go with the old one.") + Would(Car, [i](FRANDCarWork& W, int32& Stage) { W.Swap = i; W.Turbo = 0; W.bForged = false; Stage = 0; })), One.Price, Why,
			Fit(Car, TEXT("In. It started on the third try."), [i](ARANDVehicle& C) { C.Work.Swap = i; C.Work.Turbo = 0; C.Work.bForged = false; C.EngineStage = 0; }));
	}
}

void RANDTune::FillDriveline(ARANDVehicle& Car, FAdd Add)
{
	const FRANDCarWork& Work = Car.Work;
	for (int32 i = 0; i <= Boxes().Num() - FirstForSale; ++i)
	{
		const FGearbox& Box = Boxes()[i ? FirstForSale + i - 1 : 0];
		Add(Box.Name, Box.Line, Box.Price, Work.Gearbox == i ? TEXT("As it is") : TEXT(""), Fit(Car, TEXT("New oil, new clutch, new ratios."), [i](ARANDVehicle& One) { One.Work.Gearbox = i; }));
	}
	const EDrive Born = Makes[FMath::Clamp(Car.Model, 0, RANDCars::Num - 1)].Drive, Now = Of(Car.Model, Work, 0).Drive;
	static const struct { EDrive Drive; const TCHAR* Line; float Price; } Ways[] = {
		{ EDrive::Rear, TEXT("The tail comes round when you ask, and sometimes when you don't."), 85000.0f }, { EDrive::Front, TEXT("Pulls itself straight, runs wide if you ask too much."), 60000.0f }, { EDrive::All, TEXT("Nothing gets off the line like it. 65 kg of shafts."), 145000.0f } };
	for (const auto& Way : Ways)
	{
		const int32 To = Way.Drive == Born ? 0 : static_cast<int32>(Way.Drive) + 1;
		Add(FString::Printf(TEXT("Drive the %s"), DriveName(Way.Drive)), Way.Line, To ? Way.Price : 20000.0f, Way.Drive == Now ? TEXT("As it is") : TEXT(""), Fit(Car, TEXT("A new floor, and a lot of swearing."), [To](ARANDVehicle& One) { One.Work.Drive = To; }));
	}
	static const struct { const TCHAR* Name; const TCHAR* Line; float Price; } Diets[] = {
		{ TEXT("Everything in it"), TEXT("Seats, carpets, air conditioning."), 9000.0f }, { TEXT("Strip the inside"), TEXT("4.5% lighter. Loud, hot, quick."), 12000.0f }, { TEXT("Strip it and fit light panels"), TEXT("10% lighter. Don't lean on the bonnet."), 78000.0f } };
	for (int32 i = 0; i < 3; ++i) Add(Diets[i].Name, Diets[i].Line, Diets[i].Price, Work.Light == i ? TEXT("As it is") : TEXT(""), Fit(Car, TEXT("It sits higher already."), [i](ARANDVehicle& One) { One.Work.Light = i; }));
}

void RANDTune::FillSetup(ARANDVehicle& Car, FAdd Add)
{
	// Spanners, not parts: free, and back again as often as he likes.
	const auto Dial = [&](const TCHAR* Name, const TCHAR* Less, const TCHAR* More, const TCHAR* Line, int32 FRANDCarWork::* What, int32 Most)
	{
		const int32 Now = Car.Work.*What;
		for (const int32 By : { -1, 1 })
		{
			Add(FString::Printf(TEXT("%s: %s"), Name, By < 0 ? Less : More), FString::Printf(TEXT("%s Now %+d, from -%d to +%d."), Line, Now, Most, Most), 0.0f, FMath::Abs(Now + By) > Most ? TEXT("No further") : TEXT(""),
				Fit(Car, TEXT("Two turns of the spanner."), [What, By, Most](ARANDVehicle& One) { One.Work.*What = FMath::Clamp(One.Work.*What + By, -Most, Most); }));
		}
	};
	Dial(TEXT("Gearing"), TEXT("longer"), TEXT("shorter"), TEXT("Long for speed, short to leave the lights."), &FRANDCarWork::TuneGearing, 2);
	Dial(TEXT("Balance"), TEXT("looser tail"), TEXT("calmer tail"), TEXT("Loose to slide it, calm to trust it."), &FRANDCarWork::TuneBalance, 2);
	Dial(TEXT("Brake balance"), TEXT("to the back"), TEXT("to the front"), TEXT("To the front it stops straight, to the back it turns in."), &FRANDCarWork::TuneBrakes, 2);
	Dial(TEXT("Springs"), TEXT("softer"), TEXT("harder"), TEXT("Soft for the potholes, hard for the corners."), &FRANDCarWork::TuneSprings, 1);
}

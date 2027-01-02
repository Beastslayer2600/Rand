// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDCars.h"
#include "RANDCity.h"
#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"

const FRANDCarInfo& RANDCars::Info(int32 Model)
{
	static const FRANDCarInfo Table[Num] = {
		// name, title, mesh, line, price, mass, torque, grip, balance
		{ TEXT("coupe"), TEXT("Coupe"), TEXT(""), TEXT("Two doors, rear drive, quick everywhere."), 780000.0f, 1500.0f, 420.0f, 1.0f, 42.0f },
		{ TEXT("hatchback"), TEXT("Hatchback"), TEXT("Hatch"), TEXT("Small, light, parks anywhere."), 135000.0f, 1080.0f, 210.0f, 0.94f, 44.0f },
		{ TEXT("sedan"), TEXT("Sedan"), TEXT("Sedan"), TEXT("Nobody looks at it twice. That is the point."), 245000.0f, 1420.0f, 300.0f, 0.95f, 45.0f },
		{ TEXT("old classic"), TEXT("Old classic"), TEXT("Classic"), TEXT("Chrome, square corners and a lazy straight six."), 95000.0f, 1250.0f, 270.0f, 0.86f, 46.0f },
		{ TEXT("bakkie"), TEXT("Bakkie"), TEXT("Bakkie"), TEXT("One cab, one bed, no complaints."), 280000.0f, 1620.0f, 360.0f, 0.88f, 50.0f },
		{ TEXT("double cab"), TEXT("Double cab"), TEXT("DoubleCab"), TEXT("Five seats, a bed and a roll bar."), 520000.0f, 1980.0f, 480.0f, 0.90f, 52.0f },
		{ TEXT("SUV"), TEXT("SUV"), TEXT("SUV"), TEXT("Heavy, high, and hard to stop."), 640000.0f, 1950.0f, 500.0f, 0.92f, 52.0f },
		{ TEXT("off-roader"), TEXT("Off-roader"), TEXT("Offroader"), TEXT("A brick with diff locks."), 890000.0f, 2100.0f, 520.0f, 0.88f, 54.0f },
		{ TEXT("minibus"), TEXT("Minibus"), TEXT("Minibus"), TEXT("Sixteen seats and right of way."), 460000.0f, 1950.0f, 380.0f, 0.86f, 55.0f },
		{ TEXT("panel van"), TEXT("Panel van"), TEXT("Van"), TEXT("Room for everything you should not be carrying."), 350000.0f, 1850.0f, 360.0f, 0.86f, 55.0f },
		{ TEXT("supercar"), TEXT("Supercar"), TEXT("Supercar"), TEXT("Low, loud and never subtle."), 3900000.0f, 1380.0f, 690.0f, 1.14f, 36.0f },
		// Not for sale: a price of nothing keeps it out of the showrooms.
		{ TEXT("police car"), TEXT("Police car"), TEXT("Police"), TEXT("A sedan with opinions."), 0.0f, 1480.0f, 430.0f, 1.04f, 42.0f },
		// One was made.
		{ TEXT("Egoli GT"), TEXT("Egoli GT"), TEXT("Egoli"), TEXT("One of one. Built by hand for whoever ends up owning this town."), 0.0f, 1340.0f, 760.0f, 1.18f, 35.0f } };
	return Table[FMath::Clamp(Model, 0, Num - 1)];
}

UStaticMesh* RANDCars::LoadMesh(int32 Model)
{
	const FString Name = Info(Model).Mesh;
	if (Name.IsEmpty()) return nullptr;
	const FString Path = TEXT("/Game/RAND/City/Cars/SM_Car_") + Name;
	return FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".SM_Car_") + Name)) : nullptr;
}

UStaticMesh* RANDCars::LoadPart(int32 Model, const TCHAR* Part)
{
	const FString Name = FString::Printf(TEXT("SM_Part_%s_%s"), Info(Model).Mesh, Part).Replace(TEXT("SM_Part__"), TEXT("SM_Part_Coupe_"));
	const FString Path = TEXT("/Game/RAND/City/Cars/") + Name;
	return FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + Name)) : nullptr;
}

FBox RANDCars::Size(int32 Model)
{
	if (const UStaticMesh* Mesh = LoadMesh(Model)) return Mesh->GetBoundingBox();
	return FBox(FVector(-223.0, -109.0, 0.0), FVector(247.0, 109.0, 112.0));
}

int32 RANDCars::Pick(ERANDArea Area)
{
	// Out of a hundred, in the order of the table. The minibus is the taxi's.
	static const int32 Town[Num] =    { 5, 25, 25, 12, 14, 6, 5, 2, 0, 6, 0 };
	static const int32 Money[Num] =   { 12, 6, 14, 3, 4, 16, 27, 12, 0, 2, 4 };
	static const int32 Working[Num] = { 0, 12, 14, 12, 28, 14, 2, 4, 0, 14, 0 };
	const int32* Odds = Area == ERANDArea::Parktown || Area == ERANDArea::Highveld || Area == ERANDArea::Sandton ? Money : Area == ERANDArea::CityDeep ? Working : Town;
	int32 Roll = FMath::RandHelper(100);
	for (int32 i = 0; i < Num; ++i) if ((Roll -= Odds[i]) < 0) return i;
	return Sedan;
}

const TCHAR* RANDCars::PaintName(const FLinearColor& Paint)
{
	static const struct { const TCHAR* Name; FLinearColor Colour; } Names[] = { { TEXT("White"), { 0.62f, 0.62f, 0.60f } }, { TEXT("Silver"), { 0.34f, 0.35f, 0.36f } }, { TEXT("Grey"), { 0.12f, 0.13f, 0.14f } }, { TEXT("Black"), { 0.02f, 0.02f, 0.025f } },
		{ TEXT("Red"), { 0.34f, 0.02f, 0.02f } }, { TEXT("Blue"), { 0.02f, 0.07f, 0.24f } }, { TEXT("Beige"), { 0.40f, 0.34f, 0.22f } }, { TEXT("Green"), { 0.03f, 0.12f, 0.05f } }, { TEXT("Orange"), { 0.60f, 0.16f, 0.0f } }, { TEXT("Yellow"), { 0.52f, 0.42f, 0.02f } } };
	int32 Best = 0;
	for (int32 i = 1; i < UE_ARRAY_COUNT(Names); ++i) if (FLinearColor::Dist(Paint, Names[i].Colour) < FLinearColor::Dist(Paint, Names[Best].Colour)) Best = i;
	return Names[Best].Name;
}

FLinearColor RANDCars::PickPaint(int32 Model)
{
	if (Model == Police) return FLinearColor(0.68f, 0.68f, 0.66f);
	// Half of what drives here is white or silver.
	static const FLinearColor Everyday[] = { { 0.62f, 0.62f, 0.60f }, { 0.62f, 0.62f, 0.60f }, { 0.34f, 0.35f, 0.36f }, { 0.12f, 0.13f, 0.14f }, { 0.025f, 0.025f, 0.03f },
		{ 0.30f, 0.02f, 0.02f }, { 0.02f, 0.06f, 0.20f }, { 0.36f, 0.31f, 0.21f }, { 0.03f, 0.11f, 0.06f } };
	static const FLinearColor Old[] = { { 0.42f, 0.36f, 0.22f }, { 0.10f, 0.22f, 0.26f }, { 0.36f, 0.08f, 0.02f }, { 0.50f, 0.47f, 0.38f }, { 0.12f, 0.17f, 0.07f } };
	static const FLinearColor Loud[] = { { 0.60f, 0.16f, 0.0f }, { 0.50f, 0.42f, 0.01f }, { 0.36f, 0.01f, 0.01f }, { 0.04f, 0.30f, 0.05f }, { 0.02f, 0.02f, 0.025f } };
	const TConstArrayView<FLinearColor> From = Model == Classic ? TConstArrayView<FLinearColor>(Old) : Model == Supercar ? TConstArrayView<FLinearColor>(Loud) : TConstArrayView<FLinearColor>(Everyday);
	return From[FMath::RandHelper(From.Num())];
}

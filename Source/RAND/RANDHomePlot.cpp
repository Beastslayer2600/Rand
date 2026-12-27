// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDHomePlot.h"
#include "EconomyComponent.h"
#include "RANDBuildWidget.h"
#include "RANDCharacter.h"
#include "RANDHome.h"
#include "RANDHUD.h"
#include "RANDProperty.h"
#include "RANDVehicle.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"

namespace
{
	// Heights: the ground floor, its ceiling, the floor above, its ceiling, the roof.
	constexpr double GroundZ = 20.0, StoreyZ = 330.0, RoomZ = 300.0, HalfCell = ARANDHomePlot::Cell / 2.0;
	const FIntPoint PlotWays[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };   // east, south, west, north
	const TCHAR* const Coats[] = { TEXT("White"), TEXT("Sand"), TEXT("Charcoal"), TEXT("Terracotta"), TEXT("Sage"), TEXT("Brick") };
	constexpr TCHAR Nothing = TEXT('.');

	const FRANDPiece PlotPieces[] = {
		{ TEXT('R'), TEXT("Room"), TEXT("Four walls and a roof."), 18000.0f, FLinearColor(0.42f, 0.36f, 0.28f), true, true },
		{ TEXT('L'), TEXT("Lounge"), TEXT("A sofa, a rug, a television."), 26000.0f, FLinearColor(0.55f, 0.30f, 0.10f), true, true },
		{ TEXT('K'), TEXT("Kitchen"), TEXT("An island with stools."), 34000.0f, FLinearColor(0.50f, 0.42f, 0.12f), true, true },
		{ TEXT('B'), TEXT("Bedroom"), TEXT("Somewhere to rest and save."), 24000.0f, FLinearColor(0.34f, 0.16f, 0.30f), true, true },
		{ TEXT('S'), TEXT("Study"), TEXT("A desk and a wall of books."), 22000.0f, FLinearColor(0.16f, 0.22f, 0.38f), true, true },
		{ TEXT('U'), TEXT("Stairs"), TEXT("The way up. Rooms upstairs start next to it."), 15000.0f, FLinearColor(0.60f, 0.58f, 0.52f), true, false },
		{ TEXT('G'), TEXT("Garage"), TEXT("One car, kept and saved. Opens to the south."), 30000.0f, FLinearColor(0.20f, 0.20f, 0.21f), false, false },
		{ TEXT('D'), TEXT("Stoep"), TEXT("Decking. Upstairs, a balcony."), 8000.0f, FLinearColor(0.36f, 0.17f, 0.07f), false, true },
		{ TEXT('P'), TEXT("Pool"), TEXT("Squares side by side make one big one."), 40000.0f, FLinearColor(0.03f, 0.33f, 0.42f), false, false },
		{ TEXT('N'), TEXT("Garden bed"), TEXT("Hedge and flowers."), 2500.0f, FLinearColor(0.12f, 0.30f, 0.07f), false, false },
		{ TEXT('T'), TEXT("Tree"), TEXT("A young jacaranda or a fig."), 3000.0f, FLinearColor(0.24f, 0.14f, 0.42f), false, false },
		{ TEXT('V'), TEXT("Paving"), TEXT("For the drive and the paths."), 2000.0f, FLinearColor(0.30f, 0.29f, 0.27f), false, false } };

	bool IsRoom(TCHAR Code) { const FRANDPiece* Piece = ARANDHomePlot::Find(Code); return Piece && Piece->bIndoors; }
	/** Solid enough to build on. */
	bool Holds(TCHAR Code) { return (IsRoom(Code) && Code != TEXT('U')) || Code == TEXT('G'); }
}

TConstArrayView<FRANDPiece> ARANDHomePlot::Pieces() { return PlotPieces; }
const FRANDPiece* ARANDHomePlot::Find(TCHAR Code) { for (const FRANDPiece& One : PlotPieces) if (One.Code == Code) return &One; return nullptr; }
const TCHAR* ARANDHomePlot::CoatName(int32 Index) { return Coats[FMath::Clamp(Index, 0, NumCoats() - 1)]; }
int32 ARANDHomePlot::NumCoats() { return UE_ARRAY_COUNT(Coats); }

ARANDHomePlot::ARANDHomePlot()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
	Reach->SetupAttachment(RootComponent);
	Reach->SetRelativeLocation(FVector(-900.0, Out - 90.0, 100.0));
	Reach->SetBoxExtent(FVector(150.0f, 130.0f, 100.0f));
	Reach->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Reach->SetCollisionResponseToAllChannels(ECR_Ignore);
	Reach->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Reach->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	Reach->SetGenerateOverlapEvents(true);
	Board = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Board"));
	Board->SetupAttachment(RootComponent);
	Board->SetRelativeLocationAndRotation(FVector(-900.0, Out - 14.0, 165.0), FRotator(0.0f, -90.0f, 0.0f));
	Board->SetHorizontalAlignment(EHTA_Center);
	Board->SetVerticalAlignment(EVRTA_TextCenter);
	Board->SetWorldSize(34.0f);
	Board->SetTextRenderColor(FColor(60, 45, 30));
	Board->SetText(NSLOCTEXT("RANDPlot", "Board", "BUILDING PLANS"));
	Board->SetCullDistance(3500.0f);
	Plan = FString::ChrN(Floors * Cells, Nothing);
}

ARANDHomePlot* ARANDHomePlot::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<ARANDHomePlot> It(World); It; ++It) return *It;
	return nullptr;
}

void ARANDHomePlot::BeginPlay()
{
	Super::BeginPlay();
	Rebuild();
}

FText ARANDHomePlot::GetInteractionPrompt_Implementation() const { return NSLOCTEXT("RANDPlot", "Build", "[E]  Build"); }
bool ARANDHomePlot::CanInteract_Implementation(const AActor*) const { return ARANDProperty::IsHis(this, URANDHomeComponent::Plot); }
void ARANDHomePlot::OnInteract_Implementation(AActor*)
{
	if (ARANDProperty::IsHis(this, URANDHomeComponent::Plot)) URANDBuildWidget::Show(this);
}

// --- What stands where ------------------------------------------------------

FVector ARANDHomePlot::Middle(int32 Square) const
{
	return GetActorLocation() + FVector((Square % Side - Side / 2 + 0.5) * Cell, (Square / Side - Side / 2 + 0.5) * Cell, 0.0);
}

FVector ARANDHomePlot::GetEntrance() const { return GetActorLocation() + FVector(0.0, Out - 170.0, 100.0); }

TCHAR ARANDHomePlot::Seen(int32 Floor, int32 X, int32 Y) const
{
	return Floor >= 0 && Floor < Floors && X >= 0 && Y >= 0 && X < Side && Y < Side ? At(Floor, Y * Side + X) : Nothing;
}

bool ARANDHomePlot::Indoors(int32 Floor, int32 X, int32 Y) const { return IsRoom(Seen(Floor, X, Y)); }

int32 ARANDHomePlot::Count(TCHAR Code) const
{
	int32 Out_ = 0;
	for (int32 i = 0; i < Cells; ++i) Out_ += Plan[i] == Code;
	return Out_;
}

bool ARANDHomePlot::IsInside(const FVector& Where) const
{
	const FVector To = Where - GetActorLocation();
	return FMath::Abs(To.X) < Out && FMath::Abs(To.Y) < Out;
}

bool ARANDHomePlot::IsGarage(const FVector& Where) const
{
	for (const FVector& One : GetGarages()) if (FMath::Abs(Where.X - One.X) < HalfCell && Where.Y > One.Y - 260.0 && Where.Y < One.Y + 160.0) return true;
	return false;
}

TArray<FVector> ARANDHomePlot::GetGarages() const
{
	TArray<FVector> Out_;
	for (int32 i = 0; i < Cells; ++i) if (Plan[i] == TEXT('G')) Out_.Add(Middle(i) + FVector(0.0, 85.0, 0.0));
	return Out_;
}

bool ARANDHomePlot::Put(TCHAR Code, int32 Floor, int32 Square, FString& Said)
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him || Square < 0 || Square >= Cells || Floor < 0 || Floor >= Floors) return false;
	const int32 X = Square % Side, Y = Square / Side, Index = Floor * Cells + Square;
	const TCHAR Was = Plan[Index];
	const FRANDPiece* Piece = Find(Code);
	const FRANDPiece* Old = Find(Was);
	if (Code == Was) return false;
	const auto No = [&Said](const TCHAR* Why) { Said = Why; return false; };
	if (!Piece && Code != Nothing) return false;
	if (Floor == 1 && Was == TEXT('U')) return No(TEXT("That is the top of the stairs. Take them out downstairs."));
	if (Piece && Floor == 1 && !Piece->bUpstairs) return No(TEXT("Not upstairs."));
	const int32 Above = Cells + Square;
	if (Floor == 0)
	{
		if (Was == TEXT('U'))
		{
			for (int32 i = Cells; i < Floors * Cells; ++i) if (Plan[i] != Nothing && Plan[i] != TEXT('U') && Count(TEXT('U')) == 1) return No(TEXT("There would be no way up. Take the upstairs away first."));
		}
		else if (Plan[Above] != Nothing && !Holds(Code)) return No(TEXT("It is holding up the floor above."));
		if (Code == TEXT('U') && Plan[Above] != Nothing) return No(TEXT("There is a room where the stairs would come out."));
		if (Code == TEXT('G') && Y + 1 < Side && (Indoors(0, X, Y + 1) || Seen(0, X, Y + 1) == TEXT('G') || Seen(0, X, Y + 1) == TEXT('P') || Seen(0, X, Y + 1) == TEXT('T'))) return No(TEXT("The square to the south has to be open, or no car gets out."));
		if ((IsRoom(Code) || Code == TEXT('G') || Code == TEXT('P') || Code == TEXT('T')) && Seen(0, X, Y - 1) == TEXT('G')) return No(TEXT("That would shut the garage in."));
	}
	else if (Piece)
	{
		if (!Holds(Plan[Square])) return No(TEXT("Something has to hold it up: a room or a garage below."));
		bool bBeside = false;
		for (const FIntPoint& Way : PlotWays) bBeside |= Seen(1, X + Way.X, Y + Way.Y) != Nothing;
		if (!bBeside && Was == Nothing) return No(TEXT("Nobody could get to it. Start beside the stairs."));
	}
	if (Floor == 0 && Code != Nothing && Code != TEXT('V'))
	{
		for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It)
		{
			const FVector To = It->GetActorLocation() - Middle(Square);
			if (FMath::Abs(To.X) < HalfCell + 110.0 && FMath::Abs(To.Y) < HalfCell + 110.0 && !(Code == TEXT('G') && Was == TEXT('G'))) return No(TEXT("There is a car in the way."));
		}
	}
	const float Back = Old ? PriceOf(*Old, Floor) * Refund : 0.0f, Cost = Piece ? PriceOf(*Piece, Floor) : 0.0f;
	URANDEconomyComponent* Money = Him->GetEconomyComponent();
	if (Money->GetBalance() + Back < Cost)
	{
		Said = FString::Printf(TEXT("You are %s short."), *ARANDHUD::Rand(Cost - Back - Money->GetBalance()));
		return false;
	}
	if (Back > 0.0f) Money->AddFunds(Back, FString::Printf(TEXT("%s taken down"), Old->Name), false);
	if (Cost > 0.0f) Money->DeductFunds(Cost, FString::Printf(TEXT("Built: %s"), *FString(Piece->Name).ToLower()));
	Plan[Index] = Code;
	if (Floor == 0 && (Was == TEXT('U') || Code == TEXT('U'))) Plan[Above] = Code == TEXT('U') ? Code : Nothing;
	Said = Piece ? FString::Printf(TEXT("%s: %s"), Piece->Name, *ARANDHUD::Rand(Cost)) : FString::Printf(TEXT("Gone. %s back."), *ARANDHUD::Rand(Back));
	Rebuild();
	return true;
}

bool ARANDHomePlot::Paint(int32 Index, FString& Said)
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him || Index == Coat || Index < 0 || Index >= NumCoats()) return false;
	if (!Him->GetEconomyComponent()->DeductFunds(CoatPrice, TEXT("Walls painted")))
	{
		Said = FString::Printf(TEXT("You are %s short."), *ARANDHUD::Rand(CoatPrice - Him->GetEconomyComponent()->GetBalance()));
		return false;
	}
	Coat = Index;
	Said = FString::Printf(TEXT("Walls: %s"), *FString(CoatName(Coat)).ToLower());
	Rebuild();
	return true;
}

void ARANDHomePlot::Load(const FString& InPlan, int32 InCoat)
{
	Plan = FString::ChrN(Floors * Cells, Nothing);
	// Only what this version knows; anything else is left as lawn.
	for (int32 i = 0; i < FMath::Min(Plan.Len(), InPlan.Len()); ++i) if (Find(InPlan[i])) Plan[i] = InPlan[i];
	Coat = FMath::Clamp(InCoat, 0, NumCoats() - 1);
	Rebuild();
}

// --- Putting it up ----------------------------------------------------------

UInstancedStaticMeshComponent* ARANDHomePlot::Part(FName Mesh, FName Skin)
{
	const FName Key(*(Mesh.ToString() + TEXT("|") + Skin.ToString()));
	if (const TObjectPtr<UInstancedStaticMeshComponent>* Had = Parts.Find(Key)) return *Had;
	UStaticMesh* Shape = nullptr;
	if (Mesh.IsNone()) Shape = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	else
	{
		// Furniture is with the house, what grows with the trees.
		for (const TCHAR* Shelf : { TEXT("/Game/RAND/City/House/"), TEXT("/Game/RAND/City/Trees/") })
		{
			const FString Path = Shelf + Mesh.ToString();
			if (!Shape && FPackageName::DoesPackageExist(Path)) Shape = LoadObject<UStaticMesh>(nullptr, *Path);
		}
	}
	UInstancedStaticMeshComponent* New = nullptr;
	if (Shape)
	{
		New = NewObject<UInstancedStaticMeshComponent>(this);
		New->SetupAttachment(RootComponent);
		New->SetStaticMesh(Shape);
		if (!Skin.IsNone())
		{
			if (const FString Path = TEXT("/Game/RAND/City/Materials/") + Skin.ToString(); FPackageName::DoesPackageExist(Path)) New->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, *Path));
		}
		New->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		New->SetCanEverAffectNavigation(false);
		New->SetCullDistances(12000, 14000);
		if (Skin == TEXT("Stop")) { New->SetHiddenInGame(true); New->SetCastShadow(false); }
		if (Skin == TEXT("M_HouseGlass") || Skin == TEXT("M_Pool")) New->SetCastShadow(false);
		New->RegisterComponent();
	}
	Parts.Add(Key, New);
	return New;
}

void ARANDHomePlot::Box(FName Skin, double X0, double X1, double Y0, double Y1, double Z0, double Z1)
{
	if (UInstancedStaticMeshComponent* To = Part(NAME_None, Skin))
	{
		To->AddInstance(FTransform(FQuat::Identity, FVector((X0 + X1) / 2.0, (Y0 + Y1) / 2.0, (Z0 + Z1) / 2.0), FVector(X1 - X0, Y1 - Y0, Z1 - Z0) / 100.0));
	}
}

/** The side of a room that has the weather on it: paint outside, plaster inside, and a window or a door through both. */
void ARANDHomePlot::Wall(int32 Floor, int32 X, int32 Y, int32 Way, bool bDoor)
{
	const FIntPoint N = PlotWays[Way], T(FMath::Abs(N.Y), FMath::Abs(N.X));
	const FVector2D Mid = FVector2D(Middle(Y * Side + X) - GetActorLocation()) + FVector2D(N) * HalfCell;
	const double Z = GroundZ + Floor * StoreyZ;
	// Along the wall, out from its line, up.
	const auto Slab = [&](FName Skin, double A0, double A1, double N0, double N1, double Z0, double Z1)
	{
		const FVector2D P = Mid + FVector2D(T) * A0 + FVector2D(N) * N0, Q = Mid + FVector2D(T) * A1 + FVector2D(N) * N1;
		Box(Skin, FMath::Min(P.X, Q.X), FMath::Max(P.X, Q.X), FMath::Min(P.Y, Q.Y), FMath::Max(P.Y, Q.Y), Z0, Z1);
	};
	const auto Meets = [&](int32 End) { return Indoors(Floor, X + N.X + T.X * End, Y + N.Y + T.Y * End); };
	const double From = -HalfCell - (Meets(-1) ? 0.0 : 12.0), To = HalfCell + (Meets(1) ? 0.0 : 12.0);
	const double Hole = bDoor ? 60.0 : 105.0, Sill = bDoor ? 0.0 : 85.0, Head = 225.0;
	const FName Paint(*(FString(TEXT("MI_Own_")) + CoatName(Coat)));
	const double Low = Z - (Floor ? 30.0 : 20.0);
	for (const bool bInside : { false, true })
	{
		const FName Skin = bInside ? FName(TEXT("MI_Own_Inside")) : Paint;
		const double N0 = bInside ? -8.0 : 0.0, N1 = bInside ? 0.0 : 12.0, A = bInside ? -HalfCell : From, B = bInside ? HalfCell : To, Foot = bInside ? Z : Low;
		Slab(Skin, A, -Hole, N0, N1, Foot, Z + RoomZ);
		Slab(Skin, Hole, B, N0, N1, Foot, Z + RoomZ);
		Slab(Skin, -Hole, Hole, N0, N1, Z + Head, Z + RoomZ);
		if (Sill > 0.0) Slab(Skin, -Hole, Hole, N0, N1, Foot, Z + Sill);
		else if (!bInside) Slab(TEXT("MI_Own_Dark"), -Hole, Hole, N0, N1, Low, Z);
	}
	const FName Frame(TEXT("MI_Own_Dark"));
	Slab(Frame, -Hole - 5.0, -Hole, -10.0, 14.0, Z + Sill, Z + Head);
	Slab(Frame, Hole, Hole + 5.0, -10.0, 14.0, Z + Sill, Z + Head);
	Slab(Frame, -Hole - 5.0, Hole + 5.0, -10.0, 14.0, Z + Head, Z + Head + 5.0);
	if (bDoor)
	{
		if (Floor == 0) Slab(TEXT("MI_Own_Slab"), -Hole - 25.0, Hole + 25.0, 12.0, 62.0, 0.0, 10.0);   // a step
		return;
	}
	Slab(Frame, -Hole - 5.0, Hole + 5.0, -10.0, 18.0, Z + Sill - 5.0, Z + Sill);
	Slab(Frame, -2.0, 2.0, 0.0, 6.0, Z + Sill, Z + Head);
	Slab(TEXT("M_HouseGlass"), -Hole, Hole, 2.0, 4.0, Z + Sill, Z + Head);
}

void ARANDHomePlot::Rebuild()
{
	if (!GetWorld() || !GetWorld()->IsGameWorld()) return;
	for (const TPair<FName, TObjectPtr<UInstancedStaticMeshComponent>>& One : Parts) if (One.Value) One.Value->ClearInstances();
	for (UPointLightComponent* Lamp : Lamps) if (Lamp) Lamp->DestroyComponent();
	Lamps.Reset();
	const FName Paint(*(FString(TEXT("MI_Own_")) + CoatName(Coat)));
	const FName Inside(TEXT("MI_Own_Inside")), Slab(TEXT("MI_Own_Slab")), Dark(TEXT("MI_Own_Dark")), Deck(TEXT("MI_Own_Deck")), Boards(TEXT("MI_Own_Floor")), Grass(TEXT("MI_ParkGrass"));

	// One way in for every group of rooms: as far south as it goes, and as near the middle as it can be.
	TMap<int32, int32> Doors;
	{
		TArray<int32> Group;
		Group.Init(INDEX_NONE, Cells);
		for (int32 Start = 0; Start < Cells; ++Start)
		{
			if (!Indoors(0, Start % Side, Start / Side) || Group[Start] != INDEX_NONE) continue;
			TArray<int32> Ahead = { Start };
			Group[Start] = Start;
			int32 Best = INDEX_NONE, BestWay = 0;
			double BestScore = 1.0e9;
			bool bStoep = false;
			while (Ahead.Num() > 0)
			{
				const int32 One = Ahead.Pop();
				const int32 X = One % Side, Y = One / Side;
				for (int32 Way = 0; Way < 4; ++Way)
				{
					const int32 NX = X + PlotWays[Way].X, NY = Y + PlotWays[Way].Y;
					const TCHAR Next = Seen(0, NX, NY);
					if (IsRoom(Next))
					{
						if (int32& Mark = Group[NY * Side + NX]; Mark == INDEX_NONE) { Mark = Start; Ahead.Add(NY * Side + NX); }
						continue;
					}
					bStoep |= Next == TEXT('D');
					if (Next == TEXT('P') || Next == TEXT('T') || Next == TEXT('G') || Next == TEXT('N')) continue;
					const double Score = (Way == 1 ? 0.0 : Way == 3 ? 200.0 : 100.0) - Y * 10.0 + FMath::Abs(X - 4.5);
					if (Score < BestScore) { BestScore = Score; Best = One; BestWay = Way; }
				}
			}
			if (Best != INDEX_NONE && !bStoep) Doors.Add(Best, BestWay); // a stoep has its own door
		}
	}

	const int32 Top = Shown < 0 ? Floors - 1 : Shown;
	for (int32 Floor = 0; Floor <= Top; ++Floor) for (int32 Square = 0; Square < Cells; ++Square)
	{
		const TCHAR What = At(Floor, Square);
		if (What == Nothing) continue;
		const int32 X = Square % Side, Y = Square / Side;
		const FVector C = Middle(Square) - GetActorLocation();
		const double X0 = C.X - HalfCell, X1 = C.X + HalfCell, Y0 = C.Y - HalfCell, Y1 = C.Y + HalfCell, Z = GroundZ + Floor * StoreyZ;
		const bool bRoom = IsRoom(What);
		const bool bLid = Shown < 0;
		// The floor. Round the top of the stairs it leaves the way open.
		if (bRoom || What == TEXT('D'))
		{
			const FName Skin = bRoom ? Boards : Deck;
			if (Floor == 0) Box(Skin, X0, X1, Y0, Y1, 0.0, Z);
			else if (What == TEXT('U'))
			{
				Box(Skin, X0 + 135.0, X1, Y0, Y1, Z - 4.0, Z);
				Box(Inside, X0 + 135.0, X1, Y0, Y1, Z - 30.0, Z - 4.0);
				Box(Skin, X0, X0 + 135.0, Y0, Y0 + 24.0, Z - 4.0, Z);
				Box(Inside, X0, X0 + 135.0, Y0, Y0 + 24.0, Z - 30.0, Z - 4.0);
				Box(Dark, X0 + 135.0, X0 + 139.0, Y0 + 130.0, Y1 - 8.0, Z + 86.0, Z + 92.0);
				for (int32 k = 0; k < 5; ++k) Box(Dark, X0 + 135.0, X0 + 139.0, Y0 + 130.0 + k * 64.0, Y0 + 134.0 + k * 64.0, Z, Z + 86.0);
			}
			else
			{
				Box(Skin, X0, X1, Y0, Y1, Z - 4.0, Z);
				Box(Inside, X0, X1, Y0, Y1, Z - 30.0, Z - 4.0);
			}
		}
		const bool bCovered = Floor == 0 && At(1, Square) != Nothing;
		if ((bRoom || What == TEXT('G')) && !bCovered && bLid)
		{
			// A flat roof, with a lip where it ends. It goes over the car's nose as well.
			const double Over = What == TEXT('G') ? 130.0 : 26.0;
			const auto Open = [&](int32 Way) { const TCHAR Next = Seen(Floor, X + PlotWays[Way].X, Y + PlotWays[Way].Y); return !IsRoom(Next) && Next != TEXT('G'); };
			const double R1 = X1 + (Open(0) ? 26.0 : 0.0), R0 = X0 - (Open(2) ? 26.0 : 0.0), S1 = Y1 + (Open(1) ? Over : 0.0), S0 = Y0 - (Open(3) ? 26.0 : 0.0), Up = Z + RoomZ;
			Box(Inside, R0, R1, S0, S1, Up, Up + 4.0);
			Box(Slab, R0, R1, S0, S1, Up + 4.0, Up + 26.0);
			if (Open(0)) Box(Dark, R1, R1 + 4.0, S0 - 4.0, S1 + 4.0, Up - 4.0, Up + 34.0);
			if (Open(2)) Box(Dark, R0 - 4.0, R0, S0 - 4.0, S1 + 4.0, Up - 4.0, Up + 34.0);
			if (Open(1)) Box(Dark, R0, R1, S1, S1 + 4.0, Up - 4.0, Up + 34.0);
			if (Open(3)) Box(Dark, R0, R1, S0 - 4.0, S0, Up - 4.0, Up + 34.0);
		}
		if (bRoom)
		{
			for (int32 Way = 0; Way < 4; ++Way)
			{
				const int32 NX = X + PlotWays[Way].X, NY = Y + PlotWays[Way].Y;
				const TCHAR Next = Seen(Floor, NX, NY);
				if (!IsRoom(Next))
				{
					Wall(Floor, X, Y, Way, Next == TEXT('D') || Next == TEXT('G') || (Floor == 0 && Doors.Contains(Square) && Doors[Square] == Way));
					continue;
				}
				// Two different rooms: a wall with a way through. The same kind is one big room. Each wall is put up once.
				if (Way > 1 || Next == What) continue;
				const bool bAcross = Way == 0; // the wall runs north to south
				const double Line = bAcross ? X1 : Y1, A0 = bAcross ? Y0 : X0, A1 = bAcross ? Y1 : X1, M = (A0 + A1) / 2.0;
				const auto Piece = [&](double A, double B, double Low, double High) { if (bAcross) Box(Inside, Line - 6.0, Line + 6.0, A, B, Low, High); else Box(Inside, A, B, Line - 6.0, Line + 6.0, Low, High); };
				Piece(A0, M - 65.0, Z, Z + RoomZ);
				Piece(M + 65.0, A1, Z, Z + RoomZ);
				Piece(M - 65.0, M + 65.0, Z + 230.0, Z + RoomZ);
			}
			if (Lamps.Num() < 24)
			{
				UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
				Lamp->SetupAttachment(RootComponent);
				Lamp->SetRelativeLocation(FVector(C.X, C.Y, Z + RoomZ - 45.0));
				Lamp->SetIntensityUnits(ELightUnits::Candelas);
				Lamp->SetIntensity(9.0f);
				Lamp->SetAttenuationRadius(520.0f);
				Lamp->SetLightColor(FLinearColor(1.0f, 0.80f, 0.58f));
				Lamp->SetCastShadows(false);
				Lamp->MaxDrawDistance = 3200.0f;
				Lamp->MaxDistanceFadeRange = 600.0f;
				Lamp->RegisterComponent();
				Lamps.Add(Lamp);
			}
			Box(TEXT("M_HouseLamp"), C.X - 30.0, C.X + 30.0, C.Y - 30.0, C.Y + 30.0, Z + RoomZ - 5.0, Z + RoomZ);
		}
		const auto Stand = [&](const TCHAR* Mesh, float Yaw, double Scale, double Low)
		{
			if (UInstancedStaticMeshComponent* To = Part(Mesh, NAME_None)) To->AddInstance(FTransform(FRotator(0.0f, Yaw, 0.0f), FVector(C.X, C.Y, Low), FVector(Scale)));
		};
		const float Turn = 90.0f * ((X * 7 + Y * 5) % 4);
		switch (What)
		{
		case TEXT('L'): Stand(TEXT("SM_OwnLounge"), Turn, 1.0, Z); break;
		case TEXT('K'): Stand(TEXT("SM_OwnKitchen"), Turn, 1.0, Z); break;
		case TEXT('B'): Stand(TEXT("SM_OwnBedroom"), 0.0f, 1.0, Z); break;
		case TEXT('S'): Stand(TEXT("SM_OwnStudy"), 180.0f, 1.0, Z); break;
		case TEXT('U'):
			for (int32 k = 0; Floor == 0 && k < 15; ++k) Box(Boards, X0 + 10.0, X0 + 130.0, Y1 - 14.0 - (k + 1) * 24.0, Y1 - 14.0 - k * 24.0, k > 1 ? Z + (k - 1) * 22.0 : Z, Z + (k + 1) * 22.0);
			break;
		case TEXT('G'):
		{
			Box(Slab, X0, X1, Y0, Y1, 0.0, 8.0);
			for (const int32 Way : { 0, 2, 3 })
			{
				const TCHAR Next = Seen(0, X + PlotWays[Way].X, Y + PlotWays[Way].Y);
				if (IsRoom(Next) || Next == TEXT('G')) continue; // the room has a wall there already, and two garages are one
				if (Way == 0) Box(Paint, X1 - 16.0, X1, Y0, Y1, 0.0, Z + RoomZ);
				else if (Way == 2) Box(Paint, X0, X0 + 16.0, Y0, Y1, 0.0, Z + RoomZ);
				else Box(Paint, X0, X1, Y0, Y0 + 16.0, 0.0, Z + RoomZ);
			}
			break;
		}
		case TEXT('D'):
			for (int32 Way = 0; Floor == 1 && Way < 4; ++Way)
			{
				// A balcony has a rail wherever there is a drop.
				if (Seen(1, X + PlotWays[Way].X, Y + PlotWays[Way].Y) != Nothing) continue;
				const FVector2D N(PlotWays[Way]), M = FVector2D(C) + N * (HalfCell - 5.0), T(FMath::Abs(N.Y), FMath::Abs(N.X));
				const FVector2D E = T * HalfCell + FVector2D(FMath::Abs(N.X), FMath::Abs(N.Y)) * 2.0;
				Box(TEXT("M_HouseGlass"), M.X - E.X, M.X + E.X, M.Y - E.Y, M.Y + E.Y, Z + 6.0, Z + 98.0);
				Box(Dark, M.X - E.X - 1.0, M.X + E.X + 1.0, M.Y - E.Y - 1.0, M.Y + E.Y + 1.0, Z + 98.0, Z + 104.0);
				Box(Dark, M.X - E.X - 1.0, M.X + E.X + 1.0, M.Y - E.Y - 1.0, M.Y + E.Y + 1.0, Z - 30.0, Z + 6.0);
			}
			break;
		case TEXT('P'):
			Box(TEXT("M_Pool"), X0, X1, Y0, Y1, 0.0, 44.0);
			Box(TEXT("Stop"), X0, X1, Y0, Y1, 0.0, 130.0);
			for (int32 Way = 0; Way < 4; ++Way)
			{
				if (Seen(0, X + PlotWays[Way].X, Y + PlotWays[Way].Y) == TEXT('P')) continue;
				const FVector2D N(PlotWays[Way]), M = FVector2D(C) + N * (HalfCell - 14.0);
				const FVector2D E = FVector2D(FMath::Abs(N.Y), FMath::Abs(N.X)) * HalfCell + FVector2D(FMath::Abs(N.X), FMath::Abs(N.Y)) * 14.0;
				Box(Slab, M.X - E.X, M.X + E.X, M.Y - E.Y, M.Y + E.Y, 0.0, 52.0);
			}
			break;
		case TEXT('N'):
			Box(TEXT("MI_Own_Terracotta"), X0 + 40.0, X1 - 40.0, Y0 + 40.0, Y1 - 40.0, 0.0, 26.0);
			for (int32 k = 0; k < 9; ++k)
			{
				static const TCHAR* const Bed[] = { TEXT("SM_Shrub2"), TEXT("SM_Shrub1"), TEXT("SM_Aloe1") };
				if (UInstancedStaticMeshComponent* To = Part(Bed[(k + Square) % 3], NAME_None)) To->AddInstance(FTransform(FRotator(0.0f, 53.0f * k, 0.0f), FVector(X0 + 90.0 + (k % 3) * 110.0, Y0 + 90.0 + (k / 3) * 110.0, 24.0), FVector(0.45 + 0.05 * (k % 4))));
			}
			break;
		case TEXT('T'): Stand((X + Y) % 2 ? TEXT("SM_Plane2") : TEXT("SM_Jacaranda2"), 37.0f * Square, 0.62, 0.0); break;
		case TEXT('V'): Box(TEXT("MI_Paving"), X0, X1, Y0, Y1, 0.0, 5.0); break;
		default: break;
		}
	}
	MoveBed();
}

/** The place to rest is the first bedroom. Without one there is nowhere to lie down. */
void ARANDHomePlot::MoveBed()
{
	ARANDProperty* Deeds = nullptr;
	for (TActorIterator<ARANDProperty> It(GetWorld()); It; ++It) if (It->PropertyName == URANDHomeComponent::Plot) Deeds = *It;
	if (!Deeds) return;
	const int32 Bed = Plan.Find(TEXT("B"), ESearchCase::CaseSensitive);
	Deeds->SetBed(Bed != INDEX_NONE, Bed == INDEX_NONE ? GetEntrance() : Middle(Bed % Cells) + FVector(0.0, 0.0, GroundZ + (Bed / Cells) * StoreyZ + 90.0));
}

int32 ARANDHomePlot::GetNumBoxes() const
{
	int32 Out_ = 0;
	for (const TPair<FName, TObjectPtr<UInstancedStaticMeshComponent>>& One : Parts) if (One.Value) Out_ += One.Value->GetInstanceCount();
	return Out_;
}

// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDCity.h"
#include "RANDRoads.h"


namespace
{
	bool LeftOut(bool bAcross, int32 I, int32 J)
	{
		if (bAcross) return (J == 8 && (I == 5 || I == 6)) || (J == 2 && (I == 6 || I == 7));   // the estate; the park
		return (I == 6 && (J == 7 || J == 8)) || (I == 7 && (J == 1 || J == 2)) || (I == 2 && J == 9); // the estate; the park; the depot
	}
}

bool URANDCity::HasPiece(bool bAcross, int32 I, int32 J)
{
	return I >= 0 && J >= 0 && I < (bAcross ? RANDStreets::N - 1 : RANDStreets::N) && J < (bAcross ? RANDStreets::N : RANDStreets::N - 1) && !LeftOut(bAcross, I, J);
}

bool URANDCity::CanGo(int32 I, int32 J, int32 Dir)
{
	switch (Dir)
	{
	case 0: return HasPiece(true, I, J);
	case 1: return HasPiece(false, I, J);
	case 2: return HasPiece(true, I - 1, J);
	default: return HasPiece(false, I, J - 1);
	}
}

bool URANDCity::HasCrossing(int32 I, int32 J)
{
	return CanGo(I, J, 0) || CanGo(I, J, 1) || CanGo(I, J, 2) || CanGo(I, J, 3);
}

TArray<float> URANDCity::LinesX() { TArray<float> Out; for (const double V : RANDStreets::X) Out.Add(static_cast<float>(V)); return Out; }
TArray<float> URANDCity::LinesY() { TArray<float> Out; for (const double V : RANDStreets::Y) Out.Add(static_cast<float>(V)); return Out; }

TArray<FVector4> URANDCity::Blocks()
{
	// Cells with no street between them are one block.
	constexpr int32 C = RANDStreets::N - 1;
	int32 Of[C * C];
	for (int32 i = 0; i < C * C; ++i) Of[i] = i;
	const auto Join = [&Of](int32 A, int32 B) { const int32 From = Of[B], To = Of[A]; for (int32& O : Of) if (O == From) O = To; };
	for (int32 i = 0; i < C; ++i) for (int32 j = 0; j < C; ++j)
	{
		if (i > 0 && !HasPiece(false, i, j)) Join(i - 1 + j * C, i + j * C);
		if (j > 0 && !HasPiece(true, i, j)) Join(i + (j - 1) * C, i + j * C);
	}
	TArray<FVector4> Out;
	for (int32 Block = 0; Block < C * C; ++Block)
	{
		FBox2D Box(ForceInit);
		for (int32 i = 0; i < C; ++i) for (int32 j = 0; j < C; ++j)
		{
			if (Of[i + j * C] == Block) { Box += FVector2D(RANDStreets::X[i], RANDStreets::Y[j]); Box += FVector2D(RANDStreets::X[i + 1], RANDStreets::Y[j + 1]); }
		}
		if (Box.bIsValid) Out.Add(FVector4(Box.Min.X + RANDStreets::RoadWidth / 2, Box.Min.Y + RANDStreets::RoadWidth / 2, Box.Max.X - RANDStreets::RoadWidth / 2, Box.Max.Y - RANDStreets::RoadWidth / 2));
	}
	return Out;
}

ERANDArea URANDCity::AreaAt(FVector2D P)
{
	switch (FRANDRoads::TownAt(P))
	{
	case ERANDTown::Sandton: return ERANDArea::Sandton;
	case ERANDTown::Centurion: return ERANDArea::Centurion;
	case ERANDTown::Highway: if (P.Y < RANDStreets::Y[0] - 3000.0) return ERANDArea::Highway; break;
	default: break;
	}
	if (P.X > RANDStreets::X[5] && P.X < RANDStreets::X[7] && P.Y > RANDStreets::Y[7] && P.Y < RANDStreets::Y[9]) return ERANDArea::Highveld;
	if (P.X >= RANDStreets::X[4] && P.X <= RANDStreets::X[7] && P.Y >= RANDStreets::Y[4] && P.Y <= RANDStreets::Y[7]) return ERANDArea::Marshalltown;
	if (P.X > RANDStreets::X[7])
	{
		if (P.Y < RANDStreets::Y[6]) return P.Y < RANDStreets::Y[1] ? ERANDArea::Parktown : ERANDArea::Hillbrow;
		return P.Y < RANDStreets::Y[10] ? ERANDArea::Maboneng : ERANDArea::CityDeep;
	}
	if (P.Y < RANDStreets::Y[2]) return ERANDArea::Parktown;
	if (P.X >= RANDStreets::X[4]) return P.Y < RANDStreets::Y[4] ? ERANDArea::Braamfontein : ERANDArea::CityDeep;
	if (P.Y < RANDStreets::Y[3]) return ERANDArea::Parktown;
	return P.Y < RANDStreets::Y[7] ? ERANDArea::Fordsburg : ERANDArea::CityDeep;
}

FString URANDCity::AreaName(ERANDArea Area)
{
	switch (Area)
	{
	case ERANDArea::Marshalltown: return TEXT("Marshalltown");
	case ERANDArea::Braamfontein: return TEXT("Braamfontein");
	case ERANDArea::Hillbrow: return TEXT("Hillbrow");
	case ERANDArea::Maboneng: return TEXT("Maboneng");
	case ERANDArea::Fordsburg: return TEXT("Fordsburg");
	case ERANDArea::Parktown: return TEXT("Parktown");
	case ERANDArea::CityDeep: return TEXT("City Deep");
	case ERANDArea::Sandton: return TEXT("Sandton");
	case ERANDArea::Centurion: return TEXT("Centurion");
	case ERANDArea::Highway: return TEXT("The highway");
	default: return TEXT("Highveld Estate");
	}
}

FString URANDCity::StreetName(bool bAcross, int32 Line)
{
	// Johannesburg's own, more or less in their own order.
	static const TCHAR* const Down[RANDStreets::N] = { TEXT("West Ring Road"), TEXT("Ferreira Street"), TEXT("West Street"), TEXT("Sauer Street"), TEXT("Simmonds Street"), TEXT("Harrison Street"),
		TEXT("Loveday Street"), TEXT("Rissik Street"), TEXT("Joubert Street"), TEXT("Eloff Street"), TEXT("Nugget Street"), TEXT("East Ring Road") };
	static const TCHAR* const Across[RANDStreets::N] = { TEXT("North Ring Road"), TEXT("Smit Street"), TEXT("De Villiers Street"), TEXT("Market Street"), TEXT("Commissioner Street"), TEXT("Fox Street"),
		TEXT("Main Street"), TEXT("Marshall Street"), TEXT("Anderson Street"), TEXT("Frederick Street"), TEXT("Village Road"), TEXT("South Ring Road") };
	return Line >= 0 && Line < RANDStreets::N ? (bAcross ? Across : Down)[Line] : TEXT("the street");
}

bool URANDCity::HasRobots(int32 I, int32 J)
{
	int32 Ways = 0;
	for (int32 Dir = 0; Dir < 4; ++Dir) Ways += CanGo(I, J, Dir);
	const ERANDArea Area = AreaAt(FVector2D(RANDStreets::X[I], RANDStreets::Y[J]));
	return Ways >= 3 && ((Area != ERANDArea::Parktown && Area != ERANDArea::CityDeep) || (I + J) % 3 == 0);
}

float URANDCity::SignalOffset(int32 I, int32 J) { return FMath::Frac(1.0f - 0.27f * I - 0.31f * J + 16.0f); }

ERANDSignal URANDCity::SignalFor(float Offset, bool bAcross, double Now)
{
	// M_Robot: lamps that look along X are for the traffic that drives along X, half a round later.
	const double Phase = FMath::Frac(Now / SignalSeconds() + Offset + (bAcross ? 0.5 : 0.0));
	return Phase < SignalGreen() ? ERANDSignal::Green : Phase < SignalGreen() + 0.07 ? ERANDSignal::Amber : ERANDSignal::Red;
}

ERANDSignal URANDCity::Signal(int32 I, int32 J, bool bAcross, double Now) { return SignalFor(SignalOffset(I, J), bAcross, Now); }

int32 URANDCity::Nearest(const double* Lines, double At)
{
	int32 Best = 0;
	for (int32 i = 1; i < RANDStreets::N; ++i) if (FMath::Abs(Lines[i] - At) < FMath::Abs(Lines[Best] - At)) Best = i;
	return Best;
}

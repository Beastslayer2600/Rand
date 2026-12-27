// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDNews.h"
#include "HealthComponent.h"
#include "RANDCharacter.h"
#include "RANDGameMode.h"
#include "RANDHome.h"
#include "RANDProperty.h"
#include "RANDWeatherComponent.h"
#include "TimeComponent.h"
#include "WantedComponent.h"
#include "Engine/World.h"

namespace
{
	/** What a line can be about. */
	struct FCityState
	{
		EHeatLevel Street = EHeatLevel::None, Paper = EHeatLevel::None, Rank = EHeatLevel::None;
		bool bBribed = false, bHouse = false, bPlot = false, bDark = false;
	};

	struct FNewsLine
	{
		bool (*bTrue)(const FCityState&);
		const TCHAR* Board;      // four short lines at most
		const TCHAR* Phone;      // empty: only ever on a board
	};

	// The ones that are about him come first: the first true one goes to the phone.
	const FNewsLine NewsLines[] = {
		{ [](const FCityState& C) { return C.Street >= EHeatLevel::Burned; }, TEXT("POLICE:\nSHOOT ON\nSIGHT"), TEXT("The Reef Ledger: Police told to shoot on sight. Marshalltown shops close early.") },
		{ [](const FCityState& C) { return C.Street >= EHeatLevel::Wanted; }, TEXT("CBD CHASE:\nWHO IS THE\nMAN IN\nTHE SUIT?"), TEXT("Goudstad FM: Police all over the inner city this hour. They would like your dashcam.") },
		{ [](const FCityState& C) { return C.Paper >= EHeatLevel::Manhunt; }, TEXT("HAWKS:\n'WE KNOW\nHIS NAME'"), TEXT("The Reef Ledger: Hawks widen the tender probe. Arrests expected before the budget.") },
		{ [](const FCityState& C) { return C.Rank >= EHeatLevel::Wanted; }, TEXT("RANK BOSS\nMAKES\nTHREAT"), TEXT("Kasi Frequency: Taxi associations trade threats over the Pretoria corridor.") },
		{ [](const FCityState& C) { return C.Paper >= EHeatLevel::Wanted; }, TEXT("HAWKS\nOPEN A\nFILE"), TEXT("The Reef Ledger: Hawks confirm a file on the tender board. Names withheld.") },
		{ [](const FCityState& C) { return C.bHouse; }, TEXT("WHO\nBOUGHT\nHIGHVELD\nHOUSE?"), TEXT("The Reef Ledger, Property: Highveld House sold. The buyer paid at once and asked nothing.") },
		{ [](const FCityState& C) { return C.bPlot; }, TEXT("PARKTOWN:\nNOISE,\nDUST AND\nMONEY"), TEXT("") },
		{ [](const FCityState& C) { return C.bBribed; }, TEXT("SCORE\nSHEET\nTYPED\nTWICE"), TEXT("The Reef Ledger: Committee irregularities on the road contract. Names withheld.") },
		{ [](const FCityState& C) { return C.Paper >= EHeatLevel::Noticed; }, TEXT("TENDERS:\nA LEAK"), TEXT("The Reef Ledger: Somebody at the tender board is talking. Nobody will say who.") },
		{ [](const FCityState& C) { return C.bDark; }, TEXT("DARK\nAGAIN\nTONIGHT"), TEXT("") },
		// And the ones that are always true in this town.
		{ nullptr, TEXT("CLINIC:\nWHERE IS\nTHE R12M?"), TEXT("") }, { nullptr, TEXT("RATES UP.\nSERVICE\nDOWN."), TEXT("") }, { nullptr, TEXT("MAYOR:\n'WHAT\nPOTHOLE?'"), TEXT("") }, { nullptr, TEXT("CABLE\nGANG TAKES\nTHE BRIDGE"), TEXT("") },
		{ nullptr, TEXT("COUNCIL\nBLAMES\nPIGEONS"), TEXT("") }, { nullptr, TEXT("TAXI FARE:\nR2 MORE\nFROM\nMONDAY"), TEXT("") }, { nullptr, TEXT("GOLD\nUNDER\nHILLBROW?"), TEXT("") }, { nullptr, TEXT("ELEVEN\nDAYS OLD,\nWINS R40M"), TEXT("") },
		{ nullptr, TEXT("PONTE\nLIFTS\nWORK\nAGAIN"), TEXT("") }, { nullptr, TEXT("JACARANDAS\n'A HAZARD'"), TEXT("") }, { nullptr, TEXT("MINISTER\nFOUND AT\nBUFFET"), TEXT("") }, { nullptr, TEXT("RAIN AT\nFIVE.\nOBVIOUSLY."), TEXT("") } };

	FCityState ReadCity(const UObject* WorldContext)
	{
		FCityState Out;
		if (const ARANDCharacter* Him = ARANDCharacter::Get(WorldContext))
		{
			const UWantedComponent* Heat = Him->GetWantedComponent();
			Out.Street = Heat->GetHeatLevel(EAgency::SAPS);
			Out.Paper = Heat->GetHeatLevel(EAgency::Hawks);
			Out.Rank = Heat->GetHeatLevel(EAgency::Rivals);
			Out.bBribed = Him->bAcceptedBribe;
		}
		Out.bHouse = ARANDProperty::IsHis(WorldContext, URANDHomeComponent::House);
		Out.bPlot = ARANDProperty::IsHis(WorldContext, URANDHomeComponent::Plot);
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		if (const ARANDGameMode* GM = World ? World->GetAuthGameMode<ARANDGameMode>() : nullptr) Out.bDark = GM->GetWeatherComponent()->IsLoadShedding();
		return Out;
	}
}

FString RANDNews::Poster(const UObject* WorldContext, int32 Pick)
{
	const FCityState CityHere = ReadCity(WorldContext);
	TArray<const FNewsLine*> His, Town;
	for (const FNewsLine& Line : NewsLines)
	{
		if (!Line.bTrue) Town.Add(&Line);
		else if (Line.bTrue(CityHere)) His.Add(&Line);
	}
	const URANDTimeComponent* Clock = URANDTimeComponent::Get(WorldContext);
	const uint32 Roll = HashCombine(GetTypeHash(Pick), GetTypeHash(Clock ? Clock->GetCurrentDay() : 0));
	const TArray<const FNewsLine*>& From = His.Num() > 0 && Roll % 5 < 2 ? His : Town;
	return From[(Roll / 7) % From.Num()]->Board;
}

FString RANDNews::Headline(const UObject* WorldContext)
{
	const FCityState Town = ReadCity(WorldContext);
	for (const FNewsLine& Line : NewsLines) if (Line.bTrue && *Line.Phone && Line.bTrue(Town)) return Line.Phone;
	return TEXT("Goudstad FM: Another quiet day in the inner city. Taxi associations deny a corridor war.");
}

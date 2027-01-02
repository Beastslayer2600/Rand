// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ARANDVehicle;
struct FRANDOffer;

/**
 * RANDGarage: everything that can be done to a car, as price lists. The workshops use it at the
 * counter; in one of his own garages he opens it from the driver's seat with T, and watches the
 * car change behind the list.
 */
namespace RANDGarage
{
	/** Under one of his own roofs, or in front of a workshop. */
	RAND_API bool CanWorkHere(const ARANDVehicle& Car);
	/** Opens the list for this car. */
	RAND_API void Open(ARANDVehicle& Car, int32 First = 0);

	/** The pages of the list. */
	enum { Front, Paint, Trim, Wheels, Bonnet, Driveline, Setup, Num };
	/** The rows of one page. Page is where the rows that lead to another page write which. */
	RAND_API void Fill(ARANDVehicle& Car, const TSharedRef<int32>& Page, TArray<FRANDOffer>& Out);
	/** The looks that Work asks for, put on the parts of a car. */
	struct FTone { const TCHAR* Name; FLinearColor Color; float Metal, Rough; };
	RAND_API const FTone& Finish(int32 Index);
	RAND_API const FTone& Stripe(int32 Index);
	RAND_API const FTone& Rims(int32 Index);
	RAND_API const FTone& Tint(int32 Index);
	RAND_API const FTone& Neon(int32 Index);
	RAND_API const TCHAR* Plate(int32 Index);
	/** The colour and the work on the one car there is one of. */
	RAND_API void DressEgoli(ARANDVehicle& Car);
}

// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "RANDMissionSteps.h"

/**
 * The parts of the story that are played instead of told. Each gives the steps for one of them;
 * the campaign directors put them between the talking. Everything they need to remember lives in
 * the steps themselves and is gone with them.
 */
namespace RANDSetPieces
{
	/** M2: behind the committee man's SUV, by way of a car dealer, to a gate in Parktown. First is the index these steps start at. */
	RAND_API TArray<FRANDStep> Tail(const UObject* Ctx, int32 First);
	/** M3: the other rank wants Mike's queue. Three waves of them. */
	RAND_API TArray<FRANDStep> HoldTheRank(const UObject* Ctx, int32 First);
	/** M6: three containers in the depot, while the power is off and four men walk about. */
	RAND_API TArray<FRANDStep> StockTake(const UObject* Ctx, int32 First);
	/** M7: papers from two ends of town and into the box before it closes, and somebody else wants the same. */
	RAND_API TArray<FRANDStep> BoxCloses(const UObject* Ctx, int32 First);
	/** M9: the city from the roof of Ponte. */
	RAND_API FRANDStep FromTheRoof(const UObject* Ctx);
	/** M11: the Commission. Its questions come out of his own ledger. */
	RAND_API TArray<FRANDStep> Hearing(const UObject* Ctx, int32 First);
}

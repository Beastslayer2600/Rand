// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * What the papers say. The Reef Ledger's posters hang on every second lamp post, the phone gets
 * its headlines, and people in the street repeat them: all from one table, each line only while
 * it is true.
 */
namespace RANDNews
{
	/** The words on a headline board. Pick: which board; the same board says the same thing all day. */
	RAND_API FString Poster(const UObject* WorldContext, int32 Pick);
	/** The most telling line that is true now, for the phone. */
	RAND_API FString Headline(const UObject* WorldContext);
}

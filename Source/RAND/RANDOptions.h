// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** The player's own settings, kept beside Unreal's graphics settings on this PC. */
struct RAND_API FRANDOptions
{
	float Volume = 0.8f;
	float Sensitivity = 1.0f;
	bool bInvertY = false;

	static FRANDOptions& Get();
	void Save() const;

	/** 0 low, 1 medium, 2 high, 3 very high. */
	static void SetQuality(int32 Level);
	static int32 GetQuality();

	/** First start on this PC: a sensible preset for its graphics chip, without a long measurement. */
	static void PickQualityOnce();
};

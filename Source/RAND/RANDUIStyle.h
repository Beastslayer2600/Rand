// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

/** One place for RAND's interface look: warm paper type on near-black, one gold accent. */
namespace RANDUI
{
	inline const FLinearColor Ink(0.012f, 0.011f, 0.010f, 0.88f);
	inline const FLinearColor Paper(0.90f, 0.86f, 0.78f);
	inline const FLinearColor Dim(0.48f, 0.45f, 0.40f);
	inline const FLinearColor Gold(0.95f, 0.62f, 0.12f);
	inline const FLinearColor Good(0.35f, 0.75f, 0.38f);
	inline const FLinearColor Bad(0.85f, 0.16f, 0.10f);

	inline UTextBlock* Text(UWidgetTree* Tree, const FString& Value, float Size, const FLinearColor& Color, bool bBold = false, int32 Tracking = 0)
	{
		UTextBlock* Block = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
		Font.LetterSpacing = Tracking;
		Block->SetFont(Font);
		Block->SetColorAndOpacity(FSlateColor(Color));
		Block->SetText(FText::FromString(Value));
		Block->SetShadowOffset(FVector2D(1.0f, 1.0f));
		Block->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.7f));
		return Block;
	}

	inline UBorder* Panel(UWidgetTree* Tree, const FMargin& Padding, const FLinearColor& Color = Ink, float Radius = 4.0f)
	{
		UBorder* Border = Tree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Border->SetBrush(FSlateRoundedBoxBrush(Color, Radius));
		Border->SetPadding(Padding);
		return Border;
	}
}

// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDNewsTicker.h"
#include "RANDNews.h"
#include "RANDCharacter.h"
#include "WantedComponent.h"
#include "TimeComponent.h"
#include "RANDPhoneWidget.h"
#include "Kismet/GameplayStatics.h"

URANDNewsTicker::URANDNewsTicker()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URANDNewsTicker::BeginPlay()
{
	Super::BeginPlay();
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		Clock->OnHourPassed.AddDynamic(this, &URANDNewsTicker::HandleHourPassed);
	}
}

void URANDNewsTicker::HandleHourPassed(int32, int32 Hour)
{
	if (Hour % 3 != 0) return;
	Broadcast();
}

void URANDNewsTicker::Broadcast()
{
	URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this);
	if (!Phone) return;
	const FString Line = RANDNews::Headline(this);
	if (Line == Last) return; // old news
	Last = Line;
	Phone->ReceiveMessage(TEXT("News"), FText::FromString(Line));
}

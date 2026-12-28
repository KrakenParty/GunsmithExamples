// Copyright Kraken Party Limited. All Rights Reserved.

#include "UI/Replay/SGunsmithReplayList.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Game/Replay/GunsmithReplayPlayerController.h"
#include "GameFramework/PlayerController.h"
#include "Misc/PackageName.h"
#include "Replay/GSReplayData.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "GunsmithReplay"

TMap<TWeakObjectPtr<APlayerController>, TSharedPtr<SGunsmithReplayList>> SGunsmithReplayList::OpenLists;

void SGunsmithReplayList::Construct(const FArguments& InArgs)
{
	Controller = InArgs._Controller;
	
	const TSharedRef<SScrollBox> List = SNew(SScrollBox);
	for (const FString& Name : FGSReplayData::GetSavedReplays())
	{
		FString Map;
		FDateTime Date;
		float Duration = 0.0f;
		if (!FGSReplayData::LoadInfo(FGSReplayData::GetFilePath(Name), Map, Date, Duration))
		{
			continue;
		}
		
		const FString Details = FString::Printf(TEXT("%s   %s   %.1f seconds"), *Date.ToString(TEXT("%d/%m %H:%M:%S")), *FPackageName::GetShortName(Map), Duration);
		List->AddSlot()
		.Padding(0.0f, 2.0f)
		[
			SNew(SButton)
			.OnClicked(this, &SGunsmithReplayList::PlayReplay, Name)
			.ContentPadding(FMargin(10.0f, 6.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.Text(FText::FromString(Name))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.Text(FText::FromString(Details))
				]
			]
		];
	}
	
	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBox)
		.WidthOverride(620.0f)
		.MaxDesiredHeight(640.0f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(FLinearColor(0.01f, 0.01f, 0.015f, 0.92f))
			.Padding(16.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 10.0f)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
					.Text(LOCTEXT("Replays", "Replays (L to close)"))
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				[
					List
				]
			]
		]
	];
}

void SGunsmithReplayList::Toggle(APlayerController* Controller)
{
	UGameViewportClient* Viewport = Controller ? Controller->GetWorld()->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}
	
	if (OpenLists.Contains(Controller))
	{
		Close(Controller);
		return;
	}
	
	const TSharedPtr<SGunsmithReplayList> List = SNew(SGunsmithReplayList).Controller(Controller);
	OpenLists.Add(Controller, List);
	Viewport->AddViewportWidgetContent(List.ToSharedRef(), 20);
	
	Controller->SetShowMouseCursor(true);
	Controller->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
}

void SGunsmithReplayList::Close(APlayerController* Controller)
{
	TSharedPtr<SGunsmithReplayList> List;
	if (!OpenLists.RemoveAndCopyValue(Controller, List))
	{
		return;
	}
	
	if (UGameViewportClient* Viewport = Controller->GetWorld()->GetGameViewport())
	{
		Viewport->RemoveViewportWidgetContent(List.ToSharedRef());
	}
	
	// The replay controller handles its own cursor
	if (!Controller->IsA<AGunsmithReplayPlayerController>())
	{
		Controller->SetShowMouseCursor(false);
		Controller->SetInputMode(FInputModeGameOnly());
	}
}

FReply SGunsmithReplayList::PlayReplay(FString Name) const
{
	if (Controller.IsValid())
	{
		AGunsmithReplayPlayerController::OpenReplay(Controller.Get(), Name);
	}
	
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE

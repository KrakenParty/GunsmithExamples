// Copyright Kraken Party Limited. All Rights Reserved.

#include "UI/Replay/SGunsmithReplayTimeline.h"

#include "Engine/World.h"
#include "Game/Replay/GunsmithReplayPlayerController.h"
#include "Rendering/DrawElements.h"
#include "Replay/GSReplayPlayerSubsystem.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "GunsmithReplay"

void SGunsmithReplayTimelineBar::Construct(const FArguments& InArgs)
{
	Controller = InArgs._Controller;
	SetCursor(EMouseCursor::Hand);
}

int32 SGunsmithReplayTimelineBar::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect, FSlateWindowElementList& OutElements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const
{
	const UGSReplayPlayerSubsystem* Replay = SGunsmithReplayTimeline::GetReplay(Controller);
	const float Duration = Replay && Replay->GetData() ? Replay->GetData()->GetDuration() : 0.0f;
	if (Duration <= 0.0f)
	{
		return LayerId;
	}
	
	const float Width = Geometry.GetLocalSize().X;
	const float Height = Geometry.GetLocalSize().Y;
	const float PixelsPerSecond = Width / Duration;
	const float BarY = Height * 0.5f - 3.0f;
	
	DrawBox(OutElements, LayerId, Geometry, 0.0f, BarY, Width, 6.0f, FLinearColor(1.0f, 1.0f, 1.0f, 0.2f));
	DrawBox(OutElements, LayerId + 1, Geometry, 0.0f, BarY, Replay->GetTime() * PixelsPerSecond, 6.0f, FLinearColor(1.0f, 0.45f, 0.1f, 0.9f));
	
	float LoopStart = 0.0f;
	float LoopEnd = 0.0f;
	if (Replay->GetLoop(LoopStart, LoopEnd))
	{
		DrawBox(OutElements, LayerId + 2, Geometry, LoopStart * PixelsPerSecond, BarY - 5.0f, (LoopEnd - LoopStart) * PixelsPerSecond, 3.0f, FLinearColor(0.3f, 0.8f, 1.0f, 0.9f));
	}
	
	for (const FGSReplayMarker& Marker : Replay->GetData()->Markers)
	{
		DrawBox(OutElements, LayerId + 3, Geometry, Marker.Time * PixelsPerSecond - 1.5f, 3.0f, 3.0f, Height - 6.0f, FLinearColor(1.0f, 0.85f, 0.2f));
	}
	
	for (const FGunsmithReplayCameraKey& Key : Controller->GetCameraKeys())
	{
		DrawBox(OutElements, LayerId + 3, Geometry, Key.Time * PixelsPerSecond - 3.0f, Height - 8.0f, 6.0f, 6.0f, FLinearColor(0.4f, 1.0f, 0.5f));
	}
	
	DrawBox(OutElements, LayerId + 4, Geometry, Replay->GetTime() * PixelsPerSecond - 2.0f, 1.0f, 4.0f, Height - 2.0f, FLinearColor::White);
	return LayerId + 4;
}

FReply SGunsmithReplayTimelineBar::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	
	SeekToMouse(Geometry, MouseEvent);
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SGunsmithReplayTimelineBar::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Unhandled();
}

FReply SGunsmithReplayTimelineBar::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	if (!HasMouseCapture())
	{
		return FReply::Unhandled();
	}
	
	SeekToMouse(Geometry, MouseEvent);
	return FReply::Handled();
}

void SGunsmithReplayTimelineBar::SeekToMouse(const FGeometry& Geometry, const FPointerEvent& MouseEvent) const
{
	UGSReplayPlayerSubsystem* Replay = SGunsmithReplayTimeline::GetReplay(Controller);
	if (Replay && Replay->GetData())
	{
		const float Alpha = Geometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()).X / FMath::Max(Geometry.GetLocalSize().X, 1.0f);
		Replay->Seek(FMath::Clamp(Alpha, 0.0f, 1.0f) * Replay->GetData()->GetDuration());
	}
}

void SGunsmithReplayTimelineBar::DrawBox(FSlateWindowElementList& OutElements, int32 LayerId, const FGeometry& Geometry, float X, float Y, float Width, float Height, const FLinearColor& Color)
{
	FSlateDrawElement::MakeBox(OutElements, LayerId, Geometry.ToPaintGeometry(FVector2f(Width, Height), FSlateLayoutTransform(FVector2f(X, Y))), FCoreStyle::Get().GetBrush("GenericWhiteBox"), ESlateDrawEffect::None, Color);
}

void SGunsmithReplayTimeline::Construct(const FArguments& InArgs)
{
	Controller = InArgs._Controller;
	SetVisibility(EVisibility::SelfHitTestInvisible);
	
	const FText Controls = LOCTEXT("Controls",
		"Space play   Left/Right 5 seconds   ,/. one frame   Up/Down speed   [ ] markers   M add marker   I/O loop   Backspace clear loop\n"
		"Right mouse + WASD QE fly   Wheel zoom   1-9 follow a player   F free camera   C add camera key   Delete remove key   P play camera path   H hide   L replays");
	
	ChildSlot
	.VAlign(VAlign_Bottom)
	.Padding(24.0f)
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
		.BorderBackgroundColor(FLinearColor(0.01f, 0.01f, 0.015f, 0.75f))
		.Padding(16.0f, 10.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
					.Text(this, &SGunsmithReplayTimeline::GetTimeText)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
					.Text(this, &SGunsmithReplayTimeline::GetStateText)
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SGunsmithReplayTimelineBar)
				.Controller(Controller)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
				.ColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.6f))
				.Text(Controls)
			]
		]
	];
}

UGSReplayPlayerSubsystem* SGunsmithReplayTimeline::GetReplay(const TWeakObjectPtr<AGunsmithReplayPlayerController>& Controller)
{
	const UWorld* World = Controller.IsValid() ? Controller->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UGSReplayPlayerSubsystem>() : nullptr;
}

FText SGunsmithReplayTimeline::GetTimeText() const
{
	const UGSReplayPlayerSubsystem* Replay = GetReplay(Controller);
	if (!Replay || !Replay->GetData())
	{
		return LOCTEXT("Missing", "This replay couldn't be loaded");
	}
	
	return FText::FromString(FString::Printf(TEXT("%.2f / %.2f   %s"), Replay->GetTime(), Replay->GetData()->GetDuration(), *Replay->GetReplayName()));
}

FText SGunsmithReplayTimeline::GetStateText() const
{
	const UGSReplayPlayerSubsystem* Replay = GetReplay(Controller);
	if (!Replay || !Replay->GetData())
	{
		return FText::GetEmpty();
	}
	
	FString Camera = TEXT("Free camera");
	if (Controller->GetCameraMode() == EGunsmithReplayCameraMode::Path)
	{
		Camera = TEXT("Camera path");
	}
	else if (Controller->GetCameraMode() == EGunsmithReplayCameraMode::Follow)
	{
		Camera = FString::Printf(TEXT("Following player %d"), Controller->GetFollowedPlayerIndex() + 1);
	}
	
	return FText::FromString(FString::Printf(TEXT("%s   %gx   %s"), Replay->IsPaused() ? TEXT("Paused") : TEXT("Playing"), Replay->GetSpeed(), *Camera));
}

#undef LOCTEXT_NAMESPACE

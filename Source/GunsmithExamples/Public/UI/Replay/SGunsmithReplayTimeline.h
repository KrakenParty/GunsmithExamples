// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class AGunsmithReplayPlayerController;
class UGSReplayPlayerSubsystem;

// The bar that shows the loop, markers and camera keys, and can be dragged to any time
class GUNSMITHEXAMPLES_API SGunsmithReplayTimelineBar : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGunsmithReplayTimelineBar) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AGunsmithReplayPlayerController>, Controller)
	SLATE_END_ARGS()
	
	void Construct(const FArguments& InArgs);
	
	// SWidget Begin
	virtual FVector2D ComputeDesiredSize(float LayoutScale) const override { return FVector2D(400.0, 28.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect, FSlateWindowElementList& OutElements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
	// SWidget End

private:
	TWeakObjectPtr<AGunsmithReplayPlayerController> Controller;
	
	void SeekToMouse(const FGeometry& Geometry, const FPointerEvent& MouseEvent) const;
	static void DrawBox(FSlateWindowElementList& OutElements, int32 LayerId, const FGeometry& Geometry, float X, float Y, float Width, float Height, const FLinearColor& Color);
};

class GUNSMITHEXAMPLES_API SGunsmithReplayTimeline : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SGunsmithReplayTimeline) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AGunsmithReplayPlayerController>, Controller)
	SLATE_END_ARGS()
	
	void Construct(const FArguments& InArgs);
	
	static UGSReplayPlayerSubsystem* GetReplay(const TWeakObjectPtr<AGunsmithReplayPlayerController>& Controller);

private:
	TWeakObjectPtr<AGunsmithReplayPlayerController> Controller;
	
	FText GetTimeText() const;
	FText GetStateText() const;
};

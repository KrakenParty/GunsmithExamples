// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APlayerController;

// Lists every saved replay, newest first. Clicking one plays it
class GUNSMITHEXAMPLES_API SGunsmithReplayList : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SGunsmithReplayList) {}
		SLATE_ARGUMENT(TWeakObjectPtr<APlayerController>, Controller)
	SLATE_END_ARGS()
	
	void Construct(const FArguments& InArgs);
	
	static void Toggle(APlayerController* Controller);
	static void Close(APlayerController* Controller);

private:
	TWeakObjectPtr<APlayerController> Controller;
	
	static TMap<TWeakObjectPtr<APlayerController>, TSharedPtr<SGunsmithReplayList>> OpenLists;
	
	FReply PlayReplay(FString Name) const;
};

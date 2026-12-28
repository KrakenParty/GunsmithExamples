// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GunsmithReplayPlayerController.generated.h"

class SGunsmithReplayTimeline;
class UGSReplayPlayerSubsystem;

enum class EGunsmithReplayCameraMode : uint8
{
	// Flown around by the viewer
	Free,
	// Stays behind one of the recorded players
	Follow,
	// Moves smoothly between the saved camera keys
	Path
};

struct FGunsmithReplayCameraKey
{
	float Time = 0.0f;
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	float FieldOfView = 80.0f;
};

/**
 *	Controls the playback, camera and timeline while watching a replay
 */
UCLASS()
class GUNSMITHEXAMPLES_API AGunsmithReplayPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGunsmithReplayPlayerController();
	
	// APlayerController Begin
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PlayerTick(float DeltaTime) override;
	// UpdateCamera sets the rotation instead
	virtual void UpdateRotation(float DeltaTime) override {}
	// APlayerController End
	
	// Opens a replay in the map that it was recorded in
	static bool OpenReplay(const UObject* WorldContextObject, const FString& Name);
	
	// Pauses at each time in seconds and saves a screenshot. Uses the camera path if there is one
	void TakeScreenshots(const TArray<float>& Times);
	
	EGunsmithReplayCameraMode GetCameraMode() const { return CameraMode; }
	int32 GetFollowedPlayerIndex() const { return FollowedPlayerIndex; }
	const TArray<FGunsmithReplayCameraKey>& GetCameraKeys() const { return CameraKeys; }

private:
	EGunsmithReplayCameraMode CameraMode = EGunsmithReplayCameraMode::Free;
	int32 FollowedPlayerIndex = INDEX_NONE;
	float MoveSpeed = 600.0f;
	float FieldOfView = 80.0f;
	float FollowDistance = 280.0f;
	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	FVector CameraVelocity = FVector::ZeroVector;
	bool bHasFramedFirstPlayer = false;
	TArray<FGunsmithReplayCameraKey> CameraKeys;
	TSharedPtr<SGunsmithReplayTimeline> Timeline;
	TArray<float> ScreenshotTimes;
	int32 SettleFramesLeft = 0;
	
	void UpdatePlayback(UGSReplayPlayerSubsystem& Replay);
	void UpdateCamera(const UGSReplayPlayerSubsystem& Replay, float DeltaTime);
	void UpdateCameraKeys(const UGSReplayPlayerSubsystem& Replay);
	void UpdateFreeCamera(float DeltaTime);
	void FrameFirstPlayer(const UGSReplayPlayerSubsystem& Replay);
	bool GetFollowView(const UGSReplayPlayerSubsystem& Replay, FVector& OutLocation, FRotator& OutRotation) const;
	bool GetPathView(float Time, FGunsmithReplayCameraKey& OutView) const;
	void SetCursorHidden(bool bIsHidden);
	void UpdateScreenshots(UGSReplayPlayerSubsystem& Replay);
	
	void LoadCameraKeys(const UGSReplayPlayerSubsystem& Replay);
	void SaveCameraKeys(const UGSReplayPlayerSubsystem& Replay) const;
	static FString GetCameraFilePath(const FString& ReplayName);
};

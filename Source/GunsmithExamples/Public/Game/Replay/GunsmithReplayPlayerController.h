// Copyright Kraken Party Limited. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GunsmithReplayPlayerController.generated.h"

class SGunsmithReplayTimeline;
class UGSReplayPlayerSubsystem;
struct FGSReplayData;

enum class EGunsmithReplayCameraMode : uint8
{
	// Flown around by the viewer
	Free,
	// Follows one of the recorded players, and can orbit around them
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
	float FollowDistance = 180.0f;
	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	FVector CameraVelocity = FVector::ZeroVector;
	
	// While orbiting, the camera keeps its own direction instead of turning with the followed player's aim. Pitch and yaw in degrees
	bool bIsOrbiting = false;
	FVector2D OrbitTarget = FVector2D::ZeroVector;
	FVector2D OrbitAngles = FVector2D::ZeroVector;
	FVector2D OrbitOffsetFromAim = FVector2D::ZeroVector;
	FVector2D OrbitRate = FVector2D::ZeroVector;
	float OrbitAlpha = 0.0f;
	float OrbitAlphaRate = 0.0f;
	
	// Added to the followed player's location at each of their recorded keys, to smooth the camera
	TArray<FVector> FollowOffsets;
	int32 FollowOffsetsPlayerIndex = INDEX_NONE;
	
	bool bHasFramedFirstPlayer = false;
	TArray<FGunsmithReplayCameraKey> CameraKeys;
	TSharedPtr<SGunsmithReplayTimeline> Timeline;
	TArray<float> ScreenshotTimes;
	int32 SettleFramesLeft = 0;
	
	void UpdatePlayback(UGSReplayPlayerSubsystem& Replay);
	void UpdateCamera(const UGSReplayPlayerSubsystem& Replay, float DeltaTime);
	void UpdateCameraKeys(const UGSReplayPlayerSubsystem& Replay);
	void UpdateFreeCamera(float DeltaTime);
	void FollowPlayer(int32 PlayerIndex);
	void UpdateFollowCamera(const UGSReplayPlayerSubsystem& Replay, float DeltaTime);
	void UpdateOrbit(const FRotator& Aim, float DeltaTime);
	FVector2D GetLookInput() const;
	void BuildFollowOffsets(const FGSReplayData& Data);
	void SmoothFollowedKeys(const FGSReplayData& Data, int32 FirstKey, int32 NumKeys);
	static TBitArray<> FindKeysInAir(const TArray<double>& Times, const TArray<double>& Heights, double Gravity);
	static TArray<double> SmoothValues(const TArray<double>& Times, const TArray<double>& Values, double Length);
	void FrameFirstPlayer(const UGSReplayPlayerSubsystem& Replay);
	bool GetPathView(float Time, FGunsmithReplayCameraKey& OutView) const;
	void SetCursorHidden(bool bIsHidden);
	void UpdateScreenshots(UGSReplayPlayerSubsystem& Replay);
	
	void LoadCameraKeys(const UGSReplayPlayerSubsystem& Replay);
	void SaveCameraKeys(const UGSReplayPlayerSubsystem& Replay) const;
	static FString GetCameraFilePath(const FString& ReplayName);
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "GameFramework/GameModeBase.h"
#include "FPSAnimTestProps.h"
#include "FPSAnimTestAnimInstance.h"
#include "FPSAnimTestCharacter.generated.h"

class UCameraComponent;
class UAnimSequence;
class AFPSAnimTestFlashlight;
class AFPSAnimTestFuelCan;
class AFPSAnimTestStation;
class AFPSAnimTestDrownedDummy;
class AFPSAnimTestCCTVCamera;
class UFPSAnimTestAnimInstance;

DECLARE_LOG_CATEGORY_EXTERN(LogFPSAnimTest, Log, All);

/** Full-body action layer state. Pure animation playback - no gameplay rules. */
UENUM()
enum class EFPSAct : uint8 { None, Queue };

UENUM()
enum class EFPSFlash : uint8 { Belt, Equipping, Held, Raising, Raised, Lowering, Sweeping, Unequipping };

/** Prop hook on a queued clip (only acts when the prop is actually there). */
UENUM()
enum class EFPSClipEvent : uint8 { None, PickCan, PutCan };

USTRUCT()
struct FFPSQueuedClip
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UAnimSequence> Seq = nullptr;
	bool bLoop = false;
	EFPSClipEvent Event = EFPSClipEvent::None;
};

/**
 * First-person Manny for animation testing only (no gameplay systems).
 * WASD walk, Shift run, mouse look. E plays the animation of the station in front of you, Q plays
 * Repair_Fail while repairing, F equips / unequips the flashlight, hold right mouse to raise it,
 * Tab opens a menu that plays any clip on your own body, 1-4 / L drive the Drowned dummy.
 */
UCLASS(Blueprintable)
class FPSANIMTEST_API AFPSAnimTestCharacter : public ACharacter
{
	GENERATED_BODY()
public:
	AFPSAnimTestCharacter();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera") TObjectPtr<UCameraComponent> Camera;
	/** Invisible copy of the body that only casts the shadow (the visible mesh hides its head for the FPS camera). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera") TObjectPtr<USkeletalMeshComponent> ShadowMesh;
	UPROPERTY(EditAnywhere, Category = "Camera") float EyeForward = 9.f;
	UPROPERTY(EditAnywhere, Category = "Camera") float EyeUp = 7.f;
	UPROPERTY(EditAnywhere, Category = "Camera") float MouseSensitivity = 1.0f;
	/** v5 mocap cycles: walk 239, back 222, strafe 211, run 446, carry 206 cm/s planted-foot speed; play rate follows the speed. */
	UPROPERTY(EditAnywhere, Category = "Movement") float WalkSpeed = 235.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float RunSpeed = 446.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float BackSpeed = 185.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float SideSpeed = 195.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float CarrySpeed = 180.f;

	UPROPERTY(EditAnywhere, Category = "Anims|Chair") TObjectPtr<UAnimSequence> SitDown;
	UPROPERTY(EditAnywhere, Category = "Anims|Chair") TObjectPtr<UAnimSequence> SitIdle;
	UPROPERTY(EditAnywhere, Category = "Anims|Chair") TObjectPtr<UAnimSequence> StandUp;
	UPROPERTY(EditAnywhere, Category = "Anims|Chair") TObjectPtr<UAnimSequence> SitLean;
	UPROPERTY(EditAnywhere, Category = "Anims|Chair") TObjectPtr<UAnimSequence> SitPress;
	UPROPERTY(EditAnywhere, Category = "Anims|Repair") TObjectPtr<UAnimSequence> RepairStart;
	UPROPERTY(EditAnywhere, Category = "Anims|Repair") TObjectPtr<UAnimSequence> RepairLoop;
	UPROPERTY(EditAnywhere, Category = "Anims|Repair") TObjectPtr<UAnimSequence> RepairSuccess;
	UPROPERTY(EditAnywhere, Category = "Anims|Repair") TObjectPtr<UAnimSequence> RepairFail;
	UPROPERTY(EditAnywhere, Category = "Anims|Flashlight") TObjectPtr<UAnimSequence> FlashEquip;
	UPROPERTY(EditAnywhere, Category = "Anims|Flashlight") TObjectPtr<UAnimSequence> FlashHold;
	UPROPERTY(EditAnywhere, Category = "Anims|Flashlight") TObjectPtr<UAnimSequence> FlashRaise;
	UPROPERTY(EditAnywhere, Category = "Anims|Flashlight") TObjectPtr<UAnimSequence> FlashLower;
	UPROPERTY(EditAnywhere, Category = "Anims|Flashlight") TObjectPtr<UAnimSequence> FlashSweep;
	UPROPERTY(EditAnywhere, Category = "Anims|Flashlight") TObjectPtr<UAnimSequence> FlashUnequip;
	UPROPERTY(EditAnywhere, Category = "Anims|Fuel") TObjectPtr<UAnimSequence> FuelPickup;
	UPROPERTY(EditAnywhere, Category = "Anims|Fuel") TObjectPtr<UAnimSequence> FuelCarryIdle;
	UPROPERTY(EditAnywhere, Category = "Anims|Fuel") TObjectPtr<UAnimSequence> FuelPourStart;
	UPROPERTY(EditAnywhere, Category = "Anims|Fuel") TObjectPtr<UAnimSequence> FuelPourLoop;
	UPROPERTY(EditAnywhere, Category = "Anims|Fuel") TObjectPtr<UAnimSequence> FuelPourEnd;
	UPROPERTY(EditAnywhere, Category = "Anims|Fuel") TObjectPtr<UAnimSequence> FuelPutDown;
	UPROPERTY(EditAnywhere, Category = "Anims|Door") TObjectPtr<UAnimSequence> DoorGrab;
	UPROPERTY(EditAnywhere, Category = "Anims|Door") TObjectPtr<UAnimSequence> DoorHold;
	UPROPERTY(EditAnywhere, Category = "Anims|Door") TObjectPtr<UAnimSequence> DoorRelease;
	UPROPERTY(EditAnywhere, Category = "Props") TSubclassOf<AFPSAnimTestFlashlight> FlashlightClass;
	bool bCCTV = false;
	/** Mini gameplay demo: short HUD, debug keys for the Drowned off, CCTV interface at the chair. */
	UPROPERTY(EditAnywhere, Category = "Demo") bool bDemoMode = false;

	// ---- CCTV interface (read by the HUD)
	bool bCCTVOpen = false;
	int32 CCTVIndex = 0;
	bool bCCTVJustClosed = false;
	float CCTVStatic = 0.f;               // seconds of camera-switch static left
	UPROPERTY(Transient) TArray<TObjectPtr<AFPSAnimTestCCTVCamera>> CCTVCams;
	TArray<FBox2D> CCTVButtonRects;       // filled by the HUD each frame (screen pixels)
	TArray<int32> CCTVButtonIds;          // 0..N-1 camera, 100 light, 101 exit
	AFPSAnimTestCCTVCamera* CurrentCCTV() const { return CCTVCams.IsValidIndex(CCTVIndex) ? CCTVCams[CCTVIndex].Get() : nullptr; }
	bool HasCCTVSystem() const;
	void OpenCCTV();
	void CloseCCTV();
	void SelectCCTV(int32 Index);
	void CCTVAction(int32 Id);

	// ---- mini demo: flashlight battery, charger, jump scare
	UPROPERTY(EditAnywhere, Category = "Demo") float BatteryDrainPerMinute = 40.f;   // full battery ~2.5 min of light
	UPROPERTY(EditAnywhere, Category = "Demo") float ChargePerSecond = 30.f;
	/** "Waiting too long": threat builds while the Drowned is not driven away (x3 while it stares into a watched camera,
	 *  x2 without power). Driving it off with the defense light resets it. */
	UPROPERTY(EditAnywhere, Category = "Demo") float JumpScareThreshold = 60.f;
	float FlashBattery = 100.f;
	bool bCharging = false;
	float Threat = 0.f;
	float ScareT = -1.f;          // >= 0 while the jump scare plays
	bool bBeamFlickerOff = false;
	void UpdateDemoSystems(float Dt);
	void StartJumpScare();

	// ---- read by the HUD
	FString Prompt;
	FString StatusLine;
	bool bMenuOpen = false;
	int32 MenuIndex = 0;
	TArray<FString> MenuLabels;

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

protected:
	UFPSAnimTestAnimInstance* Anim() const;
	bool Pressed(const FKey& K) const;
	bool Released(const FKey& K) const;
	bool Down(const FKey& K) const;
	void HandleInput(float Dt);
	void UpdateAction(float Dt);
	void UpdateFlashlight(float Dt);
	void UpdateProps(float Dt);
	void UpdateCollisionIgnore();
	void UpdateCamera(float Dt);
	void UpdateAim(float Dt);
	void ToggleCCTV();
	FVector FlashAimPoint = FVector::ZeroVector;
	FQuat FlashViewRot = FQuat::Identity;
	void UpdatePrompt();

	void PlayQueue(const TArray<FFPSQueuedClip>& Clips, float Blend);
	void StartClip(int32 Index, float Blend);
	void FinishQueue();
	UAnimSequence* CurrentClip() const { return Queue.IsValidIndex(QueueIdx) ? Queue[QueueIdx].Seq.Get() : nullptr; }
	bool IsSeated() const { return Act == EFPSAct::Queue && CurrentClip() == SitIdle; }
	bool InClip(const UAnimSequence* S) const { return Act == EFPSAct::Queue && CurrentClip() == S; }
	void BeginAlign(const FTransform& StandPoint, float YawLimit);
	void StopAll(float Blend);
	void StowFlashlightNow();
	void SetFlash(EFPSFlash S, UAnimSequence* Clip, bool bLoop, float Blend, EFPSAnimMask Mask, bool bLocoArm = false);

	void TryInteract();
	void RunMenuEntry(int32 Id);
	void BuildMenu();
	AFPSAnimTestStation* FindStation(float& OutDist) const;
	AFPSAnimTestFuelCan* FindCan(float& OutDist) const;
	AFPSAnimTestDrownedDummy* NearestDummy() const;
	FTransform StandFor(const AFPSAnimTestStation* S) const;
	FTransform StandForCan(const AFPSAnimTestFuelCan* C) const;
	void AttachFlashToHand(bool bHand);
	void IgnoreStationProps(const AFPSAnimTestStation* S);

	EFPSAct Act = EFPSAct::None;
	UPROPERTY(Transient) TArray<FFPSQueuedClip> Queue;
	int32 QueueIdx = -1;
	float ClipTime = 0.f;
	bool bEventDone = false;
	bool bKeepCarryPose = false;
	bool bPendingStand = false;

	EFPSFlash Flash = EFPSFlash::Belt;
	float FlashTime = 0.f;
	bool bFlashInHand = false;

	UPROPERTY(Transient) TObjectPtr<AFPSAnimTestFlashlight> Flashlight;
	UPROPERTY(Transient) TObjectPtr<AFPSAnimTestFuelCan> CarriedCan;
	UPROPERTY(Transient) TObjectPtr<AFPSAnimTestFuelCan> TargetCan;
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> IgnoredProps;
	float CanBlend = 1.f; FTransform CanBlendFrom; bool bCanBlendToHand = true; FTransform CanFloorTarget;
	UPROPERTY(Transient) TObjectPtr<AFPSAnimTestFuelCan> SettlingCan;

	bool bAligning = false;
	float AlignT = 0.f;
	FTransform AlignFrom, AlignTo;
	float YawLimitDeg = 180.f;
	bool bRunning = false;

	FVector CamPos = FVector::ZeroVector;
	bool bCamInit = false;

	// ---------------- automated play-test (-FPSAnimAutoTest)
	bool bAutoTest = false;
	float AutoClock = 0.f;
	int32 AutoStep = 0;
	TArray<TPair<float, TFunction<void()>>> AutoSteps;
	TSet<FKey> AutoHeld;
	TSet<FKey> AutoPressedThisFrame, AutoReleasedThisFrame;
	float AutoYawRate = 0.f;
	void BuildAutoTest();
	void BuildDemoAutoTest();
	/** -NLAMTour="x,y,z,lookx,looky,lookz,name;..." : free-camera screenshots of any level (layout review), then exit. */
	void RunNavTest(const FString& Spec, int32 Try);
	void BuildTour(const FString& Spec);
	/** -NLAMWalk="name:x,y;x,y;...|name2:..." (cm): the character walks each route by itself and reports where it gets stuck. */
	struct FWalkRoute { FString Name; TArray<FVector2D> Pts; };
	TArray<FWalkRoute> WalkRoutes;
	int32 WalkRoute = -1, WalkPt = 0;
	float WalkTime = 0.f, WalkBestDist = 1e9f, WalkNoProgress = 0.f, WalkLen = 0.f;
	FVector WalkLast = FVector::ZeroVector;
	void StartWalkRoute(int32 Index);
	void UpdateWalkTest(float Dt);
	bool bFreeCam = false; FVector FreeCamLoc = FVector::ZeroVector; FRotator FreeCamRot = FRotator::ZeroRotator;
	void AutoTick(float Dt);
	void AutoPress(const FKey& K);
	void AutoRelease(const FKey& K);
	void Shot(const FString& Name);
	void TeleportInFront(EFPSStationType T, float Dist);
	void TeleportToDummy(float Dist);
	void Metric(const FString& S);
	TArray<FString> MetricLines;
	TArray<float> FootSpeeds;
	bool bMeasureFeet = false;
	FVector LastFoot = FVector::ZeroVector; bool bLastFootValid = false;
	float CamZMin = 1e9f, CamZMax = -1e9f;
	int32 PoseJumps = 0; float MaxBoneStep = 0.f; FString MaxBoneStepWhere; float PrevDt = 1.f / 60.f;
	TArray<FTransform> LastBoneCS;
	void TrackPoseJumps();
	// third-person debug view for screenshots of the real character
	bool bTPView = false; FVector TPOffset = FVector::ZeroVector; float TPTimer = 0.f;
	void ShotTP(const FString& Name, const FVector& Offset);
	// stance-window slide metric
	bool bInStance = false; FVector StanceStart = FVector::ZeroVector; FVector StanceLast = FVector::ZeroVector; int32 StanceFrames = 0;
	TArray<float> StanceSlides;
	TArray<FVector> FootSamples[2];
	TArray<float> FootTimes;
	TArray<FString> FootCsv;   // world ball_l / ball_r per frame while measuring (Z relative to the floor)
	TArray<float> RecentDisp[6];
	int32 SkipJumpFrames = 0;
	void TeleportTo(const FVector& Feet, float Yaw);
	friend class AFPSAnimTestHUD;
};

UCLASS()
class FPSANIMTEST_API AFPSAnimTestHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
private:
	void DrawCCTV(AFPSAnimTestCharacter* C);
};

UCLASS(Blueprintable)
class FPSANIMTEST_API AFPSAnimTestGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AFPSAnimTestGameMode();
};

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "FPSAnimTestAnimInstance.generated.h"

class UAnimSequence;

UENUM(BlueprintType)
enum class EFPSAnimMask : uint8
{
	FullBody,
	UpperBody,   // spine_01 and above (spine blended in gradually)
	RightArm     // clavicle_r chain + fingers
};

/** One clip playing on a layer. */
USTRUCT()
struct FFPSAnimLayer
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UAnimSequence> Seq = nullptr;
	float Time = 0.f;
	float PlayRate = 1.f;
	bool bLoop = false;
	float Weight = 0.f;
	float TargetWeight = 1.f;
	float BlendSpeed = 4.f;   // weight units per second
	EFPSAnimMask Mask = EFPSAnimMask::FullBody;
	int32 Stack = 0;          // 0 = upper/hold stack, 1 = full-body action stack (evaluated last)
	bool bLocoArm = false;    // hold/carry arm loop: faded out where the locomotion variant already contains the arm
};

struct FFPSAnimEvalLayer
{
	const UAnimSequence* Seq = nullptr;
	float Time = 0.f;
	float Weight = 0.f;
	bool bLoop = false;
	EFPSAnimMask Mask = EFPSAnimMask::FullBody;
};

/** Native proxy: evaluates locomotion + layered clips without an anim graph. */
struct FFPSAnimTestProxy : public FAnimInstanceProxy
{
	FFPSAnimTestProxy() = default;
	FFPSAnimTestProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	TArray<FFPSAnimEvalLayer> Loco;     // weights sum to 1
	TArray<FFPSAnimEvalLayer> Layers;   // applied in order
	// procedural aim (applied after all clips)
	float SpinePitch = 0.f;             // deg, + = look down
	float FlashAim = 0.f;               // 0..1
	FVector FlashTargetCS = FVector::ZeroVector;
	FTransform FlashInHand = FTransform::Identity;
	FTransform CameraCS = FTransform::Identity;
	float FlashRaise = 0.f;
	float HeadLook = 0.f;
	FVector HeadLookCS = FVector::ZeroVector;

private:
	void EnsureMasks(const FBoneContainer& Bones);
	void ApplyAim(FCompactPose& Pose);
	FCompactPoseBoneIndex Find(const FBoneContainer& Bones, const TCHAR* Name) const;
	TArray<float> MaskUpper, MaskRightArm;
	int32 MaskBoneCount = -1;
};

/**
 * Native anim instance for the FPS test character.
 * Locomotion: AN_Stand_Idle + 4 directional walk cycles (root locked, play rate matched to speed).
 * Layers: an upper-body "hold" stack (flashlight / fuel can) and a full-body action stack
 * (sit, generator, pick-up, refuel), each cross-faded.
 */
UCLASS(Transient, Blueprintable)
class FPSANIMTEST_API UFPSAnimTestAnimInstance : public UAnimInstance
{
	GENERATED_BODY()
public:
	UFPSAnimTestAnimInstance();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") TObjectPtr<UAnimSequence> IdleAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") TObjectPtr<UAnimSequence> WalkFwd;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") TObjectPtr<UAnimSequence> WalkBwd;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") TObjectPtr<UAnimSequence> WalkLeft;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") TObjectPtr<UAnimSequence> WalkRight;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") TObjectPtr<UAnimSequence> RunFwd;
	/** Variants used while the flashlight is held / the fuel can is carried (they contain the arm pose). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") TObjectPtr<UAnimSequence> FlashIdle;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") TObjectPtr<UAnimSequence> FlashWalkFwd;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") TObjectPtr<UAnimSequence> FlashRunFwd;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") TObjectPtr<UAnimSequence> CarryIdle;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") TObjectPtr<UAnimSequence> CarryWalkFwd;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") bool bFlashlightLoco = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") bool bCarryLoco = false;
	/** In-place speeds (cm/s) the cycles were authored at; play rate = capsule speed / authored speed. */
	/** v5 (mocap based): planted-foot speeds measured on the built clips. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") float WalkAuthoredSpeed = 239.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") float BackAuthoredSpeed = 223.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") float SideAuthoredSpeed = 208.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") float RunAuthoredSpeed = 447.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") float CarryWalkAuthoredSpeed = 205.f;
	/** Gait cycles (left-right step pairs) contained in each clip: the shared phase runs per cycle so clips with a
	 *  different number of cycles stay foot-synchronised (mocap: walk 2, back 3, strafes 2, run 3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") int32 WalkCycles = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") int32 BackCycles = 3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") int32 SideCycles = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") int32 RunCycles = 3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") int32 CarryCycles = 2;
	/** Walk -> run blend window (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") float RunBlendStart = 260.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion") float RunBlendEnd = 430.f;
	/** View pitch (deg, + up) -> upper spine follows a part of it (FPS look up / down). */
	float ViewPitch = 0.f;
	/** 0..1, character sets it to 1 in free movement and 0 during full-body clips (sitting, repair, ...). */
	float SpineAimTarget = 1.f;
	/** Flashlight aim: right arm + wrist turn the flashlight toward this world point (anatomical limits). */
	float FlashAimTarget = 0.f;
	FVector FlashAimPointWS = FVector::ZeroVector;
	FTransform FlashInHand = FTransform::Identity;
	/** Camera (world) for the view-anchored flashlight hand, and 0..1 raised (right mouse) target. */
	FTransform CameraWS = FTransform::Identity;
	float FlashRaiseTarget = 0.f;
	/** Head / neck look-at (world point) and its 0..1 target weight; the weight eases in slowly (eerie stare). */
	FVector HeadLookTargetWS = FVector::ZeroVector;
	float HeadLookTarget = 0.f;
	float HeadLookSpeed = 0.9f;
	/** Actors that are not pawns (dummies) can feed their velocity here. */
	bool bUseExternalVelocity = false;
	FVector ExternalLocalVelocity = FVector::ZeroVector;

	/** Start a clip on a stack. Older clips of that stack fade out under it. */
	void PlayLayer(int32 Stack, UAnimSequence* Seq, bool bLoop, float BlendTime, EFPSAnimMask Mask, float PlayRate = 1.f, bool bLocoArm = false);
	/** Fade the whole stack out. */
	void StopStack(int32 Stack, float BlendTime);
	/** Top clip on a stack (nullptr if none or fading out). */
	const FFPSAnimLayer* GetTop(int32 Stack) const;
	bool IsTopFinished(int32 Stack) const;
	float GetLocoSpeed() const { return Speed; }
	/** Debug: normalised time inside a clip with the given number of gait cycles. */
	float GetCycleTime(int32 Cycles) const { Cycles = FMath::Max(1, Cycles); return ((float)(CycleCount % Cycles) + Phase) / (float)Cycles; }

	UPROPERTY(Transient) TArray<FFPSAnimLayer> Layers;

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FFPSAnimTestProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete InProxy; }

	friend struct FFPSAnimTestProxy;
	float Speed = 0.f;
	float WIdle = 1.f, WFwd = 0.f, WBwd = 0.f, WLeft = 0.f, WRight = 0.f, WRun = 0.f;
	float Phase = 0.f;  // normalised gait phase shared by every cycle (left heel strike at 0)
	float IdleTime = 0.f;
	float FlashW = 0.f, CarryW = 0.f, LocoArmScale = 1.f;
	float SpineAimW = 1.f, FlashAimW = 0.f, FlashRaiseW = 0.f;
public:
	float HeadLookW = 0.f;
protected:
	struct FLocoEntry { const UAnimSequence* Seq; float Weight; bool bIdle; int32 Cycles = 1; };
	int64 CycleCount = 0;
	TArray<FLocoEntry> LocoEntries;
};

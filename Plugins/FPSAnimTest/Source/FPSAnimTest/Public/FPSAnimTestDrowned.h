#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPSAnimTestDrowned.generated.h"

class USkeletalMeshComponent;
class USpotLightComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
class UAnimSequence;

UENUM()
enum class EDrownedState : uint8 { Idle, Walking, Alert, Frightened, Reacting, Covering, Recovering, Retreating, EscapeTurning, Escaping, Returning, Scaring };

/**
 * Animation-test dummy for the Drowned enemy (Manny proxy, no AI, no perception).
 * Keys on the player: 1 Idle, 2 Walk (paces back and forth), 3 Alert, 4 Frightened, L lamp.
 * Lamp (or the player's flashlight on its face) on -> Light_Reaction -> Cover_Eyes (loop) -> (lamp stays on) Retreat -> EscapeTurn -> EscapeWalk;
 * light off during Cover / Retreat -> Recovery -> Idle. 5 Retreat, 6 Escape, 0 reset to the start point.
 */
UCLASS(Blueprintable)
class FPSANIMTEST_API AFPSAnimTestDrownedDummy : public AActor
{
	GENERATED_BODY()
public:
	AFPSAnimTestDrownedDummy();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> LampBody;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USpotLightComponent> LampSpot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UPointLightComponent> LampGlow;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UTextRenderComponent> Label;

	UPROPERTY(EditAnywhere, Category = "Anims") TObjectPtr<UAnimSequence> IdleAnim;
	UPROPERTY(EditAnywhere, Category = "Anims") TObjectPtr<UAnimSequence> WalkAnim;
	UPROPERTY(EditAnywhere, Category = "Anims") TObjectPtr<UAnimSequence> AlertAnim;
	UPROPERTY(EditAnywhere, Category = "Anims") TObjectPtr<UAnimSequence> FrightAnim;
	UPROPERTY(EditAnywhere, Category = "Anims") TObjectPtr<UAnimSequence> ReactAnim;
	UPROPERTY(EditAnywhere, Category = "Anims") TObjectPtr<UAnimSequence> CoverAnim;
	UPROPERTY(EditAnywhere, Category = "Anims") TObjectPtr<UAnimSequence> RecoverAnim;
	UPROPERTY(EditAnywhere, Category = "Anims") TObjectPtr<UAnimSequence> RetreatAnim;
	UPROPERTY(EditAnywhere, Category = "Anims") TObjectPtr<UAnimSequence> EscapeTurnAnim;
	UPROPERTY(EditAnywhere, Category = "Anims") TObjectPtr<UAnimSequence> EscapeWalkAnim;
	/** In-place speeds the Retreat / EscapeWalk loops were authored at (the actor moves at exactly this speed). */
	UPROPERTY(EditAnywhere, Category = "Walk") float RetreatSpeed = 50.f;
	UPROPERTY(EditAnywhere, Category = "Walk") float EscapeSpeed = 130.f;
	UPROPERTY(EditAnywhere, Category = "Walk") float CoverBeforeRetreat = 1.4f;
	UPROPERTY(EditAnywhere, Category = "Walk") float RetreatBeforeEscape = 2.4f;
	UPROPERTY(EditAnywhere, Category = "Walk") float EscapeDuration = 4.5f;
	UPROPERTY(EditAnywhere, Category = "Light") bool bReactToFlashlight = true;
	/** Test-area lamp in front of the dummy. The mini demo turns it off and uses the CCTV defense lights instead. */
	UPROPERTY(EditAnywhere, Category = "Light") bool bUseOwnLamp = true;
	UPROPERTY(EditAnywhere, Category = "Light") bool bShowLabel = true;
	/** Demo: patrol on its own, and walk back to the patrol line after escaping. */
	UPROPERTY(EditAnywhere, Category = "Walk") bool bPatrol = false;
	/** FNAF-style: when a CCTV camera that is on screen sees it, it stops, turns its head (then body) and stares into the lens. */
	UPROPERTY(EditAnywhere, Category = "Stare") bool bStareAtCamera = true;
	UPROPERTY(EditAnywhere, Category = "Stare") float StopAfterWatched = 0.8f;
	UPROPERTY(EditAnywhere, Category = "Stare") float ResumeAfterUnwatched = 1.5f;
	UPROPERTY(EditAnywhere, Category = "Stare") float BodyTurnSpeed = 55.f;
	bool IsStaring() const { return bStaring; }
	UPROPERTY(EditAnywhere, Category = "Walk") float WalkSpeed = 70.f;      // = authored speed of AN_Drowned_Walk
	UPROPERTY(EditAnywhere, Category = "Walk") float PaceDistance = 180.f;   // walks toward the lamp / player and back

	UFUNCTION(BlueprintCallable, Category = "Drowned") void SetLamp(bool bOn);
	UFUNCTION(BlueprintCallable, Category = "Drowned") void ToggleLamp() { SetLamp(!bLampOn); }
	UFUNCTION(BlueprintCallable, Category = "Drowned") void CmdIdle();
	UFUNCTION(BlueprintCallable, Category = "Drowned") void CmdWalk();
	UFUNCTION(BlueprintCallable, Category = "Drowned") void CmdAlert();
	UFUNCTION(BlueprintCallable, Category = "Drowned") void CmdFrightened();
	UFUNCTION(BlueprintCallable, Category = "Drowned") void CmdRetreat();
	UFUNCTION(BlueprintCallable, Category = "Drowned") void CmdEscape();
	UFUNCTION(BlueprintCallable, Category = "Drowned") void CmdReset();
	/** Play one state's clip directly (menu). */
	void CmdPlay(EDrownedState S);
	/** Mini demo jump scare: appear at Loc facing the player's eyes and lunge (Alert clip, fast). */
	void CmdJumpScare(const FVector& Loc, const FRotator& Rot, const FVector& LookAt);
	bool IsLampOn() const { return bLampOn; }
	bool IsLitByDefenseLight() const { return bDefenseLit; }
	EDrownedState GetState() const { return State; }
	FString StateName() const;

private:
	void Enter(EDrownedState S, UAnimSequence* Clip, bool bLoop, float Blend);
	class UFPSAnimTestAnimInstance* Anim() const;
	bool bLampOn = false;
	bool bBeamOnFace = false;
	float BeamHold = 0.f;
	EDrownedState State = EDrownedState::Idle;
	float StateTime = 0.f;
	bool bWantWalk = false;
	// pacing
	FVector HomeLoc;
	float HomeYaw = 0.f;
	float PaceDir = 1.f;
	float CurSpeed = 0.f;
	float TurnRemaining = 0.f;
	float MoveSpeed = 0.f;
	bool bDefenseLit = false;
	FVector LightSource = FVector::ZeroVector;
	float ReactTurnLeft = 0.f;
	float WatchedTime = 0.f, UnwatchedTime = 0.f;
	bool bStaring = false, bStoppedByStare = false;
	FVector WatcherLoc = FVector::ZeroVector;
	void UpdateStare(float Dt);
	/** The CCTV whose light started the reaction: while it stays on the sequence continues even if the body leaves the cone. */
	TWeakObjectPtr<class AFPSAnimTestCCTVCamera> ScaringCam;           // retreat (-) / escape (+) actor speed, ramped
	FTransform TurnStart;            // actor transform when EscapeTurn started (root motion applied from here)
	void ApplyTurnRootMotion();
};

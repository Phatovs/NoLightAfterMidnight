#include "FPSAnimTestDrowned.h"
#include "FPSAnimTestAnimInstance.h"
#include "FPSAnimTestProps.h"
#include "FPSAnimTestCCTV.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Animation/AnimSequence.h"
#include "UObject/ConstructorHelpers.h"

#define DSEQ(Name) TEXT("/Game/Animations/Player/Sequences/" #Name "." #Name)

AFPSAnimTestDrownedDummy::AFPSAnimTestDrownedDummy()
{
	PrimaryActorTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Manny(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cyl(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> AIdle(DSEQ(AN_Drowned_Idle));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> AWalk(DSEQ(AN_Drowned_Walk));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> AAlert(DSEQ(AN_Drowned_Alert));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> AFright(DSEQ(AN_Drowned_Frightened));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> AReact(DSEQ(AN_Drowned_Light_Reaction));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> ACover(DSEQ(AN_Drowned_Cover_Eyes));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> ARecover(DSEQ(AN_Drowned_Recovery));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> ARetreat(DSEQ(AN_Drowned_Retreat));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> ATurn(DSEQ(AN_Drowned_EscapeTurn));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> AEscape(DSEQ(AN_Drowned_EscapeWalk));
	RetreatAnim = ARetreat.Object; EscapeTurnAnim = ATurn.Object; EscapeWalkAnim = AEscape.Object;
	IdleAnim = AIdle.Object; WalkAnim = AWalk.Object; AlertAnim = AAlert.Object; FrightAnim = AFright.Object;
	ReactAnim = AReact.Object; CoverAnim = ACover.Object; RecoverAnim = ARecover.Object;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetSkeletalMeshAsset(Manny.Object);
	Mesh->SetRelativeRotation(FRotator(0, -90.f, 0));     // Manny +Y -> actor +X
	Mesh->SetAnimInstanceClass(UFPSAnimTestAnimInstance::StaticClass());
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Mesh->SetCollisionProfileName(TEXT("NoCollision"));

	// the lamp is placed separately in world space at BeginPlay (it must not walk with the dummy)
	LampBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LampBody"));
	LampBody->SetupAttachment(Root);
	LampBody->SetStaticMesh(Cyl.Object);
	LampBody->SetRelativeLocation(FVector(360.f, 0, 75.f));
	LampBody->SetRelativeScale3D(FVector(0.06f, 0.06f, 1.5f));
	LampSpot = CreateDefaultSubobject<USpotLightComponent>(TEXT("LampSpot"));
	LampSpot->SetupAttachment(Root);
	LampSpot->SetRelativeLocation(FVector(350.f, 0, 152.f));
	LampSpot->SetRelativeRotation(FRotator(-6.f, 180.f, 0));
	LampSpot->SetIntensityUnits(ELightUnits::Lumens);
	LampSpot->SetIntensity(9000.f);
	LampSpot->SetOuterConeAngle(34.f);
	LampSpot->SetInnerConeAngle(16.f);
	LampSpot->SetAttenuationRadius(1500.f);
	LampSpot->SetLightColor(FLinearColor(1.f, 0.97f, 0.9f));
	LampSpot->SetVisibility(false);
	LampGlow = CreateDefaultSubobject<UPointLightComponent>(TEXT("LampGlow"));
	LampGlow->SetupAttachment(Root);
	LampGlow->SetRelativeLocation(FVector(356.f, 0, 152.f));
	LampGlow->SetIntensityUnits(ELightUnits::Lumens);
	LampGlow->SetIntensity(400.f);
	LampGlow->SetAttenuationRadius(120.f);
	LampGlow->SetVisibility(false);
	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Label->SetupAttachment(Root);
	Label->SetRelativeLocation(FVector(0, 0, 210.f));
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetWorldSize(9.f);
}

UFPSAnimTestAnimInstance* AFPSAnimTestDrownedDummy::Anim() const
{
	return Cast<UFPSAnimTestAnimInstance>(Mesh->GetAnimInstance());
}

void AFPSAnimTestDrownedDummy::BeginPlay()
{
	Super::BeginPlay();
	HomeLoc = GetActorLocation();
	HomeYaw = GetActorRotation().Yaw;
	// keep the lamp where it was placed even when the dummy paces
	for (USceneComponent* C : { (USceneComponent*)LampBody, (USceneComponent*)LampSpot, (USceneComponent*)LampGlow })
	{
		const FTransform W = C->GetComponentTransform();
		C->SetUsingAbsoluteLocation(true); C->SetUsingAbsoluteRotation(true);
		C->SetWorldLocationAndRotation(W.GetLocation(), W.GetRotation());
	}
	if (UFPSAnimTestAnimInstance* A = Anim())
	{
		A->IdleAnim = IdleAnim;
		A->WalkFwd = WalkAnim;
		A->WalkAuthoredSpeed = WalkSpeed;
		A->WalkCycles = 1;
		A->WalkBwd = A->WalkLeft = A->WalkRight = A->RunFwd = nullptr;
		A->FlashIdle = A->FlashWalkFwd = A->FlashRunFwd = A->CarryIdle = A->CarryWalkFwd = nullptr;
		A->bUseExternalVelocity = true;
	}
	if (!bUseOwnLamp)
	{
		LampBody->SetVisibility(false); LampSpot->SetVisibility(false); LampGlow->SetVisibility(false);
	}
	Label->SetVisibility(bShowLabel);
	if (bPatrol) { bWantWalk = true; State = EDrownedState::Walking; }
}

void AFPSAnimTestDrownedDummy::SetLamp(bool bOn)
{
	bLampOn = bOn;
	LampSpot->SetVisibility(bOn);
	LampGlow->SetVisibility(bOn);
}

FString AFPSAnimTestDrownedDummy::StateName() const
{
	return StaticEnum<EDrownedState>()->GetNameStringByValue((int64)State);
}

void AFPSAnimTestDrownedDummy::Enter(EDrownedState S, UAnimSequence* Clip, bool bLoop, float Blend)
{
	State = S; StateTime = 0.f;
	if (UFPSAnimTestAnimInstance* A = Anim())
	{
		if (Clip) A->PlayLayer(1, Clip, bLoop, Blend, EFPSAnimMask::FullBody);
		else A->StopStack(1, Blend);
	}
}

void AFPSAnimTestDrownedDummy::CmdIdle() { bWantWalk = false; if (State == EDrownedState::Alert || State == EDrownedState::Frightened) Enter(EDrownedState::Idle, nullptr, false, 0.6f); }
void AFPSAnimTestDrownedDummy::CmdWalk() { bWantWalk = true; if (State == EDrownedState::Alert || State == EDrownedState::Frightened) Enter(EDrownedState::Idle, nullptr, false, 0.6f); }
void AFPSAnimTestDrownedDummy::CmdAlert()
{
	if (State == EDrownedState::Idle || State == EDrownedState::Walking) { bWantWalk = false; CurSpeed = 0.f; Enter(EDrownedState::Alert, AlertAnim, false, 0.12f); }
}
void AFPSAnimTestDrownedDummy::CmdFrightened()
{
	if (State == EDrownedState::Idle || State == EDrownedState::Walking || State == EDrownedState::Alert) { bWantWalk = false; CurSpeed = 0.f; Enter(EDrownedState::Frightened, FrightAnim, false, 0.06f); }
}

void AFPSAnimTestDrownedDummy::CmdRetreat()
{
	if (State == EDrownedState::Covering || State == EDrownedState::Reacting) Enter(EDrownedState::Retreating, RetreatAnim, true, 0.3f);
	else if (State != EDrownedState::Retreating) { CurSpeed = 0.f; bWantWalk = false; Enter(EDrownedState::Retreating, RetreatAnim, true, 0.4f); }
}

void AFPSAnimTestDrownedDummy::CmdEscape()
{
	if (State == EDrownedState::EscapeTurning || State == EDrownedState::Escaping) return;
	CurSpeed = 0.f; bWantWalk = false; MoveSpeed = 0.f;
	TurnStart = GetActorTransform();
	Enter(EDrownedState::EscapeTurning, EscapeTurnAnim, false, 0.25f);
}

void AFPSAnimTestDrownedDummy::CmdJumpScare(const FVector& Loc, const FRotator& Rot, const FVector& LookAt)
{
	CurSpeed = 0.f; MoveSpeed = 0.f; TurnRemaining = 0.f; bWantWalk = false; bStoppedByStare = false; ScaringCam = nullptr;
	SetActorLocationAndRotation(Loc, Rot);
	State = EDrownedState::Scaring; StateTime = 0.f;
	if (UFPSAnimTestAnimInstance* A = Anim())
	{
		A->PlayLayer(1, AlertAnim ? AlertAnim.Get() : FrightAnim.Get(), false, 0.f, EFPSAnimMask::FullBody, 2.2f);
		A->HeadLookTargetWS = LookAt; A->HeadLookTarget = 1.f; A->HeadLookSpeed = 8.f;
	}
}

void AFPSAnimTestDrownedDummy::CmdReset()
{
	SetLamp(false); BeamHold = 0.f; bWantWalk = false; CurSpeed = 0.f; MoveSpeed = 0.f; TurnRemaining = 0.f; PaceDir = 1.f;
	SetActorLocationAndRotation(HomeLoc, FRotator(0, HomeYaw, 0));
	Enter(EDrownedState::Idle, nullptr, false, 0.f);
	bStoppedByStare = false; bWantWalk = bPatrol;
	if (UFPSAnimTestAnimInstance* A = Anim()) { A->HeadLookTarget = 0.f; A->HeadLookW = 0.f; A->HeadLookSpeed = 0.9f; }
}

void AFPSAnimTestDrownedDummy::CmdPlay(EDrownedState S)
{
	bWantWalk = false; CurSpeed = 0.f;
	switch (S)
	{
	case EDrownedState::Reacting: Enter(S, ReactAnim, false, 0.1f); break;
	case EDrownedState::Covering: Enter(S, CoverAnim, true, 0.25f); break;
	case EDrownedState::Recovering: Enter(S, RecoverAnim, false, 0.25f); break;
	default: break;
	}
}

namespace
{
	float Smoother(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * T * (T * (T * 6.f - 15.f) + 10.f); }
	float RampS(float U, float A, float B) { return Smoother((U - A) / (B - A)); }
}

void AFPSAnimTestDrownedDummy::ApplyTurnRootMotion()
{
	// same curves as choreo5.escape_turn_root (= the clip's root track): yaw 0 -> 180 deg to the right while the body
	// pivots in place, so the root travels the 27 cm cover/retreat body offset. The test AnimInstance locks the root bone,
	// this actor carries the root motion instead (an AI AnimBP can use the clip's root motion directly).
	const float Len = EscapeTurnAnim ? EscapeTurnAnim->GetPlayLength() : 1.4f;
	const float U = FMath::Clamp(StateTime / Len, 0.f, 1.f);
	const float S = Smoother(RampS(U, 0.1f, 0.85f));
	const float Psi = 180.f * S;
	const FVector B(-27.f, 0.f, 0.f);                 // actor space (X forward): body centre during cover / retreat
	const FVector Rt = B - FRotator(0, Psi, 0).RotateVector(B * (1.f - S));
	SetActorLocationAndRotation(TurnStart.TransformPosition(Rt), FRotator(0, TurnStart.Rotator().Yaw + Psi, 0));
}

void AFPSAnimTestDrownedDummy::UpdateStare(float Dt)
{
	UFPSAnimTestAnimInstance* A = Anim();
	if (!A || State == EDrownedState::Scaring) return;
	const bool bCalm = State == EDrownedState::Idle || State == EDrownedState::Walking || State == EDrownedState::Returning;
	AFPSAnimTestCCTVCamera* Watcher = nullptr;
	if (bStareAtCamera && bCalm)
	{
		const FVector Head = Mesh->GetBoneLocation(TEXT("head"));
		for (TActorIterator<AFPSAnimTestCCTVCamera> It(GetWorld()); It; ++It)
		{
			if (It->IsViewed() && It->CanSee(Head)) { Watcher = *It; break; }
		}
	}
	if (Watcher)
	{
		WatchedTime += Dt; UnwatchedTime = 0.f;
		WatcherLoc = Watcher->Capture->GetComponentLocation();
		bStaring = true;
		A->HeadLookTargetWS = WatcherLoc;
		A->HeadLookTarget = 1.f;
		if (WatchedTime > StopAfterWatched && (State == EDrownedState::Walking || State == EDrownedState::Returning))
		{
			bStoppedByStare = true; bWantWalk = false; TurnRemaining = 0.f;
			State = EDrownedState::Idle;
		}
		if (State == EDrownedState::Idle && WatchedTime > StopAfterWatched + 0.2f)
		{
			// the body follows the head, slowly
			const float D = FRotator::NormalizeAxis((WatcherLoc - GetActorLocation()).Rotation().Yaw - GetActorRotation().Yaw);
			AddActorWorldRotation(FRotator(0, FMath::Clamp(D, -BodyTurnSpeed * Dt, BodyTurnSpeed * Dt), 0));
		}
	}
	else
	{
		UnwatchedTime += Dt; WatchedTime = 0.f;
		A->HeadLookTarget = 0.f;
		bStaring = false;
		if (bStoppedByStare && UnwatchedTime > ResumeAfterUnwatched && State == EDrownedState::Idle)
		{
			bStoppedByStare = false;
			if (bPatrol)
			{
				// back onto the patrol line, then the pacing continues
				State = EDrownedState::Returning;
			}
		}
	}
}

void AFPSAnimTestDrownedDummy::Tick(float Dt)
{
	Super::Tick(Dt);
	StateTime += Dt;
	// flashlight beam on the face counts as light (with a short hold so a wobbling beam does not flicker it)
	bBeamOnFace = false;
	if (bReactToFlashlight)
	{
		const FVector Face = Mesh->GetBoneLocation(TEXT("head")) + GetActorForwardVector() * 10.f;
		for (TActorIterator<AFPSAnimTestFlashlight> It(GetWorld()); It; ++It)
		{
			if (!It->Beam || !It->Beam->IsVisible()) continue;
			const FVector ToFace = Face - It->Beam->GetComponentLocation();
			const float Dist = ToFace.Size();
			if (Dist < 1200.f && FVector::DotProduct(It->Beam->GetForwardVector(), ToFace / Dist) > FMath::Cos(FMath::DegreesToRadians(12.f))) bBeamOnFace = true;
		}
	}
	BeamHold = bBeamOnFace ? 0.6f : FMath::Max(0.f, BeamHold - Dt);
	// CCTV defense lights: reaction starts the same frame the light comes on (no hold / delay)
	bDefenseLit = false;
	{
		const FVector Chest = Mesh->GetBoneLocation(TEXT("spine_05"));
		for (TActorIterator<AFPSAnimTestCCTVCamera> It(GetWorld()); It; ++It)
		{
			if (It->IsInLight(Chest)) { bDefenseLit = true; LightSource = It->DefenseLight->GetComponentLocation(); if (!ScaringCam.IsValid()) ScaringCam = *It; break; }
		}
	}
	if (ScaringCam.IsValid() && !ScaringCam->IsDefenseLightOn()) ScaringCam = nullptr;
	if (State == EDrownedState::Escaping || State == EDrownedState::Returning || State == EDrownedState::Walking || State == EDrownedState::Idle)
	{
		if (!bDefenseLit) ScaringCam = nullptr;
	}
	const bool bStrong = bLampOn || bDefenseLit || ScaringCam.IsValid();     // strong light: cover -> retreat -> escape
	const bool bLit = bStrong || BeamHold > 0.f;
	const float ReactLen = ReactAnim ? ReactAnim->GetPlayLength() : 0.f;
	const float RecLen = RecoverAnim ? RecoverAnim->GetPlayLength() : 0.f;

	switch (State)
	{
	case EDrownedState::Idle:
	case EDrownedState::Walking:
	case EDrownedState::Returning:
		if (bLit)
		{
			bWantWalk = false; CurSpeed = 0.f; TurnRemaining = 0.f;
			// flinch toward the light: up to 100 deg of turn in the first 0.3 s of the reaction
			ReactTurnLeft = 0.f;
			if (bDefenseLit)
			{
				const float Want = (LightSource - GetActorLocation()).Rotation().Yaw;
				ReactTurnLeft = FMath::Clamp(FRotator::NormalizeAxis(Want - GetActorRotation().Yaw), -100.f, 100.f);
			}
			Enter(EDrownedState::Reacting, ReactAnim, false, State == EDrownedState::Idle ? 0.06f : 0.1f);
			break;
		}
		if (State == EDrownedState::Returning)
		{
			const FVector To = HomeLoc - GetActorLocation();
			if (To.Size2D() < 80.f)
			{
				PaceDir = 1.f; bWantWalk = true; State = EDrownedState::Walking;
				TurnRemaining = FMath::Fmod(HomeYaw - GetActorRotation().Yaw + 720.f, 360.f);
			}
			else
			{
				const float D = FRotator::NormalizeAxis(To.Rotation().Yaw - GetActorRotation().Yaw);
				AddActorWorldRotation(FRotator(0, FMath::Clamp(D, -90.f * Dt, 90.f * Dt), 0));
			}
			break;
		}
		if (!bStoppedByStare) State = bWantWalk ? EDrownedState::Walking : EDrownedState::Idle;
		break;
	case EDrownedState::Alert:
	case EDrownedState::Frightened:
		if (bLit) { Enter(EDrownedState::Reacting, ReactAnim, false, 0.1f); break; }
		if (StateTime > (State == EDrownedState::Alert ? 3.0f : 2.6f))
		{
			if (State == EDrownedState::Frightened)
			{
				// the clip stepped back ~23 cm: move the actor so the return to idle does not slide the feet forward
				AddActorWorldOffset(-GetActorForwardVector() * 23.f);
			}
			Enter(EDrownedState::Idle, nullptr, false, 0.8f);
		}
		break;
	case EDrownedState::Reacting:
		if (FMath::Abs(ReactTurnLeft) > 0.01f && StateTime < 0.35f)
		{
			const float Step = FMath::Clamp(ReactTurnLeft, -330.f * Dt, 330.f * Dt);
			AddActorWorldRotation(FRotator(0, Step, 0)); ReactTurnLeft -= Step;
		}
		if (StateTime >= ReactLen) Enter(bLit ? EDrownedState::Covering : EDrownedState::Recovering, bLit ? CoverAnim : RecoverAnim, bLit, 0.05f);
		break;
	case EDrownedState::Covering:
		if (!bLit && StateTime > 0.4f) Enter(EDrownedState::Recovering, RecoverAnim, false, 0.2f);
		else if (bStrong && StateTime > CoverBeforeRetreat) Enter(EDrownedState::Retreating, RetreatAnim, true, 0.3f);
		break;
	case EDrownedState::Retreating:
		if (!bLit && StateTime > 0.4f) { MoveSpeed = 0.f; Enter(EDrownedState::Recovering, RecoverAnim, false, 0.3f); }
		else if ((bStrong || (bPatrol && StateTime > 0.4f)) && StateTime > RetreatBeforeEscape) CmdEscape();
		break;
	case EDrownedState::EscapeTurning:
		ApplyTurnRootMotion();
		if (EscapeTurnAnim && StateTime >= EscapeTurnAnim->GetPlayLength()) { MoveSpeed = 0.f; Enter(EDrownedState::Escaping, EscapeWalkAnim, true, 0.2f); }
		break;
	case EDrownedState::Escaping:
		if (StateTime > EscapeDuration)
		{
			MoveSpeed = 0.f;
			if (bUseOwnLamp) SetLamp(false);     // got away: test lamp off so it does not react again
			if (bPatrol) { Enter(EDrownedState::Returning, nullptr, false, 0.5f); }
			else Enter(EDrownedState::Idle, nullptr, false, 0.5f);
		}
		break;
	case EDrownedState::Recovering:
		if (bLit && StateTime < RecLen * 0.5f) Enter(EDrownedState::Covering, CoverAnim, true, 0.35f);
		else if (StateTime >= RecLen) { Enter(EDrownedState::Idle, nullptr, false, 0.1f); bWantWalk = bPatrol; }
		break;
	}

	UpdateStare(Dt);
	// pacing: walk forward at the authored speed, turn around at the ends of the line
	const float Target = (State == EDrownedState::Walking || State == EDrownedState::Returning) ? WalkSpeed : 0.f;
	CurSpeed = FMath::FInterpConstantTo(CurSpeed, Target, Dt, 140.f);
	if (State == EDrownedState::Walking)
	{
		if (TurnRemaining > 0.f)
		{
			const float Step = FMath::Min(TurnRemaining, 120.f * Dt);
			AddActorWorldRotation(FRotator(0, Step, 0));
			TurnRemaining -= Step;
		}
		else
		{
			const FVector Axis = FRotator(0, HomeYaw, 0).Vector();
			const float Along = FVector::DotProduct(GetActorLocation() - HomeLoc, Axis);
			if ((PaceDir > 0 && Along > PaceDistance) || (PaceDir < 0 && Along < 0.f)) { PaceDir = -PaceDir; TurnRemaining = 180.f; }
		}
	}
	AddActorWorldOffset(GetActorForwardVector() * CurSpeed * Dt);
	// retreat / escape loops are in place: the actor moves at their authored speed
	const float MoveTarget = State == EDrownedState::Retreating ? -RetreatSpeed : (State == EDrownedState::Escaping ? EscapeSpeed : 0.f);
	MoveSpeed = FMath::FInterpConstantTo(MoveSpeed, MoveTarget, Dt, State == EDrownedState::Escaping ? 600.f : 250.f);
	if (State != EDrownedState::EscapeTurning) AddActorWorldOffset(GetActorForwardVector() * MoveSpeed * Dt);
	if (UFPSAnimTestAnimInstance* A = Anim()) A->ExternalLocalVelocity = FVector(CurSpeed, 0, 0);
	if (bShowLabel) Label->SetText(FText::FromString(FString::Printf(TEXT("Drowned: %s   [1] Idle [2] Walk [3] Alert [4] Frightened [5] Retreat [6] Escape [0] reset [L] lamba %s"),
		*StateName(), bLampOn ? TEXT("ACIK") : TEXT("KAPALI"))));
}

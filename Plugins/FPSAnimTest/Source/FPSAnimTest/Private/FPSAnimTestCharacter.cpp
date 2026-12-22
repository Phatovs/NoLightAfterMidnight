#include "FPSAnimTestCharacter.h"
#include "FPSAnimTestAnimInstance.h"
#include "FPSAnimTestData.h"
#include "FPSAnimTestProps.h"
#include "FPSAnimTestDrowned.h"
#include "FPSAnimTestCCTV.h"
#include "FPSDemoPower.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Components/SpotLightComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Components/SpotLightComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/OverlapResult.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Animation/AnimSequence.h"
#include "UnrealClient.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformMisc.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "UObject/ConstructorHelpers.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY(LogFPSAnimTest);

#define SEQ(Name) TEXT("/Game/Animations/Player/Sequences/" #Name "." #Name)

namespace
{
	UAnimSequence* FindSeq(const TCHAR* P)
	{
		ConstructorHelpers::FObjectFinder<UAnimSequence> F(P);
		return F.Object;
	}
	FFPSQueuedClip Clip(UAnimSequence* S, bool bLoop = false, EFPSClipEvent E = EFPSClipEvent::None)
	{
		FFPSQueuedClip C; C.Seq = S; C.bLoop = bLoop; C.Event = E; return C;
	}
	FString SeqName(const UAnimSequence* S) { return S ? S->GetName() : FString(TEXT("-")); }
	const TCHAR* TrackedBones[] = { TEXT("pelvis"), TEXT("head"), TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r") };
}

AFPSAnimTestCharacter::AFPSAnimTestCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(30.f, 92.f);
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Manny(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	USkeletalMeshComponent* M = GetMesh();
	M->SetSkeletalMeshAsset(Manny.Object);
	M->SetRelativeLocationAndRotation(FVector(0, 0, -92.f), FRotator(0, -90.f, 0));
	M->SetAnimInstanceClass(UFPSAnimTestAnimInstance::StaticClass());
	M->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	M->SetCastShadow(false);
	ShadowMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ShadowMesh"));
	ShadowMesh->SetupAttachment(M);
	ShadowMesh->SetSkeletalMeshAsset(Manny.Object);
	ShadowMesh->SetVisibility(false);
	ShadowMesh->bCastHiddenShadow = true;
	ShadowMesh->SetCastShadow(true);
	ShadowMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(10.f, 0, 70.f));
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(90.f);
	Camera->PostProcessSettings.bOverride_MotionBlurAmount = true;
	Camera->PostProcessSettings.MotionBlurAmount = 0.f;
	Camera->PostProcessSettings.bOverride_BloomIntensity = true;
	Camera->PostProcessSettings.BloomIntensity = 0.25f;

	UCharacterMovementComponent* CM = GetCharacterMovement();
	CM->MaxWalkSpeed = WalkSpeed;
	CM->BrakingDecelerationWalking = 900.f;
	CM->MaxAcceleration = 650.f;
	CM->bOrientRotationToMovement = false;

	SitDown = FindSeq(SEQ(AN_Sit_Down)); SitIdle = FindSeq(SEQ(AN_Sit_Idle)); StandUp = FindSeq(SEQ(AN_Stand_Up));
	SitLean = FindSeq(SEQ(AN_Sit_LeanForward)); SitPress = FindSeq(SEQ(AN_Sit_ButtonPress));
	RepairStart = FindSeq(SEQ(AN_Repair_Start)); RepairLoop = FindSeq(SEQ(AN_Repair_Loop));
	RepairSuccess = FindSeq(SEQ(AN_Repair_Success)); RepairFail = FindSeq(SEQ(AN_Repair_Fail));
	FlashEquip = FindSeq(SEQ(AN_Flashlight_Equip)); FlashHold = FindSeq(SEQ(AN_Flashlight_Hold_Idle));
	FlashRaise = FindSeq(SEQ(AN_Flashlight_Raise)); FlashLower = FindSeq(SEQ(AN_Flashlight_Lower));
	FlashSweep = FindSeq(SEQ(AN_Flashlight_RaiseSweep)); FlashUnequip = FindSeq(SEQ(AN_Flashlight_Unequip));
	FuelPickup = FindSeq(SEQ(AN_Fuel_Pickup)); FuelCarryIdle = FindSeq(SEQ(AN_Fuel_Carry_Idle));
	FuelPourStart = FindSeq(SEQ(AN_Fuel_Pour_Start)); FuelPourLoop = FindSeq(SEQ(AN_Fuel_Pour_Loop));
	FuelPourEnd = FindSeq(SEQ(AN_Fuel_Pour_End)); FuelPutDown = FindSeq(SEQ(AN_Fuel_PutDown));
	DoorGrab = FindSeq(SEQ(AN_Door_GrabHandle)); DoorHold = FindSeq(SEQ(AN_Door_HoldLoop)); DoorRelease = FindSeq(SEQ(AN_Door_Release));
	FlashlightClass = AFPSAnimTestFlashlight::StaticClass();
}

UFPSAnimTestAnimInstance* AFPSAnimTestCharacter::Anim() const
{
	return Cast<UFPSAnimTestAnimInstance>(GetMesh()->GetAnimInstance());
}

void AFPSAnimTestCharacter::BeginPlay()
{
	Super::BeginPlay();
	GetMesh()->HideBoneByName(TEXT("head"), PBO_None);   // camera sits at the eyes
	ShadowMesh->SetLeaderPoseComponent(GetMesh());
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
		if (PC->PlayerCameraManager) { PC->PlayerCameraManager->ViewPitchMin = -82.f; PC->PlayerCameraManager->ViewPitchMax = 75.f; }
	}
	if (FlashlightClass)
	{
		FActorSpawnParameters P; P.Owner = this;
		Flashlight = GetWorld()->SpawnActor<AFPSAnimTestFlashlight>(FlashlightClass, GetActorTransform(), P);
		AttachFlashToHand(false);
	}
	// the camera sits a few cm in front of the eyes: a short near plane keeps the own body from being cut open when looking down
	GetWorld()->Exec(GetWorld(), TEXT("r.SetNearClipPlane 4"));
	if (UFPSAnimTestAnimInstance* A = Anim()) A->FlashInHand = FPSAnimData::FlashlightInHand();
	BuildMenu();
	bAutoTest = FParse::Param(FCommandLine::Get(), TEXT("FPSAnimAutoTest"));
	FString TourSpec, WalkSpec;
	if (FParse::Value(FCommandLine::Get(), TEXT("NLAMWalk="), WalkSpec, false))
	{
		TArray<FString> Rs; WalkSpec.ParseIntoArray(Rs, TEXT("|"), true);
		for (const FString& R : Rs)
		{
			FString Name, Pts;
			if (!R.Split(TEXT(":"), &Name, &Pts)) continue;
			FWalkRoute W; W.Name = Name;
			TArray<FString> Ps; Pts.ParseIntoArray(Ps, TEXT(";"), true);
			for (const FString& P : Ps) { FString X, Y; if (P.Split(TEXT(","), &X, &Y)) W.Pts.Add(FVector2D(FCString::Atof(*X), FCString::Atof(*Y))); }
			if (W.Pts.Num() >= 2) WalkRoutes.Add(W);
		}
		bAutoTest = true;
		GetWorld()->Exec(GetWorld(), TEXT("t.MaxFPS 60"));
		FTimerHandle H; GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this]() { StartWalkRoute(0); }), 2.0f, false);
	}
	else if (FParse::Value(FCommandLine::Get(), TEXT("NLAMNav="), TourSpec, false)) { bAutoTest = true; RunNavTest(TourSpec, 0); }
	else if (FParse::Value(FCommandLine::Get(), TEXT("NLAMTour="), TourSpec, false)) { bAutoTest = true; BuildTour(TourSpec); }
	else if (bAutoTest) { GetWorld()->Exec(GetWorld(), TEXT("t.MaxFPS 60")); if (bDemoMode) BuildDemoAutoTest(); else BuildAutoTest(); }
}

void AFPSAnimTestCharacter::AttachFlashToHand(bool bHand)
{
	if (!Flashlight) return;
	Flashlight->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, bHand ? FName("hand_r") : FName("pelvis"));
	Flashlight->SetActorRelativeTransform(bHand ? FPSAnimData::FlashlightInHand() : FPSAnimData::FlashlightOnBelt());
	Flashlight->SetLightOn(bHand);
	bFlashInHand = bHand;
	if (!bHand && Flashlight->Beam) Flashlight->Beam->SetRelativeRotation(FRotator::ZeroRotator);
}

// ------------------------------------------------------------------------------------ input
bool AFPSAnimTestCharacter::Pressed(const FKey& K) const
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	return (PC && PC->WasInputKeyJustPressed(K)) || AutoPressedThisFrame.Contains(K);
}

bool AFPSAnimTestCharacter::Released(const FKey& K) const
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	return (PC && PC->WasInputKeyJustReleased(K)) || AutoReleasedThisFrame.Contains(K);
}

bool AFPSAnimTestCharacter::Down(const FKey& K) const
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	return (PC && PC->IsInputKeyDown(K)) || AutoHeld.Contains(K);
}

void AFPSAnimTestCharacter::Tick(float Dt)
{
	Super::Tick(Dt);
	if (bAutoTest) AutoTick(Dt);
	HandleInput(Dt);
	UpdateAction(Dt);
	UpdateFlashlight(Dt);
	UpdateProps(Dt);
	UpdateCollisionIgnore();
	UpdateCamera(Dt);
	UpdateAim(Dt);
	if (bDemoMode) UpdateDemoSystems(Dt);
	if (WalkRoute >= 0) UpdateWalkTest(Dt);
	UpdatePrompt();
	if (bAutoTest) TrackPoseJumps();
	AutoPressedThisFrame.Reset();
	AutoReleasedThisFrame.Reset();
}

void AFPSAnimTestCharacter::HandleInput(float Dt)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	float Mx = 0, My = 0;
	PC->GetInputMouseDelta(Mx, My);
	Mx += AutoYawRate * Dt;
	if (bCCTVOpen)
	{
		// ---- security camera interface: the mouse is a cursor, keys switch cameras / light
		CCTVStatic = FMath::Max(0.f, CCTVStatic - Dt);
		const int32 N = CCTVCams.Num();
		if (Pressed(EKeys::One)) SelectCCTV(0);
		if (Pressed(EKeys::Two)) SelectCCTV(1);
		if (Pressed(EKeys::Three)) SelectCCTV(2);
		if (N > 0 && (Pressed(EKeys::Right) || Pressed(EKeys::D))) SelectCCTV((CCTVIndex + 1) % N);
		if (N > 0 && (Pressed(EKeys::Left) || Pressed(EKeys::A))) SelectCCTV((CCTVIndex + N - 1) % N);
		if (Pressed(EKeys::L) || Pressed(EKeys::SpaceBar)) CCTVAction(100);
		if (Pressed(EKeys::LeftMouseButton))
		{
			float X = 0, Y = 0;
			if (PC->GetMousePosition(X, Y))
			{
				for (int32 i = 0; i < CCTVButtonRects.Num(); ++i)
				{
					if (CCTVButtonRects[i].IsInside(FVector2D(X, Y))) { CCTVAction(CCTVButtonIds[i]); break; }
				}
			}
		}
		if (bCCTVOpen && (Pressed(EKeys::Escape) || Pressed(EKeys::E))) CloseCCTV();
		return;
	}
	AddControllerYawInput(Mx * MouseSensitivity);
	AddControllerPitchInput(-My * MouseSensitivity);

	const bool bFree = Act == EFPSAct::None && !bAligning;
	if (bFree)
	{
		const FRotator YawRot(0, PC->GetControlRotation().Yaw, 0);
		const float F = (Down(EKeys::W) ? 1.f : 0.f) - (Down(EKeys::S) ? 1.f : 0.f);
		const float R = (Down(EKeys::D) ? 1.f : 0.f) - (Down(EKeys::A) ? 1.f : 0.f);
		AddMovementInput(YawRot.Vector(), F);
		AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y), R);
		const bool bCarry = CarriedCan || bKeepCarryPose;
		bRunning = F > 0.f && !bCarry && (Down(EKeys::LeftShift) || Down(EKeys::RightShift));
		// elliptical limit: forward / backward / sideways each have their own top speed
		const float Fm = F >= 0.f ? (bRunning ? RunSpeed : WalkSpeed) : BackSpeed;
		float Max = WalkSpeed;
		if (FMath::Abs(F) + FMath::Abs(R) > 0.f)
		{
			const FVector2D Dir = FVector2D(F, R).GetSafeNormal();
			Max = 1.f / FMath::Sqrt(FMath::Square(Dir.X / Fm) + FMath::Square(Dir.Y / SideSpeed));
		}
		if (bCarry) Max = FMath::Min(Max, CarrySpeed);
		UCharacterMovementComponent* CM = GetCharacterMovement();
		// accelerate into the run a bit slower than into the walk -> smooth walk/run transition
		CM->MaxWalkSpeed = FMath::FInterpConstantTo(CM->MaxWalkSpeed, Max, Dt, 420.f);
		CM->MaxAcceleration = bRunning ? 520.f : 650.f;
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), YawRot, Dt, 12.f));
	}
	else
	{
		FRotator C = PC->GetControlRotation();
		const float Rel = FRotator::NormalizeAxis(C.Yaw - GetActorRotation().Yaw);
		const float Cl = FMath::Clamp(Rel, -YawLimitDeg, YawLimitDeg);
		if (!FMath::IsNearlyEqual(Rel, Cl)) { C.Yaw = GetActorRotation().Yaw + FMath::FInterpTo(Rel, Cl, Dt, 10.f); PC->SetControlRotation(C); }
	}

	// ---- animation menu
	if (Pressed(EKeys::Tab)) bMenuOpen = !bMenuOpen;
	if (bMenuOpen)
	{
		if (Pressed(EKeys::Escape)) { bMenuOpen = false; return; }
		if (Pressed(EKeys::Down) || Pressed(EKeys::MouseScrollDown)) MenuIndex = (MenuIndex + 1) % MenuLabels.Num();
		if (Pressed(EKeys::Up) || Pressed(EKeys::MouseScrollUp)) MenuIndex = (MenuIndex + MenuLabels.Num() - 1) % MenuLabels.Num();
		if (Pressed(EKeys::Enter) || Pressed(EKeys::LeftMouseButton)) { RunMenuEntry(MenuIndex); bMenuOpen = false; }
		return;   // the open menu takes the other keys (movement and look still work)
	}

	// ---- direct keys
	if (Pressed(EKeys::E)) TryInteract();
	if (Pressed(EKeys::Q) && InClip(RepairLoop)) PlayQueue({ Clip(RepairFail), Clip(RepairLoop, true) }, 0.12f);
	if (Pressed(EKeys::F)) RunMenuEntry(9);
	if (Pressed(EKeys::RightMouseButton) && Flash == EFPSFlash::Held && Act == EFPSAct::None) SetFlash(EFPSFlash::Raising, FlashRaise, false, 0.12f, EFPSAnimMask::UpperBody);
	if (Released(EKeys::RightMouseButton) && (Flash == EFPSFlash::Raised || Flash == EFPSFlash::Raising)) SetFlash(EFPSFlash::Lowering, FlashLower, false, 0.08f, EFPSAnimMask::UpperBody);
	if (bDemoMode && IsSeated() && bCCTVJustClosed && Pressed(EKeys::R)) OpenCCTV();
	if (AFPSAnimTestDrownedDummy* D = bDemoMode ? nullptr : NearestDummy())
	{
		if (Pressed(EKeys::L)) D->ToggleLamp();
		if (Pressed(EKeys::One)) D->CmdIdle();
		if (Pressed(EKeys::Two)) D->CmdWalk();
		if (Pressed(EKeys::Three)) D->CmdAlert();
		if (Pressed(EKeys::Four)) D->CmdFrightened();
		if (Pressed(EKeys::Five)) D->CmdRetreat();
		if (Pressed(EKeys::Six)) D->CmdEscape();
		if (Pressed(EKeys::Zero)) D->CmdReset();
	}
	if (Pressed(EKeys::C)) ToggleCCTV();
}

void AFPSAnimTestCharacter::ToggleCCTV()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	ACameraActor* Cam = nullptr;
	for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It) { if (It->ActorHasTag(TEXT("CCTV"))) { Cam = *It; break; } }
	bCCTV = !bCCTV && Cam;
	PC->SetViewTargetWithBlend(bCCTV ? (AActor*)Cam : (AActor*)this, 0.f);
	ShadowMesh->SetVisibility(bCCTV);       // full body with head in the preview
}

void AFPSAnimTestCharacter::UpdateAim(float Dt)
{
	UFPSAnimTestAnimInstance* A = Anim();
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!A || !PC) return;
	const FRotator View = PC->GetControlRotation();
	A->ViewPitch = FRotator::NormalizeAxis(View.Pitch);
	A->SpineAimTarget = (Act == EFPSAct::None && !bAligning) ? 1.f : 0.f;
	// camera look point: what the crosshair is on (trace), at least 1.5 m away
	const FVector Start = Camera->GetComponentLocation();
	const FVector Dir = View.Vector();
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(FPSAnimTestAim), false, this);
	if (Flashlight) Q.AddIgnoredActor(Flashlight);
	if (CarriedCan) Q.AddIgnoredActor(CarriedCan);
	float Dist = 2500.f;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start + Dir * 20.f, Start + Dir * 2500.f, ECC_Visibility, Q)) Dist = FMath::Max(150.f, Hit.Distance + 20.f);
	FlashAimPoint = Start + Dir * Dist;
	A->FlashAimPointWS = FlashAimPoint;
	// carry frame for the light: FPS eye position + a slightly lagging view rotation (the hand follows the view
	// with a short delay instead of being glued to it; the beam itself still points exactly at the look point)
	FlashViewRot = FQuat::Slerp(FlashViewRot, View.Quaternion(), FMath::Clamp(Dt * 14.f, 0.f, 1.f));
	{   // never trail more than 40 deg behind the view (continuous, no snap)
		const float Lag = FlashViewRot.AngularDistance(View.Quaternion()), MaxLag = FMath::DegreesToRadians(40.f);
		if (Lag > MaxLag) FlashViewRot = FQuat::Slerp(View.Quaternion(), FlashViewRot, MaxLag / Lag);
	}
	A->CameraWS = FTransform(FlashViewRot, CamPos);
	A->FlashRaiseTarget = (Flash == EFPSFlash::Raised || Flash == EFPSFlash::Raising) ? 1.f : 0.f;
	const bool bAim = bFlashInHand && Act == EFPSAct::None && (Flash == EFPSFlash::Held || Flash == EFPSFlash::Raised || Flash == EFPSFlash::Raising || Flash == EFPSFlash::Lowering);
	A->FlashAimTarget = bAim ? 1.f : 0.f;
	// the spot itself always points exactly at the look point (the arm/wrist aim gets the model within a few degrees)
	if (bFlashInHand && Flashlight && Flashlight->Beam)
	{
		const FVector From = Flashlight->Beam->GetComponentLocation();
		const FVector Want = (FlashAimPoint - From).GetSafeNormal();
		const FVector Model = Flashlight->GetActorForwardVector();
		const float W = bAim ? 1.f : 0.f;
		const FVector Dir2 = (Model * (1.f - W) + Want * W).GetSafeNormal();
		Flashlight->Beam->SetWorldRotation(Dir2.Rotation());
	}
}

// ------------------------------------------------------------------------------------ menu
void AFPSAnimTestCharacter::BuildMenu()
{
	MenuLabels = {
		TEXT("0  Dur / ayakta nefes (AN_Standing_Breathing_Idle)"),
		TEXT("1  Otur -> bekle (AN_Sit_Down -> AN_Sit_Idle)  [E: kalk]"),
		TEXT("2  Kalk (AN_Stand_Up)"),
		TEXT("3  Otururken d\u00fc\u011fmeye bas (AN_Sit_ButtonPress)  - varsay\u0131lan ak\u0131\u015fta yok"),
		TEXT("4  Otururken masaya e\u011fil (AN_Sit_LeanForward)  - varsay\u0131lan ak\u0131\u015fta yok"),
		TEXT("5  Tamir: Start -> Loop  (AN_Repair_Start / Loop)"),
		TEXT("6  Tamir: Fail -> Loop  (AN_Repair_Fail)  [Q]"),
		TEXT("7  Tamir: Success  (AN_Repair_Success)  [E]"),
		TEXT("8  Bidonu al (AN_Fuel_Pickup)  -> ta\u015f\u0131ma"),
		TEXT("9  El fenerini \u00e7\u0131kar / kald\u0131r (AN_Flashlight_Equip / Unequip)  [F]"),
		TEXT("10 El feneri: etraf\u0131 tara (AN_Flashlight_RaiseSweep)"),
		TEXT("11 Yak\u0131t d\u00f6k: Start -> Loop  (AN_Fuel_Pour_Start / Loop)  [E: End]"),
		TEXT("12 Bidonu yere b\u0131rak (AN_Fuel_PutDown)"),
		TEXT("13 Drowned: Idle  [1]"),
		TEXT("14 Drowned: Walk  [2]"),
		TEXT("15 Drowned: Alert  [3]"),
		TEXT("16 Drowned: Frightened  [4]"),
		TEXT("17 Drowned: lamba a\u00e7 / kapat (Light Reaction -> Cover -> Retreat -> Escape / Recovery)  [L]"),
		TEXT("18 Kap\u0131 kolunu tut (AN_Door_GrabHandle -> AN_Door_HoldLoop)  [E: b\u0131rak]"),
		TEXT("19 Kap\u0131 kolunu b\u0131rak (AN_Door_Release)"),
		TEXT("20 Drowned: Light_Reaction (tek ba\u015f\u0131na)"),
		TEXT("21 Drowned: Cover_Eyes (d\u00f6ng\u00fc)"),
		TEXT("22 Drowned: Recovery -> Idle"),
		TEXT("23 Drowned: Retreat (geri ad\u0131m, d\u00f6ng\u00fc)  [5]"),
		TEXT("24 Drowned: EscapeTurn -> EscapeWalk (d\u00f6n\u00fcp ka\u00e7)  [6]"),
		TEXT("25 Drowned: ba\u015flang\u0131\u00e7 noktas\u0131na s\u0131f\u0131rla  [0]"),
		TEXT("26 CCTV \u00f6nizleme kameras\u0131 a\u00e7 / kapat  [C]"),
	};
}

void AFPSAnimTestCharacter::RunMenuEntry(int32 Id)
{
	AFPSAnimTestDrownedDummy* D = NearestDummy();
	switch (Id)
	{
	case 0: StopAll(0.3f); break;
	case 1: if (!IsSeated()) PlayQueue({ Clip(SitDown), Clip(SitIdle, true) }, 0.3f); break;
	case 2: if (IsSeated()) PlayQueue({ Clip(StandUp) }, 0.08f); break;
	case 3: PlayQueue(IsSeated() ? TArray<FFPSQueuedClip>{ Clip(SitPress), Clip(SitIdle, true) } : TArray<FFPSQueuedClip>{ Clip(SitDown), Clip(SitPress), Clip(SitIdle, true) }, IsSeated() ? 0.08f : 0.3f); break;
	case 4: PlayQueue(IsSeated() ? TArray<FFPSQueuedClip>{ Clip(SitLean), Clip(SitIdle, true) } : TArray<FFPSQueuedClip>{ Clip(SitDown), Clip(SitLean), Clip(SitIdle, true) }, IsSeated() ? 0.08f : 0.3f); break;
	case 5: PlayQueue({ Clip(RepairStart), Clip(RepairLoop, true) }, 0.3f); break;
	case 6: if (InClip(RepairLoop)) PlayQueue({ Clip(RepairFail), Clip(RepairLoop, true) }, 0.12f); else PlayQueue({ Clip(RepairStart), Clip(RepairLoop), Clip(RepairFail), Clip(RepairLoop, true) }, 0.3f); break;
	case 7: if (InClip(RepairLoop)) PlayQueue({ Clip(RepairSuccess) }, 0.12f); else PlayQueue({ Clip(RepairStart), Clip(RepairLoop), Clip(RepairSuccess) }, 0.3f); break;
	case 8: bKeepCarryPose = true; PlayQueue({ Clip(FuelPickup) }, 0.3f); break;
	case 9:
		if (Act != EFPSAct::None || CarriedCan || bKeepCarryPose) break;
		if (Flash == EFPSFlash::Belt) SetFlash(EFPSFlash::Equipping, FlashEquip, false, 0.2f, EFPSAnimMask::RightArm);
		else if (Flash == EFPSFlash::Held) SetFlash(EFPSFlash::Unequipping, FlashUnequip, false, 0.12f, EFPSAnimMask::RightArm);
		break;
	case 10: if (Flash == EFPSFlash::Held && Act == EFPSAct::None) SetFlash(EFPSFlash::Sweeping, FlashSweep, false, 0.2f, EFPSAnimMask::UpperBody); break;
	case 11: PlayQueue({ Clip(FuelPourStart), Clip(FuelPourLoop, true) }, 0.25f); break;
	case 12: PlayQueue({ Clip(FuelPutDown, false, CarriedCan ? EFPSClipEvent::PutCan : EFPSClipEvent::None) }, 0.2f); bKeepCarryPose = false; break;
	case 13: if (D) D->CmdIdle(); break;
	case 14: if (D) D->CmdWalk(); break;
	case 15: if (D) D->CmdAlert(); break;
	case 16: if (D) D->CmdFrightened(); break;
	case 17: if (D) D->ToggleLamp(); break;
	case 18: PlayQueue({ Clip(DoorGrab), Clip(DoorHold, true) }, 0.25f); break;
	case 19: PlayQueue({ Clip(DoorRelease) }, InClip(DoorHold) ? 0.12f : 0.2f); break;
	case 20: if (D) D->CmdPlay(EDrownedState::Reacting); break;
	case 21: if (D) D->CmdPlay(EDrownedState::Covering); break;
	case 22: if (D) D->CmdPlay(EDrownedState::Recovering); break;
	case 23: if (D) D->CmdRetreat(); break;
	case 24: if (D) D->CmdEscape(); break;
	case 25: if (D) D->CmdReset(); break;
	case 26: ToggleCCTV(); break;
	default: break;
	}
}

// ------------------------------------------------------------------------------------ clip queue
void AFPSAnimTestCharacter::PlayQueue(const TArray<FFPSQueuedClip>& Clips, float Blend)
{
	if (Clips.Num() == 0) return;
	StowFlashlightNow();
	Queue = Clips;
	Act = EFPSAct::Queue;
	bPendingStand = false;
	UCharacterMovementComponent* CM = GetCharacterMovement();
	CM->StopMovementImmediately();
	CM->DisableMovement();
	if (!bAligning) YawLimitDeg = 100.f;
	StartClip(0, Blend);
}

void AFPSAnimTestCharacter::StartClip(int32 Index, float Blend)
{
	QueueIdx = Index; ClipTime = 0.f; bEventDone = false;
	const FFPSQueuedClip& C = Queue[Index];
	if (C.Seq) Anim()->PlayLayer(1, C.Seq, C.bLoop, Blend, EFPSAnimMask::FullBody);
	if (C.Seq == SitIdle && bPendingStand) { bPendingStand = false; PlayQueue({ Clip(StandUp) }, 0.08f); }
}

void AFPSAnimTestCharacter::FinishQueue()
{
	Act = EFPSAct::None;
	QueueIdx = -1;
	Anim()->StopStack(1, 0.25f);
	if (bKeepCarryPose || CarriedCan)
	{
		const FFPSAnimLayer* Top = Anim()->GetTop(0);
		if (!Top || Top->Seq != FuelCarryIdle) Anim()->PlayLayer(0, FuelCarryIdle, true, 0.0f, EFPSAnimMask::RightArm, 1.f, true);
	}
	else if (Flash == EFPSFlash::Belt)
	{
		Anim()->StopStack(0, 0.2f);
	}
	// hand control back: walking mode, no residual velocity, capsule exactly on the floor
	UCharacterMovementComponent* CM = GetCharacterMovement();
	CM->StopMovementImmediately();
	CM->SetMovementMode(MOVE_Walking);
	CM->MaxWalkSpeed = WalkSpeed;
	YawLimitDeg = 180.f;
}

void AFPSAnimTestCharacter::StopAll(float Blend)
{
	if (Act == EFPSAct::Queue)
	{
		FinishQueue();
		Anim()->StopStack(1, Blend);
	}
}

void AFPSAnimTestCharacter::StowFlashlightNow()
{
	if (Flash == EFPSFlash::Belt) return;
	AttachFlashToHand(false);
	Flash = EFPSFlash::Belt;
	Anim()->StopStack(0, 0.2f);
}

void AFPSAnimTestCharacter::SetFlash(EFPSFlash S, UAnimSequence* ClipSeq, bool bLoop, float Blend, EFPSAnimMask Mask, bool bLocoArm)
{
	Flash = S; FlashTime = 0.f;
	if (ClipSeq) Anim()->PlayLayer(0, ClipSeq, bLoop, Blend, Mask, 1.f, bLocoArm);
}

void AFPSAnimTestCharacter::BeginAlign(const FTransform& Stand, float YawLimit)
{
	bAligning = true; AlignT = 0.f;
	AlignFrom = GetActorTransform(); AlignTo = Stand;
	YawLimitDeg = YawLimit;
}

// ------------------------------------------------------------------------------------ stations
AFPSAnimTestStation* AFPSAnimTestCharacter::FindStation(float& OutDist) const
{
	AFPSAnimTestStation* Best = nullptr; OutDist = 1e9f;
	for (TActorIterator<AFPSAnimTestStation> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist2D(It->GetActorLocation(), GetActorLocation());
		if (D < It->InteractRadius && D < OutDist) { Best = *It; OutDist = D; }
	}
	return Best;
}

AFPSAnimTestFuelCan* AFPSAnimTestCharacter::FindCan(float& OutDist) const
{
	AFPSAnimTestFuelCan* Best = nullptr; OutDist = 1e9f;
	for (TActorIterator<AFPSAnimTestFuelCan> It(GetWorld()); It; ++It)
	{
		if (It->bCarried) continue;
		const float D = FVector::Dist2D(It->GetActorLocation(), GetActorLocation());
		if (D < 130.f && D < OutDist) { Best = *It; OutDist = D; }
	}
	return Best;
}

AFPSAnimTestDrownedDummy* AFPSAnimTestCharacter::NearestDummy() const
{
	AFPSAnimTestDrownedDummy* Best = nullptr; float BD = 1e9f;
	for (TActorIterator<AFPSAnimTestDrownedDummy> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
		if (D < BD) { BD = D; Best = *It; }
	}
	return Best;
}

FTransform AFPSAnimTestCharacter::StandFor(const AFPSAnimTestStation* S) const
{
	FTransform T = S->GetActorTransform();
	T.SetScale3D(FVector::OneVector);
	T.AddToTranslation(FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	return T;
}

FTransform AFPSAnimTestCharacter::StandForCan(const AFPSAnimTestFuelCan* C) const
{
	const FRotator Yaw(0, C->GetActorRotation().Yaw, 0);
	const FVector Feet = C->GetActorLocation() - Yaw.RotateVector(FPSAnimData::CanSpotActor());
	return FTransform(Yaw, Feet + FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
}

void AFPSAnimTestCharacter::IgnoreStationProps(const AFPSAnimTestStation* S)
{
	// The chair / desk block the pawn, but the stand point is closer to them than the capsule radius:
	// ignore them while seated and until the capsule is clear again (fixes "stuck after standing up").
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		const UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (!C || C->Bounds.SphereRadius > 200.f) continue;    // skip floor / walls
		if (FVector::Dist2D(It->GetActorLocation(), S->GetActorLocation()) > 150.f) continue;
		GetCapsuleComponent()->IgnoreActorWhenMoving(*It, true);
		IgnoredProps.AddUnique(*It);
	}
}

void AFPSAnimTestCharacter::UpdateCollisionIgnore()
{
	if (IgnoredProps.Num() == 0 || Act != EFPSAct::None) return;
	// restore collision with each prop as soon as the capsule no longer overlaps it
	TArray<FOverlapResult> Hits;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(FPSAnimTestClear), false, this);
	GetWorld()->OverlapMultiByChannel(Hits, GetCapsuleComponent()->GetComponentLocation(), GetCapsuleComponent()->GetComponentQuat(), ECC_Pawn,
		FCollisionShape::MakeCapsule(GetCapsuleComponent()->GetScaledCapsuleRadius() + 2.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), Q);
	for (int32 i = IgnoredProps.Num() - 1; i >= 0; --i)
	{
		AActor* A = IgnoredProps[i];
		const bool bStillOverlapping = Hits.ContainsByPredicate([A](const FOverlapResult& R) { return R.GetActor() == A; });
		if (!A || !bStillOverlapping)
		{
			if (A) GetCapsuleComponent()->IgnoreActorWhenMoving(A, false);
			IgnoredProps.RemoveAt(i);
		}
	}
}

void AFPSAnimTestCharacter::TryInteract()
{
	if (bAligning) return;
	if (Act == EFPSAct::Queue)
	{
		if (IsSeated())
		{
			// demo: first E at the desk opens the security cameras, E after closing them stands up
			if (HasCCTVSystem() && !bCCTVJustClosed) OpenCCTV();
			else PlayQueue({ Clip(StandUp) }, 0.1f);
		}
		else if (InClip(SitDown) || InClip(SitPress) || InClip(SitLean)) bPendingStand = true;   // stand right after
		else if (InClip(RepairLoop)) { PlayQueue({ Clip(RepairSuccess) }, 0.12f); if (AFPSDemoPower* P = AFPSDemoPower::Get(this)) { P->Repair(); Metric(TEXT("generator repaired")); } }
		else if (InClip(FuelPourLoop)) { PlayQueue({ Clip(FuelPourEnd) }, 0.12f); if (AFPSDemoPower* P = AFPSDemoPower::Get(this)) { P->AddFuel(P->FuelPerPour); Metric(FString::Printf(TEXT("fuel added -> %.0f %%"), P->Fuel)); } }
		else if (InClip(DoorHold)) PlayQueue({ Clip(DoorRelease) }, 0.12f);
		else if (InClip(DoorGrab)) { Queue.SetNum(QueueIdx + 1); Queue.Add(Clip(DoorRelease)); }   // release right after the grab
		else if (Queue.IsValidIndex(QueueIdx) && Queue[QueueIdx].bLoop) StopAll(0.3f);
		return;
	}
	float DS = 0, DC = 0;
	AFPSAnimTestStation* S = FindStation(DS);
	AFPSAnimTestFuelCan* C = CarriedCan ? nullptr : FindCan(DC);
	if (C && (!S || DC < DS))
	{
		TargetCan = C;
		bKeepCarryPose = true;
		BeginAlign(StandForCan(C), 70.f);
		PlayQueue({ Clip(FuelPickup, false, EFPSClipEvent::PickCan) }, 0.25f);
		return;
	}
	if (S && S->Type == EFPSStationType::FuelFill)
	{
		BeginAlign(StandFor(S), 70.f);
		PlayQueue({ Clip(FuelPourStart), Clip(FuelPourLoop, true) }, 0.25f);
		return;
	}
	if (CarriedCan)
	{
		bKeepCarryPose = false;
		PlayQueue({ Clip(FuelPutDown, false, EFPSClipEvent::PutCan) }, 0.2f);
		return;
	}
	if (!S) return;
	switch (S->Type)
	{
	case EFPSStationType::Chair:
		bCCTVJustClosed = false;
		IgnoreStationProps(S);
		BeginAlign(StandFor(S), 105.f);
		PlayQueue({ Clip(SitDown), Clip(SitIdle, true) }, 0.3f);
		break;
	case EFPSStationType::Generator: BeginAlign(StandFor(S), 75.f); PlayQueue({ Clip(RepairStart), Clip(RepairLoop, true) }, 0.3f); break;
	case EFPSStationType::Flashlight: RunMenuEntry(Flash == EFPSFlash::Held ? 10 : 9); break;
	case EFPSStationType::Door: BeginAlign(StandFor(S), 70.f); PlayQueue({ Clip(DoorGrab), Clip(DoorHold, true) }, 0.25f); break;
	case EFPSStationType::Charger: bCharging = !bCharging; break;
	default: break;
	}
}

void AFPSAnimTestCharacter::UpdateAction(float Dt)
{
	if (bAligning)
	{
		AlignT = FMath::Min(1.f, AlignT + Dt / 0.3f);
		const float A = FMath::SmoothStep(0.f, 1.f, AlignT);
		SetActorLocationAndRotation(FMath::Lerp(AlignFrom.GetLocation(), AlignTo.GetLocation(), A),
			FQuat::Slerp(AlignFrom.GetRotation(), AlignTo.GetRotation(), A), false, nullptr, ETeleportType::TeleportPhysics);
		if (AlignT >= 1.f) bAligning = false;
	}
	Anim()->bCarryLoco = (CarriedCan || bKeepCarryPose) && Act == EFPSAct::None;
	if (Act != EFPSAct::Queue || !Queue.IsValidIndex(QueueIdx)) return;
	ClipTime += Dt;
	FFPSQueuedClip& C = Queue[QueueIdx];
	const float Len = C.Seq ? C.Seq->GetPlayLength() : 0.f;
	if (C.Event == EFPSClipEvent::PickCan && !bEventDone && TargetCan && ClipTime >= FPSAnimData::FuelGrabT * Len)
	{
		bEventDone = true;
		// the right hand has closed on the handle: attach and blend out the small hand-over offset
		CarriedCan = TargetCan; TargetCan = nullptr;
		CarriedCan->SetCarried(true);
		const FTransform Before = CarriedCan->GetActorTransform();
		const FTransform HandCS = GetMesh()->GetSocketTransform(TEXT("hand_r"), RTS_Component);
		CarriedCan->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepWorldTransform, TEXT("hand_r"));
		CanBlendFrom = CarriedCan->GetRootComponent()->GetRelativeTransform();
		CanBlend = 0.f; bCanBlendToHand = true;
		const FTransform Target = FPSAnimData::CanInHand() * GetMesh()->GetSocketTransform(TEXT("hand_r"), RTS_World);
		const FVector Off = GetActorTransform().InverseTransformVectorNoScale(Target.GetLocation() - Before.GetLocation());
		Metric(FString::Printf(TEXT("can hand-over offset %.2f cm (actor dx=%.1f dy=%.1f dz=%.1f); hand_r CS=(%.1f, %.1f, %.1f)"), Off.Size(), Off.X, Off.Y, Off.Z,
			HandCS.GetLocation().X, HandCS.GetLocation().Y, HandCS.GetLocation().Z));
	}
	if (C.Event == EFPSClipEvent::PutCan && !bEventDone && CarriedCan && ClipTime >= FPSAnimData::CanReleaseT * Len)
	{
		bEventDone = true;
		CarriedCan->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		const FTransform W = CarriedCan->GetActorTransform();
		const float FloorZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		CanFloorTarget = FTransform(FRotator(0, W.Rotator().Yaw, 0), FVector(W.GetLocation().X, W.GetLocation().Y, FloorZ));
		Metric(FString::Printf(TEXT("can release: %.2f cm above floor (settles over 0.2 s)"), W.GetLocation().Z - FloorZ));
		CanBlendFrom = W; CanBlend = 0.f; bCanBlendToHand = false; SettlingCan = CarriedCan;
		CarriedCan->SetCarried(false);
		CarriedCan = nullptr;
	}
	if (!C.bLoop && ClipTime >= Len)
	{
		if (QueueIdx + 1 < Queue.Num()) StartClip(QueueIdx + 1, 0.05f);
		else FinishQueue();
	}
}

void AFPSAnimTestCharacter::UpdateFlashlight(float Dt)
{
	Anim()->bFlashlightLoco = Flash == EFPSFlash::Held;
	if (Flash == EFPSFlash::Belt || Flash == EFPSFlash::Held || Flash == EFPSFlash::Raised) return;
	FlashTime += Dt;
	auto Len = [](UAnimSequence* S) { return S ? S->GetPlayLength() : 0.f; };
	auto ToHold = [this](float Blend) { SetFlash(EFPSFlash::Held, FlashHold, true, Blend, EFPSAnimMask::RightArm, true); };
	switch (Flash)
	{
	case EFPSFlash::Equipping:
		if (!bFlashInHand && FlashTime >= FPSAnimData::FlashGrabT * Len(FlashEquip))
		{
			const FVector Before = Flashlight->GetActorLocation();
			AttachFlashToHand(true);
			Metric(FString::Printf(TEXT("flashlight belt->hand hand-over %.2f cm"), FVector::Dist(Before, Flashlight->GetActorLocation())));
		}
		if (FlashTime >= Len(FlashEquip)) ToHold(0.08f);
		break;
	case EFPSFlash::Raising: if (FlashTime >= Len(FlashRaise)) Flash = EFPSFlash::Raised; break;   // clip holds its last (raised) frame
	case EFPSFlash::Lowering: if (FlashTime >= Len(FlashLower)) ToHold(0.1f); break;
	case EFPSFlash::Sweeping: if (FlashTime >= Len(FlashSweep)) ToHold(0.2f); break;
	case EFPSFlash::Unequipping:
		if (bFlashInHand && FlashTime >= FPSAnimData::FlashReleaseT * Len(FlashUnequip))
		{
			const FVector Before = Flashlight->GetActorLocation();
			AttachFlashToHand(false);
			Metric(FString::Printf(TEXT("flashlight hand->belt hand-over %.2f cm"), FVector::Dist(Before, Flashlight->GetActorLocation())));
		}
		if (FlashTime >= Len(FlashUnequip)) { Flash = EFPSFlash::Belt; Anim()->StopStack(0, 0.15f); }
		break;
	default: break;
	}
}

void AFPSAnimTestCharacter::UpdateProps(float Dt)
{
	if (CanBlend >= 1.f) return;
	CanBlend = FMath::Min(1.f, CanBlend + Dt / (bCanBlendToHand ? 0.25f : 0.2f));
	const float A = FMath::SmoothStep(0.f, 1.f, CanBlend);
	if (bCanBlendToHand && CarriedCan)
	{
		FTransform T; T.Blend(CanBlendFrom, FPSAnimData::CanInHand(), A);
		CarriedCan->SetActorRelativeTransform(T);
	}
	else if (!bCanBlendToHand && SettlingCan)
	{
		FTransform T; T.Blend(CanBlendFrom, CanFloorTarget, A);
		SettlingCan->SetActorTransform(T);
	}
}

// ------------------------------------------------------------------------------------ camera
void AFPSAnimTestCharacter::UpdateCamera(float Dt)
{
	const FVector Head = GetMesh()->GetBoneLocation(TEXT("head"));
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const FRotator View = PC ? PC->GetControlRotation() : GetActorRotation();
	const FVector Flat = FRotator(0, View.Yaw, 0).Vector();
	const float Pitch = FRotator::NormalizeAxis(View.Pitch);
	const float DownT = Pitch < 0 ? FMath::Clamp(-Pitch / 80.f, 0.f, 1.f) : 0.f;
	// looking down the eyes move forward over the chest (with the spine bend from the AnimInstance): the chest no longer
	// fills the lower half of the view and the camera never ends up inside the neck / collar
	const FVector Eye = Head + GetActorForwardVector() * EyeForward + FVector(0, 0, EyeUp) + Flat * (DownT * 4.f);
	if (!bCamInit) { CamPos = Eye; bCamInit = true; }
	const float Spd = GetVelocity().Size2D();
	const bool bMoving = Act == EFPSAct::None && Spd > 20.f;
	// moving: damp the vertical head bob more the faster we go (run bob is filtered harder than walk bob)
	const float XY = bMoving ? 25.f : 16.f;
	const float Z = bMoving ? FMath::GetMappedRangeValueClamped(FVector2D(150.f, 446.f), FVector2D(7.f, 2.2f), Spd) : 14.f;
	CamPos.X = FMath::FInterpTo(CamPos.X, Eye.X, Dt, XY);
	CamPos.Y = FMath::FInterpTo(CamPos.Y, Eye.Y, Dt, XY);
	CamPos.Z = FMath::FInterpTo(CamPos.Z, Eye.Z, Dt, Z);
	if (bFreeCam)
	{
		Camera->bUsePawnControlRotation = false;
		Camera->SetWorldLocationAndRotation(FreeCamLoc, FreeCamRot);
	}
	else if (bTPView)
	{
		const FVector Target = GetActorLocation() + FVector(0, 0, -15.f);
		const FVector P = GetActorLocation() + GetActorRotation().RotateVector(TPOffset);
		Camera->bUsePawnControlRotation = false;
		Camera->SetWorldLocationAndRotation(P, (Target - P).Rotation());
		TPTimer -= Dt;
		if (TPTimer <= 0.f) { bTPView = false; Camera->bUsePawnControlRotation = true; ShadowMesh->SetVisibility(false); }
	}
	else
	{
		FVector Shake = FVector::ZeroVector;
		if (ScareT >= 0.f && ScareT < 1.3f) Shake = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)) * 3.5f * (1.f - ScareT / 1.3f);
		Camera->SetWorldLocation(CamPos + Shake);
	}
	if (bMeasureFeet)
	{
		CamZMin = FMath::Min(CamZMin, (float)CamPos.Z); CamZMax = FMath::Max(CamZMax, (float)CamPos.Z);
		const FVector Foot = GetMesh()->GetBoneLocation(TEXT("ball_l"));
		const float FloorZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const float AnkleZ = GetMesh()->GetBoneLocation(TEXT("foot_l")).Z - FloorZ;
		// a stance window = ball on the floor and heel not yet lifted; the world distance the ball travels
		// inside one window is the foot slide (0 = perfectly planted)
		const bool bStance = Foot.Z - FloorZ < 2.6f && AnkleZ < 9.5f;
		if (bStance && !bInStance) { bInStance = true; StanceStart = Foot; StanceFrames = 0; }
		if (bStance) { StanceLast = Foot; ++StanceFrames; }
		if (!bStance && bInStance)
		{
			bInStance = false;
			if (StanceFrames >= 3) StanceSlides.Add(FVector::Dist2D(StanceStart, StanceLast));
		}
		LastFoot = Foot; bLastFootValid = true;
		FootSamples[0].Add(FVector(Foot.X, Foot.Y, Foot.Z - FloorZ));
		const FVector FootR = GetMesh()->GetBoneLocation(TEXT("ball_r"));
		FootSamples[1].Add(FVector(FootR.X, FootR.Y, FootR.Z - FloorZ));
		FootTimes.Add(AutoClock);
		{
			UFPSAnimTestAnimInstance* A = Anim();
			const FVector L = GetActorLocation();
			const FVector FL = GetMesh()->GetBoneLocation(TEXT("foot_l"));
			FootCsv.Add(FString::Printf(TEXT("%.5f,%.5f,%.3f,%.3f,%.3f,%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.5f,%.5f,%.5f"),
				AutoClock, GetWorld()->GetDeltaSeconds(), L.X, L.Y, L.Z, GetActorRotation().Yaw, Foot.X, Foot.Y, Foot.Z, FL.X, FL.Y, FL.Z,
				A->GetCycleTime(A->RunCycles), A->GetCycleTime(A->WalkCycles), A->GetLocoSpeed()));
		}
	}
	else bLastFootValid = false;
}

void AFPSAnimTestCharacter::UpdatePrompt()
{
	Prompt.Reset();
	if (Act == EFPSAct::Queue)
	{
		if (IsSeated() && HasCCTVSystem())
		{
			if (bCCTVOpen) Prompt.Reset();
			else if (bCCTVJustClosed) Prompt = TEXT("[E] Kalk     [R] Kameraları tekrar aç");
			else Prompt = TEXT("[E] Güvenlik kameraları");
		}
		else if (IsSeated()) Prompt = TEXT("[E] Kalk    (Fare: etrafa bak)");
		else if (InClip(RepairLoop)) Prompt = TEXT("[E] Repair_Success    [Q] Repair_Fail -> Loop");
		else if (InClip(FuelPourLoop)) Prompt = TEXT("[E] Fuel_Pour_End");
		else if (InClip(DoorHold)) Prompt = TEXT("[E] Kap\u0131 kolunu b\u0131rak (AN_Door_Release)");
		else if (Queue.IsValidIndex(QueueIdx) && Queue[QueueIdx].bLoop) Prompt = TEXT("[E] Durdur");
	}
	else
	{
		float DS, DC;
		const AFPSAnimTestStation* S = FindStation(DS);
		const AFPSAnimTestFuelCan* C = CarriedCan ? nullptr : FindCan(DC);
		if (C && (!S || DC < DS)) Prompt = TEXT("[E] Bidonu al (AN_Fuel_Pickup)");
		else if (S && S->Type == EFPSStationType::FuelFill) Prompt = TEXT("[E] Yak\u0131t d\u00f6k (Pour_Start -> Loop)");
		else if (CarriedCan) Prompt = TEXT("[E] Bidonu yere b\u0131rak (AN_Fuel_PutDown)");
		else if (S)
		{
			switch (S->Type)
			{
			case EFPSStationType::Chair: Prompt = bDemoMode ? TEXT("[E] Sandalyeye otur") : TEXT("[E] Otur (Sit_Down -> Sit_Idle)"); break;
				case EFPSStationType::Generator:
				{
					const AFPSDemoPower* P = bDemoMode ? AFPSDemoPower::Get(this) : nullptr;
					Prompt = P ? (P->IsBroken() ? TEXT("[E] Jenerat\u00f6r ARIZALI - tamir et") : TEXT("[E] Jenerat\u00f6r\u00fc kontrol et / tamir")) : TEXT("[E] Tamir (Repair_Start -> Loop)");
					break;
				}
			case EFPSStationType::Door: Prompt = TEXT("[E] Kap\u0131 kolunu tut (Door_GrabHandle -> HoldLoop)"); break;
			case EFPSStationType::Charger:
			{
				const AFPSDemoPower* P = AFPSDemoPower::Get(this);
				if (P && !P->HasPower()) Prompt = TEXT("\u015earj istasyonu: G\u00dc\u00c7 YOK (jenerat\u00f6r)");
				else if (bCharging) Prompt = FString::Printf(TEXT("Fener \u015farj ediliyor... %%%d   [E] durdur"), FMath::RoundToInt(FlashBattery));
				else Prompt = FString::Printf(TEXT("[E] El fenerini \u015farj et   (pil %%%d)"), FMath::RoundToInt(FlashBattery));
				break;
			}
			case EFPSStationType::Flashlight: Prompt = Flash == EFPSFlash::Held ? TEXT("[E] Etraf\u0131 tara    [Sa\u011f T\u0131k bas\u0131l\u0131] Feneri kald\u0131r") : TEXT("[F] El fenerini \u00e7\u0131kar"); break;
			default: break;
			}
		}
	}
	const FFPSAnimLayer* Up = Anim() ? Anim()->GetTop(0) : nullptr;
	StatusLine = FString::Printf(TEXT("Tam v\u00fccut: %s   |   \u00dcst v\u00fccut: %s   |   H\u0131z: %.0f cm/s%s"),
		*SeqName(CurrentClip()), *SeqName(Up ? Up->Seq.Get() : nullptr), GetVelocity().Size2D(), bRunning ? TEXT(" (ko\u015fu)") : TEXT(""));
}

// ------------------------------------------------------------------------------------ HUD / GameMode
void AFPSAnimTestHUD::DrawHUD()
{
	Super::DrawHUD();
	AFPSAnimTestCharacter* C = Cast<AFPSAnimTestCharacter>(GetOwningPawn());
	if (!C || !Canvas) return;
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	UFont* Font = GEngine->GetMediumFont();
	if (C->bCCTVOpen) { DrawCCTV(C); }
	// jump scare overlay (flash, red static, fade)
	if (C->ScareT >= 0.f)
	{
		const float T = C->ScareT;
		if (T < 0.12f) DrawRect(FLinearColor(1, 1, 1, 0.85f * (1.f - T / 0.12f)), 0, 0, W, H);
		if (T < 1.5f)
		{
			DrawRect(FLinearColor(0.5f, 0.f, 0.f, 0.22f), 0, 0, W, H);
			FRandomStream R((int32)(T * 60.f));
			for (int32 i = 0; i < 700; ++i) { const float G = R.FRand(); DrawRect(FLinearColor(G, G * 0.4f, G * 0.4f, 0.5f), R.FRand() * W, R.FRand() * H, 3.f + R.FRand() * 12.f, 2.f); }
		}
		const float Black = T < 1.4f ? 0.f : (T < 2.1f ? (T - 1.4f) / 0.7f : (T < 2.6f ? 1.f : FMath::Max(0.f, 1.f - (T - 2.6f) / 0.6f)));
		if (Black > 0.f) DrawRect(FLinearColor(0, 0, 0, Black), 0, 0, W, H);
		return;
	}
	if (C->bCCTVOpen) return;
	DrawRect(FLinearColor(1, 1, 1, 0.6f), W * 0.5f - 2, H * 0.5f - 2, 4, 4);
	if (C->bDemoMode)
	{
		DrawText(TEXT("WASD hareket  ·  Shift koş  ·  Fare bak  ·  F el feneri  ·  E etkileşim  ·  Q tamir hatası (test)"),
			FLinearColor(0.55f, 0.6f, 0.65f, 0.8f), 20, 18, Font, 0.9f);
		if (!C->Prompt.IsEmpty())
		{
			float TW, TH; GetTextSize(C->Prompt, TW, TH, Font, 1.25f);
			DrawText(C->Prompt, FLinearColor(0.85f, 0.88f, 0.8f), (W - TW) * 0.5f, H * 0.78f, Font, 1.25f);
		}
		// flashlight battery
		const float B = FMath::Clamp(C->FlashBattery / 100.f, 0.f, 1.f);
		const FLinearColor BC = B < 0.15f ? FLinearColor(1.f, 0.25f, 0.15f) : (B < 0.4f ? FLinearColor(1.f, 0.75f, 0.25f) : FLinearColor(0.7f, 0.85f, 0.7f));
		DrawText(FString::Printf(TEXT("FENER %%%d%s"), FMath::RoundToInt(C->FlashBattery), C->bCharging ? TEXT("  (\u015farj)") : TEXT("")), BC, 24, H - 58, Font, 1.0f);
		DrawRect(FLinearColor(0, 0, 0, 0.55f), 24, H - 34, 160, 12);
		DrawRect(BC, 24, H - 34, 160 * B, 12);
		return;
	}
	if (C->bCCTV) DrawText(TEXT("CCTV \u00d6N\u0130ZLEME  (C: FPS g\u00f6r\u00fcn\u00fcm\u00fcne d\u00f6n)"), FLinearColor(1.f, 0.3f, 0.3f), 20, 68, Font, 1.2f);
	DrawText(TEXT("WASD y\u00fcr\u00fc | Shift ko\u015f | Fare bak | E istasyon | Q tamir-fail | F fener | Sa\u011f T\u0131k feneri kald\u0131r | 1-6, 0, L Drowned | C CCTV | Tab men\u00fc"),
		FLinearColor(0.8f, 0.8f, 0.8f), 20, 20, Font, 1.0f);
	DrawText(C->StatusLine, FLinearColor(0.6f, 0.9f, 1.f), 20, 44, Font, 1.0f);
	if (!C->Prompt.IsEmpty())
	{
		float TW, TH; GetTextSize(C->Prompt, TW, TH, Font, 1.3f);
		DrawText(C->Prompt, FLinearColor(1, 1, 0.6f), (W - TW) * 0.5f, H * 0.80f, Font, 1.3f);
	}
	if (C->bMenuOpen)
	{
		const float X = 40, Y0 = 90, LH = 22;
		DrawRect(FLinearColor(0, 0, 0, 0.65f), X - 12, Y0 - 34, 700, LH * C->MenuLabels.Num() + 50);
		DrawText(TEXT("AN\u0130MASYON MEN\u00dcS\u00dc  (Yukar\u0131/A\u015fa\u011f\u0131 veya tekerlek, Enter / Sol T\u0131k oynat, Tab / Esc kapat)"), FLinearColor(1, 0.85f, 0.5f), X, Y0 - 26, Font, 1.0f);
		for (int32 i = 0; i < C->MenuLabels.Num(); ++i)
		{
			const bool bSel = i == C->MenuIndex;
			if (bSel) DrawRect(FLinearColor(0.3f, 0.5f, 0.8f, 0.6f), X - 6, Y0 + i * LH - 2, 680, LH);
			DrawText(C->MenuLabels[i], bSel ? FLinearColor::White : FLinearColor(0.8f, 0.8f, 0.8f), X, Y0 + i * LH, Font, 1.0f);
		}
	}
}

AFPSAnimTestGameMode::AFPSAnimTestGameMode()
{
	DefaultPawnClass = AFPSAnimTestCharacter::StaticClass();
	HUDClass = AFPSAnimTestHUD::StaticClass();
}

// ------------------------------------------------------------------------------------ automated play-test
void AFPSAnimTestCharacter::Metric(const FString& S)
{
	UE_LOG(LogFPSAnimTest, Display, TEXT("[AUTOTEST] %s"), *S);
	MetricLines.Add(S);
}

void AFPSAnimTestCharacter::AutoPress(const FKey& K)
{
	AutoPressedThisFrame.Add(K);
	Metric(FString::Printf(TEXT("t=%.2f press %s (clip=%s)"), AutoClock, *K.ToString(), *SeqName(CurrentClip())));
}

void AFPSAnimTestCharacter::AutoRelease(const FKey& K) { AutoReleasedThisFrame.Add(K); }

void AFPSAnimTestCharacter::Shot(const FString& Name)
{
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("FPSAnimTest"));
	FScreenshotRequest::RequestScreenshot(Dir / (Name + TEXT(".png")), true, false);
	const FFPSAnimLayer* Up = Anim()->GetTop(0);
	Metric(FString::Printf(TEXT("t=%.2f screenshot %s full=%s upper=%s speed=%.0f"), AutoClock, *Name, *SeqName(CurrentClip()),
		*SeqName(Up ? Up->Seq.Get() : nullptr), GetVelocity().Size2D()));
}

void AFPSAnimTestCharacter::TrackPoseJumps()
{
	// per-frame bone velocity in actor space vs. the recent average -> flags sudden pose pops in transitions
	// (velocity, not displacement, so a long frame / hitch is not reported as a pop)
	const float Dt = FMath::Max(1e-4f, GetWorld()->GetDeltaSeconds());
	TArray<FTransform> Now;
	for (const TCHAR* B : TrackedBones) Now.Add(GetMesh()->GetSocketTransform(B, RTS_Actor));
	if (bTPView) SkipJumpFrames = 4;
	const bool bSkip = SkipJumpFrames > 0;
	if (SkipJumpFrames > 0) --SkipJumpFrames;
	if (LastBoneCS.Num() == Now.Num() && !bAligning && !bSkip && !bMenuOpen)
	{
		for (int32 i = 0; i < Now.Num(); ++i)
		{
			// second difference of the position: ~0 for any smooth motion (fast or slow), large for a pop
			TArray<float>& R = RecentDisp[i];       // stores x,y,z of the previous two frames
			const FVector P = Now[i].GetLocation();
			if (R.Num() == 6)
			{
				const FVector P1(R[3], R[4], R[5]), P2(R[0], R[1], R[2]);
				// predicted from the previous frame's velocity, scaled by this frame's length
				const float Ratio = FMath::Clamp(Dt / FMath::Max(1e-4f, PrevDt), 0.25f, 4.f);
				const float Jerk = FVector::Dist(P, P1 + (P1 - P2) * Ratio);
				const float Lim = i < 2 ? 2.5f : 5.0f;
				if (Jerk > Lim && Dt < 0.05f && PrevDt < 0.05f)
				{
					++PoseJumps;
					Metric(FString::Printf(TEXT("t=%.2f POSE JUMP %s %.1f cm off its own motion (dt %.3f) clip=%s speed=%.0f"), AutoClock, TrackedBones[i], Jerk, Dt, *SeqName(CurrentClip()), GetVelocity().Size2D()));
				}
				if (Jerk > MaxBoneStep) { MaxBoneStep = Jerk; MaxBoneStepWhere = FString::Printf(TEXT("%s during %s"), TrackedBones[i], *SeqName(CurrentClip())); }
				R.RemoveAt(0, 3);
			}
			R.Add(P.X); R.Add(P.Y); R.Add(P.Z);
		}
	}
	else for (TArray<float>& R : RecentDisp) R.Reset();
	LastBoneCS = Now;
	PrevDt = Dt;
}

void AFPSAnimTestCharacter::TeleportTo(const FVector& Feet, float Yaw)
{
	SetActorLocationAndRotation(Feet + FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->StopMovementImmediately();
	bCamInit = false; LastBoneCS.Reset(); SkipJumpFrames = 3;
	if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->SetControlRotation(FRotator(-10.f, Yaw, 0));
}

void AFPSAnimTestCharacter::ShotTP(const FString& Name, const FVector& Offset)
{
	bTPView = true; TPOffset = Offset; TPTimer = 0.25f;
	ShadowMesh->SetVisibility(true);   // adds the head (same pose via leader pose); the visible body keeps animating
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, Name]() { Shot(Name); }), 0.05f, false);
}

void AFPSAnimTestCharacter::TeleportInFront(EFPSStationType T, float Dist)
{
	for (TActorIterator<AFPSAnimTestStation> It(GetWorld()); It; ++It)
	{
		if (It->Type != T) continue;
		const FTransform S = StandFor(*It);
		SetActorLocationAndRotation(S.GetLocation() - S.GetRotation().GetForwardVector() * Dist, S.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		bCamInit = false; LastBoneCS.Reset();
		if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->SetControlRotation(FRotator(-10.f, S.Rotator().Yaw, 0));
		return;
	}
}

void AFPSAnimTestCharacter::TeleportToDummy(float Dist)
{
	if (AFPSAnimTestDrownedDummy* D = NearestDummy())
	{
		const FVector P = D->GetActorLocation() + D->GetActorForwardVector() * Dist + D->GetActorRightVector() * 90.f
			+ FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		const FRotator Face = (D->GetActorLocation() - P).GetSafeNormal2D().Rotation();
		SetActorLocationAndRotation(P, Face, false, nullptr, ETeleportType::TeleportPhysics);
		bCamInit = false; LastBoneCS.Reset();
		if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->SetControlRotation(FRotator(-6.f, Face.Yaw, 0));
	}
}

static FString DummyState(UWorld* W)
{
	for (TActorIterator<AFPSAnimTestDrownedDummy> It(W); It; ++It) return It->StateName();
	return TEXT("none");
}

void AFPSAnimTestCharacter::BuildAutoTest()
{
	auto Look = [this](float Pitch, float YawOff)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->SetControlRotation(FRotator(Pitch, GetActorRotation().Yaw + YawOff, 0));
	};
	float T = 0.f;
	auto At = [this, &T](float Delay, TFunction<void()> Fn) { T += Delay; AutoSteps.Add(TPair<float, TFunction<void()>>(T, MoveTemp(Fn))); };
	auto FootReport = [this](const TCHAR* What)
	{
		// stance = ball within 1 cm of its lowest height in this segment (same definition as the offline clip check)
		StanceSlides.Reset();
		FVector2D DriftSum(0, 0); float DriftT = 0.f;
		for (TArray<FVector>& S : FootSamples)
		{
			float Lo = 1e9f; for (const FVector& P : S) Lo = FMath::Min(Lo, (float)P.Z);
			for (int32 i = 0; i < S.Num();)
			{
				if (S[i].Z < Lo + 1.f)
				{
					int32 j = i; while (j + 1 < S.Num() && S[j + 1].Z < Lo + 1.f) ++j;
					if (j - i >= 3)
					{
						StanceSlides.Add(FVector::Dist2D(S[i], S[j]));
						if (FootTimes.IsValidIndex(j)) { DriftSum += FVector2D(S[j] - S[i]); DriftT += FootTimes[j] - FootTimes[i]; }
					}
					i = j + 1;
				}
				else ++i;
			}
			S.Reset();
		}
		FootTimes.Reset();
		if (FootCsv.Num())
		{
			FString Name = FString(What).Replace(TEXT(" "), TEXT("_")).Replace(TEXT("("), TEXT("")).Replace(TEXT(")"), TEXT(""));
			FootCsv.Insert(TEXT("t,dt,ax,ay,az,yaw,bx,by,bz,fx,fy,fz,run_u,walk_u,speed"), 0);
			FFileHelper::SaveStringArrayToFile(FootCsv, *(FPaths::ProjectSavedDir() / TEXT("FPSAnimTest") / (TEXT("feet_") + Name + TEXT(".csv"))));
			FootCsv.Reset();
		}
		if (DriftT > 0.f)
		{
			const FVector2D D = DriftSum / DriftT;
			const FVector2D Fwd(GetActorForwardVector()), Rt(GetActorRightVector());
			Metric(FString::Printf(TEXT("   planted-foot mean drift: %.1f cm/s forward, %.1f cm/s right (0 = no slide); anim authored walk %.0f run %.0f carry %.0f back %.0f side %.0f, cycles %d/%d/%d"),
				FVector2D::DotProduct(D, Fwd), FVector2D::DotProduct(D, Rt), Anim()->WalkAuthoredSpeed, Anim()->RunAuthoredSpeed, Anim()->CarryWalkAuthoredSpeed,
				Anim()->BackAuthoredSpeed, Anim()->SideAuthoredSpeed, Anim()->WalkCycles, Anim()->RunCycles, Anim()->CarryCycles));
		}
		StanceSlides.Sort();
		const float Med = StanceSlides.Num() ? StanceSlides[StanceSlides.Num() / 2] : -1.f;
		const float Mx = StanceSlides.Num() ? StanceSlides.Last() : -1.f;
		Metric(FString::Printf(TEXT("%s: planted-foot slide per stance median %.2f cm, max %.2f cm (%d stances), camera Z range %.2f cm, capsule %.0f cm/s"),
			What, Med, Mx, StanceSlides.Num(), CamZMax - CamZMin, GetVelocity().Size2D()));
		StanceSlides.Reset(); bInStance = false; CamZMin = 1e9f; CamZMax = -1e9f; bMeasureFeet = false;
	};
	auto AimReport = [this](const TCHAR* What)
	{
		if (!Flashlight || !Flashlight->Beam) return;
		const FVector Cam = Camera->GetComponentLocation();
		const FVector Beam = Flashlight->Beam->GetForwardVector();
		const FVector Model = Flashlight->GetActorForwardVector();
		const FVector ToTarget = (FlashAimPoint - Flashlight->Beam->GetComponentLocation()).GetSafeNormal();
		const FVector Look = (FlashAimPoint - Cam).GetSafeNormal();
		auto Deg = [](const FVector& A, const FVector& B) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((float)FVector::DotProduct(A, B), -1.f, 1.f))); };
		Metric(FString::Printf(TEXT("aim %s: beam->look point %.2f deg, flashlight model axis vs beam %.1f deg, beam vs camera direction %.1f deg (parallax, same target), look point %.0f cm away"),
			What, Deg(Beam, ToTarget), Deg(Model, Beam), Deg(Beam, Look), FVector::Dist(Cam, FlashAimPoint)));
	};
	auto Measure = [this](bool b) { bMeasureFeet = b; };
	const FVector Side(0.f, 330.f, 30.f), Front(300.f, 140.f, 40.f), Back(-260.f, 90.f, 60.f);
	// 1a) locomotion transitions (pose-jump detector active, no screenshots)
	At(2.0f, [=, this] { TeleportTo(FVector(-850.f, 200.f, 0.f), 0.f); PoseJumps = 0; Metric(TEXT("--- locomotion transitions ---")); });
	At(0.5f, [=, this] { AutoHeld.Add(EKeys::W); });
	At(1.2f, [=, this] { Measure(true); });
	At(2.0f, [=, this] { FootReport(TEXT("walk 235 (steady)")); AutoHeld.Add(EKeys::LeftShift); });
	At(2.6f, [=, this] { Measure(true); });   // capsule reaches 446 cm/s after ~2 s
	At(1.8f, [=, this] { FootReport(TEXT("run 446 (steady)")); AutoHeld.Remove(EKeys::LeftShift); });
	At(1.6f, [=, this] { AutoHeld.Remove(EKeys::W); });                         // run -> walk -> idle
	At(1.4f, [=, this] { TeleportTo(FVector(-850.f, 500.f, 0.f), 0.f); });
	At(0.5f, [=, this] { AutoHeld.Add(EKeys::W); AutoHeld.Add(EKeys::LeftShift); });   // idle -> run
	At(2.4f, [=, this] { AutoHeld.Remove(EKeys::W); AutoHeld.Remove(EKeys::LeftShift); }); // run -> idle
	At(1.8f, [=, this] { TeleportTo(FVector(1300.f, 200.f, 0.f), 0.f); });
	At(0.5f, [=, this] { AutoHeld.Add(EKeys::S); });
	At(1.2f, [=, this] { Measure(true); });
	At(2.0f, [=, this] { FootReport(TEXT("walk back 185 (steady)")); AutoHeld.Remove(EKeys::S); });
	At(1.2f, [=, this] { TeleportTo(FVector(-700.f, 1300.f, 0.f), 0.f); });
	At(0.5f, [=, this] { AutoHeld.Add(EKeys::D); });
	At(1.0f, [=, this] { Measure(true); });
	At(2.0f, [=, this] { FootReport(TEXT("strafe right 195 (steady)")); AutoHeld.Remove(EKeys::D); });
	At(1.0f, [=, this] { AutoHeld.Add(EKeys::A); });
	At(1.0f, [=, this] { Measure(true); });
	At(2.0f, [=, this] { FootReport(TEXT("strafe left 195 (steady)")); AutoHeld.Remove(EKeys::A); });
	At(1.2f, [=, this] { Metric(FString::Printf(TEXT("locomotion transitions: pose jumps flagged %d (largest deviation from smooth motion %.1f cm: %s)"), PoseJumps, MaxBoneStep, *MaxBoneStepWhere)); MaxBoneStep = 0.f; });
	At(0.2f, [=, this] { TeleportTo(FVector(-850.f, 200.f, 0.f), 0.f); });
	// 1b) views: FPS look-down and third-person cycle shots
	At(0.3f, [=, this] { Look(-45.f, 0); });
	At(0.5f, [=, this] { Shot(TEXT("01_idle_look45")); });
	At(0.2f, [=, this] { Look(-75.f, 0); });
	At(0.6f, [=, this] { Shot(TEXT("01a_idle_look75")); });
	At(0.3f, [=, this] { ShotTP(TEXT("01b_idle_lookdown_tp"), Side); });
	At(0.4f, [=, this] { Look(-15.f, 0); AutoHeld.Add(EKeys::W); });
	At(1.5f, [=, this] { Look(-60.f, 0); });
	At(0.5f, [=, this] { Shot(TEXT("02_walk_lookdown")); });
	At(0.2f, [=, this] { Look(-8.f, 0); });
	for (int32 i = 0; i < 6; ++i) At(0.3f, [=, this] { ShotTP(FString::Printf(TEXT("02b_walk_tp_%d"), i), Side); });
	At(0.3f, [=, this] { ShotTP(TEXT("02c_walk_tp_front"), Front); });
	At(0.4f, [=, this] { ShotTP(TEXT("02d_walk_tp_front2"), Front); });
	At(0.3f, [=, this] { ShotTP(TEXT("02e_walk_tp_back"), FVector(-300.f, -60.f, 40.f)); });
	At(0.3f, [=, this] { AutoHeld.Add(EKeys::LeftShift); });
	At(1.8f, [] {});
	for (int32 i = 0; i < 5; ++i) At(0.17f, [=, this] { ShotTP(FString::Printf(TEXT("03_run_tp_%d"), i), Side); });
	At(0.3f, [=, this] { Look(-50.f, 0); });
	At(0.4f, [=, this] { Shot(TEXT("04_run_lookdown")); });
	At(0.3f, [=, this] { Look(-10.f, 0); AutoHeld.Remove(EKeys::LeftShift); AutoHeld.Remove(EKeys::W); });
	At(1.0f, [=, this] { TeleportTo(FVector(-300.f, 900.f, 0.f), 0.f); AutoHeld.Add(EKeys::D); });
	At(1.4f, [=, this] { ShotTP(TEXT("04b_strafe_tp"), Front); });
	At(0.4f, [=, this] { AutoHeld.Remove(EKeys::D); AutoHeld.Add(EKeys::S); });
	At(1.4f, [=, this] { ShotTP(TEXT("04c_back_tp"), Side); });
	At(0.3f, [=, this] { ShotTP(TEXT("04d_back_tp_front"), Front); });
	At(0.4f, [=, this] { AutoHeld.Remove(EKeys::S); });
	At(1.2f, [=, this] { PoseJumps = 0; });
	// 2) chair: sit -> idle -> stand, walk away, walk back into the chair
	At(1.0f, [=, this] { TeleportInFront(EFPSStationType::Chair, 60.f); });
	At(0.5f, [=, this] { AutoPress(EKeys::E); });
	At(1.0f, [=, this] { ShotTP(TEXT("05_sit_down_tp"), Side); });
	At(2.0f, [=, this] { Look(-68.f, 0); });
	At(0.5f, [=, this] { Shot(TEXT("06_seated_lookdown_hands")); });
	At(0.3f, [=, this] { ShotTP(TEXT("06b_seated_tp_side"), Side); });
	At(0.3f, [=, this] { ShotTP(TEXT("06c_seated_tp_front"), FVector(70.f, 60.f, 90.f)); });
	At(0.4f, [=, this] { Look(-5.f, 0); AutoPress(EKeys::E); });
	At(1.0f, [=, this] { ShotTP(TEXT("07_stand_up_tp"), Side); });
	At(1.8f, [=, this] { Metric(FString::Printf(TEXT("after stand-up: clip=%s movementMode=%d ignoredProps=%d"), *SeqName(CurrentClip()),
		(int32)GetCharacterMovement()->MovementMode.GetValue(), IgnoredProps.Num())); Look(0.f, 0); AutoHeld.Add(EKeys::W); });
	At(1.0f, [=, this] { Metric(FString::Printf(TEXT("walking away from the chair: speed %.0f cm/s, ignoredProps=%d"), GetVelocity().Size2D(), IgnoredProps.Num())); AutoHeld.Remove(EKeys::W); });
	At(0.6f, [=, this] { Look(0.f, 180.f); });
	At(0.3f, [=, this] { AutoHeld.Add(EKeys::W); });
	At(1.6f, [=, this] { AutoHeld.Remove(EKeys::W); Metric(FString::Printf(TEXT("after walking back toward the chair: ignoredProps=%d (0 = chair/desk block again)"), IgnoredProps.Num())); });
	// 3) flashlight: equip, aim in several directions, walk, run, raise, lower, unequip
	At(0.6f, [=, this] { TeleportInFront(EFPSStationType::Flashlight, 30.f); Look(-10.f, 0); });
	At(0.4f, [=, this] { AutoPress(EKeys::F); });
	At(0.5f, [=, this] { ShotTP(TEXT("09_flash_equip_tp"), Front); });
	At(1.2f, [=, this] { Shot(TEXT("10_flash_hold_idle")); AimReport(TEXT("straight")); });
	At(0.2f, [=, this] { ShotTP(TEXT("10b_flash_hold_tp"), Side); });
	At(0.4f, [=, this] { Look(22.f, 0); });
	At(0.6f, [=, this] { Shot(TEXT("10c_flash_aim_up")); AimReport(TEXT("up 22")); });
	At(0.2f, [=, this] { ShotTP(TEXT("10d_flash_aim_up_tp"), Side); });
	At(0.4f, [=, this] { Look(-40.f, 0); });
	At(0.6f, [=, this] { Shot(TEXT("10e_flash_aim_down")); AimReport(TEXT("down 40")); });
	At(0.2f, [=, this] { ShotTP(TEXT("10f_flash_aim_down_tp"), Side); });
	At(0.4f, [=, this] { Look(-12.f, -35.f); });
	At(0.15f, [=, this] { AimReport(TEXT("left 35, 0.15 s after the turn")); });
	At(0.5f, [=, this] { Shot(TEXT("10g_flash_aim_left")); AimReport(TEXT("left 35 (body turned)")); });
	At(0.4f, [=, this] { Look(-10.f, 180.f); });
	At(0.6f, [=, this] { AutoHeld.Add(EKeys::W); });
	At(1.2f, [=, this] { Shot(TEXT("11_flash_walk_fps")); AimReport(TEXT("walking")); });
	At(0.2f, [=, this] { ShotTP(TEXT("11b_flash_walk_tp"), Side); });
	At(0.3f, [=, this] { AutoHeld.Add(EKeys::LeftShift); });
	At(1.2f, [=, this] { Shot(TEXT("12_flash_run_fps")); AimReport(TEXT("running")); });
	At(0.2f, [=, this] { ShotTP(TEXT("12b_flash_run_tp"), Side); });
	At(0.3f, [=, this] { AutoHeld.Remove(EKeys::LeftShift); AutoHeld.Remove(EKeys::W); Look(-5.f, 0); });
	At(1.6f, [=, this] { AutoPress(EKeys::RightMouseButton); });
	At(1.0f, [=, this] { Shot(TEXT("13_flash_raised_fps")); AimReport(TEXT("raised")); });
	At(0.2f, [=, this] { ShotTP(TEXT("13b_flash_raised_tp"), Front); });
	At(0.4f, [=, this] { AutoRelease(EKeys::RightMouseButton); });
	At(1.0f, [=, this] { AutoPress(EKeys::F); });
	At(1.6f, [] {});
	// 4) repair: Start -> Loop -> Fail -> Loop -> Success
	At(0.3f, [=, this] { TeleportInFront(EFPSStationType::Generator, 60.f); Look(-50.f, 0); });
	At(0.5f, [=, this] { AutoPress(EKeys::E); });
	At(1.8f, [=, this] { Shot(TEXT("14_repair_loop_fps")); });
	At(0.2f, [=, this] { ShotTP(TEXT("14b_repair_loop_tp"), Back); });
	At(0.5f, [=, this] { AutoPress(EKeys::Q); });
	At(0.12f, [=, this] { ShotTP(TEXT("15_repair_fail_tp"), Back); });
	At(1.4f, [=, this] { Metric(TEXT("after Repair_Fail: clip=") + SeqName(CurrentClip())); });
	At(0.6f, [=, this] { AutoPress(EKeys::E); });
	At(0.8f, [=, this] { ShotTP(TEXT("16_repair_success_tp"), Back); });
	At(1.6f, [=, this] { Metric(TEXT("after Repair_Success: clip=") + SeqName(CurrentClip())); });
	// 5) fuel: pickup, carry walk, pour start/loop/end, put down
	At(0.3f, [=, this]
	{
		for (TActorIterator<AFPSAnimTestFuelCan> It(GetWorld()); It; ++It)
		{
			const FTransform S = StandForCan(*It);
			SetActorLocationAndRotation(S.GetLocation() - S.GetRotation().GetForwardVector() * 50.f, S.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
			bCamInit = false; LastBoneCS.Reset(); Look(-40.f, 0);
			break;
		}
	});
	At(0.5f, [=, this] { AutoPress(EKeys::E); });
	At(1.1f, [=, this] { ShotTP(TEXT("17_fuel_pickup_tp"), Side); });
	At(1.7f, [=, this] { Look(-58.f, -38.f); });
	At(0.3f, [=, this] { Shot(TEXT("18_fuel_carry_lookdown")); });
	At(0.3f, [=, this] { Look(-15.f, 0); AutoHeld.Add(EKeys::W); });
	At(1.0f, [=, this] { Measure(true); });
	At(1.6f, [=, this] { FootReport(TEXT("carry walk 180 (steady)")); ShotTP(TEXT("19_fuel_carry_walk_tp"), Side); });
	At(0.4f, [=, this] { AutoHeld.Remove(EKeys::W); });
	At(0.6f, [=, this] { TeleportInFront(EFPSStationType::FuelFill, 60.f); Look(-40.f, 0); });
	At(0.5f, [=, this] { AutoPress(EKeys::E); });
	At(2.2f, [=, this] { Shot(TEXT("20_fuel_pour_fps")); });
	At(0.2f, [=, this] { ShotTP(TEXT("20b_fuel_pour_tp"), Front); });
	At(0.8f, [=, this] { AutoPress(EKeys::E); });
	At(1.8f, [=, this] { Metric(FString::Printf(TEXT("after Pour_End: clip=%s can=%d"), *SeqName(CurrentClip()), CarriedCan ? 1 : 0)); });
	At(0.4f, [=, this] { SetActorLocation(GetActorLocation() - GetActorForwardVector() * 150.f); bCamInit = false; LastBoneCS.Reset(); Look(-40.f, 0); });
	At(0.5f, [=, this] { AutoPress(EKeys::E); });
	At(0.9f, [=, this] { ShotTP(TEXT("21_fuel_putdown_tp"), Side); });
	At(1.4f, [=, this] { Metric(FString::Printf(TEXT("after put-down can=%d"), CarriedCan ? 1 : 0)); });
	// 6) door handle: grab -> hold loop -> release
	At(0.5f, [=, this] { TeleportInFront(EFPSStationType::Door, 50.f); Look(-15.f, 0); });
	At(0.5f, [=, this] { AutoPress(EKeys::E); });
	At(0.5f, [=, this] { ShotTP(TEXT("30_door_grab_tp"), FVector(-60.f, 200.f, 40.f)); });
	At(1.2f, [=, this] { Shot(TEXT("31_door_hold_fps")); Metric(TEXT("door: clip=") + SeqName(CurrentClip())); });
	At(0.3f, [=, this] { ShotTP(TEXT("31b_door_hold_tp"), FVector(-60.f, 200.f, 40.f)); });
	At(0.5f, [=, this] { ShotTP(TEXT("31c_door_hold_tp_back"), FVector(-200.f, -80.f, 60.f)); });
	At(0.6f, [=, this] { AutoPress(EKeys::E); });
	At(0.35f, [=, this] { ShotTP(TEXT("32_door_release_tp"), FVector(-60.f, 200.f, 40.f)); });
	At(1.2f, [=, this] { Metric(TEXT("after Door_Release: clip=") + SeqName(CurrentClip())); });
	At(0.3f, [=, this] { Metric(FString::Printf(TEXT("pose jumps flagged in the station segment: %d (largest %.1f cm: %s)"), PoseJumps, MaxBoneStep, *MaxBoneStepWhere)); PoseJumps = 0; MaxBoneStep = 0.f; });
	// 7) Drowned dummy seen from the CCTV preview camera
	At(0.5f, [=, this] { TeleportToDummy(450.f); ToggleCCTV(); Metric(FString::Printf(TEXT("CCTV view: %d"), bCCTV ? 1 : 0)); });
	At(1.0f, [=, this] { Shot(TEXT("40_cctv_idle")); Metric(TEXT("dummy=") + DummyState(GetWorld())); });
	At(0.2f, [=, this] { AutoPress(EKeys::Two); });
	At(1.6f, [=, this] { Shot(TEXT("41_cctv_walk")); Metric(TEXT("dummy=") + DummyState(GetWorld())); });
	At(0.5f, [=, this] { AutoPress(EKeys::L); });
	At(0.45f, [=, this] { Shot(TEXT("42_cctv_light_reaction")); Metric(TEXT("dummy=") + DummyState(GetWorld())); });
	At(1.2f, [=, this] { Shot(TEXT("43_cctv_cover")); Metric(TEXT("dummy=") + DummyState(GetWorld())); });
	At(1.0f, [=, this] { Shot(TEXT("44_cctv_retreat_a")); Metric(TEXT("dummy=") + DummyState(GetWorld())); });
	At(0.8f, [=, this] { Shot(TEXT("44b_cctv_retreat_b")); });
	At(1.0f, [=, this] { Shot(TEXT("45_cctv_turn_a")); Metric(TEXT("dummy=") + DummyState(GetWorld())); });
	At(0.4f, [=, this] { Shot(TEXT("45b_cctv_turn_b")); });
	At(0.5f, [=, this] { Shot(TEXT("45c_cctv_turn_c")); });
	At(0.7f, [=, this] { Shot(TEXT("46_cctv_escape_a")); Metric(TEXT("dummy=") + DummyState(GetWorld())); });
	At(0.5f, [=, this] { Shot(TEXT("46b_cctv_escape_b")); });
	At(3.6f, [=, this] { Metric(TEXT("dummy after escape=") + DummyState(GetWorld())); AutoPress(EKeys::Zero); });
	At(0.8f, [=, this] { AutoPress(EKeys::L); });
	At(2.0f, [=, this] { AutoPress(EKeys::L); });                         // lamp off while covering -> recovery
	At(0.6f, [=, this] { Shot(TEXT("47_cctv_recovery")); Metric(TEXT("dummy=") + DummyState(GetWorld())); });
	At(2.0f, [=, this] { Metric(TEXT("dummy after recovery=") + DummyState(GetWorld())); AutoPress(EKeys::Three); });
	At(0.9f, [=, this] { Shot(TEXT("48_cctv_alert")); });
	At(3.4f, [=, this] { AutoPress(EKeys::Four); });
	At(0.9f, [=, this] { Shot(TEXT("49_cctv_frightened")); });
	At(3.0f, [=, this] { ToggleCCTV(); AutoPress(EKeys::Zero); });
	// close-up of the light reaction / cover / retreat from the player's view
	At(0.8f, [=, this] { TeleportToDummy(330.f); });
	At(0.4f, [=, this] { AutoPress(EKeys::L); });
	At(1.6f, [=, this] { Shot(TEXT("50_close_cover")); });
	At(1.3f, [=, this] { Shot(TEXT("51_close_retreat")); });
	At(3.0f, [=, this] { Shot(TEXT("52_close_escape")); Metric(TEXT("dummy=") + DummyState(GetWorld())); });
	At(3.0f, [=, this]
	{
		Metric(FString::Printf(TEXT("pose jumps flagged after the station segment (Drowned): %d (largest deviation from smooth motion %.1f cm: %s)"), PoseJumps, MaxBoneStep, *MaxBoneStepWhere));
		FFileHelper::SaveStringArrayToFile(MetricLines, *(FPaths::ProjectSavedDir() / TEXT("FPSAnimTest") / TEXT("autotest_report.txt")));
		Metric(TEXT("DONE"));
	});
	At(1.0f, [] { FPlatformMisc::RequestExit(false); });
}

void AFPSAnimTestCharacter::AutoTick(float Dt)
{
	AutoClock += Dt;
	while (AutoStep < AutoSteps.Num() && AutoClock >= AutoSteps[AutoStep].Key)
	{
		AutoSteps[AutoStep].Value();
		++AutoStep;
	}
}


// ------------------------------------------------------------------------------------ CCTV (mini demo)
bool AFPSAnimTestCharacter::HasCCTVSystem() const
{
	for (TActorIterator<AFPSAnimTestCCTVCamera> It(GetWorld()); It; ++It) return true;
	return false;
}

void AFPSAnimTestCharacter::OpenCCTV()
{
	CCTVCams.Reset();
	for (TActorIterator<AFPSAnimTestCCTVCamera> It(GetWorld()); It; ++It) CCTVCams.Add(*It);
	CCTVCams.Sort([](const AFPSAnimTestCCTVCamera& A, const AFPSAnimTestCCTVCamera& B) { return A.CameraIndex < B.CameraIndex; });
	if (CCTVCams.Num() == 0) return;
	bCCTVOpen = true;
	bCCTVJustClosed = false;
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->bShowMouseCursor = true;
		FInputModeGameAndUI M; M.SetHideCursorDuringCapture(false); M.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
		PC->SetInputMode(M);
	}
	SelectCCTV(FMath::Clamp(CCTVIndex, 0, CCTVCams.Num() - 1));
	Metric(TEXT("CCTV opened: ") + (CurrentCCTV() ? CurrentCCTV()->CameraName : FString()));
}

void AFPSAnimTestCharacter::CloseCCTV()
{
	for (AFPSAnimTestCCTVCamera* Cam : CCTVCams) if (Cam) Cam->SetViewed(false);
	bCCTVOpen = false;
	bCCTVJustClosed = true;
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->bShowMouseCursor = false;
		PC->SetInputMode(FInputModeGameOnly());
	}
	Metric(TEXT("CCTV closed"));
}

void AFPSAnimTestCharacter::SelectCCTV(int32 Index)
{
	if (!CCTVCams.IsValidIndex(Index)) return;
	for (int32 i = 0; i < CCTVCams.Num(); ++i) if (CCTVCams[i]) CCTVCams[i]->SetViewed(i == Index);
	if (Index != CCTVIndex || CCTVStatic <= 0.f) CCTVStatic = 0.28f;
	CCTVIndex = Index;
}

void AFPSAnimTestCharacter::CCTVAction(int32 Id)
{
	if (Id >= 0 && Id < 100) SelectCCTV(Id);
	else if (Id == 100 && AFPSDemoPower::Get(this) && !AFPSDemoPower::Get(this)->HasPower()) { Metric(TEXT("defense light: no power")); }
	else if (Id == 100) { if (AFPSAnimTestCCTVCamera* Cam = CurrentCCTV()) { Cam->SetDefenseLight(!Cam->IsDefenseLightOn()); Metric(FString::Printf(TEXT("t=%.2f defense light %s on %s"), AutoClock, Cam->IsDefenseLightOn() ? TEXT("ON") : TEXT("OFF"), *Cam->CameraName)); } }
	else if (Id == 101) CloseCCTV();
}

void AFPSAnimTestHUD::DrawCCTV(AFPSAnimTestCharacter* C)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	UFont* Font = GEngine->GetMediumFont();
	UFont* Big = GEngine->GetLargeFont();
	const float T = GetWorld()->GetTimeSeconds();
	DrawRect(FLinearColor::Black, 0, 0, W, H);
	AFPSAnimTestCCTVCamera* Cam = C->CurrentCCTV();
	// feed (16:9 fitted)
	float FW = W, FH = W * 9.f / 16.f;
	if (FH > H) { FH = H; FW = H * 16.f / 9.f; }
	const float FX = (W - FW) * 0.5f, FY = (H - FH) * 0.5f;
	const AFPSDemoPower* Pw = AFPSDemoPower::Get(C);
	const bool bNoSignal = Pw && !Pw->HasPower();
	if (Cam && Cam->RenderTarget && !bNoSignal)
	{
		const float Jit = FMath::Sin(T * 37.f) > 0.97f ? 3.f : 0.f;    // rare horizontal jitter
		DrawTexture(Cam->RenderTarget, FX + Jit, FY, FW, FH, 0, 0, 1, 1, FLinearColor::White, BLEND_Opaque);
	}
	// scanlines, rolling band, grain
	for (float Y = FY; Y < FY + FH; Y += 4.f) DrawRect(FLinearColor(0, 0, 0, 0.16f), FX, Y, FW, 1.5f);
	const float Band = FMath::Fmod(T * 90.f, FH + 120.f) - 60.f;
	DrawRect(FLinearColor(1, 1, 1, 0.035f), FX, FY + Band, FW, 60.f);
	FRandomStream R((int32)(T * 30.f));
	const int32 Specks = (C->CCTVStatic > 0.f || bNoSignal) ? 2600 : 160;
	for (int32 i = 0; i < Specks; ++i)
	{
		const float G = R.FRand();
		DrawRect(FLinearColor(G, G, G, C->CCTVStatic > 0.f ? 0.85f : 0.12f), FX + R.FRand() * FW, FY + R.FRand() * FH, 2.f + R.FRand() * (C->CCTVStatic > 0.f ? 10.f : 2.f), 2.f);
	}
	if (C->CCTVStatic > 0.f) DrawRect(FLinearColor(0.5f, 0.5f, 0.5f, 0.35f * C->CCTVStatic / 0.28f), FX, FY, FW, FH);
	// vignette
	for (int32 i = 0; i < 6; ++i)
	{
		const float S = 18.f + i * 18.f, A = 0.10f;
		DrawRect(FLinearColor(0, 0, 0, A), FX, FY, FW, S); DrawRect(FLinearColor(0, 0, 0, A), FX, FY + FH - S, FW, S);
		DrawRect(FLinearColor(0, 0, 0, A), FX, FY, S, FH); DrawRect(FLinearColor(0, 0, 0, A), FX + FW - S, FY, S, FH);
	}
	// overlay text
	const FLinearColor Txt(0.82f, 0.9f, 0.82f);
	if (FMath::Fmod(T, 1.2f) < 0.7f) { DrawRect(FLinearColor(0.9f, 0.05f, 0.05f), FX + 34, FY + 34, 14, 14); }
	DrawText(TEXT("REC"), FLinearColor(0.9f, 0.15f, 0.12f), FX + 56, FY + 28, Big, 1.0f);
	if (Cam) DrawText(Cam->CameraName, Txt, FX + 34, FY + 64, Big, 1.0f);
	const int32 Secs = 3 * 3600 + 12 * 60 + (int32)T;
	DrawText(FString::Printf(TEXT("%02d:%02d:%02d"), (Secs / 3600) % 24, (Secs / 60) % 60, Secs % 60), Txt, FX + FW - 190, FY + 28, Big, 1.0f);
	if (bNoSignal)
	{
		float TW, TH; GetTextSize(TEXT("S\u0130NYAL YOK"), TW, TH, Big, 2.f);
		DrawRect(FLinearColor(0, 0, 0, 0.7f), (W - TW) * 0.5f - 30, H * 0.42f - 10, TW + 60, TH + 60);
		DrawText(TEXT("S\u0130NYAL YOK"), FLinearColor(0.9f, 0.9f, 0.9f), (W - TW) * 0.5f, H * 0.42f, Big, 2.f);
		DrawText(TEXT("jenerat\u00f6r \u00e7al\u0131\u015fm\u0131yor"), FLinearColor(0.7f, 0.7f, 0.7f), (W - TW) * 0.5f, H * 0.42f + TH * 2.f, Font, 1.1f);
	}
	if (Pw)
	{
		const FString PS = Pw->StatusText();
		DrawText(PS, Pw->HasPower() ? (Pw->Fuel < 20.f ? FLinearColor(1.f, 0.6f, 0.2f) : Txt) : FLinearColor(1.f, 0.25f, 0.2f), FX + 34, FY + 100, Font, 1.05f);
		// fuel bar
		DrawRect(FLinearColor(0, 0, 0, 0.6f), FX + 34, FY + 126, 220, 10);
		DrawRect(Pw->Fuel < 20.f ? FLinearColor(1.f, 0.5f, 0.1f) : FLinearColor(0.6f, 0.85f, 0.6f), FX + 34, FY + 126, 220 * FMath::Clamp(Pw->Fuel / 100.f, 0.f, 1.f), 10);
	}
	if (Cam)
	{
		const bool bOn = Cam->IsDefenseLightOn();
		DrawText(bOn ? TEXT("SAVUNMA I\u015eI\u011eI: A\u00c7IK") : TEXT("SAVUNMA I\u015eI\u011eI: KAPALI"), bOn ? FLinearColor(1.f, 0.85f, 0.3f) : FLinearColor(0.55f, 0.6f, 0.55f), FX + FW - 330, FY + 64, Font, 1.1f);
	}
	// buttons
	C->CCTVButtonRects.Reset(); C->CCTVButtonIds.Reset();
	float MX = -1, MY = -1;
	if (APlayerController* PC = GetOwningPlayerController()) PC->GetMousePosition(MX, MY);
	const float BH = 46.f, BY = FY + FH - BH - 30.f;
	float BX = FX + 34.f;
	auto Button = [&](const FString& Label, int32 Id, bool bActive, float BW)
	{
		const FBox2D Box(FVector2D(BX, BY), FVector2D(BX + BW, BY + BH));
		const bool bHover = Box.IsInside(FVector2D(MX, MY));
		DrawRect(bActive ? FLinearColor(0.75f, 0.8f, 0.7f, 0.85f) : FLinearColor(0.05f, 0.07f, 0.06f, bHover ? 0.9f : 0.7f), BX, BY, BW, BH);
		DrawRect(FLinearColor(0.7f, 0.8f, 0.7f, 0.6f), BX, BY, BW, 2); DrawRect(FLinearColor(0.7f, 0.8f, 0.7f, 0.6f), BX, BY + BH - 2, BW, 2);
		float TW, TH; GetTextSize(Label, TW, TH, Font, 1.0f);
		DrawText(Label, bActive ? FLinearColor(0.05f, 0.06f, 0.05f) : Txt, BX + (BW - TW) * 0.5f, BY + (BH - TH) * 0.5f, Font, 1.0f);
		C->CCTVButtonRects.Add(Box); C->CCTVButtonIds.Add(Id);
		BX += BW + 12.f;
	};
	for (int32 i = 0; i < C->CCTVCams.Num(); ++i) Button(FString::Printf(TEXT("CAM %02d"), i + 1), i, i == C->CCTVIndex, 120.f);
	BX += 24.f;
	Button(bNoSignal ? TEXT("G\u00dc\u00c7 YOK") : (Cam && Cam->IsDefenseLightOn() ? TEXT("I\u015eI\u011eI KAPAT") : TEXT("I\u015eI\u011eI A\u00c7")), 100, false, 170.f);
	Button(TEXT("\u00c7IKI\u015e"), 101, false, 120.f);
	DrawText(TEXT("1-3 / \u2190 \u2192 kamera   \u00b7   L / Bo\u015fluk \u0131\u015f\u0131k   \u00b7   E / Esc \u00e7\u0131k"), FLinearColor(0.6f, 0.65f, 0.6f, 0.8f), FX + 34, BY - 30, Font, 0.9f);
}


// ------------------------------------------------------------------------------------ mini demo play-test (-FPSAnimAutoTest with bDemoMode)
void AFPSAnimTestCharacter::BuildDemoAutoTest()
{
	auto Look = [this](float Pitch, float YawOff)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->SetControlRotation(FRotator(Pitch, GetActorRotation().Yaw + YawOff, 0));
	};
	float T = 0.f;
	auto At = [this, &T](float Delay, TFunction<void()> Fn) { T += Delay; AutoSteps.Add(TPair<float, TFunction<void()>>(T, MoveTemp(Fn))); };
	auto State = [this](const TCHAR* What)
	{
		AFPSAnimTestDrownedDummy* D = NearestDummy();
		AFPSAnimTestCCTVCamera* Cam = CurrentCCTV();
		Metric(FString::Printf(TEXT("t=%.2f %s: dummy=%s staring=%d lit=%d cam=%s light=%d clip=%s"), AutoClock, What, D ? *D->StateName() : TEXT("none"), D && D->IsStaring() ? 1 : 0,
			D && D->IsLitByDefenseLight() ? 1 : 0, Cam ? *Cam->CameraName : TEXT("-"), Cam && Cam->IsDefenseLightOn() ? 1 : 0, *SeqName(CurrentClip())));
	};
	auto Aim = [this](const TCHAR* What)
	{
		if (!Flashlight || !Flashlight->Beam) return;
		const FVector Beam = Flashlight->Beam->GetForwardVector();
		const FVector ToT = (FlashAimPoint - Flashlight->Beam->GetComponentLocation()).GetSafeNormal();
		const float A = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((float)FVector::DotProduct(Beam, ToT), -1.f, 1.f)));
		const float M = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((float)FVector::DotProduct(Beam, Flashlight->GetActorForwardVector()), -1.f, 1.f)));
		Metric(FString::Printf(TEXT("aim %s: beam->look point %.2f deg, model vs beam %.1f deg"), What, A, M));
	};
	JumpScareThreshold = 1e9f;   // the scripted run triggers the jump scare itself at the end State(TEXT("start")); Shot(TEXT("d01_start_fps")); });
	At(0.4f, [=, this] { ShotTP(TEXT("d01b_start_tp"), FVector(-420.f, 180.f, 160.f)); });
	At(0.5f, [=, this] { Look(-25.f, 0); });
	At(0.4f, [=, this] { Shot(TEXT("d01c_lookdown_body")); });
	// 1) chair -> CCTV
	At(0.4f, [=, this] { TeleportInFront(EFPSStationType::Chair, 70.f); Look(-8.f, 0); });
	At(0.6f, [=, this] { Shot(TEXT("d02_desk_fps")); AutoPress(EKeys::E); });
	At(3.2f, [=, this] { State(TEXT("seated")); Shot(TEXT("d03_seated_fps")); });
	At(0.3f, [=, this] { ShotTP(TEXT("d03b_seated_tp"), FVector(120.f, 160.f, 80.f)); });
	At(0.6f, [=, this] { AutoPress(EKeys::E); });
	At(0.8f, [=, this] { State(TEXT("cctv open")); Shot(TEXT("d04_cam01")); });
	At(0.3f, [=, this] { AutoPress(EKeys::Two); });
	At(0.8f, [=, this] { State(TEXT("cam 2")); Shot(TEXT("d05_cam02")); });
	At(1.6f, [=, this] { State(TEXT("cam 2 +1.6 s (stare?)")); Shot(TEXT("d05b_cam02_stare_start")); });
	At(2.2f, [=, this] { State(TEXT("cam 2 +3.8 s (stare?)")); Shot(TEXT("d05c_cam02_stare")); });
	At(0.3f, [=, this] { AutoPress(EKeys::Three); });
	At(0.8f, [=, this] { State(TEXT("cam 3")); Shot(TEXT("d06_cam03")); });
	At(0.3f, [=, this] { AutoPress(EKeys::Two); if (AFPSAnimTestDrownedDummy* D = NearestDummy()) D->CmdReset(); });   // put the patrol at its start (inside the light zone) for a repeatable test
	At(1.8f, [=, this] { State(TEXT("before light")); Shot(TEXT("d07_cam02_before_light")); AutoPress(EKeys::L); });
	At(0.25f, [=, this] { State(TEXT("light +0.25 s")); Shot(TEXT("d08_light_reaction")); });
	At(1.0f, [=, this] { State(TEXT("light +1.25 s")); Shot(TEXT("d09_cover")); });
	At(1.4f, [=, this] { State(TEXT("light +2.65 s")); Shot(TEXT("d10_retreat")); });
	At(1.4f, [=, this] { State(TEXT("light +4.05 s")); Shot(TEXT("d11_retreat_or_turn")); });
	At(1.2f, [=, this] { State(TEXT("light +5.25 s")); Shot(TEXT("d12_turn_or_escape")); });
	At(1.5f, [=, this] { State(TEXT("light +6.75 s")); Shot(TEXT("d13_escape")); });
	At(1.5f, [=, this] { State(TEXT("light +8.25 s")); Shot(TEXT("d13b_escape")); AutoPress(EKeys::L); });
	At(0.3f, [=, this] { if (AFPSDemoPower* P = AFPSDemoPower::Get(this)) { P->Break(); Metric(TEXT("power: forced breakdown")); } });
	At(0.8f, [=, this] { Shot(TEXT("d14_cam01_generator")); AutoPress(EKeys::E); });
	At(0.8f, [=, this] { State(TEXT("cctv closed")); Shot(TEXT("d15_seated_after_cctv")); AutoPress(EKeys::E); });
	At(3.0f, [=, this] { State(TEXT("stood up")); Metric(FString::Printf(TEXT("after stand-up: movementMode=%d loc=%s yaw=%.0f ignored=%d"), (int32)GetCharacterMovement()->MovementMode.GetValue(), *GetActorLocation().ToString(), GetActorRotation().Yaw, IgnoredProps.Num())); Look(0.f, 180.f); AutoHeld.Add(EKeys::W); });
	At(0.8f, [=, this] { Metric(FString::Printf(TEXT("walking from chair: speed %.0f loc=%s"), GetVelocity().Size2D(), *GetActorLocation().ToString())); ShotTP(TEXT("d15b_walk_from_chair_tp"), FVector(-250.f, 120.f, 120.f)); });
	At(0.8f, [=, this] { AutoHeld.Remove(EKeys::W); State(TEXT("walked away from chair")); Metric(FString::Printf(TEXT("speed after walking from the chair: %.0f"), GetVelocity().Size2D())); });
	// 2) outside: flashlight
	At(0.5f, [=, this] { TeleportInFront(EFPSStationType::Generator, 420.f); Look(-5.f, 160.f); });
	At(0.5f, [=, this] { AutoPress(EKeys::F); });
	At(2.0f, [=, this] { Shot(TEXT("d16_flashlight_forest")); Aim(TEXT("forest")); });
	At(0.3f, [=, this] { Look(-30.f, 160.f); });
	At(0.6f, [=, this] { Shot(TEXT("d17_flashlight_down")); Aim(TEXT("down")); });
	At(0.3f, [=, this] { Look(-8.f, 0.f); AutoHeld.Add(EKeys::W); });
	At(1.5f, [=, this] { Shot(TEXT("d18_flashlight_walk")); Aim(TEXT("walking")); AutoHeld.Remove(EKeys::W); });
	At(0.3f, [=, this] { ShotTP(TEXT("d18b_flashlight_tp"), FVector(160.f, 260.f, 60.f)); });
	At(0.6f, [=, this] { AutoPress(EKeys::F); });
	At(0.1f, [=, this] { Metric(FString::Printf(TEXT("flashlight battery after use: %.1f %%"), FlashBattery)); });
	// 3) generator repair
	At(1.6f, [=, this] { if (AFPSDemoPower* P = AFPSDemoPower::Get(this)) P->Break(); TeleportInFront(EFPSStationType::Generator, 300.f); Look(-5.f, 0); });
	At(1.6f, [=, this] { Shot(TEXT("d19a_power_out_generator")); if (AFPSDemoPower* P = AFPSDemoPower::Get(this)) Metric(TEXT("power: ") + P->StatusText()); });
	At(0.3f, [=, this] { ShotTP(TEXT("d19b_power_out_overview"), FVector(-900.f, -500.f, 600.f)); });
	At(0.6f, [=, this] { TeleportInFront(EFPSStationType::Generator, 60.f); Look(-25.f, 0); });
	At(0.5f, [=, this] { Shot(TEXT("d19_generator_fps")); AutoPress(EKeys::E); });
	At(2.2f, [=, this] { State(TEXT("repair")); Shot(TEXT("d20_repair_loop_fps")); });
	At(0.3f, [=, this] { ShotTP(TEXT("d20b_repair_tp"), FVector(-200.f, 200.f, 80.f)); });
	At(0.5f, [=, this] { AutoPress(EKeys::Q); });
	At(0.15f, [=, this] { ShotTP(TEXT("d21_repair_fail_tp"), FVector(-200.f, 200.f, 80.f)); });
	At(1.4f, [=, this] { State(TEXT("after fail")); AutoPress(EKeys::E); });
	At(0.8f, [=, this] { ShotTP(TEXT("d22_repair_success_tp"), FVector(-200.f, 200.f, 80.f)); });
	At(1.6f, [=, this] { State(TEXT("after success")); if (AFPSDemoPower* P = AFPSDemoPower::Get(this)) Metric(TEXT("power after repair: ") + P->StatusText()); });
	At(1.0f, [=, this] { TeleportInFront(EFPSStationType::Generator, 300.f); Look(-5.f, 0); });
	At(0.6f, [=, this] { Shot(TEXT("d22b_power_back")); });
	// 4) fuel can: pick up, pour into the generator tank, put down
	At(0.3f, [=, this]
	{
		for (TActorIterator<AFPSAnimTestFuelCan> It(GetWorld()); It; ++It)
		{
			const FTransform S = StandForCan(*It);
			SetActorLocationAndRotation(S.GetLocation() - S.GetRotation().GetForwardVector() * 50.f, S.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
			bCamInit = false; LastBoneCS.Reset(); Look(-35.f, 0);
			break;
		}
	});
	At(0.6f, [=, this] { Shot(TEXT("d23_fuel_can_fps")); AutoPress(EKeys::E); });
	At(1.2f, [=, this] { ShotTP(TEXT("d24_fuel_pickup_tp"), FVector(0.f, 260.f, 50.f)); });
	At(1.8f, [=, this] { State(TEXT("carrying")); Metric(FString::Printf(TEXT("carrying can=%d"), CarriedCan ? 1 : 0)); });
	At(0.3f, [=, this] { TeleportInFront(EFPSStationType::FuelFill, 60.f); Look(-30.f, 0); });
	At(0.5f, [=, this] { AutoPress(EKeys::E); });
	At(2.4f, [=, this] { State(TEXT("pouring")); Shot(TEXT("d25_pour_fps")); });
	At(0.3f, [=, this] { ShotTP(TEXT("d25b_pour_tp"), FVector(40.f, 230.f, 60.f)); });
	At(0.6f, [=, this] { AutoPress(EKeys::E); });
	At(1.8f, [=, this] { SetActorLocation(GetActorLocation() - GetActorForwardVector() * 150.f); bCamInit = false; LastBoneCS.Reset(); Look(-35.f, 0); });
	At(0.5f, [=, this] { AutoPress(EKeys::E); });
	At(2.2f, [=, this] { State(TEXT("after put-down")); Metric(FString::Printf(TEXT("can after put-down=%d"), CarriedCan ? 1 : 0)); });
	// 5) flashlight charger
	At(0.3f, [=, this] { FlashBattery = 12.f; TeleportInFront(EFPSStationType::Charger, 40.f); Look(-20.f, 0); });
	At(0.6f, [=, this] { Shot(TEXT("d25c_charger")); AutoPress(EKeys::E); });
	At(3.4f, [=, this] { Metric(FString::Printf(TEXT("battery after charging 3.4 s: %.1f %% (charging=%d)"), FlashBattery, bCharging ? 1 : 0)); });
	// 6) jump scare (threat forced to the threshold)
	At(0.4f, [=, this] { TeleportInFront(EFPSStationType::Chair, 260.f); Look(-5.f, 0); });
	At(0.6f, [=, this] { JumpScareThreshold = 60.f; Threat = 59.9f; });
	At(0.25f, [=, this] { Shot(TEXT("d29_jumpscare_a")); State(TEXT("jump scare")); });
	At(0.5f, [=, this] { Shot(TEXT("d29_jumpscare_b")); });
	At(3.0f, [=, this] { State(TEXT("after jump scare")); Metric(FString::Printf(TEXT("threat after scare %.1f"), Threat)); JumpScareThreshold = 1e9f; });
	// 7) atmosphere overview (third-person debug camera)
	At(0.4f, [=, this] { TeleportInFront(EFPSStationType::Chair, 700.f); Look(-5.f, 0); });
	At(0.6f, [=, this] { Shot(TEXT("d26_night_fps")); });
	At(0.3f, [=, this] { ShotTP(TEXT("d27_overview_a"), FVector(-900.f, -500.f, 600.f)); });
	At(0.5f, [=, this] { ShotTP(TEXT("d28_overview_b"), FVector(600.f, 900.f, 500.f)); });
	At(0.6f, [=, this]
	{
		Metric(FString::Printf(TEXT("pose jumps flagged in the demo run: %d (largest %.1f cm: %s)"), PoseJumps, MaxBoneStep, *MaxBoneStepWhere));
		FFileHelper::SaveStringArrayToFile(MetricLines, *(FPaths::ProjectSavedDir() / TEXT("FPSAnimTest") / TEXT("demo_autotest_report.txt")));
		Metric(TEXT("DONE"));
	});
	At(1.0f, [] { FPlatformMisc::RequestExit(false); });
}


// ------------------------------------------------------------------------------------ mini demo systems
void AFPSAnimTestCharacter::UpdateDemoSystems(float Dt)
{
	AFPSDemoPower* Pw = AFPSDemoPower::Get(this);
	// ---- flashlight battery
	const bool bLightWanted = bFlashInHand && Flash != EFPSFlash::Belt && Flash != EFPSFlash::Equipping && Flash != EFPSFlash::Unequipping;
	if (bLightWanted) FlashBattery = FMath::Max(0.f, FlashBattery - BatteryDrainPerMinute / 60.f * Dt);
	if (Flashlight && Flashlight->Beam && bFlashInHand)
	{
		bool bVisible = FlashBattery > 0.f;
		if (bVisible && FlashBattery < 15.f) bVisible = FMath::FRand() > 0.12f * (1.f - FlashBattery / 15.f) * 3.f;   // weak battery flicker
		Flashlight->Beam->SetVisibility(bVisible);
		Flashlight->Beam->SetIntensity(320.f * FMath::Clamp(0.35f + FlashBattery / 60.f, 0.35f, 1.f));
	}
	// ---- charger (needs generator power, must stay near it)
	if (bCharging)
	{
		float D = 0.f;
		const AFPSAnimTestStation* S = FindStation(D);
		if (!S || S->Type != EFPSStationType::Charger || (Pw && !Pw->HasPower())) bCharging = false;
		else
		{
			FlashBattery = FMath::Min(100.f, FlashBattery + ChargePerSecond * Dt);
			if (FlashBattery >= 100.f) { bCharging = false; Metric(TEXT("flashlight charged to 100 %")); }
		}
	}
	// ---- threat / jump scare
	AFPSAnimTestDrownedDummy* D = NearestDummy();
	if (ScareT >= 0.f)
	{
		ScareT += Dt;
		if (ScareT > 2.6f && D && D->GetState() == EDrownedState::Scaring) D->CmdReset();
		if (ScareT > 3.2f) { ScareT = -1.f; Threat = 0.f; }
		return;
	}
	if (!D) return;
	const EDrownedState St = D->GetState();
	const bool bRepelled = St == EDrownedState::Reacting || St == EDrownedState::Covering || St == EDrownedState::Retreating ||
		St == EDrownedState::EscapeTurning || St == EDrownedState::Escaping;
	if (bRepelled) Threat = 0.f;
	else Threat += Dt * (D->IsStaring() ? 3.f : 1.f) * ((Pw && !Pw->HasPower()) ? 2.f : 1.f);
	if (Threat >= JumpScareThreshold) StartJumpScare();
}

void AFPSAnimTestCharacter::StartJumpScare()
{
	AFPSAnimTestDrownedDummy* D = NearestDummy();
	if (!D) return;
	if (bCCTVOpen) CloseCCTV();
	bCCTVJustClosed = false;
	APlayerController* PC = Cast<APlayerController>(GetController());
	const FVector Eye = Camera->GetComponentLocation();
	const FRotator View = PC ? PC->GetControlRotation() : GetActorRotation();
	const FVector Flat = FRotator(0, View.Yaw, 0).Vector();
	const float FloorZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Loc(Eye.X + Flat.X * 78.f, Eye.Y + Flat.Y * 78.f, FloorZ);
	D->CmdJumpScare(Loc, FRotator(0, View.Yaw + 180.f, 0), Eye);
	// look at its face
	if (PC) { FRotator R = PC->GetControlRotation(); R.Pitch = FMath::Clamp((FVector(Loc.X, Loc.Y, FloorZ + 160.f) - Eye).Rotation().Pitch, -10.f, 35.f); PC->SetControlRotation(R); }
	ScareT = 0.f;
	Metric(FString::Printf(TEXT("t=%.2f JUMP SCARE (threat %.1f)"), AutoClock, Threat));
}


// ------------------------------------------------------------------------------------ layout review tour
void AFPSAnimTestCharacter::BuildTour(const FString& Spec)
{
	TArray<FString> Views;
	Spec.ParseIntoArray(Views, TEXT(";"), true);
	float T = 2.0f;
	for (const FString& V : Views)
	{
		TArray<FString> P;
		V.ParseIntoArray(P, TEXT(","), true);
		if (P.Num() < 7) continue;
		const FVector L(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2]));
		const FVector Look(FCString::Atof(*P[3]), FCString::Atof(*P[4]), FCString::Atof(*P[5]));
		const FString Name = P[6];
		AutoSteps.Add(TPair<float, TFunction<void()>>(T, [this, L, Look]() { bFreeCam = true; FreeCamLoc = L; FreeCamRot = (Look - L).Rotation(); }));
		AutoSteps.Add(TPair<float, TFunction<void()>>(T + 1.6f, [this, Name]() { Shot(Name); }));
		T += 2.2f;
	}
	AutoSteps.Add(TPair<float, TFunction<void()>>(T + 0.5f, [] { FPlatformMisc::RequestExit(false); }));
}


// ------------------------------------------------------------------------------------ walkability test (-NLAMWalk)
static float GroundZAt(UWorld* W, const FVector2D& P, const AActor* Ignore)
{
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(WalkGround), true, Ignore);
	if (W->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, 20000.f), FVector(P.X, P.Y, -5000.f), ECC_Visibility, Q)) return Hit.ImpactPoint.Z;
	return 0.f;
}

void AFPSAnimTestCharacter::StartWalkRoute(int32 Index)
{
	if (!WalkRoutes.IsValidIndex(Index))
	{
		WalkRoute = -1; AutoHeld.Remove(EKeys::W); AutoHeld.Remove(EKeys::LeftShift);
		FFileHelper::SaveStringArrayToFile(MetricLines, *(FPaths::ProjectSavedDir() / TEXT("FPSAnimTest") / TEXT("walk_report.txt")));
		Metric(TEXT("DONE"));
		FPlatformMisc::RequestExit(false);
		return;
	}
	WalkRoute = Index; WalkPt = 1; WalkTime = 0.f; WalkBestDist = 1e9f; WalkNoProgress = 0.f; WalkLen = 0.f;
	const FWalkRoute& R = WalkRoutes[Index];
	const FVector2D P0 = R.Pts[0];
	const float Z = GroundZAt(GetWorld(), P0, this);
	TeleportTo(FVector(P0.X, P0.Y, Z + 5.f), FMath::RadiansToDegrees(FMath::Atan2(R.Pts[1].Y - P0.Y, R.Pts[1].X - P0.X)));
	WalkLast = GetActorLocation();
	AutoHeld.Add(EKeys::W);
	Metric(FString::Printf(TEXT("--- route %s (%d points) start (%.0f, %.0f, %.0f)"), *R.Name, R.Pts.Num(), P0.X, P0.Y, Z));
}

void AFPSAnimTestCharacter::UpdateWalkTest(float Dt)
{
	const FWalkRoute& R = WalkRoutes[WalkRoute];
	const FVector Loc = GetActorLocation();
	WalkLen += FVector::Dist2D(Loc, WalkLast); WalkLast = Loc;
	WalkTime += Dt;
	const FVector2D Target = R.Pts[WalkPt];
	const float D = FVector2D::Distance(FVector2D(Loc.X, Loc.Y), Target);
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Target.Y - Loc.Y, Target.X - Loc.X));
		PC->SetControlRotation(FRotator(-8.f, Yaw, 0.f));
	}
	if (D < WalkBestDist - 20.f) { WalkBestDist = D; WalkNoProgress = 0.f; }
	else WalkNoProgress += Dt;
	if (D < 110.f)
	{
		++WalkPt; WalkBestDist = 1e9f; WalkNoProgress = 0.f;
		if (WalkPt >= R.Pts.Num())
		{
			Metric(FString::Printf(TEXT("route %s: REACHED end in %.1f s, walked %.1f m, end height %.1f m"), *R.Name, WalkTime, WalkLen / 100.f, Loc.Z / 100.f));
			Shot(TEXT("walk_") + R.Name);
			StartWalkRoute(WalkRoute + 1);
		}
		return;
	}
	if (WalkNoProgress > 3.0f || WalkTime > 150.f || Loc.Z < -400.f)
	{
		Metric(FString::Printf(TEXT("route %s: STUCK before point %d/%d at (%.0f, %.0f, %.0f), %.1f m from it, after %.1f s (%.1f m walked)"),
			*R.Name, WalkPt, R.Pts.Num() - 1, Loc.X, Loc.Y, Loc.Z, D / 100.f, WalkTime, WalkLen / 100.f));
		ShotTP(TEXT("stuck_") + R.Name, FVector(-350.f, 150.f, 200.f));
		FTimerHandle H; const int32 Next = WalkRoute + 1; WalkRoute = -1; AutoHeld.Remove(EKeys::W);
		GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, Next]() { StartWalkRoute(Next); }), 0.6f, false);
	}
}

// ------------------------------------------------------------------------------------ enemy navigation test (-NLAMNav=name:x,y,x2,y2|...  cm)
// waits for the runtime navmesh, then for each pair: nav path (found / partial / length) + capsule sweeps with the Pawn and DusmanKapsul profiles
void AFPSAnimTestCharacter::RunNavTest(const FString& Spec, int32 Try)
{
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (Try < 120 && (!Nav || !Nav->GetDefaultNavDataInstance() || Nav->IsNavigationBuildInProgress()))
	{
		FTimerHandle H; GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, Spec, Try]() { RunNavTest(Spec, Try + 1); }), 1.0f, false);
		return;
	}
	TArray<FString> Out; Out.Add(FString::Printf(TEXT("nav ready after %d s, navdata %s"), Try, Nav && Nav->GetDefaultNavDataInstance() ? TEXT("yes") : TEXT("NO")));
	TArray<FString> Rs; Spec.ParseIntoArray(Rs, TEXT("|"), true);
	auto Ground = [this](float X, float Y) { FHitResult H; GetWorld()->LineTraceSingleByChannel(H, FVector(X, Y, 6000), FVector(X, Y, -3000), ECC_Visibility); return H.bBlockingHit ? H.ImpactPoint.Z : 0.f; };
	for (const FString& R : Rs)
	{
		FString Name, Pts; if (!R.Split(TEXT(":"), &Name, &Pts)) continue;
		TArray<FString> V; Pts.ParseIntoArray(V, TEXT(","), true); if (V.Num() < 4) continue;
		const float X0 = FCString::Atof(*V[0]), Y0 = FCString::Atof(*V[1]), X1 = FCString::Atof(*V[2]), Y1 = FCString::Atof(*V[3]);
		const FVector A(X0, Y0, Ground(X0, Y0) + 60.f), B(X1, Y1, Ground(X1, Y1) + 60.f);
		FString Line = Name + TEXT(": ");
		if (Nav)
		{
			UNavigationPath* P = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), A, B);
			if (P && P->IsValid())
			{
				const FVector E = P->PathPoints.Num() ? P->PathPoints.Last() : FVector::ZeroVector;
				Line += FString::Printf(TEXT("path %s, %d points, %.1f m, ends %.1f m from target at (%.1f, %.1f, %.1f)"), P->IsPartial() ? TEXT("PARTIAL") : TEXT("FOUND"), P->PathPoints.Num(), P->GetPathLength() / 100.f, FVector::Dist2D(E, B) / 100.f, E.X / 100.f, E.Y / 100.f, E.Z / 100.f);
			}
			else Line += TEXT("path NONE");
		}
		for (const TCHAR* Prof : { TEXT("Pawn"), TEXT("DusmanKapsul") })
		{
			FHitResult H; const FVector S = A + FVector(0, 0, 60), T = FVector(B.X, B.Y, A.Z + 60);
			const bool bHit = GetWorld()->SweepSingleByProfile(H, S, T, FQuat::Identity, FName(Prof), FCollisionShape::MakeCapsule(30.f, 90.f), FCollisionQueryParams(NAME_None, false, this));
			Line += FString::Printf(TEXT(" | sweep %s: %s"), Prof, bHit ? *FString::Printf(TEXT("hit %s at %.1f m"), H.GetActor() ? *H.GetActor()->GetName() : TEXT("?"), H.Distance / 100.f) : TEXT("free"));
		}
		Out.Add(Line);
	}
	FFileHelper::SaveStringArrayToFile(Out, *(FPaths::ProjectSavedDir() / TEXT("FPSAnimTest") / TEXT("nav_report.txt")));
	FPlatformMisc::RequestExit(false);
}

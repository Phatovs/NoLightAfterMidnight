#include "NLJumpscareGrab.h"
#include "Camera/CameraComponent.h"
#include "NLBodyRigComponent.h"
#include "NLClipAnimInstance.h"
#include "AnimationRuntime.h"
#include "Engine/SkinnedAsset.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"

void FNLJumpscareGrab::Begin(AActor* Creature, const USkeletalMeshComponent* RefMesh, APlayerController* InVictim)
{
	const bool bAgain = bActive;
	bActive = true;
	bClip = bLook = false;
	Style = 0;
	SideSign = FMath::RandBool() ? 1.f : -1.f;
	HeldRig = Creature ? Creature->FindComponentByClass<UNLBodyRigComponent>() : nullptr;
	Victim = InVictim;
	if (!Creature || !InVictim || !InVictim->PlayerCameraManager) return;

	// Bakışı yataya yakın düzelt (yere ya da tavana bakıyorsa yüz yine tam karşıda olsun)
	FRotator View = InVictim->GetControlRotation();
	View.Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch), -8.f, 8.f);
	View.Roll = 0.f;
	InVictim->SetControlRotation(View);

	CamLoc = InVictim->PlayerCameraManager->GetCameraLocation();
	// Kamera yöneticisi bir kare geriden gelir (oyuncu o kare ışınlandıysa yanlış olur): oyuncunun kendi kamerasını kullan
	if (const APawn* VictimPawn = InVictim->GetPawn())
	{
		if (const UCameraComponent* Cam = VictimPawn->FindComponentByClass<UCameraComponent>()) CamLoc = Cam->GetComponentLocation();
	}
	BaseRot = View;
	if (!bAgain) BaseFov = InVictim->PlayerCameraManager->GetFOVAngle();
	const FRotator FaceRot(0.f, View.Yaw + 180.f, 0.f);

	// Kafanın aktöre göre konumu (referans pozdan; animasyondan bağımsız)
	FVector HeadOffset(0.f, 0.f, FallbackHeadHeight);
	float FaceUp = FaceCenterOffset;
	const USkinnedMeshComponent* HeadMesh = RefMesh;
	FTransform MeshToActor = RefMesh ? RefMesh->GetRelativeTransform() : FTransform::Identity;
	// Takılan canavar modeli mankenden uzun ya da kısa olabilir: kafa yüksekliği o modelden alınır
	if (UNLBodyRigComponent* Rig = Creature->FindComponentByClass<UNLBodyRigComponent>(); Rig && Rig->HasCreatureLook())
	{
		HeadMesh = Rig;
		// Boyu farklı modelin ayağı yerden kesilir, animasyonu düşme pozuna geçerdi: yakalarken kendi duruş pozunda kalır
		Rig->SetHoldStandPose(true);
		bLook = true;
		MeshToActor = Rig->GetComponentTransform().GetRelativeTransform(Creature->GetActorTransform());
		FaceUp *= MeshToActor.GetScale3D().Z;
	}
	if (HeadMesh && HeadMesh->GetSkinnedAsset())
	{
		const FReferenceSkeleton& RefSkel = HeadMesh->GetSkinnedAsset()->GetRefSkeleton();
		const int32 HeadIndex = RefSkel.FindBoneIndex(HeadBone);
		if (HeadIndex != INDEX_NONE)
		{
			const FTransform HeadCS = FAnimationRuntime::GetComponentSpaceTransformRefPose(RefSkel, HeadIndex);
			HeadOffset = MeshToActor.TransformPosition(HeadCS.GetLocation());
		}
	}

	// Yüz bakış yönünde tam ekranın ortasında
	const FVector FaceTarget = CamLoc + View.Vector() * Distance - FVector(0.f, 0.f, FaceUp);
	HeadTarget = FaceTarget;
	StartLoc = FaceTarget - FaceRot.RotateVector(HeadOffset);
	Creature->SetActorLocationAndRotation(StartLoc, FaceRot, false, nullptr, ETeleportType::TeleportPhysics);

	if (!FaceLight.IsValid())
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(Creature);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(0.2f);
		L->SetAttenuationRadius(130.f);
		L->SetLightColor(FLinearColor(0.75f, 0.82f, 1.f));
		L->SetCastShadows(false);
		L->RegisterComponent();
		FaceLight = L;
	}
	FaceLight->SetWorldLocation(CamLoc + View.Vector() * 4.f - FVector(0.f, 0.f, 16.f));
	FaceLight->SetVisibility(true);
}

void FNLJumpscareGrab::Stop()
{
	bActive = false;
	if (APlayerController* PC = Victim.Get(); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->UnlockFOV();
	if (UNLBodyRigComponent* Rig = HeldRig.Get())
	{
		Rig->SetHoldStandPose(false);
		FNLBodyPoseInput& In = Rig->GetPoseInput();
		In.FaceAlpha = In.ClearFaceAlpha = 0.f;
		In.MouthOpen = In.MouthTalk = 0.f;
		In.bPinHead = false;
	}
	if (UNLClipAnimInstance* A = ClipAnim.Get()) A->StopActions(0.f);
	ClipAnim.Reset();
	bClip = false;
	if (UPointLightComponent* L = FaceLight.Get()) L->SetVisibility(false);
	HeldRig.Reset();
}

void FNLJumpscareGrab::AddDefaultAttacks(TArray<TObjectPtr<UAnimSequence>>& Out)
{
	TObjectPtr<UAnimSequence> A;
	NL_DEFAULT_ANIM(A, "AS_NL_Drowned_Attack"); if (A) Out.Add(A);
	NL_DEFAULT_ANIM(A, "AS_NL_Attack_Wide"); if (A) Out.Add(A);
	NL_DEFAULT_ANIM(A, "AS_NL_Attack_Claw"); if (A) Out.Add(A);
	NL_DEFAULT_ANIM(A, "AS_NL_Attack_Slam"); if (A) Out.Add(A);
	NL_DEFAULT_ANIM(A, "AS_NL_Attack_Swing"); if (A) Out.Add(A);
	NL_DEFAULT_ANIM(A, "AS_NL_Attack_Crush"); if (A) Out.Add(A);
}

float FNLJumpscareGrab::Start(UNLClipAnimInstance* Clips, const TArray<TObjectPtr<UAnimSequence>>& Attacks, float Duration)
{
	// Oyuncu ölünce harita yeniden yüklenir: son saldırılar burada tutulur ki arka arkaya aynısı gelmesin
	static FName LastClip;
	static int32 LastStyle = INDEX_NONE;
	Duration = FMath::Max(Duration, 0.3f);
	// Oyun her açıldığında farklı olsun: motorun sayı dizisine bağlı kalmaz
	auto Random = [](int32 Num) { return int32(GetTypeHash(FGuid::NewGuid()) % uint32(FMath::Max(Num, 1))); };

	TArray<UAnimSequence*> Options;
	if (Clips) for (UAnimSequence* A : Attacks) if (A) Options.Add(A);
	if (Options.Num() > 0)
	{
		UAnimSequence* Pick = nullptr;
		if (Options.IsValidIndex(DebugNextAttack)) Pick = Options[DebugNextAttack];
		else
		{
			if (Options.Num() > 1) Options.RemoveAll([](const UAnimSequence* A) { return A->GetFName() == LastClip; });
			if (Options.Num() > 0) Pick = Options[Random(Options.Num())];
		}
		DebugNextAttack = INDEX_NONE;
		// Hareket saldırı bitmeden tamamlansın
		if (Pick && Clips->PlayAction(Pick, FMath::Max(0.85f, Pick->GetPlayLength() / Duration), 0.05f, 0.1f, false, true) > 0.f)
		{
			LastClip = Pick->GetFName();
			bClip = true;
			ClipAnim = Clips;
			if (UNLBodyRigComponent* Rig = HeldRig.Get()) Rig->SetHoldStandPose(false);
			UE_LOG(LogTemp, Log, TEXT("NLJumpscareGrab: attack %s (%.1f s)"), *Pick->GetName(), Duration);
			return Duration;
		}
	}

	if (DebugNextAttack >= 0 && DebugNextAttack < 4) Style = DebugNextAttack;
	else
	{
		Style = Random(LastStyle == INDEX_NONE ? 4 : 3);
		if (LastStyle != INDEX_NONE && Style >= LastStyle) ++Style;
	}
	DebugNextAttack = INDEX_NONE;
	LastStyle = Style;
	UE_LOG(LogTemp, Log, TEXT("NLJumpscareGrab: attack style %d (%.1f s)"), Style, Duration);
	return Duration;
}

void FNLJumpscareGrab::UpdateClip(AActor* Creature, float Time, float T, FNLBodyPoseInput& In)
{
	UNLBodyRigComponent* Rig = HeldRig.Get();
	if (!Rig) return;
	// Uzaktan başlar, üstüne atılır; kollar animasyondaki gibi savrulur, sonunda kamerayı kavrar
	const float Leap = FMath::SmoothStep(0.22f, 0.5f, T);
	const float Hold = FMath::SmoothStep(0.58f, 0.75f, T);
	const FVector CamFwd = BaseRot.Vector();
	const FVector CamRight = FRotationMatrix(BaseRot).GetUnitAxis(EAxis::Y);
	const FVector CamUp = FRotationMatrix(BaseRot).GetUnitAxis(EAxis::Z);
	const float S = Rig->GetComponentScale().Z;
	const FVector Shake = (CamUp * FMath::Sin(Time * 38.f) * 1.6f + CamRight * FMath::Cos(Time * 31.f) * 1.2f) * Hold;
	const float Side = (bLook ? 28.f : 24.f) * S;
	In.ReachTargetL = CamLoc + CamFwd * 40.f + CamRight * Side - CamUp * 4.f + Shake;
	In.ReachTargetR = CamLoc + CamFwd * 40.f - CamRight * Side - CamUp * 1.f - Shake;
	In.ReachAlphaL = In.ReachAlphaR = Hold;
	In.ElbowsOut = Hold;
	In.ExtraLean = 0.f;
	// Animasyon kafayı oynatır: yüz yine ekranın ortasında, oyuncuya dönük ve açıkta kalsın
	In.FaceAlpha = 1.f;
	In.FaceTarget = CamLoc;
	In.ClearFaceAlpha = 1.f;
	In.ClearFaceFrom = CamLoc;
	const FVector HeadFromActor = Rig->GetSocketLocation(HeadBone) - Creature->GetActorLocation();
	const FVector FlatFwd = FVector(CamFwd.X, CamFwd.Y, 0.f).GetSafeNormal();
	In.bPinHead = true;
	In.PinHeadTarget = HeadTarget + (FlatFwd * LeapDistance + CamRight * (22.f * SideSign)) * (1.f - Leap);
	Creature->SetActorLocation(In.PinHeadTarget - HeadFromActor);

	if (APlayerController* PC = Victim.Get())
	{
		if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetFOV(BaseFov - FovPunch * Leap);
		const float C = CameraShake * Leap;
		PC->SetControlRotation(BaseRot + FRotator(FMath::Sin(Time * 47.f) * C, FMath::Cos(Time * 41.f) * C, FMath::Sin(Time * 29.f) * C * 0.6f));
	}
}

void FNLJumpscareGrab::Update(AActor* Creature, float Time, float T, FNLBodyPoseInput& In)
{
	if (!bActive || !Creature) return;
	// Üstüne atılırken ağzı sonuna kadar açılır
	In.MouthTalk = 0.f;
	In.HeavyAlpha = 0.f;
	In.MouthOpen = FMath::SmoothStep(0.1f, 0.34f, T);
	if (bClip) { UpdateClip(Creature, Time, T, In); return; }

	// Kollar iki yana açılarak kalkar, sonra kapanıp kameranın iki yanını (kulak hizası) kavrar
	const float Rise = FMath::SmoothStep(0.f, 0.12f, T);
	// Alttan fırlama ve yandan dalma önce yol alır, kavrama biraz sonra
	const float GrabAt = Style == 0 ? 0.1f : Style == 3 ? 0.42f : 0.26f;
	const float Grab = FMath::SmoothStep(GrabAt, GrabAt + 0.14f, T);
	const float Strike = FMath::SmoothStep(0.04f, 0.3f, T);
	// Küçük beden (çocuk): kollar kısa, iki yana değil öne uzansın
	const float S = HeldRig.IsValid() ? FMath::Min(HeldRig->GetComponentScale().Z, 1.f) : 1.f;
	const FVector CamFwd = BaseRot.Vector();
	const FVector CamRight = FRotationMatrix(BaseRot).GetUnitAxis(EAxis::Y);
	const FVector CamUp = FRotationMatrix(BaseRot).GetUnitAxis(EAxis::Z);

	// Takılı modelin elleri büyük görünür: kameranın içine girmesin, yüzün iki yanında dursun
	const float Side = FMath::Lerp(50.f, bLook ? (S < 0.8f ? 16.f : 27.f) : 13.f, Grab) * S;
	const float Ahead = FMath::Lerp(40.f, bLook ? 32.f : 12.f, Grab);
	const float Height = FMath::Lerp(-30.f, -4.f, Rise);
	const FVector Shake = (CamUp * FMath::Sin(Time * 38.f) * 1.6f + CamRight * FMath::Cos(Time * 31.f) * 1.2f) * Grab;

	// Yaratık oyuncuya dönük: onun sol eli oyuncunun sağında, sağ eli solunda (kollar çaprazlanmasın)
	In.ReachTargetL = CamLoc + CamFwd * Ahead + CamRight * Side + CamUp * Height + Shake;
	In.ReachTargetR = CamLoc + CamFwd * Ahead - CamRight * Side + CamUp * (Height + 3.f) - Shake;
	FVector Offset = FVector::ZeroVector;
	float Kick = 0.f;
	if (Style == 1)
	{
		// Alttan: ekranın altından yüzüyle birlikte fırlar
		Offset = (CamFwd * 18.f - CamUp * 62.f * S) * (1.f - Strike);
	}
	else if (Style == 2)
	{
		// Yandan: ekranın kenarından içeri dalar
		Offset = (CamFwd * 12.f + CamRight * (62.f * SideSign)) * (1.f - Strike);
		Kick = 7.f * SideSign * (Strike - Grab);
	}
	else if (Style == 3)
	{
		// Pençe: bir kolu havaya kalkar, yüzün önünden çaprazlama savrulur; bakış da o yöne sarsılır
		const float Swipe = FMath::SmoothStep(0.2f, 0.36f, T);
		FVector& Claw = SideSign > 0.f ? In.ReachTargetL : In.ReachTargetR;
		const FVector From = CamLoc + CamFwd * 34.f + (CamRight * (24.f * SideSign) + CamUp * 26.f) * S;
		const FVector To = CamLoc + CamFwd * 30.f - (CamRight * (12.f * SideSign) + CamUp * 20.f) * S;
		Claw = FMath::Lerp(FMath::Lerp(From, To, Swipe), Claw, Grab);
		Kick = -11.f * SideSign * Swipe * (1.f - Grab);
	}
	In.ReachAlphaL = In.ReachAlphaR = Rise;
	In.ElbowsOut = Rise * FMath::GetMappedRangeValueClamped(FVector2f(0.55f, 0.95f), FVector2f(0.25f, 1.f), S);
	In.ExtraLean = 14.f * Rise;
	if (bLook)
	{
		// Öne eğilse de gözleri oyuncuda
		In.FaceAlpha = Rise;
		In.FaceTarget = CamLoc;
	}

	// Yüz öne atılır
	const FVector FlatFwd = FVector(CamFwd.X, CamFwd.Y, 0.f).GetSafeNormal();
	Creature->SetActorLocation(StartLoc + FlatFwd * (Lunge * Grab) + Offset);

	// Yakalanmış gibi bakış sarsılır
	if (APlayerController* PC = Victim.Get())
	{
		if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetFOV(BaseFov - FovPunch * Grab);
		const float C = CameraShake * Grab;
		PC->SetControlRotation(BaseRot + FRotator(FMath::Sin(Time * 47.f) * C, FMath::Cos(Time * 41.f) * C + Kick * 0.5f, FMath::Sin(Time * 29.f) * C * 0.6f + Kick));
	}
}

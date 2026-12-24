#include "NLBodyRigComponent.h"
#include "TwoBoneIK.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInterface.h"
#include "NLCreatureLooks.h"

namespace NLBones
{
	static const FName Pelvis(TEXT("pelvis"));
	static const FName Spine1(TEXT("spine_01"));
	static const FName Spine3(TEXT("spine_03"));
	static const FName Head(TEXT("head"));
	static const FName ThighL(TEXT("thigh_l")), CalfL(TEXT("calf_l")), FootL(TEXT("foot_l"));
	static const FName ThighR(TEXT("thigh_r")), CalfR(TEXT("calf_r")), FootR(TEXT("foot_r"));
	static const FName UpperArmL(TEXT("upperarm_l")), LowerArmL(TEXT("lowerarm_l")), HandL(TEXT("hand_l"));
	static const FName UpperArmR(TEXT("upperarm_r")), LowerArmR(TEXT("lowerarm_r")), HandR(TEXT("hand_r"));
}

UNLBodyRigComponent::UNLBodyRigComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Sürücünün animasyonu tamamlandıktan sonra çalış
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCastShadow(false);
}

void UNLBodyRigComponent::BeginPlay()
{
	Super::BeginPlay();
	if (Driver) AddTickPrerequisiteComponent(Driver);
	if (AActor* Owner = GetOwner()) AddTickPrerequisiteActor(Owner);
}

void UNLBodyRigComponent::SetDriver(USkeletalMeshComponent* InDriver)
{
	Driver = InDriver;
	if (Driver && HasBegunPlay()) AddTickPrerequisiteComponent(Driver);
}

static void NLRefPoseCS(const FReferenceSkeleton& Skel, TArray<FTransform>& Out)
{
	const TArray<FTransform>& Local = Skel.GetRefBonePose();
	Out.SetNum(Local.Num());
	for (int32 i = 0; i < Local.Num(); ++i)
	{
		const int32 Parent = Skel.GetParentIndex(i);
		Out[i] = Parent == INDEX_NONE ? Local[i] : Local[i] * Out[Parent];
	}
}

bool UNLBodyRigComponent::ApplyCreatureLook(const FNLCreatureLook& Look)
{
	if (Look.Mesh.IsNull()) return false;
	USkeletalMesh* M = Look.Mesh.LoadSynchronous();
	if (!M)
	{
		UE_LOG(LogTemp, Warning, TEXT("NLCreatureLook: %s could not be loaded, keeping the mannequin"), *Look.Mesh.ToString());
		return false;
	}
	const FReferenceSkeleton& Skel = M->GetRefSkeleton();
	for (const FName Bone : { NLBones::Pelvis, NLBones::Spine1, NLBones::Head, NLBones::ThighL, NLBones::CalfL, NLBones::FootL, NLBones::ThighR, NLBones::CalfR, NLBones::FootR,
		NLBones::UpperArmL, NLBones::LowerArmL, NLBones::HandL, NLBones::UpperArmR, NLBones::LowerArmR, NLBones::HandR })
	{
		if (Skel.FindBoneIndex(Bone) != INDEX_NONE) continue;
		UE_LOG(LogTemp, Warning, TEXT("NLCreatureLook: %s has no bone '%s' (needs the Epic mannequin skeleton), keeping the mannequin"), *M->GetName(), *Bone.ToString());
		return false;
	}
	SetSkinnedAssetAndUpdate(M);
	// Yüzü birden yakına gelir: ince dokuları önden yüklensin (yoksa ilk anda bulanık görünür)
	bForceMipStreaming = true;
	EmptyOverrideMaterials();
	// Yüz kameranın dibine kadar gelir: en ayrıntılı model, dokular da saldırıdan önce yüklü olsun
	SetForcedLOD(1);
	bForceMipStreaming = true;
	// Gizli dururken motor dokuları yüklemez, yüz ilk yarım saniye bulanık çıkardı: bellekte tut (model başına ~15 MB)
	for (const FSkeletalMaterial& Mat : M->GetMaterials())
	{
		TArray<UTexture*> Textures;
		if (Mat.MaterialInterface) Mat.MaterialInterface->GetUsedTextures(Textures);
		for (UTexture* T : Textures) if (T) T->SetForceMipLevelsToBeResident(1.e6f);
	}
	bRetarget = true;
	RetargetSource.Reset();
	MouthMax = Look.MouthOpen;
	LookScale = Look.Height / FMath::Max(float(M->GetImportedBounds().BoxExtent.Z) * 2.f, 1.f);
	SetRelativeScale3D(FVector(LookScale));
	UE_LOG(LogTemp, Log, TEXT("NLCreatureLook: %s uses %s, scale %.2f"), *GetNameSafe(GetOwner()), *M->GetName(), LookScale);
	return true;
}

void UNLBodyRigComponent::OpenJaw(UPoseableMeshComponent* Mesh, float Open)
{
	static const FName Jaw(TEXT("jaw"));
	const int32 Index = Mesh ? Mesh->GetBoneIndex(Jaw) : INDEX_NONE;
	if (Index == INDEX_NONE || !Mesh->BoneSpaceTransforms.IsValidIndex(Index)) return;
	const FReferenceSkeleton& Skel = Mesh->GetSkinnedAsset()->GetRefSkeleton();
	const int32 Parent = Skel.GetParentIndex(Index);
	// Duruş pozunda yüz +Y'ye bakar: çene, kulakların hizasındaki X ekseni çevresinde aşağı döner
	const FQuat ParentCS = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skel, Parent).GetRotation();
	const FVector Axis = ParentCS.UnrotateVector(FVector(-1.f, 0.f, 0.f));
	FTransform T = Skel.GetRefBonePose()[Index];
	T.SetRotation(FQuat(Axis, FMath::DegreesToRadians(FMath::Clamp(Open, 0.f, 1.2f) * JawMaxDegrees)) * T.GetRotation());
	Mesh->BoneSpaceTransforms[Index] = T;
	Mesh->MarkRefreshTransformDirty();
}

void UNLBodyRigComponent::UpdateMouth(float DeltaTime)
{
	if (!bRetarget) return;
	if (MouthTime <= 0.f) MouthTime = 1.f + FMath::FRand() * 50.f;   // yaratıklar aynı anda aynı heceyi söylemesin
	MouthTime += DeltaTime;
	// Hece hece açılıp kapanır, ara ara susar
	const float Phrase = FMath::SmoothStep(-0.35f, 0.1f, FMath::PerlinNoise1D(MouthTime * 0.55f));
	const float Syllable = FMath::Clamp(0.45f + 1.1f * FMath::PerlinNoise1D(MouthTime * 4.3f + 17.f), 0.f, 1.f);
	const float Talk = FMath::Clamp(Input.MouthTalk, 0.f, 1.f) * Phrase * Syllable;
	// Çığlıkta çene titrer
	const float Scream = FMath::Clamp(Input.MouthOpen, 0.f, 1.f) * (0.93f + 0.07f * FMath::Sin(MouthTime * 43.f));
	MouthNow = FMath::FInterpTo(MouthNow, FMath::Max(Talk, Scream), DeltaTime, 16.f);
	OpenJaw(this, MouthNow * MouthMax);
}

void UNLBodyRigComponent::CopyPoseRetargeted()
{
	USkinnedAsset* Src = Driver->GetSkinnedAsset();
	if (!Src || !GetSkinnedAsset()) return;
	const FReferenceSkeleton& Skel = GetSkinnedAsset()->GetRefSkeleton();
	if (RetargetSource.Get() != Src)
	{
		RetargetSource = Src;
		NLRefPoseCS(Skel, LookRefCS);
		NLRefPoseCS(Src->GetRefSkeleton(), DriverRefCS);
		DriverBone.SetNum(Skel.GetNum());
		for (int32 i = 0; i < Skel.GetNum(); ++i) DriverBone[i] = Src->GetRefSkeleton().FindBoneIndex(Skel.GetBoneName(i));
	}
	const TArray<FTransform>& Pose = Driver->GetComponentSpaceTransforms();
	const TArray<FTransform>& Local = Skel.GetRefBonePose();
	if (BoneSpaceTransforms.Num() != Skel.GetNum()) return;
	const int32 PelvisIndex = Skel.FindBoneIndex(NLBones::Pelvis);
	TArray<FTransform> CS;
	CS.SetNum(Skel.GetNum());
	for (int32 i = 0; i < Skel.GetNum(); ++i)
	{
		const int32 Parent = Skel.GetParentIndex(i);
		CS[i] = Parent == INDEX_NONE ? Local[i] : Local[i] * CS[Parent];
		const int32 D = DriverBone[i];
		if (!bHoldStandPose && Pose.IsValidIndex(D) && DriverRefCS.IsValidIndex(D))
		{
			// Sürücü kemiği duruş pozundan ne kadar döndüyse model de o kadar döner
			CS[i].SetRotation((Pose[D].GetRotation() * DriverRefCS[D].GetRotation().Inverse() * LookRefCS[i].GetRotation()).GetNormalized());
			if (i == PelvisIndex)
			{
				const float Ratio = LookRefCS[i].GetLocation().Z / FMath::Max(DriverRefCS[D].GetLocation().Z, 1.f);
				CS[i].SetLocation(LookRefCS[i].GetLocation() + (Pose[D].GetLocation() - DriverRefCS[D].GetLocation()) * Ratio);
			}
		}
		BoneSpaceTransforms[i] = Parent == INDEX_NONE ? CS[i] : CS[i].GetRelativeTransform(CS[Parent]);
	}
	MarkRefreshTransformDirty();
}

void UNLBodyRigComponent::SetCanState(bool bShow, float GrabAlpha, const FVector& InCanWorldLocation)
{
	bCanVisible = bShow;
	CanGrabAlpha = FMath::Clamp(GrabAlpha, 0.f, 1.f);
	CanWorldLocation = InCanWorldLocation;
}

bool UNLBodyRigComponent::HasBone(FName Bone) const
{
	return GetBoneIndex(Bone) != INDEX_NONE;
}

FVector UNLBodyRigComponent::BoneWorld(FName Bone)
{
	return GetComponentTransform().TransformPosition(GetBoneTransformByName(Bone, EBoneSpaces::ComponentSpace).GetLocation());
}

FVector UNLBodyRigComponent::ToCS(const FVector& World) const
{
	return GetComponentTransform().InverseTransformPosition(World);
}

void UNLBodyRigComponent::SolveLimb(FName Upper, FName Middle, FName End, const FVector& TargetWorld, const FVector& PoleWorld, float Alpha, const FQuat* KeepEndRotationCS)
{
	if (Alpha <= KINDA_SMALL_NUMBER || !HasBone(Upper) || !HasBone(Middle) || !HasBone(End)) return;

	FTransform A = GetBoneTransformByName(Upper, EBoneSpaces::ComponentSpace);
	FTransform B = GetBoneTransformByName(Middle, EBoneSpaces::ComponentSpace);
	FTransform C = GetBoneTransformByName(End, EBoneSpaces::ComponentSpace);

	const FVector Effector = FMath::Lerp(C.GetLocation(), ToCS(TargetWorld), FMath::Clamp(Alpha, 0.f, 1.f));
	AnimationCore::SolveTwoBoneIK(A, B, C, ToCS(PoleWorld), Effector, false, 1.0, 1.0);

	if (KeepEndRotationCS) C.SetRotation(*KeepEndRotationCS);

	SetBoneTransformByName(Upper, A, EBoneSpaces::ComponentSpace);
	SetBoneTransformByName(Middle, B, EBoneSpaces::ComponentSpace);
	SetBoneTransformByName(End, C, EBoneSpaces::ComponentSpace);
}

void UNLBodyRigComponent::RotateBoneWorldAxis(FName Bone, const FVector& AxisWorld, float Degrees)
{
	if (FMath::IsNearlyZero(Degrees) || !HasBone(Bone)) return;
	FTransform T = GetBoneTransformByName(Bone, EBoneSpaces::ComponentSpace);
	const FVector AxisCS = GetComponentTransform().InverseTransformVectorNoScale(AxisWorld).GetSafeNormal();
	T.SetRotation(FQuat(AxisCS, FMath::DegreesToRadians(Degrees)) * T.GetRotation());
	SetBoneTransformByName(Bone, T, EBoneSpaces::ComponentSpace);
}

void UNLBodyRigComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Driver || !GetSkinnedAsset() || !GetOwner()) return;

	using namespace NLBones;

	// 1) Yürüme/durma animasyonunu kopyala
	if (bRetarget) CopyPoseRetargeted();
	else CopyPoseFromSkeletalComponent(Driver);

	const FVector Up = FVector::UpVector;
	const FRotator YawRot(0.f, GetOwner()->GetActorRotation().Yaw, 0.f);
	const FVector Fwd = YawRot.Vector();
	const FVector Right = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);

	const float Sit = FMath::Clamp(Input.SitAlpha, 0.f, 1.f);
	const float Crouch = FMath::Clamp(Input.CrouchAlpha, 0.f, 1.f);
	const float Work = FMath::Clamp(Input.WorkAlpha, 0.f, 1.f);
	const float Aim = FMath::Clamp(Input.FlashlightAim, 0.f, 1.f);

	const FVector SitFwd = Input.SitForward.GetSafeNormal2D().IsNearlyZero() ? Fwd : Input.SitForward.GetSafeNormal2D();
	const FVector SitRight = FVector::CrossProduct(Up, SitFwd);

	// 2) Kalça + bacaklar (oturma / eğilme). Ayaklar yerinde kalır ya da sandalyenin önüne gider.
	const float Heavy = FMath::Clamp(Input.HeavyAlpha, 0.f, 1.f);
	const float HeavyA = 2.f * PI * Input.HeavyPhase;
	// Yakalanan hareket gövdeyi döndürebilir (ışıktan arkasını döner): dizler ve yığılma aktörün değil, gövdenin baktığı yöne olur
	FVector BodyFwd = Fwd, BodyRight = Right;
	if (Heavy > KINDA_SMALL_NUMBER && Input.bAnimatedArms)
	{
		const FVector Hips = (BoneWorld(ThighR) - BoneWorld(ThighL)).GetSafeNormal2D();
		if (!Hips.IsNearlyZero())
		{
			BodyRight = Hips;
			BodyFwd = FVector::CrossProduct(Hips, Up);
		}
	}
	if (Sit > KINDA_SMALL_NUMBER || Crouch > KINDA_SMALL_NUMBER || Heavy > KINDA_SMALL_NUMBER)
	{
		const FVector FootL0 = BoneWorld(FootL);
		const FVector FootR0 = BoneWorld(FootR);
		const FQuat FootLRot = GetBoneTransformByName(FootL, EBoneSpaces::ComponentSpace).GetRotation();
		const FQuat FootRRot = GetBoneTransformByName(FootR, EBoneSpaces::ComponentSpace).GetRotation();

		const FVector Pelvis0 = BoneWorld(Pelvis);
		// Hantal çökme az olmalı: adım en açıkken kalça zaten en alçakta, fazlası arka dizi yere yatırır
		FVector PelvisTarget = Pelvis0 - Up * (Input.CrouchDepth * Crouch) - Fwd * (8.f * Crouch)
			- Up * (Heavy * (5.f + 1.f * FMath::Cos(2.f * HeavyA))) - BodyRight * (Heavy * 5.f * FMath::Sin(HeavyA + 0.5f));
		PelvisTarget = FMath::Lerp(PelvisTarget, Input.SitPelvis, Sit);

		FTransform PT = GetBoneTransformByName(Pelvis, EBoneSpaces::ComponentSpace);
		PT.SetLocation(ToCS(PelvisTarget));
		SetBoneTransformByName(Pelvis, PT, EBoneSpaces::ComponentSpace);

		const float FootLift = 9.f;
		FVector SitFootL = Input.SitPelvis + SitFwd * 44.f - SitRight * 14.f;
		FVector SitFootR = Input.SitPelvis + SitFwd * 44.f + SitRight * 14.f;
		SitFootL.Z = SitFootR.Z = Input.SitFloorZ + FootLift;

		const FVector TargetL = FMath::Lerp(FootL0, SitFootL, Sit);
		const FVector TargetR = FMath::Lerp(FootR0, SitFootR, Sit);
		const FVector KneeDir = FMath::Lerp(BodyFwd, SitFwd, Sit);

		SolveLimb(ThighL, CalfL, FootL, TargetL, (PelvisTarget + TargetL) * 0.5f + KneeDir * 100.f - BodyRight * Input.KneeOut + Up * 20.f, 1.f, &FootLRot);
		SolveLimb(ThighR, CalfR, FootR, TargetR, (PelvisTarget + TargetR) * 0.5f + KneeDir * 100.f + BodyRight * Input.KneeOut + Up * 20.f, 1.f, &FootRRot);
	}

	// Gövde öne eğilir (oturunca monitöre, eğilince yere, kalkarken masaya yaslanarak)
	RotateBoneWorldAxis(Spine1, Right, 8.f * Sit + Input.CrouchLean * Crouch + Input.ExtraLean);
	if (Heavy > KINDA_SMALL_NUMBER)
	{
		RotateBoneWorldAxis(Spine1, BodyRight, Heavy * (13.f + 6.f * FMath::Cos(2.f * HeavyA - 0.7f)));
		RotateBoneWorldAxis(Spine1, BodyFwd, Heavy * -9.f * FMath::Sin(HeavyA + 0.2f));
		RotateBoneWorldAxis(Spine3, Up, Heavy * 7.f * FMath::Sin(HeavyA));
		// Kafa boynun üstünde ağır bir yük gibi, gecikerek sallanır
		RotateBoneWorldAxis(Head, BodyFwd, Heavy * (8.f + 11.f * FMath::Sin(HeavyA - 0.9f)));
	}

	if (Input.bPinHead && HasBone(Head))
	{
		FTransform PT = GetBoneTransformByName(Pelvis, EBoneSpaces::ComponentSpace);
		PT.AddToTranslation(ToCS(Input.PinHeadTarget) - GetBoneTransformByName(Head, EBoneSpaces::ComponentSpace).GetLocation());
		SetBoneTransformByName(Pelvis, PT, EBoneSpaces::ComponentSpace);
	}

	// 3) Kollar
	const FVector ViewLoc = Input.View.GetLocation();
	const FQuat ViewQ = Input.View.GetRotation();
	const FVector ViewFwd = ViewQ.GetForwardVector();
	const FVector ViewRight = ViewQ.GetRightVector();
	const FVector ViewUp = ViewQ.GetUpVector();

	const FVector DeskBase = Input.SitPelvis + SitFwd * 56.f + FVector(0.f, 0.f, Input.SitFloorZ + Input.SitDeskHeight - Input.SitPelvis.Z);
	const float Desk = FMath::Max(Sit, FMath::Clamp(Input.DeskHandsAlpha, 0.f, 1.f));
	const float ReachR = FMath::Clamp(Input.ReachAlphaR, 0.f, 1.f);
	const float ReachL = FMath::Clamp(Input.ReachAlphaL, 0.f, 1.f);
	const float Pour = FMath::Clamp(Input.CanOverrideAlpha, 0.f, 1.f);

	// Benzin dökerken: sol el bidonun kulpunda, sağ el altından destekler
	const FVector PourHandle = Input.CanOverride.GetLocation();
	const FVector PourBottom = Input.CanOverride.TransformPosition(FVector(0.f, 0.f, -30.f));

	// Sabit referans: kapsül merkezi (yürüme animasyonuyla sallanmaz). Eğilince eller de iner.
	const FVector Base = GetOwner()->GetActorLocation() - Up * (Input.CrouchDepth * Crouch);
	// Boştaki eller yanda durur; yürüme salınımı büyük oranda bastırılır
	const float IdleHold = FMath::Clamp(Input.IdleArmHold, 0.f, 1.f);
	const FVector IdleR = Base + Fwd * 6.f + Right * 22.f - Up * 8.f;
	const FVector IdleL = Base + Fwd * 6.f - Right * 22.f - Up * 8.f;

	// Sağ el: fener. Kapalıyken göğsün altında önde (ışık aşağı-ileri), açıkken bakılan yöne kalkar.
	{
		const float A = Input.bHoldFlashlight ? 1.f : FMath::Max(IdleHold, FMath::Max3(Desk, Work, FMath::Max(ReachR, Pour)));
		if (A > KINDA_SMALL_NUMBER)
		{
			const FVector Lowered = Base + Fwd * 38.f + Right * 17.f + Up * 33.f;
			const FVector Aimed = ViewLoc + ViewFwd * 50.f + ViewRight * 16.f - ViewUp * 17.f;
			FVector T = Input.bHoldFlashlight ? FMath::Lerp(Lowered, Aimed, Aim) : FMath::Lerp(BoneWorld(HandR), IdleR, IdleHold);
			T = FMath::Lerp(T, DeskBase + SitRight * 17.f + SitFwd * (8.f * Aim * Sit), Desk);
			T = FMath::Lerp(T, ViewLoc + ViewFwd * 48.f + ViewRight * 13.f - ViewUp * 40.f, Work);
			T = FMath::Lerp(T, Input.ReachTargetR, ReachR);
			T = FMath::Lerp(T, PourBottom + Right * 6.f, Pour);

			const FVector Shoulder = BoneWorld(UpperArmR);
			const FVector PoleR = FMath::Lerp(Shoulder - Up * 60.f + Right * 40.f - Fwd * 25.f, Shoulder + Right * 80.f + Up * 10.f, FMath::Clamp(Input.ElbowsOut, 0.f, 1.f));
			SolveLimb(UpperArmR, LowerArmR, HandR, T, PoleR, Input.bAnimatedArms && !Input.bHoldFlashlight ? FMath::SmoothStep(0.f, 0.3f, A) : A);
			if (Input.bHoldFlashlight)
			{
				const FVector AimDir = HeldFlashlightRotation().GetForwardVector();
				StraightenWrist(LowerArmR, HandR, A, &AimDir);
			}
			else
			{
				StraightenWrist(LowerArmR, HandR, A);
			}
		}
	}

	// Sol el: masaya, işe, uzanılan noktaya ya da bidonun kulpuna
	{
		const float A = Input.bAnimatedArms ? FMath::Max3(IdleHold, FMath::Max(Desk, Work), FMath::Max(ReachL, Pour)) : 1.f;
		if (A > KINDA_SMALL_NUMBER)
		{
			FVector T = FMath::Lerp(BoneWorld(HandL), IdleL, IdleHold);
			T = FMath::Lerp(T, DeskBase - SitRight * 17.f, Desk);
			T = FMath::Lerp(T, ViewLoc + ViewFwd * 48.f - ViewRight * 13.f - ViewUp * 40.f, Work);
			T = FMath::Lerp(T, Input.ReachTargetL + Up * 4.f, ReachL);
			T = FMath::Lerp(T, PourHandle + Up * 3.f, Pour);

			const FVector Shoulder = BoneWorld(UpperArmL);
			const FVector PoleL = FMath::Lerp(Shoulder - Up * 60.f - Right * 40.f - Fwd * 25.f, Shoulder - Right * 80.f + Up * 10.f, FMath::Clamp(Input.ElbowsOut, 0.f, 1.f));
			SolveLimb(UpperArmL, LowerArmL, HandL, T, PoleL, Input.bAnimatedArms ? FMath::SmoothStep(0.f, 0.3f, A) : 1.f);
			StraightenWrist(LowerArmL, HandL, FMath::Max(FMath::Max(IdleHold, Desk), FMath::Max3(Work, ReachL, Pour)));
		}
	}

	if (Input.ClearFaceAlpha > KINDA_SMALL_NUMBER && HasBone(Head))
	{
		KeepArmOffFace(UpperArmL, LowerArmL, HandL, -Right);
		KeepArmOffFace(UpperArmR, LowerArmR, HandR, Right);
	}

	// Yüzü hedefe çevir (saldırıda oyuncuya bakar; animasyon öne eğilse bile)
	if (Input.FaceAlpha > KINDA_SMALL_NUMBER && HasBone(Head))
	{
		TArray<FTransform> RefCS;
		NLRefPoseCS(GetSkinnedAsset()->GetRefSkeleton(), RefCS);
		FTransform H = GetBoneTransformByName(Head, EBoneSpaces::ComponentSpace);
		const FVector Want = (ToCS(Input.FaceTarget) - H.GetLocation()).GetSafeNormal();
		if (!Want.IsNearlyZero())
		{
			// Manken duruş pozunda +Y'ye bakar, Z yukarı
			const FQuat Desired = FRotationMatrix::MakeFromYZ(Want, FVector::UpVector).ToQuat() * RefCS[GetBoneIndex(Head)].GetRotation();
			H.SetRotation(FQuat::Slerp(H.GetRotation(), Desired, FMath::Clamp(Input.FaceAlpha, 0.f, 1.f)).GetNormalized());
			SetBoneTransformByName(Head, H, EBoneSpaces::ComponentSpace);
		}
	}

	UpdateMouth(DeltaTime);

	// 4) Kafa gizli (kamera kafanın içinde kalmasın)
	if (bHideHead && HasBone(Head))
	{
		SetBoneScaleByName(Head, FVector(0.001f), EBoneSpaces::ComponentSpace);
	}

	RefreshBoneTransforms();
	PlaceHeldProps();

	// 5) Göz: kafa kemiğinin biraz önü/üstü. Aşağı bakınca boyun öne eğilmiş gibi göz öne kayar.
	if (HasBone(Head))
	{
		const float Pitch = FRotator::NormalizeAxis(Input.View.Rotator().Pitch);
		const float LookDown = FMath::Clamp(-FMath::Sin(FMath::DegreesToRadians(Pitch)), 0.f, 1.f);
		const FVector EyeWorld = BoneWorld(Head) + Fwd * (EyeForward + EyeForwardWhenLookingDown * LookDown) + Up * EyeUp;
		EyeActorSpace = GetOwner()->GetActorTransform().InverseTransformPosition(EyeWorld);
		bEyeValid = true;
	}
}

void UNLBodyRigComponent::KeepArmOffFace(FName Upper, FName Middle, FName End, const FVector& SideWorld)
{
	if (!HasBone(Upper) || !HasBone(Middle) || !HasBone(End)) return;
	const float Scale = GetComponentScale().Z;
	const FVector Eye = Input.ClearFaceFrom;
	const FVector Face = BoneWorld(NLBones::Head) + FVector(0.f, 0.f, 9.f * Scale);
	const float FaceDist = FVector::Dist(Eye, Face);
	if (FaceDist < 1.f) return;
	const FVector Look = (Face - Eye) / FaceDist;

	for (int32 Pass = 0; Pass < 4; ++Pass)
	{
		const FVector Elbow = BoneWorld(Middle), Hand = BoneWorld(End);
		const FVector Tip = Hand + (Hand - Elbow).GetSafeNormal() * 14.f * Scale;
		// Kolun en çok kapattığı yer: gözden yüze giden koninin dışına ne kadar itilmeli
		float Push = 0.f;
		for (int32 i = 0; i <= 6; ++i)
		{
			const FVector P = i < 4 ? FMath::Lerp(Elbow, Hand, i / 4.f) : FMath::Lerp(Hand, Tip, (i - 4) / 2.f);
			const FVector D = P - Eye;
			const float Along = FVector::DotProduct(D, Look);
			const float InFront = FMath::SmoothStep(-4.f, 8.f, Along) * (1.f - FMath::SmoothStep(FaceDist - 2.f, FaceDist + 12.f, Along));
			if (InFront <= 0.f) continue;
			const FVector Off = D - Look * Along;
			const float Cone = 13.f * Scale * FMath::Clamp(Along / FaceDist, 0.15f, 1.f) + 6.f * Scale;
			const float High = 1.f - FMath::SmoothStep(Cone, Cone * 1.5f, FMath::Abs(float(Off.Z)));
			Push = FMath::Max(Push, (Cone - float(FVector::DotProduct(Off, SideWorld))) * InFront * High);
		}
		if (Push < 0.5f) return;
		const FVector Shoulder = BoneWorld(Upper);
		SolveLimb(Upper, Middle, End, Hand + SideWorld * (Push * Input.ClearFaceAlpha), Shoulder + SideWorld * 80.f - FVector(0.f, 0.f, 20.f), 1.f);
		if (Input.ClearFaceAlpha < 0.99f) return;
	}
}

void UNLBodyRigComponent::PlaceHeldProps()
{
	using namespace NLBones;
	const FRotator YawRot(0.f, GetOwner()->GetActorRotation().Yaw, 0.f);
	if (FlashlightPivot)
	{
		FlashlightPivot->SetVisibility(Input.bHoldFlashlight || Input.bFlashlightRest, true);
		if (!Input.bHoldFlashlight && Input.bFlashlightRest)
		{
			// Şarj istasyonunda yatıyor
			FlashlightPivot->SetWorldTransform(Input.FlashlightRest);
		}
		else if (Input.bHoldFlashlight)
		{
			const FQuat R = HeldFlashlightRotation();
			const FVector Hand = GetSocketLocation(HandR);
			FlashlightPivot->SetWorldLocationAndRotation(Hand + R.RotateVector(FVector(2.f, 0.f, -2.f)), R);
		}
	}

	if (CanPivot)
	{
		CanPivot->SetVisibility(bCanVisible, true);
		if (bCanVisible)
		{
			// Bidon gövdeden biraz dışarıda sallanır (bacağa girmesin)
			const FVector Outward = -FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);
			const FVector HandLoc = GetSocketLocation(NLBones::HandL) - FVector(0.f, 0.f, 3.f) + Outward * 7.f;
			const FVector Carried = FMath::Lerp(CanWorldLocation, HandLoc, CanGrabAlpha);
			// Benzin dökerken bidon kaldırılıp eğilir
			const float Pour = FMath::Clamp(Input.CanOverrideAlpha, 0.f, 1.f);
			const FQuat Rot = FQuat::Slerp(YawRot.Quaternion(), Input.CanOverride.GetRotation(), Pour);
			CanPivot->SetWorldLocationAndRotation(FMath::Lerp(Carried, Input.CanOverride.GetLocation(), Pour), Rot);
		}
	}
}

FQuat UNLBodyRigComponent::HeldFlashlightRotation() const
{
	const float Yaw = GetOwner() ? GetOwner()->GetActorRotation().Yaw : 0.f;
	const float Aim = FMath::Clamp(Input.FlashlightAim, 0.f, 1.f);
	const float Sit = FMath::Clamp(Input.SitAlpha, 0.f, 1.f);
	const FQuat Lowered = FRotator(-35.f, Yaw, 0.f).Quaternion();
	const FQuat Aimed = Input.View.GetRotation();
	const FQuat OnDesk = FRotator(-6.f, Yaw, 0.f).Quaternion();
	FQuat R = FQuat::Slerp(Lowered, Aimed, Aim);
	return FQuat::Slerp(R, OnDesk, Sit * (1.f - Aim));
}

void UNLBodyRigComponent::StraightenWrist(FName Middle, FName End, float Alpha, const FVector* AimWorld, float MaxBendDeg)
{
	Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
	if (Alpha <= KINDA_SMALL_NUMBER || !GetSkinnedAsset()) return;
	const int32 MidIdx = GetBoneIndex(Middle);
	const int32 EndIdx = GetBoneIndex(End);
	if (MidIdx == INDEX_NONE || EndIdx == INDEX_NONE) return;
	const FReferenceSkeleton& Ref = GetSkinnedAsset()->GetRefSkeleton();
	if (Ref.GetParentIndex(EndIdx) != MidIdx) return;

	const FTransform B = GetBoneTransformByName(Middle, EBoneSpaces::ComponentSpace);
	FTransform C = GetBoneTransformByName(End, EBoneSpaces::ComponentSpace);

	// Referans pozdaki (düz) bilek açısı, IK sonrası ön kolun üstüne
	FQuat Straight = B.GetRotation() * Ref.GetRefBonePose()[EndIdx].GetRotation();
	Straight.Normalize();

	if (AimWorld)
	{
		const FVector Forearm = (C.GetLocation() - B.GetLocation()).GetSafeNormal();
		const FVector AimCS = GetComponentTransform().InverseTransformVectorNoScale(*AimWorld).GetSafeNormal();
		if (!Forearm.IsNearlyZero() && !AimCS.IsNearlyZero())
		{
			FQuat Bend = FQuat::FindBetweenNormals(Forearm, AimCS);
			FVector Axis; float Angle;
			Bend.ToAxisAndAngle(Axis, Angle);
			Angle = FMath::Min(Angle, FMath::DegreesToRadians(MaxBendDeg));
			Straight = FQuat(Axis, Angle) * Straight;
		}
	}

	C.SetRotation(FQuat::Slerp(C.GetRotation(), Straight, Alpha).GetNormalized());
	SetBoneTransformByName(End, C, EBoneSpaces::ComponentSpace);
}

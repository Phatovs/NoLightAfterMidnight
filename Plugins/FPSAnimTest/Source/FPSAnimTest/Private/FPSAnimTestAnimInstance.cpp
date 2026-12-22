#include "FPSAnimTestAnimInstance.h"
#include "FPSAnimTestData.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimNodeBase.h"
#include "GameFramework/Pawn.h"
#include "Components/SkeletalMeshComponent.h"
#include "TwoBoneIK.h"
#include "UObject/ConstructorHelpers.h"

static UAnimSequence* LoadSeq(const TCHAR* Path)
{
	ConstructorHelpers::FObjectFinder<UAnimSequence> F(Path);
	return F.Object;
}

UFPSAnimTestAnimInstance::UFPSAnimTestAnimInstance()
{
	IdleAnim = LoadSeq(TEXT("/Game/Animations/Player/Sequences/AN_Standing_Breathing_Idle.AN_Standing_Breathing_Idle"));
	WalkFwd = LoadSeq(TEXT("/Game/Animations/Player/Sequences/AN_Walking.AN_Walking"));
	WalkBwd = LoadSeq(TEXT("/Game/Animations/Player/Sequences/AN_Walking_Bwd.AN_Walking_Bwd"));
	WalkLeft = LoadSeq(TEXT("/Game/Animations/Player/Sequences/AN_Walking_Left.AN_Walking_Left"));
	WalkRight = LoadSeq(TEXT("/Game/Animations/Player/Sequences/AN_Walking_Right.AN_Walking_Right"));
	RunFwd = LoadSeq(TEXT("/Game/Animations/Player/Sequences/AN_Run.AN_Run"));
	FlashIdle = LoadSeq(TEXT("/Game/Animations/Player/Sequences/AN_Flashlight_Hold_Idle.AN_Flashlight_Hold_Idle"));
	FlashWalkFwd = LoadSeq(TEXT("/Game/Animations/Player/Sequences/AN_Flashlight_Walk.AN_Flashlight_Walk"));
	FlashRunFwd = LoadSeq(TEXT("/Game/Animations/Player/Sequences/AN_Flashlight_Run.AN_Flashlight_Run"));
	CarryIdle = LoadSeq(TEXT("/Game/Animations/Player/Sequences/AN_Fuel_Carry_Idle.AN_Fuel_Carry_Idle"));
	CarryWalkFwd = LoadSeq(TEXT("/Game/Animations/Player/Sequences/AN_Fuel_Carry_Walk.AN_Fuel_Carry_Walk"));
}

void UFPSAnimTestAnimInstance::PlayLayer(int32 Stack, UAnimSequence* Seq, bool bLoop, float BlendTime, EFPSAnimMask Mask, float PlayRate, bool bLocoArm)
{
	if (!Seq) return;
	const float Speed01 = BlendTime > KINDA_SMALL_NUMBER ? 1.f / BlendTime : 1000.f;
	for (FFPSAnimLayer& L : Layers)
	{
		if (L.Stack == Stack) { L.TargetWeight = 0.f; L.BlendSpeed = Speed01; L.bLoop = L.bLoop; }
	}
	FFPSAnimLayer N;
	N.Seq = Seq; N.Time = 0.f; N.PlayRate = PlayRate; N.bLoop = bLoop; N.Weight = BlendTime > KINDA_SMALL_NUMBER ? 0.f : 1.f;
	N.TargetWeight = 1.f; N.BlendSpeed = Speed01; N.Mask = Mask; N.Stack = Stack; N.bLocoArm = bLocoArm;
	Layers.Add(N);
}

void UFPSAnimTestAnimInstance::StopStack(int32 Stack, float BlendTime)
{
	const float Speed01 = BlendTime > KINDA_SMALL_NUMBER ? 1.f / BlendTime : 1000.f;
	for (FFPSAnimLayer& L : Layers)
	{
		if (L.Stack == Stack) { L.TargetWeight = 0.f; L.BlendSpeed = Speed01; }
	}
}

const FFPSAnimLayer* UFPSAnimTestAnimInstance::GetTop(int32 Stack) const
{
	for (int32 i = Layers.Num() - 1; i >= 0; --i)
	{
		if (Layers[i].Stack == Stack)
		{
			return Layers[i].TargetWeight > 0.f ? &Layers[i] : nullptr;
		}
	}
	return nullptr;
}

bool UFPSAnimTestAnimInstance::IsTopFinished(int32 Stack) const
{
	const FFPSAnimLayer* T = GetTop(Stack);
	return T && !T->bLoop && T->Seq && T->Time >= T->Seq->GetPlayLength() - KINDA_SMALL_NUMBER;
}

void UFPSAnimTestAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const APawn* Pawn = TryGetPawnOwner();
	FVector LocalVel = bUseExternalVelocity ? ExternalLocalVelocity : FVector::ZeroVector;
	if (Pawn && !bUseExternalVelocity)
	{
		LocalVel = Pawn->GetActorTransform().InverseTransformVectorNoScale(Pawn->GetVelocity());
	}
	LocalVel.Z = 0.f;
	Speed = LocalVel.Size();
	// directional fractions (actor space: X forward, Y right)
	const float MoveW = FMath::Clamp(Speed / 50.f, 0.f, 1.f);
	float F = 0, B = 0, R = 0, Lw = 0;
	if (Speed > 1.f)
	{
		const FVector D = LocalVel / Speed;
		F = FMath::Max(0.f, (float)D.X); B = FMath::Max(0.f, (float)-D.X);
		R = FMath::Max(0.f, (float)D.Y); Lw = FMath::Max(0.f, (float)-D.Y);
		const float S = F + B + R + Lw;
		F /= S; B /= S; R /= S; Lw /= S;
	}
	const float RunT = RunFwd ? FMath::Clamp((Speed - RunBlendStart) / FMath::Max(1.f, RunBlendEnd - RunBlendStart), 0.f, 1.f) : 0.f;
	auto Smooth = [DeltaSeconds](float& V, float T, float Rate) { V = FMath::FInterpTo(V, T, DeltaSeconds, Rate); };
	Smooth(WIdle, 1.f - MoveW, 10.f); Smooth(WFwd, F * MoveW * (1.f - RunT), 10.f); Smooth(WRun, F * MoveW * RunT, 10.f);
	Smooth(WBwd, B * MoveW, 10.f); Smooth(WRight, R * MoveW, 10.f); Smooth(WLeft, Lw * MoveW, 10.f);
	FlashW = FMath::FInterpConstantTo(FlashW, (bFlashlightLoco && FlashIdle) ? 1.f : 0.f, DeltaSeconds, 4.f);
	CarryW = FMath::FInterpConstantTo(CarryW, (bCarryLoco && CarryIdle) ? 1.f : 0.f, DeltaSeconds, 4.f);
	const float Plain = FMath::Max(0.f, 1.f - FlashW - CarryW);

	// entries: (clip, weight, authored speed) -> one shared phase whose rate keeps the planted foot still
	LocoEntries.Reset();
	float RateNum = 0.f, RateDen = 0.f;
	auto Add = [&](const UAnimSequence* S, float W, float Auth, int32 Cycles)
	{
		if (!S || W <= 0.001f) return;
		Cycles = FMath::Max(1, Cycles);
		LocoEntries.Add({ S, W, false, Cycles });
		// gait cycles per second at this speed
		RateNum += W * (Speed / FMath::Max(1.f, Auth)) * Cycles / FMath::Max(0.05f, S->GetPlayLength());
		RateDen += W;
	};
	Add(WalkFwd, WFwd * Plain, WalkAuthoredSpeed, WalkCycles);
	Add(FlashWalkFwd ? FlashWalkFwd.Get() : WalkFwd.Get(), WFwd * FlashW, WalkAuthoredSpeed, WalkCycles);
	Add(CarryWalkFwd ? CarryWalkFwd.Get() : WalkFwd.Get(), WFwd * CarryW, CarryWalkFwd ? CarryWalkAuthoredSpeed : WalkAuthoredSpeed, CarryWalkFwd ? CarryCycles : WalkCycles);
	Add(RunFwd, WRun * (1.f - FlashW), RunAuthoredSpeed, RunCycles);
	Add(FlashRunFwd ? FlashRunFwd.Get() : RunFwd.Get(), WRun * FlashW, RunAuthoredSpeed, RunCycles);
	Add(WalkBwd, WBwd, BackAuthoredSpeed, BackCycles);
	Add(WalkLeft, WLeft, SideAuthoredSpeed, SideCycles);
	Add(WalkRight, WRight, SideAuthoredSpeed, SideCycles);
	if (RateDen > KINDA_SMALL_NUMBER)
	{
		Phase += DeltaSeconds * RateNum / RateDen;
		while (Phase >= 1.f) { Phase -= 1.f; ++CycleCount; }
	}
	if (IdleAnim) LocoEntries.Add({ IdleAnim, WIdle * Plain, true, 1 });
	if (FlashIdle) LocoEntries.Add({ FlashIdle, WIdle * FlashW, true, 1 });
	if (CarryIdle) LocoEntries.Add({ CarryIdle, WIdle * CarryW, true, 1 });
	// the hold / carry arm layer is only needed where the active cycle does not contain the arm (back, strafes)
	LocoArmScale = FMath::Clamp(WBwd + WLeft + WRight + (1.f - FlashW - CarryW), 0.f, 1.f);
	IdleTime = FMath::Fmod(IdleTime + DeltaSeconds, 480.f);
	SpineAimW = FMath::FInterpConstantTo(SpineAimW, SpineAimTarget, DeltaSeconds, 3.f);
	FlashAimW = FMath::FInterpConstantTo(FlashAimW, FlashAimTarget, DeltaSeconds, 3.f);
	FlashRaiseW = FMath::FInterpTo(FlashRaiseW, FlashRaiseTarget, DeltaSeconds, 7.f);
	HeadLookW = FMath::FInterpConstantTo(HeadLookW, HeadLookTarget, DeltaSeconds, HeadLookTarget > HeadLookW ? HeadLookSpeed : 2.5f);   // 4 s / 3 s / 2 s / 3.2 s idles share one clock

	// advance layers
	for (FFPSAnimLayer& L : Layers)
	{
		if (!L.Seq) continue;
		const float Len = L.Seq->GetPlayLength();
		L.Time += DeltaSeconds * L.PlayRate;
		L.Time = L.bLoop ? FMath::Fmod(L.Time, Len) : FMath::Min(L.Time, Len);
		L.Weight = FMath::FInterpConstantTo(L.Weight, L.TargetWeight, DeltaSeconds, L.BlendSpeed);
	}
	// remove faded layers and layers fully covered by a newer layer on the same stack+mask
	for (int32 i = Layers.Num() - 1; i >= 0; --i)
	{
		if (Layers[i].TargetWeight <= 0.f && Layers[i].Weight <= 0.f)
		{
			Layers.RemoveAt(i);
		}
	}
	for (int32 i = Layers.Num() - 1; i >= 0; --i)
	{
		if (Layers[i].Weight >= 1.f)
		{
			for (int32 j = i - 1; j >= 0; --j)
			{
				if (Layers[j].Stack == Layers[i].Stack && Layers[j].Mask == Layers[i].Mask)
				{
					Layers.RemoveAt(j); --i;
				}
			}
		}
	}
}

// ----------------------------------------------------------------------------------- proxy
void FFPSAnimTestProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UFPSAnimTestAnimInstance* I = CastChecked<UFPSAnimTestAnimInstance>(InAnimInstance);
	Loco.Reset();
	auto AddLoco = [this](const UAnimSequence* S, float T, float W)
	{
		if (S && W > 0.001f) { FFPSAnimEvalLayer E; E.Seq = S; E.Time = T; E.Weight = W; E.bLoop = true; Loco.Add(E); }
	};
	for (const UFPSAnimTestAnimInstance::FLocoEntry& E : I->LocoEntries)
	{
		const float Len = E.Seq->GetPlayLength();
		const float CycleT = ((float)(I->CycleCount % E.Cycles) + I->Phase) / (float)E.Cycles;
		AddLoco(E.Seq, E.bIdle ? FMath::Fmod(I->IdleTime, Len) : CycleT * Len, E.Weight);
	}
	SpinePitch = -FMath::Clamp(I->ViewPitch, -80.f, 80.f) * I->SpineAimW;
	FlashAim = I->FlashAimW;
	FlashInHand = I->FlashInHand;
	if (const USkeletalMeshComponent* SK = I->GetSkelMeshComponent())
	{
		FlashTargetCS = SK->GetComponentTransform().InverseTransformPosition(I->FlashAimPointWS);
		CameraCS = I->CameraWS.GetRelativeTransform(SK->GetComponentTransform());
	}
	FlashRaise = I->FlashRaiseW;
	HeadLook = I->HeadLookW;
	if (const USkeletalMeshComponent* SK2 = I->GetSkelMeshComponent()) HeadLookCS = SK2->GetComponentTransform().InverseTransformPosition(I->HeadLookTargetWS);
	Layers.Reset();
	// hold stack first, then the full-body action stack
	for (int32 Stack = 0; Stack < 2; ++Stack)
	{
		for (const FFPSAnimLayer& L : I->Layers)
		{
			if (L.Stack == Stack && L.Seq && L.Weight > 0.001f)
			{
				FFPSAnimEvalLayer E; E.Seq = L.Seq; E.Time = L.Time; E.Weight = L.Weight * (L.bLocoArm ? I->LocoArmScale : 1.f); E.bLoop = L.bLoop; E.Mask = L.Mask;
				if (E.Weight <= 0.001f) continue;
				Layers.Add(E);
			}
		}
	}
}

void FFPSAnimTestProxy::EnsureMasks(const FBoneContainer& Bones)
{
	const int32 Num = Bones.GetCompactPoseNumBones();
	if (Num == MaskBoneCount) return;
	MaskBoneCount = Num;
	MaskUpper.Init(0.f, Num);
	MaskRightArm.Init(0.f, Num);
	const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
	for (int32 c = 0; c < Num; ++c)
	{
		const int32 MeshIdx = Bones.MakeMeshPoseIndex(FCompactPoseBoneIndex(c)).GetInt();
		if (MeshIdx == INDEX_NONE) continue;
		const FName Own = Ref.GetBoneName(MeshIdx);
		// upper body: gradual on the spine, full above
		float Up = 0.f; bool bRight = false;
		for (int32 b = MeshIdx; b != INDEX_NONE; b = Ref.GetParentIndex(b))
		{
			const FName N = Ref.GetBoneName(b);
			if (N == TEXT("clavicle_r")) bRight = true;
			if (N == TEXT("spine_03") || N == TEXT("spine_04") || N == TEXT("spine_05")) { Up = 1.f; break; }
		}
		if (Own == TEXT("spine_01")) Up = 0.35f;
		if (Own == TEXT("spine_02")) Up = 0.7f;
		if (Own == TEXT("spine_03")) Up = 1.f;
		if (Own.ToString().StartsWith(TEXT("ik_hand"))) { Up = 1.f; bRight = true; }
		MaskUpper[c] = Up;
		MaskRightArm[c] = bRight ? 1.f : 0.f;
	}
}

static void BlendInto(FCompactPose& Dst, const FCompactPose& Src, float Alpha, const TArray<float>* Mask)
{
	for (const FCompactPoseBoneIndex I : Dst.ForEachBoneIndex())
	{
		const float A = Alpha * (Mask ? (*Mask)[I.GetInt()] : 1.f);
		if (A <= 0.f) continue;
		FTransform& D = Dst[I];
		const FTransform& S = Src[I];
		if (A >= 1.f) { D = S; continue; }
		const FQuat Q = FQuat::Slerp(D.GetRotation(), S.GetRotation(), A).GetNormalized();
		D.SetTranslation(FMath::Lerp(D.GetTranslation(), S.GetTranslation(), A));
		D.SetRotation(Q);
		D.SetScale3D(FMath::Lerp(D.GetScale3D(), S.GetScale3D(), A));
	}
}

static void SampleInto(const UAnimSequence* Seq, float Time, bool bLoop, FPoseContext& Out)
{
	FAnimationPoseData PD(Out);
	Seq->GetAnimationPose(PD, FAnimExtractContext((double)Time, false, FDeltaTimeRecord(), bLoop));
	// root lock: the test character is driven by the capsule, never by animation root motion
	const FCompactPoseBoneIndex Root(0);
	Out.Pose[Root] = Out.Pose.GetRefPose(Root);
}

bool FFPSAnimTestProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	EnsureMasks(Output.Pose.GetBoneContainer());
	FPoseContext Tmp(Output);
	float WSum = 0.f;
	for (const FFPSAnimEvalLayer& L : Loco)
	{
		SampleInto(L.Seq, L.Time, true, Tmp);
		if (WSum <= 0.f) { Output.Pose.CopyBonesFrom(Tmp.Pose); }
		else { BlendInto(Output.Pose, Tmp.Pose, L.Weight / (WSum + L.Weight), nullptr); }
		WSum += L.Weight;
	}
	for (const FFPSAnimEvalLayer& L : Layers)
	{
		SampleInto(L.Seq, L.Time, L.bLoop, Tmp);
		const TArray<float>* M = L.Mask == EFPSAnimMask::UpperBody ? &MaskUpper : (L.Mask == EFPSAnimMask::RightArm ? &MaskRightArm : nullptr);
		BlendInto(Output.Pose, Tmp.Pose, FMath::Min(1.f, L.Weight), M);
	}
	ApplyAim(Output.Pose);
	return true;
}

// ----------------------------------------------------------------------------------- procedural aim
FCompactPoseBoneIndex FFPSAnimTestProxy::Find(const FBoneContainer& Bones, const TCHAR* Name) const
{
	const int32 MeshIdx = Bones.GetReferenceSkeleton().FindBoneIndex(FName(Name));
	if (MeshIdx == INDEX_NONE) return FCompactPoseBoneIndex(INDEX_NONE);
	return Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIdx));
}

static FTransform ComponentSpace(const FCompactPose& Pose, FCompactPoseBoneIndex B)
{
	FTransform T = FTransform::Identity;
	for (FCompactPoseBoneIndex I = B; I.GetInt() != INDEX_NONE; I = Pose.GetParentBoneIndex(I))
	{
		T = T * Pose[I];
	}
	return T;
}

// rotate bone B by the component-space rotation D about its own joint (children follow)
static void RotateCS(FCompactPose& Pose, FCompactPoseBoneIndex B, const FQuat& D)
{
	const FCompactPoseBoneIndex P = Pose.GetParentBoneIndex(B);
	const FQuat Rp = P.GetInt() != INDEX_NONE ? ComponentSpace(Pose, P).GetRotation() : FQuat::Identity;
	Pose[B].SetRotation((Rp.Inverse() * D * Rp * Pose[B].GetRotation()).GetNormalized());
}

static FQuat ClampedBetween(const FVector& From, const FVector& To, float MaxDeg, float Fraction)
{
	const FQuat Q = FQuat::FindBetweenNormals(From, To);
	FVector Axis; float Angle;
	Q.ToAxisAndAngle(Axis, Angle);
	if (Angle > PI) Angle -= 2.f * PI;
	Angle = FMath::Clamp(Angle * Fraction, -FMath::DegreesToRadians(MaxDeg), FMath::DegreesToRadians(MaxDeg));
	return FQuat(Axis, Angle);
}

static FQuat RefComponentRotation(const FBoneContainer& Bones, FCompactPoseBoneIndex B)
{
	FQuat Q = FQuat::Identity;
	for (FCompactPoseBoneIndex I = B; I.GetInt() != INDEX_NONE; I = Bones.GetParentBoneIndex(I)) Q = Bones.GetRefPoseTransform(I).GetRotation() * Q;
	return Q;
}

void FFPSAnimTestProxy::ApplyAim(FCompactPose& Pose)
{
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	// 0) head look-at: neck_01 / neck_02 / head share the turn (limited to 75 deg from the current face direction)
	if (HeadLook > 0.001f)
	{
		const FCompactPoseBoneIndex N1 = Find(Bones, TEXT("neck_01")), N2 = Find(Bones, TEXT("neck_02")), Hd = Find(Bones, TEXT("head"));
		if (N1.GetInt() != INDEX_NONE && N2.GetInt() != INDEX_NONE && Hd.GetInt() != INDEX_NONE)
		{
			const FTransform HeadCS = ComponentSpace(Pose, Hd);
			// face direction: component +Y (character forward) carried by the head's rotation away from its reference pose
			const FQuat Delta = HeadCS.GetRotation() * RefComponentRotation(Bones, Hd).Inverse();
			const FVector Face = Delta.RotateVector(FVector(0.f, 1.f, 0.f));
			const FVector Want = (HeadLookCS - HeadCS.GetLocation()).GetSafeNormal();
			if (!Want.IsNearlyZero())
			{
				const FQuat D = ClampedBetween(Face, Want, 75.f, HeadLook);
				RotateCS(Pose, N1, FQuat::Slerp(FQuat::Identity, D, 0.3f));
				RotateCS(Pose, N2, FQuat::Slerp(FQuat::Identity, D, 0.3f));
				RotateCS(Pose, Hd, FQuat::Slerp(FQuat::Identity, D, 0.4f));
			}
		}
	}
	// 1) upper spine follows part of the view pitch (Manny component space: +Y forward, +X = character's left)
	if (FMath::Abs(SpinePitch) > 0.05f)
	{
		const float Total = SpinePitch > 0.f ? FMath::Min(SpinePitch * 0.2f, 15.f) : FMath::Max(SpinePitch * 0.15f, -8.f);
		const TCHAR* Spine[] = { TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05") };
		const float Share[] = { 0.3f, 0.35f, 0.35f };
		for (int32 i = 0; i < 3; ++i)
		{
			const FCompactPoseBoneIndex B = Find(Bones, Spine[i]);
			if (B.GetInt() == INDEX_NONE) continue;
			RotateCS(Pose, B, FQuat(FVector(-1.f, 0.f, 0.f), FMath::DegreesToRadians(Total * Share[i])));
		}
	}
	// 2) flashlight, view anchored: the light is carried at a point in front of the camera (lower right, higher when
	//    raised), the arm reaches it with two-bone IK and the hand turns the light toward the look point. 20 % of the
	//    clip's own hand motion (walk / run swing, breathing) is kept so the light is not glued to the camera.
	if (FlashAim > 0.001f)
	{
		const FCompactPoseBoneIndex CL = Find(Bones, TEXT("clavicle_r")), UA = Find(Bones, TEXT("upperarm_r")), LA = Find(Bones, TEXT("lowerarm_r")), H = Find(Bones, TEXT("hand_r"));
		if (CL.GetInt() == INDEX_NONE || UA.GetInt() == INDEX_NONE || LA.GetInt() == INDEX_NONE || H.GetInt() == INDEX_NONE) return;
		const FTransform ClCS = ComponentSpace(Pose, CL);
		FTransform UaCS = Pose[UA] * ClCS;
		FTransform LaCS = Pose[LA] * UaCS;
		FTransform HCS = Pose[H] * LaCS;
		const FTransform FlashAnim = FlashInHand * HCS;
		// camera frame with the pitch limited for the carry point (looking far down / up must not push the hand into the body)

		const FVector CamPos = CameraCS.GetLocation();
		// component space has +Y forward: work in a frame whose X is the camera forward
		const FVector Fwd = CameraCS.GetRotation().GetAxisX();
		const FVector Up0(0.f, 0.f, 1.f);
		const float PitchDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp((float)Fwd.Z, -1.f, 1.f)));
		const float ClampedPitch = FMath::Clamp(PitchDeg, -42.f, 32.f);
		FVector Flat = FVector(Fwd.X, Fwd.Y, 0.f).GetSafeNormal();
		if (Flat.IsNearlyZero()) Flat = FVector(0.f, 1.f, 0.f);
		const FVector F2 = (Flat * FMath::Cos(FMath::DegreesToRadians(ClampedPitch)) + Up0 * FMath::Sin(FMath::DegreesToRadians(ClampedPitch))).GetSafeNormal();
		const FVector Right = FVector::CrossProduct(Up0, Flat).GetSafeNormal();   // UE: Z x X = Y (right)
		const FVector Up2 = FVector::CrossProduct(F2, Right).GetSafeNormal();
		const FVector Held(30.f, 15.f, -15.f), Raised(38.f, 11.f, -6.f);   // camera frame: forward, right, up (elbow stays bent)
		const FVector Off = FMath::Lerp(Held, Raised, FlashRaise);
		const FVector Anchor = CamPos + F2 * Off.X + Right * Off.Y + Up2 * Off.Z;
		const FVector FlashPos = FMath::Lerp(FlashAnim.GetLocation(), Anchor, 0.8f * FlashAim);
		// light axis toward the look point: minimal rotation from the authored grip (keeps a natural wrist roll)
		const FVector Want = (FlashTargetCS - FlashPos).GetSafeNormal();
		const FVector Axis = FlashAnim.GetRotation().GetAxisX();
		FQuat Turn = FQuat::FindBetweenNormals(Axis, Want.IsNearlyZero() ? Axis : Want);
		Turn = FQuat::Slerp(FQuat::Identity, Turn, FlashAim);
		const FTransform FlashWant(Turn * FlashAnim.GetRotation(), FlashPos);
		const FTransform HandWant = FlashInHand.Inverse() * FlashWant;
		// elbow hangs down and a little out (right = -X)
		const FVector Pole = LaCS.GetLocation() + FVector(-14.f, -6.f, -28.f);
		FTransform R = UaCS, J = LaCS, E = HCS;
		AnimationCore::SolveTwoBoneIK(R, J, E, Pole, HandWant.GetLocation(), false, 1.f, 1.f);
		E.SetRotation(HandWant.GetRotation());
		Pose[UA] = R.GetRelativeTransform(ClCS);
		Pose[LA] = J.GetRelativeTransform(R);
		Pose[H] = E.GetRelativeTransform(J);
		for (const FCompactPoseBoneIndex B : { UA, LA, H }) { Pose[B].SetScale3D(FVector::OneVector); Pose[B].NormalizeRotation(); }
	}
}


#include "NLClipAnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Components/AudioComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

/** Oyun iş parçacığında hesaplanan örnekleri kopyalar, pozları animasyon iş parçacığında karıştırır */
struct FNLClipAnimInstanceProxy : public FAnimInstanceProxy
{
	explicit FNLClipAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override
	{
		FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
		Samples = CastChecked<UNLClipAnimInstance>(InAnimInstance)->GetSamples();
	}

	virtual bool Evaluate(FPoseContext& Output) override
	{
		float Total = 0.f;
		for (const UNLClipAnimInstance::FSample& S : Samples)
		{
			if (!S.Sequence || S.Weight <= UE_KINDA_SMALL_NUMBER) continue;

			FPoseContext Clip(Output);
			FAnimationPoseData ClipData(Clip);
			S.Sequence->GetAnimationPose(ClipData, FAnimExtractContext(double(S.Time), false, FDeltaTimeRecord(), S.bLoop));
			// Yer değiştirmeyi kod yapar: kliplerdeki kök hareketi kullanılmaz
			Clip.Pose[FCompactPoseBoneIndex(0)].SetTranslation(FVector::ZeroVector);

			Total += S.Weight;
			if (Total <= S.Weight)
			{
				Output = Clip;
				continue;
			}
			FPoseContext Previous(Output);
			Previous = Output;
			const FAnimationPoseData PreviousData(Previous);
			const FAnimationPoseData NextData(Clip);
			FAnimationPoseData OutData(Output);
			FAnimationRuntime::BlendTwoPosesTogether(PreviousData, NextData, 1.f - S.Weight / Total, OutData);
		}
		if (Total <= 0.f) Output.ResetToRefPose();
		return true;
	}

private:
	TArray<UNLClipAnimInstance::FSample> Samples;
};

FAnimInstanceProxy* UNLClipAnimInstance::CreateAnimInstanceProxy()
{
	return new FNLClipAnimInstanceProxy(this);
}

UNLClipAnimInstance* UNLClipAnimInstance::Install(USkeletalMeshComponent* Mesh, const FNLLocomotionSet& Set)
{
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (!Asset || !Set.IsValid() || Asset->GetSkeleton() != Set.WalkFwd->GetSkeleton())
	{
		UE_LOG(LogTemp, Warning, TEXT("NLClips: %s keeps its old animation (mesh or clips missing)"), *GetNameSafe(Mesh ? Mesh->GetOwner() : nullptr));
		return nullptr;
	}
	Mesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Mesh->SetAnimInstanceClass(UNLClipAnimInstance::StaticClass());
	UNLClipAnimInstance* Clips = Cast<UNLClipAnimInstance>(Mesh->GetAnimInstance());
	if (Clips) Clips->SetLocomotion(Set);
	return Clips;
}

float UNLClipAnimInstance::PlayAction(UAnimSequence* Sequence, float Rate, float BlendIn, float BlendOut, bool bLoop, bool bHoldEnd)
{
	if (!Sequence || Rate <= 0.f) return 0.f;
	for (FNLClipAction& A : Actions) { A.bStopping = true; A.BlendOut = FMath::Max(BlendIn, 0.01f); }
	FNLClipAction& New = Actions.AddDefaulted_GetRef();
	New.Sequence = Sequence;
	New.Rate = Rate;
	New.BlendIn = BlendIn;
	New.BlendOut = BlendOut;
	New.bLoop = bLoop;
	New.bHoldEnd = bHoldEnd;
	return Sequence->GetPlayLength() / Rate;
}

void UNLClipAnimInstance::StopActions(float BlendOut)
{
	if (BlendOut <= 0.f) { Actions.Reset(); return; }
	for (FNLClipAction& A : Actions) { A.bStopping = true; A.BlendOut = BlendOut; }
}

bool UNLClipAnimInstance::IsPlaying(const UAnimSequence* Sequence) const
{
	return Sequence && Actions.ContainsByPredicate([Sequence](const FNLClipAction& A) { return A.Sequence == Sequence && !A.bStopping; });
}

float UNLClipAnimInstance::GetActionWeight() const
{
	float Remaining = 1.f;
	for (const FNLClipAction& A : Actions) Remaining *= 1.f - A.Weight;
	return 1.f - Remaining;
}

float UNLClipAnimInstance::GetHeavyPace() const
{
	// İki adımın biri diğerinden ağır: bacağını sürür
	const float A = 2.f * PI * Phase;
	return 1.f + 0.4f * FMath::Cos(2.f * A - 0.6f) + 0.14f * FMath::Cos(A);
}

void UNLClipAnimInstance::MakeVoicePositional(UAudioComponent* Audio)
{
	if (!Audio) return;
	Audio->bOverrideAttenuation = true;
	FSoundAttenuationSettings& A = Audio->AttenuationOverrides;
	A.bAttenuate = true;
	A.bSpatialize = true;
	A.AttenuationShape = EAttenuationShape::Sphere;
	A.AttenuationShapeExtents = FVector(350.f, 0.f, 0.f);
	A.FalloffDistance = 4500.f;
	A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	A.dBAttenuationAtMax = -36.f;
}

void UNLClipAnimInstance::SetStepSound(USoundBase* Sound, float Volume, float Pitch)
{
	StepSound = Sound;
	StepVolume = Volume;
	StepPitch = Pitch;
	if (StepAttenuation) return;
	StepAttenuation = NewObject<USoundAttenuation>(this);
	FSoundAttenuationSettings& S = StepAttenuation->Attenuation;
	S.bAttenuate = true;
	S.bSpatialize = true;
	S.AttenuationShape = EAttenuationShape::Sphere;
	S.AttenuationShapeExtents = FVector(250.f, 0.f, 0.f);
	S.FalloffDistance = 2200.f;
	S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	S.dBAttenuationAtMax = -45.f;
}

void UNLClipAnimInstance::AddSample(const UAnimSequence* Sequence, float Time, float Weight, bool bLoop)
{
	if (!Sequence || Weight <= UE_KINDA_SMALL_NUMBER) return;
	FSample& S = Samples.AddDefaulted_GetRef();
	S.Sequence = Sequence;
	S.Time = Time;
	S.Weight = Weight;
	S.bLoop = bLoop;
}

void UNLClipAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	Samples.Reset();

	// --- Hareketler: en yenisi en üstte ---
	float Remaining = 1.f;
	for (int32 i = Actions.Num() - 1; i >= 0; --i)
	{
		FNLClipAction& A = Actions[i];
		const float Len = A.Sequence ? A.Sequence->GetPlayLength() : 0.f;
		if (Len <= 0.f) { Actions.RemoveAt(i); continue; }
		A.Time += DeltaSeconds * A.Rate;
		if (A.bLoop) A.Time = FMath::Fmod(A.Time, Len);
		else
		{
			// Bitmeden sönmeye başlar; sonunda son karede bekler
			if (!A.bHoldEnd && A.Time >= Len - A.BlendOut * A.Rate) A.bStopping = true;
			A.Time = FMath::Min(A.Time, Len);
		}
		const float Step = DeltaSeconds / FMath::Max(A.bStopping ? A.BlendOut : A.BlendIn, 0.01f);
		A.Weight = FMath::Clamp(A.Weight + (A.bStopping ? -Step : Step), 0.f, 1.f);
		if (A.bStopping && A.Weight <= 0.f) { Actions.RemoveAt(i); continue; }

		const float W = FMath::SmoothStep(0.f, 1.f, A.Weight);
		AddSample(A.Sequence, A.Time, W * Remaining, A.bLoop);
		Remaining *= 1.f - W;
	}

	// --- Yürüme / koşma ---
	const APawn* Pawn = TryGetPawnOwner();
	const FVector Local = Pawn ? Pawn->GetActorRotation().UnrotateVector(Pawn->GetVelocity()) : FVector::ZeroVector;
	const float Speed = MoveSpeedOverride >= 0.f ? MoveSpeedOverride : Local.Size2D();
	if (MoveSpeedOverride >= 0.f) MoveDir = FVector2D(1.f, 0.f);
	else
	if (Speed > 5.f) MoveDir = FMath::Vector2DInterpTo(MoveDir, FVector2D(Local.X, Local.Y) / Speed, DeltaSeconds, 10.f);
	MoveAlpha = FMath::FInterpTo(MoveAlpha, FMath::Clamp(Speed / FMath::Max(Loco.FullWalkSpeed, 1.f), 0.f, 1.f), DeltaSeconds, 9.f);
	RunAlpha = FMath::FInterpTo(RunAlpha, Loco.RunFwd ? FMath::SmoothStep(Loco.RunBlendStart, Loco.RunBlendEnd, Speed) : 0.f, DeltaSeconds, 9.f);

	const float Stride = FMath::Max(FMath::Lerp(Loco.WalkStride, Loco.RunStride, RunAlpha), 20.f);
	const float OldPhase = Phase;
	Phase = FMath::Frac(Phase + DeltaSeconds * Speed / Stride);
	if (StepSound && Pawn && Speed > 20.f && !Pawn->IsHidden() && ((OldPhase < 0.5f) != (Phase < 0.5f)))
	{
		UGameplayStatics::PlaySoundAtLocation(Pawn, StepSound, Pawn->GetActorLocation() - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator,
			StepVolume * FMath::FRandRange(0.8f, 1.f), StepPitch * FMath::FRandRange(0.88f, 1.06f), 0.f, StepAttenuation);
	}
	IdleTime += DeltaSeconds;

	if (Loco.Idle) AddSample(Loco.Idle, FMath::Fmod(IdleTime, FMath::Max(Loco.Idle->GetPlayLength(), 0.01f)), Remaining * (1.f - MoveAlpha), true);

	const float Dir[4] = { FMath::Max(MoveDir.X, 0.f), FMath::Max(-MoveDir.X, 0.f), FMath::Max(-MoveDir.Y, 0.f), FMath::Max(MoveDir.Y, 0.f) };
	const float DirSum = FMath::Max(Dir[0] + Dir[1] + Dir[2] + Dir[3], UE_KINDA_SMALL_NUMBER);
	const UAnimSequence* Walk[4] = { Loco.WalkFwd, Loco.WalkBwd, Loco.WalkLeft, Loco.WalkRight };
	const UAnimSequence* Run[4] = { Loco.RunFwd, Loco.RunBwd, Loco.RunLeft, Loco.RunRight };
	for (int32 i = 0; i < 4; ++i)
	{
		const float W = Remaining * MoveAlpha * Dir[i] / DirSum;
		const UAnimSequence* A = Walk[i] ? Walk[i] : Walk[0];
		const UAnimSequence* B = Run[i] ? Run[i] : Run[0];
		if (A) AddSample(A, Phase * A->GetPlayLength(), W * (B ? 1.f - RunAlpha : 1.f), true);
		if (B) AddSample(B, Phase * B->GetPlayLength(), W * RunAlpha, true);
	}
}

// NoLightAfterMidnight - Animasyon denetimi: her karakteri düz zeminde oyundaki hızı ve pozuyla yürütür, hareketlerini oynatır,
// kemikleri kare kare ölçer (ayak kayması, yere batma, ters diz, kemik sıçraması, gövdeye giren el) ve yandan görüntü alır.
// Kullanım: -game -benchmark -fps=30 -ExecCmds="NLDebugAnimKontrol -1"  (0-..: tek test). Sonuç log'da "NLAnim" satırları, kareler Saved/Anim.
#include "NLPlayerCharacter.h"
#include "NLBodyRigComponent.h"
#include "NLClipAnimInstance.h"
#include "NLCreatureLooks.h"
#include "NLDrowned.h"
#include "NLDrownedDirector.h"
#include "NLMother.h"
#include "NLRunner.h"
#include "NLSaboteur.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/PointLight.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"

namespace NLAnimTest
{
	struct FCase
	{
		FString Name;
		FNLCreatureLook Look;
		FNLLocomotionSet Loco;
		float Speed = 0.f, Heavy = 0.f, Crouch = 0.f, CrouchDepth = 0.f;
		UAnimSequence* Action = nullptr;
		float Rate = 1.f;
		bool bLoop = false;
		float Length = 5.f;
	};
	static const FName Tracked[] = { TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_03"), TEXT("neck_01"), TEXT("head"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"),
		TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r") };

	struct FState
	{
		TArray<FCase> Cases;
		int32 Index = -1, Frame = 0, Samples = 0;
		float Time = 0.f;
		FVector Floor = FVector::ZeroVector;
		TWeakObjectPtr<AActor> Actor;
		USkeletalMeshComponent* Driver = nullptr;
		UNLBodyRigComponent* Rig = nullptr;
		UNLClipAnimInstance* Clips = nullptr;
		TWeakObjectPtr<ACameraActor> Cam;
		TArray<TWeakObjectPtr<APointLight>> Lamps;
		TArray<FQuat> LastRot;
		TArray<float> MaxTurn, MaxTurnAt;
		TArray<FVector> Foot[2];      // ayak ucu, her kare (dünya)
		TArray<FVector> Heel[2];
		TArray<float> Root;
		float RefBall[2] = { 0.f, 0.f }, RefFoot[2] = { 0.f, 0.f };
		float KneeBack = 0.f, KneeBackAt = 0.f, ElbowMin = 180.f, ElbowAt = 0.f, KneeMin = 180.f, HandBody = 999.f, HandBodyAt = 0.f, HeadLow = 999.f, NeckMax = 0.f, NeckAt = 0.f;
	};
	static FState S;

	template<class T> T Prop(const UObject* O, const TCHAR* Name)
	{
		const FProperty* P = O->GetClass()->FindPropertyByName(Name);
		check(P);
		return *P->ContainerPtrToValuePtr<T>(O);
	}

	void Build()
	{
		S.Cases.Reset();
		const UNLCreatureLooks* L = GetDefault<UNLCreatureLooks>();
		const ANLRunner* R = GetDefault<ANLRunner>();
		const ANLDrowned* D = GetDefault<ANLDrowned>();
		const ANLMother* M = GetDefault<ANLMother>();
		const ANLSaboteur* B = GetDefault<ANLSaboteur>();
		auto Loco = [](const UObject* O) { return Prop<FNLLocomotionSet>(O, TEXT("Locomotion")); };
		auto Walk = [&](const TCHAR* N, const FNLCreatureLook& Look, const UObject* O, float Speed, float Heavy, float Crouch = 0.f)
		{
			FCase& C = S.Cases.AddDefaulted_GetRef();
			C.Name = N; C.Look = Look; C.Loco = Loco(O); C.Speed = Speed; C.Heavy = Heavy; C.Crouch = Crouch;
			if (Crouch > 0.f) C.CrouchDepth = Prop<float>(O, TEXT("SneakCrouchDepth"));
		};
		auto Act = [&](const FNLCreatureLook& Look, const UObject* O, UAnimSequence* A, float Rate, bool bLoop, float Heavy)
		{
			if (!A) return;
			FCase& C = S.Cases.AddDefaulted_GetRef();
			C.Name = A->GetName().Replace(TEXT("AS_NL_"), TEXT("")); C.Look = Look; C.Loco = Loco(O); C.Action = A; C.Rate = Rate; C.bLoop = bLoop; C.Heavy = Heavy;
			C.Length = FMath::Min(A->GetPlayLength() / Rate + 0.4f, 12.f);
		};
		Walk(TEXT("Kosucu"), L->Runner, R, Prop<float>(R, TEXT("ChaseSpeed")), 1.f);
		Walk(TEXT("Bogulmus"), L->Drowned, D, Prop<float>(D, TEXT("RunSpeed")), 1.f);
		Walk(TEXT("Anne"), L->Mother, M, Prop<float>(M, TEXT("RunSpeed")), 1.f);
		Walk(TEXT("SabSinsi"), L->Saboteur, B, Prop<float>(B, TEXT("SneakSpeed")), 0.45f, 1.f);
		Walk(TEXT("SabKacis"), L->Saboteur, B, Prop<float>(B, TEXT("FleeSpeed")), 0.9f);
		Walk(TEXT("BogBekle"), L->Drowned, D, 0.f, 0.25f);
		const float LookRate = Prop<float>(D, TEXT("CameraLookPlayRate")), CoverRate = Prop<float>(D, TEXT("CoverFacePlayRate")), HitRate = Prop<float>(D, TEXT("FlashHitPlayRate"));
		for (UAnimSequence* A : Prop<TArray<TObjectPtr<UAnimSequence>>>(D, TEXT("CameraLooks"))) Act(L->Drowned, D, A, LookRate, true, 0.25f);
		const UAnimSequence* Cover = Prop<TObjectPtr<UAnimSequence>>(D, TEXT("CoverFaceAnimation"));
		const UAnimSequence* Hit = Prop<TObjectPtr<UAnimSequence>>(D, TEXT("FlashHitAnimation"));
		for (UAnimSequence* A : Prop<TArray<TObjectPtr<UAnimSequence>>>(D, TEXT("CameraFlashReactions"))) Act(L->Drowned, D, A, A == Hit ? HitRate : A == Cover ? CoverRate : CoverRate * 0.85f, false, 0.25f);
		if (UAnimSequence* A = Prop<TObjectPtr<UAnimSequence>>(B, TEXT("TamperAnimation"))) Act(L->Saboteur, B, A, A->GetPlayLength() / FMath::Max(Prop<float>(B, TEXT("TamperDuration")) + 0.3f, 0.5f), false, 0.f);
	}

	FVector Bone(FName N) { return S.Rig->GetBoneLocation(N); }

	float Angle(const FVector& A, const FVector& B, const FVector& C)
	{
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(float(FVector::DotProduct((A - B).GetSafeNormal(), (C - B).GetSafeNormal())), -1.f, 1.f)));
	}

	void Start(UWorld* W)
	{
		const FCase& C = S.Cases[S.Index];
		S.Time = 0.f; S.Frame = S.Samples = 0;
		S.LastRot.Reset();
		S.MaxTurn.Init(0.f, UE_ARRAY_COUNT(Tracked)); S.MaxTurnAt.Init(0.f, UE_ARRAY_COUNT(Tracked));
		for (int32 i = 0; i < 2; ++i) { S.Foot[i].Reset(); S.Heel[i].Reset(); }
		S.Root.Reset();
		S.KneeBack = 0.f; S.ElbowMin = S.KneeMin = 180.f; S.HandBody = S.HeadLow = 999.f; S.NeckMax = 0.f;
		if (S.Actor.IsValid()) S.Actor->Destroy();

		AActor* A = W->SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(A);
		A->SetRootComponent(Root);
		Root->RegisterComponent();
		A->SetActorLocation(S.Floor + FVector(0.f, 0.f, 90.f));
		S.Driver = NewObject<USkeletalMeshComponent>(A);
		S.Driver->SetupAttachment(Root);
		S.Driver->SetSkeletalMeshAsset(LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")));
		S.Driver->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));
		S.Driver->SetHiddenInGame(true);
		S.Driver->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		S.Driver->RegisterComponent();
		S.Rig = NewObject<UNLBodyRigComponent>(A);
		S.Rig->SetupAttachment(Root);
		S.Rig->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));
		S.Rig->bHideHead = false;
		S.Rig->RegisterComponent();
		S.Rig->SetSkinnedAssetAndUpdate(S.Driver->GetSkeletalMeshAsset());
		S.Rig->ApplyCreatureLook(C.Look);
		// Duruş pozunda ayakların zeminden yüksekliği
		for (int32 i = 0; i < 2; ++i)
		{
			S.RefBall[i] = Bone(i ? TEXT("ball_r") : TEXT("ball_l")).Z - S.Floor.Z;
			S.RefFoot[i] = Bone(i ? TEXT("foot_r") : TEXT("foot_l")).Z - S.Floor.Z;
		}
		S.Clips = UNLClipAnimInstance::Install(S.Driver, C.Loco);
		S.Rig->SetDriver(S.Driver);
		FNLBodyPoseInput& In = S.Rig->GetPoseInput();
		In.bHoldFlashlight = false;
		In.IdleArmHold = 0.f;
		In.bAnimatedArms = true;
		S.Actor = A;
	}

	void Finish()
	{
		const FCase& C = S.Cases[S.Index];
		// Ayak yerdeyken (en alçak konumuna yakın) ne kadar kayıyor; ideal adım boyu
		float Low[2] = { 999.f, 999.f }, High = -999.f, Slide = 0.f, Ratio = 0.f;
		int32 Planted = 0, Air = 0;
		const int32 Num = S.Foot[0].Num();
		for (int32 f = 0; f < 2; ++f) for (const FVector& P : S.Foot[f]) Low[f] = FMath::Min(Low[f], float(P.Z - S.Floor.Z) - S.RefBall[f]);
		float HeelLow = 999.f;
		for (int32 f = 0; f < 2; ++f) for (const FVector& P : S.Heel[f]) HeelLow = FMath::Min(HeelLow, float(P.Z - S.Floor.Z) - S.RefFoot[f]);
		TArray<float> Slides;
		for (int32 i = 1; i < Num; ++i)
		{
			bool bAny = false;
			float LowNow = 999.f;
			for (int32 f = 0; f < 2; ++f)
			{
				const float H = S.Foot[f][i].Z - S.Floor.Z - S.RefBall[f];
				LowNow = FMath::Min(LowNow, H);
				if (H > Low[f] + 2.f) continue;
				bAny = true;
				// Öne savrulan ayak yere yakın geçse de basmıyordur
				if (S.Foot[f][i].X - S.Foot[f][i - 1].X > 0.5f * (S.Root[i] - S.Root[i - 1]) && S.Root[i] - S.Root[i - 1] > 0.03f) continue;
				const float V = (S.Foot[f][i].X - S.Foot[f][i - 1].X) * 30.f, Vy = (S.Foot[f][i].Y - S.Foot[f][i - 1].Y) * 30.f;
				const float Body = (S.Root[i] - S.Root[i - 1]) * 30.f;
				Slides.Add(FMath::Sqrt(V * V + Vy * Vy));
				if (Body > 1.f) Ratio += (Body - V) / Body;
				++Planted;
			}
			High = FMath::Max(High, LowNow);
			if (!bAny) ++Air;
		}
		for (float V : Slides) Slide += V;
		if (Planted) { Slide /= Planted; Ratio /= Planted; }
		int32 W1 = 0, W2 = 1;
		for (int32 i = 0; i < S.MaxTurn.Num(); ++i) if (S.MaxTurn[i] > S.MaxTurn[W1]) W1 = i;
		W2 = W1 ? 0 : 1;
		for (int32 i = 0; i < S.MaxTurn.Num(); ++i) if (i != W1 && S.MaxTurn[i] > S.MaxTurn[W2]) W2 = i;
		UE_LOG(LogTemp, Log, TEXT("NLAnim %-16s hiz=%.0f kayma=%.0f cm/s idealAdimOrani=%.2f | uc en alcak L%.1f R%.1f topuk %.1f, iki ayak en yuksek %.1f havada %d/%d | sicrama %s %.0f@%.1f, %s %.0f@%.1f derece/kare | ters diz %.1f@%.1f diz min %.0f dirsek min %.0f@%.1f | el-govde %.0f@%.1f boyun %.0f@%.1f kafa-kalca %.0f"),
			*C.Name, C.Speed, Slide, Ratio, Low[0], Low[1], HeelLow, High, Air, Num, *Tracked[W1].ToString(), S.MaxTurn[W1], S.MaxTurnAt[W1], *Tracked[W2].ToString(), S.MaxTurn[W2], S.MaxTurnAt[W2],
			S.KneeBack, S.KneeBackAt, S.KneeMin, S.ElbowMin, S.ElbowAt, S.HandBody, S.HandBodyAt, S.NeckMax, S.NeckAt, S.HeadLow);
	}

	void Measure(float Clock)
	{
		const float Scale = S.Rig->GetComponentScale().Z;
		TArray<FQuat> Rot;
		for (const FName N : Tracked) Rot.Add(S.Rig->GetBoneQuaternion(N));
		if (S.LastRot.Num()) for (int32 i = 0; i < Rot.Num(); ++i)
		{
			const float Deg = FMath::RadiansToDegrees(Rot[i].AngularDistance(S.LastRot[i]));
			if (Deg > S.MaxTurn[i]) { S.MaxTurn[i] = Deg; S.MaxTurnAt[i] = Clock; }
		}
		S.LastRot = Rot;
		if (S.Cases[S.Index].Speed > 0.f && Clock > 0.f)
		{
			const FVector A = Bone(TEXT("ball_l")) - S.Floor, B = Bone(TEXT("ball_r")) - S.Floor;
			UE_LOG(LogTemp, Log, TEXT("NLAdim %d %.4f %.2f %.2f %.2f %.2f %.2f"), S.Index, S.Clips->GetPhase(), S.Actor->GetActorLocation().X, A.X, A.Z, B.X, B.Z);
		}
		S.Root.Add(S.Actor->GetActorLocation().X);
		const FVector Side = (Bone(TEXT("thigh_r")) - Bone(TEXT("thigh_l"))).GetSafeNormal();
		const FVector Pelvis = Bone(TEXT("pelvis")), Chest = Bone(TEXT("spine_03")), Head = Bone(TEXT("head"));
		for (int32 f = 0; f < 2; ++f)
		{
			auto N = [f](const TCHAR* B) { return Bone(FName(*FString::Printf(TEXT("%s_%s"), B, f ? TEXT("r") : TEXT("l")))); };
			S.Foot[f].Add(N(TEXT("ball")));
			S.Heel[f].Add(N(TEXT("foot")));
			const FVector Hip = N(TEXT("thigh")), Knee = N(TEXT("calf")), Ankle = N(TEXT("foot"));
			// Diz, kalça-bilek çizgisinin arkasına geçiyor mu (bacağın kendi düzleminde)
			const FVector Leg = (Ankle - Hip).GetSafeNormal();
			const FVector Front = FVector::CrossProduct(Leg, Side).GetSafeNormal();
			const float Fwd = FVector::DotProduct(Knee - Hip, Front) * (FVector::DotProduct(Front, FVector::CrossProduct(FVector::DownVector, Side)) >= -0.2f ? 1.f : 1.f);
			if (Fwd < S.KneeBack) { S.KneeBack = Fwd; S.KneeBackAt = Clock; }
			S.KneeMin = FMath::Min(S.KneeMin, Angle(Hip, Knee, Ankle));
			const FVector Hand = N(TEXT("hand"));
			const float E = Angle(N(TEXT("upperarm")), N(TEXT("lowerarm")), Hand);
			if (E < S.ElbowMin) { S.ElbowMin = E; S.ElbowAt = Clock; }
			const float HB = FMath::PointDistToSegment(Hand, Pelvis, Chest) / Scale;
			if (HB < S.HandBody) { S.HandBody = HB; S.HandBodyAt = Clock; }
		}
		const float Neck = 180.f - Angle(Pelvis, Chest, Head);
		if (Neck > S.NeckMax) { S.NeckMax = Neck; S.NeckAt = Clock; }
		S.HeadLow = FMath::Min(S.HeadLow, float(Head.Z - Pelvis.Z));
	}

	bool Tick(ANLPlayerCharacter* P, float Dt, int32 Last)
	{
		if (!S.Actor.IsValid()) return false;
		const FCase& C = S.Cases[S.Index];
		const float Warm = C.Action ? 0.f : 2.f;
		S.Time += Dt;
		if (S.Time > 1.f) Measure(S.Time - 1.f - Warm);   // geçen karenin pozu
		if (S.Time <= 1.f + Warm)
		{
			// Isınma ölçülmez
			S.Foot[0].Reset(); S.Foot[1].Reset(); S.Heel[0].Reset(); S.Heel[1].Reset(); S.Root.Reset();
			if (!C.Action) { S.MaxTurn.Init(0.f, UE_ARRAY_COUNT(Tracked)); S.KneeBack = 0.f; S.HandBody = S.HeadLow = 999.f; S.ElbowMin = S.KneeMin = 180.f; S.NeckMax = 0.f; }
		}
		else
		{
			const float Every = FMath::Max(C.Length / 12.f, 0.1f);
			if (S.Frame < 12 && S.Time - 1.f - Warm >= (S.Frame + 0.5f) * (C.Action ? Every : 0.17f))
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Anim/%02d_%s_%02d.bmp"), S.Index, *C.Name, S.Frame++), false, false);
		}
		FNLBodyPoseInput& In = S.Rig->GetPoseInput();
		const bool bWalk = C.Speed > 0.f;
		const float Speed = C.Speed * (bWalk && S.Clips ? S.Clips->GetHeavyPace() : 1.f);
		S.Clips->SetMoveSpeed(Speed);
		S.Actor->AddActorWorldOffset(FVector(Speed * Dt, 0.f, 0.f));
		In.View = S.Actor->GetActorTransform();
		In.HeavyAlpha = C.Heavy;
		In.HeavyPhase = bWalk ? S.Clips->GetPhase() : FMath::Frac(In.HeavyPhase + Dt * 0.16f);
		In.CrouchAlpha = C.Crouch;
		In.CrouchDepth = C.CrouchDepth;
		In.CrouchLean = 0.f;
		if (C.Name == TEXT("Anne")) In.KneeOut = ANLMother::SkirtKneeOut;
		if (C.Action && S.Time > 1.f && S.Time - Dt <= 1.f) S.Clips->PlayAction(C.Action, C.Rate, 0.3f, 0.6f, C.bLoop, !C.bLoop);

		const FVector At = S.Actor->GetActorLocation();
		const FVector From = At + FVector(C.Action ? 330.f : 190.f, -300.f, 20.f);
		S.Cam->SetActorLocationAndRotation(From, (At - FVector(0.f, 0.f, 5.f) - From).Rotation());
		for (int32 i = 0; i < S.Lamps.Num(); ++i) S.Lamps[i]->SetActorLocation(At + FVector(i ? -200.f : 230.f, i ? -190.f : -230.f, 170.f));
		P->SetActorLocation(At + FVector(0.f, 0.f, 900.f), false, nullptr, ETeleportType::TeleportPhysics);

		if (S.Time > 1.f + Warm + C.Length)
		{
			Finish();
			if (++S.Index > Last || !S.Cases.IsValidIndex(S.Index))
			{
				if (APlayerController* PC = Cast<APlayerController>(P->GetController())) PC->ConsoleCommand(TEXT("quit"));
				return false;
			}
			Start(P->GetWorld());
		}
		return true;
	}
}

void ANLPlayerCharacter::NLDebugAnimKontrol(int32 First, int32 Last)
{
	using namespace NLAnimTest;
	Build();
	S.Index = FMath::Clamp(First, 0, S.Cases.Num() - 1);
	if (Last < First || First < 0) Last = S.Cases.Num() - 1;
	UWorld* W = GetWorld();
	for (TActorIterator<ANLDrownedDirector> It(W); It; ++It) It->SetActorTickEnabled(false);
	SetActorHiddenInGame(true);
	GetCharacterMovement()->DisableMovement();
	S.Floor = FVector(0.f, 0.f, 9000.f);
	AStaticMeshActor* F = W->SpawnActor<AStaticMeshActor>(S.Floor - FVector(0.f, 0.f, 5.f), FRotator::ZeroRotator);
	F->SetMobility(EComponentMobility::Movable);
	F->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	F->SetActorScale3D(FVector(100.f, 100.f, 0.1f));
	S.Cam = W->SpawnActor<ACameraActor>();
	S.Cam->GetCameraComponent()->SetFieldOfView(38.f);
	S.Cam->GetCameraComponent()->bConstrainAspectRatio = false;
	if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->SetViewTarget(S.Cam.Get());
	S.Lamps.Reset();
	for (int32 i = 0; i < 2; ++i)
	{
		APointLight* L = W->SpawnActor<APointLight>();
		L->SetMobility(EComponentMobility::Movable);
		L->PointLightComponent->SetIntensityUnits(ELightUnits::Candelas);
		L->PointLightComponent->SetIntensity(i ? 25.f : 45.f);
		L->PointLightComponent->SetAttenuationRadius(1500.f);
		S.Lamps.Add(L);
	}
	Start(W);
	TWeakObjectPtr<ANLPlayerCharacter> Weak(this);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Last](float Dt) { return Weak.IsValid() && NLAnimTest::Tick(Weak.Get(), Dt, Last); }));
}

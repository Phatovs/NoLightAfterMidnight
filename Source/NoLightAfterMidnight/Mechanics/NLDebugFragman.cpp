// NoLightAfterMidnight - Fragman çekimi: sahneleri kurar, kamerayı gezdirir, her kareyi Saved/Fragman altına yazar.
// Kullanım: -game -benchmark -fps=30 -ExecCmds="NLTrailer <sahne>"  (KURULUM_NL.md > Fragman)
#include "NLPlayerCharacter.h"
#include "NLBodyRigComponent.h"
#include "NLCreatureLooks.h"
#include "NLDrowned.h"
#include "NLDrownedDirector.h"
#include "NLGameMode.h"
#include "NLGenerator.h"
#include "NLLighthouse.h"
#include "NLMother.h"
#include "NLMotherHouse.h"
#include "NLRunner.h"
#include "NLSaboteur.h"
#include "NLSeatedFigure.h"
#include "NLSecurityDesk.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/PointLight.h"
#include "Engine/SpotLight.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "UnrealClient.h"

bool GNLFilming = false;   // çekimde test komutlarının ekran görüntüleri kapalı

namespace NLFilm
{
	struct FRec { FString Name; float Start, End; bool bUI; int32 Frame = 0; };
	static TArray<FRec> Recs;
	static float Clock = 0.f;
	static bool bTicking = false;
	static TFunction<void(float, float)> CameraFn;   // (saat, dt)

	void Tick(float Dt)
	{
		Clock += Dt;
		if (CameraFn) CameraFn(Clock, Dt);
		for (FRec& R : Recs)
		{
			if (Clock < R.Start || Clock >= R.End) continue;
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Fragman/%s_%04d.bmp"), *R.Name, R.Frame++), R.bUI, false);
			break;
		}
	}
	void Begin()
	{
		if (bTicking) return;
		bTicking = GNLFilming = true;
		if (GEngine) GEngine->bEnableOnScreenDebugMessages = false;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float Dt) { Tick(Dt); return true; }));
	}
	void Rec(const FString& Name, float Start, float Dur, bool bUI = false)
	{
		Recs.Add({ Name, Start, Start + Dur, bUI });
		Begin();
	}
	void At(ANLPlayerCharacter* P, float Time, TFunction<void()> Fn)
	{
		FTimerHandle H;
		P->GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(P, [Fn]() { Fn(); }), FMath::Max(Time, 0.01f), false);
	}
	void Quit(ANLPlayerCharacter* P, float Time)
	{
		At(P, Time, [P]() { if (APlayerController* PC = Cast<APlayerController>(P->GetController())) PC->ConsoleCommand(TEXT("quit")); });
	}
	ACameraActor* Camera(ANLPlayerCharacter* P, float Fov, float Bias)
	{
		ACameraActor* C = P->GetWorld()->SpawnActor<ACameraActor>();
		C->GetCameraComponent()->SetFieldOfView(Fov);
		C->GetCameraComponent()->bConstrainAspectRatio = false;
		FPostProcessSettings& S = C->GetCameraComponent()->PostProcessSettings;
		S.bOverride_AutoExposureBias = true; S.AutoExposureBias = Bias;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.6f;
		S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.25f;
		C->GetCameraComponent()->PostProcessBlendWeight = 1.f;
		if (APlayerController* PC = Cast<APlayerController>(P->GetController())) PC->SetViewTarget(C);
		return C;
	}
	APointLight* Lamp(UWorld* W, const FVector& At, float Candela, FLinearColor Color, float Radius)
	{
		APointLight* L = W->SpawnActor<APointLight>(At, FRotator::ZeroRotator);
		L->SetMobility(EComponentMobility::Movable);
		L->PointLightComponent->SetIntensityUnits(ELightUnits::Candelas);
		L->PointLightComponent->SetIntensity(Candela);
		L->PointLightComponent->SetLightColor(Color);
		L->PointLightComponent->SetAttenuationRadius(Radius);
		return L;
	}
	// El kamerası gibi hafif oynar
	void Place(AActor* Cam, const FVector& Loc, const FVector& Look, float T, float Shake = 0.35f)
	{
		FRotator R = (Look - Loc).Rotation();
		R.Pitch += Shake * FMath::PerlinNoise1D(T * 0.9f);
		R.Yaw += Shake * FMath::PerlinNoise1D(T * 0.8f + 31.f);
		R.Roll += Shake * 0.6f * FMath::PerlinNoise1D(T * 0.6f + 77.f);
		Cam->SetActorLocationAndRotation(Loc, R);
	}
	float Ground(UWorld* W, float X, float Y, const AActor* Ignore, float Top = 6000.f)
	{
		FHitResult H;
		FCollisionQueryParams Q(TEXT("NLFilm"), false, Ignore);
		return W->LineTraceSingleByChannel(H, FVector(X, Y, Top), FVector(X, Y, -3000.f), ECC_Visibility, Q) ? H.ImpactPoint.Z : 0.f;
	}
	template<class T> T* Find(UWorld* W) { for (TActorIterator<T> It(W); It; ++It) return *It; return nullptr; }
}

void ANLPlayerCharacter::NLTrailerRec(const FString& Name, float Start, float Duration, int32 bUI)
{
	NLFilm::Rec(Name, Start, Duration, bUI != 0);
}

void ANLPlayerCharacter::NLTrailer(const FString& Scene)
{
	using namespace NLFilm;
	UWorld* W = GetWorld();
	Begin();
	if (ANLDrownedDirector* D = Find<ANLDrownedDirector>(W)) D->SetActorTickEnabled(false);
	auto Hide = [this]() { SetActorHiddenInGame(true); };

	if (Scene == TEXT("Harita"))
	{
		// Adanın yerleşimi: aktör yerleri log'a, tepeden ve çevreden kareler Saved/Fragman'a
		static TArray<FVector> Spots;
		Spots.Reset();
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			const FString N = It->GetClass()->GetName();
			if (!N.StartsWith(TEXT("NL")) || N.Contains(TEXT("Scatter")) || N.Contains(TEXT("Director"))) continue;
			const FBox B = It->GetComponentsBoundingBox(true);
			UE_LOG(LogTemp, Log, TEXT("NLTrailer: %s [%s] at %s yaw %.0f box %s .. %s"), *It->GetActorNameOrLabel(), *N, *It->GetActorLocation().ToCompactString(), It->GetActorRotation().Yaw, *B.Min.ToCompactString(), *B.Max.ToCompactString());
			if (N == TEXT("NLLighthouse") || N == TEXT("NLMotherHouse") || N == TEXT("NLGenerator") || N == TEXT("NLPlankDock") || N == TEXT("NLLogCabin")) Spots.Add(It->GetActorLocation());
		}
		Spots.Add(GetActorLocation());
		ACameraActor* Cam = Camera(this, 75.f, 3.f);
		Hide();
		GetCharacterMovement()->DisableMovement();
		static int32 Last;
		Last = -1;
		CameraFn = [this, Cam, W](float T, float)
		{
			const int32 i = FMath::FloorToInt((T - 3.f) / 0.7f);
			if (i < 0 || i == Last) return;
			Last = i;
			if (i == 0) { Cam->SetActorLocationAndRotation(FVector(0, 0, 14000.f), FRotator(-89.9f, 0.f, 0.f)); return; }
			const int32 S = (i - 1) / 4, K = (i - 1) % 4;
			if (!Spots.IsValidIndex(S)) { Quit(this, 0.1f); return; }
			const FVector D = FRotator(0.f, K * 90.f + 45.f, 0.f).Vector() * 1100.f;
			FVector P = Spots[S] + D;
			P.Z = Ground(W, P.X, P.Y, this) + 180.f;
			Cam->SetActorLocationAndRotation(P, (Spots[S] + FVector(0, 0, 100.f) - P).Rotation());
			SetActorLocation(P + FVector(0, 0, 300.f), false, nullptr, ETeleportType::TeleportPhysics);
			UE_LOG(LogTemp, Log, TEXT("NLTrailer: view %d spot %d %s from %s"), i, S, *Spots[S].ToCompactString(), *P.ToCompactString());
		};
		for (int32 i = 0; i < 40; ++i) Rec(FString::Printf(TEXT("harita%02d"), i), 3.6f + i * 0.7f, 0.04f);
	}
	else if (Scene == TEXT("Dis"))
	{
		// Dış çekimler: her biri 5 sn, kamera yavaşça ilerler. Noktalar: yer (x, y, zeminden yükseklik) -> bakış
		struct FMoveShot { FVector A, B, Look; float Fov; };
		static TArray<FMoveShot> Shots;
		Shots.Reset();
		const ANLLighthouse* LH = Find<ANLLighthouse>(W);
		if (!LH) return;
		const FVector L = LH->GetActorLocation() + FVector(0, 0, 120.f);
		// İskele ve deniz, fener (iki yandan), evin önü, jeneratör, iskeleye tepeden bakış (noktalar "Harita" sahnesinden)
		Shots.Add({ FVector(-330.f, 3300.f, 760.f), FVector(-180.f, 3400.f, 690.f), FVector(650.f, 4400.f, 330.f), 70.f });
		Shots.Add({ FVector(-2250.f, 40.f, 1560.f), FVector(-2100.f, -90.f, 1640.f), L, 72.f });
		Shots.Add({ FVector(-520.f, -1700.f, 1560.f), FVector(-600.f, -1580.f, 1640.f), L, 72.f });
		Shots.Add({ FVector(1700.f, 480.f, 1570.f), FVector(1500.f, 330.f, 1560.f), FVector(500.f, -350.f, 1700.f), 70.f });
		Shots.Add({ FVector(80.f, -1880.f, 1640.f), FVector(260.f, -2060.f, 1600.f), FVector(950.f, -2750.f, 1560.f), 55.f });
		Shots.Add({ FVector(-330.f, 5000.f, 1300.f), FVector(-180.f, 4850.f, 1150.f), FVector(600.f, 4100.f, 200.f), 65.f });
		ACameraActor* Cam = Camera(this, 60.f, 2.6f);
		Hide();
		for (int32 i = 0; i < Shots.Num(); ++i) Rec(FString::Printf(TEXT("dis%d"), i), 7.f + i * 6.f, 4.5f);
		for (int32 i = 0; i < Shots.Num(); ++i) At(this, 8.6f + i * 6.f, [W, i]() { if (i % 2 == 0) if (ANLGameMode* GM = W->GetAuthGameMode<ANLGameMode>()) GM->NLDebugLightning(); });
		static int32 Last;
		static float ZA, ZB;
		Last = -1;
		CameraFn = [this, Cam, W](float T, float)
		{
			const int32 i = FMath::Clamp(FMath::FloorToInt((T - 5.5f) / 6.f), 0, Shots.Num() - 1);
			const FMoveShot& S = Shots[i];
			if (i != Last)
			{
				Last = i;
				ZA = S.A.Z;
				ZB = S.B.Z;
				Cam->GetCameraComponent()->SetFieldOfView(S.Fov);
				SetActorLocation(FVector(S.A.X, S.A.Y, ZA), false, nullptr, ETeleportType::TeleportPhysics);
				GetCharacterMovement()->DisableMovement();
			}
			const float K = FMath::Clamp((T - 7.f - i * 6.f) / 4.5f, 0.f, 1.f);
			Place(Cam, FMath::Lerp(FVector(S.A.X, S.A.Y, ZA), FVector(S.B.X, S.B.Y, FMath::Lerp(ZA, ZB, 1.f)), K), S.Look, T);
		};
		Quit(this, 7.f + Shots.Num() * 6.f);
	}
	else if (Scene == TEXT("Yuzler"))
	{
		// Beş yüz karanlıkta: önce fısıldar gibi konuşur, sonra bağırır
		const UNLCreatureLooks* L = GetDefault<UNLCreatureLooks>();
		const FNLCreatureLook Looks[] = { L->Drowned, L->Saboteur, L->Runner, L->Child, L->Mother };
		static const TCHAR* Names[] = { TEXT("bogulmus"), TEXT("sabotajci"), TEXT("kosucu"), TEXT("cocuk"), TEXT("anne") };
		static TWeakObjectPtr<ANLSeatedFigure> Figs[5];
		static TWeakObjectPtr<APointLight> Key[5], Rim[5];
		const FVector O = GetActorLocation() + FVector(0, 0, 4000.f);
		for (int32 i = 0; i < 5; ++i)
		{
			const FVector P = O + FVector(0, i * 900.f, 0);
			ANLSeatedFigure* F = W->SpawnActorDeferred<ANLSeatedFigure>(ANLSeatedFigure::StaticClass(), FTransform(P));
			F->bSeated = false;
			F->bReachRight = false;
			F->FinishSpawning(FTransform(P));
			if (UNLBodyRigComponent* R = F->FindComponentByClass<UNLBodyRigComponent>()) R->ApplyCreatureLook(Looks[i]);
			Figs[i] = F;
			Key[i] = Lamp(W, P, 0.f, FLinearColor(0.72f, 0.82f, 1.f), 400.f);
			Rim[i] = Lamp(W, P, 0.f, FLinearColor(1.f, 0.25f, 0.12f), 400.f);
			Rec(Names[i], 7.f + i * 5.f, 4.f);
		}
		ACameraActor* Cam = Camera(this, 32.f, 0.f);
		Hide();
		CameraFn = [Cam](float T, float)
		{
			const int32 i = FMath::Clamp(FMath::FloorToInt((T - 6.f) / 5.f), 0, 4);
			ANLSeatedFigure* F = Figs[i].Get();
			UNLBodyRigComponent* R = F ? F->FindComponentByClass<UNLBodyRigComponent>() : nullptr;
			if (!R) return;
			const float S = T - 7.f - i * 5.f;   // sahne içi süre
			const float U = R->GetComponentScale().Z;
			const FVector Head = R->GetBoneLocation(TEXT("head")) + FVector(0, 0, 3.f * U);
			const FVector Fwd = F->GetActorForwardVector(), Right = F->GetActorRightVector();
			const FVector Loc = Head + Fwd * FMath::Lerp(112.f, 78.f, FMath::Clamp(S / 4.f, 0.f, 1.f)) + Right * 10.f - FVector(0, 0, 4.f);
			const float Scream = FMath::SmoothStep(2.35f, 2.55f, S);
			Place(Cam, Loc, Head, T, 0.35f + 2.2f * Scream);
			FNLBodyPoseInput& In = R->GetPoseInput();
			In.IdleArmHold = 0.f;
			In.MouthTalk = S < 2.3f ? 1.f : 0.f;
			In.MouthOpen = S < 2.35f ? 0.28f * FMath::Max(0.f, FMath::Sin(S * 9.f) * FMath::Sin(S * 3.1f + 0.6f)) : 1.f;
			In.FaceAlpha = 1.f;
			In.FaceTarget = Loc;
			const float Flicker = S < 2.35f ? (FMath::PerlinNoise1D(T * 7.f) > -0.35f ? 1.f : 0.25f) : 1.35f;
			Key[i]->SetActorLocation(Head + Fwd * 62.f + Right * 38.f - FVector(0, 0, 30.f));
			Key[i]->PointLightComponent->SetIntensity(1.3f * Flicker);
			Rim[i]->SetActorLocation(Head - Fwd * 45.f - Right * 42.f + FVector(0, 0, 28.f));
			Rim[i]->PointLightComponent->SetIntensity(2.2f);
		};
		Quit(this, 32.f);
	}
	else if (Scene == TEXT("Ev"))
	{
		// Ağlayan çocuk
		ANLMotherHouse* H = Find<ANLMotherHouse>(W);
		if (!H) return;
		const FVector C = H->GetChildLocation(), Fwd = H->GetActorForwardVector();
		// Çocuğun önündeki en uzak açık nokta
		FVector Dir = Fwd;
		float Best = 0.f;
		for (int32 i = -3; i <= 3; ++i)
		{
			const FVector D = Fwd.RotateAngleAxis(i * 15.f, FVector::UpVector);
			FHitResult Hit;
			FCollisionQueryParams Q(TEXT("NLFilm"), false, this);
			const float Dist = W->LineTraceSingleByChannel(Hit, C + FVector(0, 0, 95.f) + D * 40.f, C + FVector(0, 0, 95.f) + D * 480.f, ECC_Visibility, Q) ? Hit.Distance + 40.f : 480.f;
			const float Score = Dist - FMath::Abs(i) * 60.f;
			if (Score > Best) { Best = Score; Dir = D; }
		}
		UE_LOG(LogTemp, Log, TEXT("NLTrailer: child at %s, clear %.0f cm"), *C.ToCompactString(), Best);
		const float Far = FMath::Clamp(Best - 25.f, 150.f, 380.f);
		SetActorLocation(C + Dir * FMath::Max(Far, 200.f) + FVector(0, 0, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
		ACameraActor* Cam = Camera(this, 50.f, 0.8f);
		Hide();
		At(this, 3.f, [this, H]() { H->StartEventNow(); GetCharacterMovement()->DisableMovement(); });
		APointLight* L = Lamp(W, C + Dir * 90.f + FVector(0, 0, 190.f) + FVector::CrossProduct(Dir, FVector::UpVector) * 60.f, 1.2f, FLinearColor(0.7f, 0.8f, 1.f), 500.f);
		CameraFn = [Cam, C, Dir, Far, L](float T, float)
		{
			const float K = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - 8.f) / 7.f, 0.f, 1.f));
			const FVector Look = C + FVector(0, 0, FMath::Lerp(70.f, 88.f, K));
			Place(Cam, C + FVector(0, 0, 100.f) + Dir * FMath::Lerp(Far, FMath::Min(Far, 95.f), K), Look, T, 0.7f);
			L->PointLightComponent->SetIntensity(FMath::PerlinNoise1D(T * 6.f) > -0.4f ? 1.2f : 0.35f);
		};
		Rec(TEXT("ev"), 8.f, 8.f);
		Quit(this, 16.5f);
	}
	else if (Scene == TEXT("Anne") || Scene == TEXT("Kosucu"))
	{
		// Kameraya doğru koşan yaratık: kamera önünde geri geri gider
		const bool bMother = Scene == TEXT("Anne");
		static TWeakObjectPtr<ACharacter> Who;
		static FVector CamAt;
		static bool bPlaced;
		bPlaced = false;
		Who = bMother ? static_cast<ACharacter*>(ANLMother::GetOrSpawn(W)) : static_cast<ACharacter*>(Find<ANLRunner>(W));
		if (!Who.IsValid()) return;
		ACameraActor* Cam = Camera(this, 58.f, 2.f);
		APointLight* L = Lamp(W, FVector::ZeroVector, 0.f, FLinearColor(0.7f, 0.82f, 1.f), 900.f);
		At(this, 0.5f, [this, W, bMother]()
		{
			// Koşucu evin önünde, Anne ormanda
			const FVector2D Spot = bMother ? FVector2D(1582.f, -2500.f) : FVector2D(1750.f, 330.f);
			SetActorLocation(FVector(Spot, Ground(W, Spot.X, Spot.Y, this) + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
			SetActorHiddenInGame(true);
		});
		At(this, 6.f, [this, bMother]()
		{
			if (bMother) CastChecked<ANLMother>(Who.Get())->Attack(this, GetActorLocation(), FVector(100.f));
			else CastChecked<ANLRunner>(Who.Get())->StartChase(this, FTransform(FRotator::ZeroRotator, FVector(-200.f, 330.f, Ground(GetWorld(), -200.f, 330.f, this) + 100.f)));
		});
		CameraFn = [this, Cam, L](float T, float Dt)
		{
			ACharacter* C = Who.Get();
			if (!C || C->IsHidden() || GetMode() == ENLPlayerMode::Dead) return;
			const FVector P = C->GetActorLocation(), F = C->GetActorForwardVector(), R = C->GetActorRightVector();
			const float Swing = FMath::Sin(T * 0.8f);
			const FVector Want = P + F * 230.f + R * (45.f * Swing) + FVector(0, 0, 30.f);
			CamAt = bPlaced ? FMath::VInterpTo(CamAt, Want, Dt, 9.f) : Want;
			bPlaced = true;
			Place(Cam, CamAt, P + FVector(0, 0, 45.f), T * 3.f, 2.2f);
			L->SetActorLocation(P + F * 170.f - R * 110.f + FVector(0, 0, 130.f));
			L->PointLightComponent->SetIntensity(7.f);
		};
		Rec(bMother ? TEXT("annekos") : TEXT("kosu"), 6.1f, 7.f);
		Quit(this, 13.3f);
	}
	else if (Scene == TEXT("Sabotaj"))
	{
		// Sabotajcı jeneratöre sinsice gelir ve kurcalar
		ANLGenerator* G = Find<ANLGenerator>(W);
		if (!G) return;
		ACameraActor* Cam = Camera(this, 50.f, 2.f);
		APointLight* L = Lamp(W, FVector::ZeroVector, 0.f, FLinearColor(0.75f, 0.85f, 1.f), 900.f);
		static FVector CamAt;
		static bool bPlaced, bRecording;
		bPlaced = bRecording = false;
		At(this, 0.5f, [this, G]() { SetActorLocation(G->GetActorLocation() + FVector(0, 0, 900.f), false, nullptr, ETeleportType::TeleportPhysics); GetCharacterMovement()->DisableMovement(); SetActorHiddenInGame(true); });
		At(this, 5.f, [W, G]() { ANLSaboteur::RequestSabotage(W, G, []() {}); });
		CameraFn = [this, Cam, L, W](float T, float Dt)
		{
			ANLSaboteur* S = ANLSaboteur::Preload(W);
			if (!S || !S->IsBusy()) return;
			if (S->GetDebugState() == 3) { Quit(this, 1.f); if (Recs.Num()) Recs.Last().End = FMath::Min(Recs.Last().End, Clock + 0.8f); }
			const FVector P = S->GetActorLocation(), F = S->GetActorForwardVector(), R = S->GetActorRightVector();
			FVector Want = P + F * (S->GetDebugState() == 2 ? 20.f : 190.f) + R * 185.f + FVector(0, 0, 15.f);
			FHitResult Hit;
			FCollisionQueryParams Q(TEXT("NLFilm"), false, S);
			if (W->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 30.f), Want, ECC_Visibility, Q)) Want = Hit.ImpactPoint + Hit.ImpactNormal * 12.f;
			CamAt = bPlaced ? FMath::VInterpTo(CamAt, Want, Dt, 3.f) : Want;
			bPlaced = true;
			Place(Cam, CamAt, P + F * 25.f + FVector(0, 0, 18.f), T, 0.8f);
			L->SetActorLocation(CamAt + FVector(0, 0, 90.f) - F * 60.f);
			L->PointLightComponent->SetIntensity(5.f);
			if (!bRecording) { bRecording = true; Rec(TEXT("sabotaj"), Clock + 0.4f, 20.f); }
		};
		Quit(this, 26.f);
	}
	else if (Scene == TEXT("Acilar") || Scene == TEXT("AcilarAnne"))
	{
		// Aynı yaratık, farklı bakışlar: 0 ayaklar, 1 arkadan, 2 ışığa karşı siluet, 3 sarkan el, 4 omuz üstü, 5 yukarıdan
		const bool bMother = Scene == TEXT("AcilarAnne");
		static TWeakObjectPtr<ACharacter> Who;
		static FVector CamAt, Fixed, Dir;
		static int32 Last;
		static FString Prefix;
		Last = -1;
		Prefix = bMother ? TEXT("anne") : TEXT("kosucu");
		Who = bMother ? static_cast<ACharacter*>(ANLMother::GetOrSpawn(W)) : static_cast<ACharacter*>(Find<ANLRunner>(W));
		if (!Who.IsValid()) return;
		ACameraActor* Cam = Camera(this, 40.f, 2.f);
		APointLight* Key = Lamp(W, FVector::ZeroVector, 0.f, FLinearColor(0.7f, 0.82f, 1.f), 900.f);
		APointLight* Back = Lamp(W, FVector::ZeroVector, 0.f, FLinearColor(0.62f, 0.78f, 1.f), 1500.f);
		At(this, 0.5f, [this, W, bMother]()
		{
			const FVector2D Spot = bMother ? FVector2D(1582.f, -2500.f) : FVector2D(1950.f, 330.f);
			SetActorLocation(FVector(Spot, Ground(W, Spot.X, Spot.Y, this) + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
			SetActorHiddenInGame(true);
		});
		const int32 Num = bMother ? 4 : 6;
		for (int32 i = 0; i < Num; ++i)
		{
			const float T0 = 6.f + i * (bMother ? 7.6f : 9.f);   // anne yakalamadan önce biter
			At(this, T0, [this, bMother]()
			{
				if (bMother)
				{
					ANLMother* M = CastChecked<ANLMother>(Who.Get());
					M->Vanish();
					M->Attack(this, GetActorLocation(), FVector(100.f));
				}
				else
				{
					ANLRunner* R = CastChecked<ANLRunner>(Who.Get());
					R->StopChase();
					R->StartChase(this, FTransform(FRotator::ZeroRotator, FVector(-200.f, 330.f, Ground(GetWorld(), -200.f, 330.f, this) + 100.f)));
				}
			});
			Rec(FString::Printf(TEXT("%s_a%d"), *Prefix, i), T0 + (bMother ? 2.4f : 2.f), bMother ? 4.9f : 6.5f);
		}
		CameraFn = [this, Cam, Key, Back, bMother, Num](float T, float Dt)
		{
			ACharacter* C = Who.Get();
			const int32 i = FMath::Clamp(FMath::FloorToInt((T - 6.f) / (bMother ? 7.6f : 9.f)), 0, Num - 1);
			const float S = T - 6.f - i * (bMother ? 7.6f : 9.f);
			if (!C || C->IsHidden() || S < 0.3f) return;
			UNLBodyRigComponent* Rig = C->FindComponentByClass<UNLBodyRigComponent>();
			const FVector P = C->GetActorLocation(), F = C->GetActorForwardVector(), R = C->GetActorRightVector();
			const FVector Feet = P - FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			const FVector Head = Rig ? Rig->GetBoneLocation(TEXT("head")) : P + FVector(0, 0, 70.f);
			const FVector Hand = Rig ? Rig->GetBoneLocation(TEXT("hand_r")) : P;
			const bool bNew = i != Last && S > (bMother ? 2.2f : 1.8f);
			if (bNew)
			{
				Last = i;
				Dir = F;
				const float Ahead = bMother ? 320.f : 640.f;
				Fixed = Feet + F * Ahead;
				if (i == 0) Fixed += R * 55.f;
				if (i == 2) Fixed += F * 260.f - R * 40.f;
				if (i == 5) Fixed += R * 380.f;
				Fixed.Z = Ground(GetWorld(), Fixed.X, Fixed.Y, C) + (i == 0 ? 14.f : i == 2 ? 45.f : i == 5 ? 620.f : 60.f);
			}
			if (Last != i) return;
			auto Follow = [&](const FVector& Want, float Speed) { CamAt = bNew ? Want : FMath::VInterpTo(CamAt, Want, Dt, Speed); };
			float KeyCd = 0.f, BackCd = 0.f, Fov = 40.f;
			switch (i)
			{
			case 0:   // yerde: sürünen ayaklar yaklaşır ve üstünden geçer
				CamAt = Fixed; Fov = 34.f; KeyCd = 1.6f; BackCd = 14.f;
				Place(Cam, CamAt, Feet + FVector(0, 0, 26.f) + F * 25.f, T, 0.25f);
				break;
			case 1:   // arkadan, bel hizasından
				Follow(P - F * 235.f + R * 62.f - FVector(0, 0, 22.f), 5.f); Fov = 46.f; KeyCd = 1.3f; BackCd = 0.f;
				Place(Cam, CamAt, Head + F * 220.f - FVector(0, 0, 18.f), T, 0.9f);
				break;
			case 2:   // ışığa karşı: sadece karartısı seçilir
				CamAt = Fixed; Fov = 26.f; BackCd = 60.f;
				Place(Cam, CamAt, P + FVector(0, 0, 22.f), T, 0.3f);
				break;
			case 3:   // sarkan el
				Follow(Hand + R * 58.f - F * 14.f - FVector(0, 0, 10.f), 14.f); Fov = 38.f; KeyCd = 1.1f; BackCd = 5.f;
				Place(Cam, CamAt, Hand + F * 10.f, T, 0.8f);
				break;
			case 4:   // omzunun hemen arkası
				Follow(Head - F * 88.f + R * 34.f + FVector(0, 0, 12.f), 8.f); Fov = 50.f; KeyCd = 0.9f; BackCd = 0.f;
				Place(Cam, CamAt, Head + F * 300.f - FVector(0, 0, 30.f), T, 1.2f);
				break;
			default:  // yukarıdan
				CamAt = Fixed; Fov = 38.f; BackCd = 24.f; KeyCd = 1.f;
				Place(Cam, CamAt, P, T, 0.25f);
			}
			Cam->GetCameraComponent()->SetFieldOfView(Fov);
			Key->SetActorLocation(CamAt + FVector(0, 0, 40.f));
			Key->PointLightComponent->SetIntensity(KeyCd);
			Back->SetActorLocation(P - F * 300.f + FVector(0, 0, i == 0 ? 20.f : 110.f) - R * 60.f);
			Back->PointLightComponent->SetIntensity(BackCd);
		};
		Quit(this, 6.f + Num * (bMother ? 7.6f : 9.f) - 0.1f);
	}
	else if (Scene == TEXT("Iskele"))
	{
		// İskele: şimşek çakınca Boğulmuş orada duruyor; ikinci çakmada daha yakın; üçüncüde yok
		ANLDrownedDirector* D = Find<ANLDrownedDirector>(W);
		ANLDrowned* Dr = D ? D->GetDrowned() : nullptr;
		if (!Dr) return;
		const FVector CamA(-250.f, 3350.f, 720.f), CamB(-190.f, 3390.f, 700.f);
		ACameraActor* Cam = Camera(this, 46.f, 2.6f);
		Hide();
		// Kıpırdamadan, kolları sarkık durur
		Dr->bStandStill = true;
		APointLight* Sky = Lamp(W, CamA + FVector(-250.f, 150.f, 500.f), 0.f, FLinearColor(0.72f, 0.82f, 1.f), 4500.f);
		Sky->PointLightComponent->SetVolumetricScatteringIntensity(0.f);
		At(this, 0.4f, [this, CamA]() { SetActorLocation(CamA, false, nullptr, ETeleportType::TeleportPhysics); GetCharacterMovement()->DisableMovement(); });
		// Kadrajın içindeki bir noktaya basar: kameradan o yöne bakınca değen zemin
		auto Stand = [this, W, Dr, CamA](float YawOff, float PitchOff)
		{
			const FVector Aim = ((FVector(420.f, 4130.f, 330.f) - CamA).Rotation() + FRotator(PitchOff, YawOff, 0.f)).Vector();
			FHitResult Hit;
			FCollisionQueryParams Q(TEXT("NLFilm"), false, this);
			// Görünmez duvarları ve korkulukları geç, basılabilir zemine kadar
			for (int32 k = 0; k < 12; ++k)
			{
				if (!W->LineTraceSingleByChannel(Hit, CamA + Aim * 60.f, CamA + Aim * 5000.f, ECC_Visibility, Q)) return;
				if (Hit.ImpactNormal.Z > 0.8f && Hit.GetComponent() && Hit.GetComponent()->IsVisible()) break;
				if (Hit.GetComponent()) Q.AddIgnoredComponent(Hit.GetComponent());
			}
			const FVector P = Hit.ImpactPoint + FVector(0, 0, 5.f);
			Dr->SetLookTarget(CamA);
			Dr->AppearAt(FTransform(FRotator(0.f, (CamA - P).Rotation().Yaw, 0.f), P));
			UE_LOG(LogTemp, Log, TEXT("NLTrailer: drowned stands at %s"), *P.ToCompactString());
		};
		auto Bolt = [W]() { if (ANLGameMode* GM = W->GetAuthGameMode<ANLGameMode>()) GM->NLDebugLightning(); };
		At(this, 6.f, [Stand]() { Stand(-1.f, 0.5f); });
		At(this, 8.6f, Bolt);
		At(this, 10.4f, [Stand]() { Stand(-5.f, -9.f); });
		At(this, 11.6f, Bolt);
		At(this, 13.2f, [Dr]() { Dr->Vanish(); });
		At(this, 14.6f, Bolt);
		CameraFn = [Cam, CamA, CamB, Sky](float T, float)
		{
			float I = 0.f;
			for (const float B : { 8.6f, 11.6f, 14.6f })
				for (const float P : { 0.f, 0.16f, 0.42f })
				{
					const float D = T - B - P;
					if (D >= 0.f && D < 1.2f) I = FMath::Max(I, FMath::Exp(-D * (P > 0.4f ? 4.f : 14.f)));
				}
			Sky->PointLightComponent->SetIntensity(1100.f * I);
			Place(Cam, FMath::Lerp(CamA, CamB, FMath::Clamp((T - 7.f) / 10.f, 0.f, 1.f)), FVector(420.f, 4130.f, 330.f), T, 0.3f);
		};
		Rec(TEXT("iskele"), 7.f, 9.5f);
		Quit(this, 16.8f);
	}
	else if (Scene == TEXT("Fener"))
	{
		// Oyuncunun gözü: el feneri ormanı tarar. Bir şey vardı... yok. Dönünce dibinde.
		static TWeakObjectPtr<ANLSeatedFigure> Fig;
		static TWeakObjectPtr<ASpotLight> Torch;
		static FVector Eye;
		const UNLCreatureLooks* L = GetDefault<UNLCreatureLooks>();
		const FVector2D Spot(250.f, 330.f);
		Eye = FVector(Spot, Ground(W, Spot.X, Spot.Y, this) + 160.f);
		static float Open;   // baktığı ana yön: avlu boyunca, önü açık
		Open = 0.f;
		SetActorLocation(Eye + FVector(0, 0, 400.f), false, nullptr, ETeleportType::TeleportPhysics);
		GetCharacterMovement()->DisableMovement();
		Hide();
		ANLSeatedFigure* F = W->SpawnActorDeferred<ANLSeatedFigure>(ANLSeatedFigure::StaticClass(), FTransform(Eye));
		F->bSeated = false;
		F->bReachRight = false;
		F->FinishSpawning(FTransform(Eye));
		if (UNLBodyRigComponent* R = F->FindComponentByClass<UNLBodyRigComponent>()) R->ApplyCreatureLook(L->Mother);
		F->SetActorHiddenInGame(true);
		Fig = F;
		ASpotLight* S = W->SpawnActor<ASpotLight>(Eye, FRotator::ZeroRotator);
		S->SetMobility(EComponentMobility::Movable);
		S->SpotLightComponent->SetIntensityUnits(ELightUnits::Candelas);
		S->SpotLightComponent->SetIntensity(70.f);
		S->SpotLightComponent->SetAttenuationRadius(2600.f);
		S->SpotLightComponent->SetInnerConeAngle(7.f);
		S->SpotLightComponent->SetOuterConeAngle(19.f);
		S->SpotLightComponent->SetLightColor(FLinearColor(1.f, 0.93f, 0.8f));
		S->SpotLightComponent->SetVolumetricScatteringIntensity(0.12f);
		Torch = S;
		ACameraActor* Cam = Camera(this, 62.f, 1.4f);
		auto Put = [W](float Yaw, float Dist)
		{
			ANLSeatedFigure* G = Fig.Get();
			if (!G) return;
			FVector P = Eye + FRotator(0.f, Yaw, 0.f).Vector() * Dist;
			P.Z = Ground(W, P.X, P.Y, G, Eye.Z + 60.f) + G->StandHipHeight;
			G->SetActorLocationAndRotation(P, FRotator(0.f, Yaw + 180.f, 0.f));
			G->SetActorHiddenInGame(false);
		};
		At(this, 6.5f, [Put]() { Put(Open + 4.f, 720.f); });
		At(this, 11.f, []() { if (Fig.IsValid()) Fig->SetActorHiddenInGame(true); });
		At(this, 14.6f, [Put]() { Put(Open - 88.f, 150.f); });
		CameraFn = [Cam](float T, float)
		{
			const float C = T - 7.f;
			// sağdan sola tarar, figürü geçer, durur, hızla geri döner (yok), bekler, yavaşça arkaya döner
			struct FK { float T, Yaw; };
			static const FK Keys[] = { { 0.f, 48.f }, { 2.2f, 8.f }, { 3.1f, -26.f }, { 3.6f, -28.f }, { 4.25f, 6.f }, { 6.4f, 3.f }, { 7.4f, -20.f }, { 8.9f, -86.f }, { 12.f, -88.f } };
			float Yaw = Keys[0].Yaw;
			for (int32 k = 1; k < UE_ARRAY_COUNT(Keys); ++k) if (C >= Keys[k - 1].T) Yaw = FMath::Lerp(Keys[k - 1].Yaw, Keys[k].Yaw, FMath::SmoothStep(0.f, 1.f, FMath::Clamp((C - Keys[k - 1].T) / (Keys[k].T - Keys[k - 1].T), 0.f, 1.f)));
			const FVector Loc = Eye + FVector(0, 0, 1.6f * FMath::Sin(T * 2.4f));
			// Sonda bakış göğüsten yüze ağır ağır kalkar
			const float Pitch = C < 7.4f ? -5.f : FMath::Lerp(FMath::Lerp(-5.f, -24.f, FMath::SmoothStep(7.4f, 8.8f, C)), 0.f, FMath::SmoothStep(9.1f, 10.4f, C));
			const FVector Aim = FRotator(Pitch, Open + Yaw, 0.f).Vector();
			Place(Cam, Loc, Loc + Aim * 500.f, T, 1.7f);
			if (ASpotLight* Tl = Torch.Get())
			{
				// Fener elde, göze göre biraz geriden gelir ve titrer
				const FVector HandAt = Loc + Cam->GetActorRightVector() * 22.f - FVector(0, 0, 24.f);
				const FRotator Hand = (Loc + Aim * (C > 8.f ? 150.f : 600.f) - HandAt).Rotation() + FRotator(2.f * FMath::PerlinNoise1D(T * 1.3f), 3.f * FMath::PerlinNoise1D(T * 1.1f + 9.f), 0.f);
				Tl->SetActorLocationAndRotation(HandAt, Hand);
				float I = 70.f;
				if (C > 6.3f && C < 8.9f) I *= FMath::PerlinNoise1D(T * 11.f) > -0.12f ? 0.75f : 0.04f;   // pili biter gibi
				if (C > 8.9f) I = C < 9.15f ? 1.5f : C < 10.95f ? 9.f : 0.f;
				Tl->SpotLightComponent->SetIntensity(I);
			}
			if (ANLSeatedFigure* G = Fig.Get()) if (UNLBodyRigComponent* R = G->FindComponentByClass<UNLBodyRigComponent>())
			{
				FNLBodyPoseInput& In = R->GetPoseInput();
				In.IdleArmHold = 0.f;
				In.HeavyAlpha = 0.75f;
				In.HeavyPhase = FMath::Frac(T * 0.09f + 0.1f);
				In.FaceAlpha = 1.f;
				In.FaceTarget = Loc;
				In.MouthTalk = 0.f;
				In.MouthOpen = C > 8.5f ? FMath::SmoothStep(9.3f, 10.5f, C) : 0.15f;
			}
		};
		Rec(TEXT("fener"), 7.f, 11.4f);
		Quit(this, 18.7f);
	}
	else if (Scene == TEXT("Ev2"))
	{
		// Çocuk, uzaktan ve alçaktan; ışık her titrediğinde arkasında annesi
		ANLMotherHouse* H = Find<ANLMotherHouse>(W);
		if (!H) return;
		const FVector C = H->GetChildLocation(), Fwd = H->GetActorForwardVector();
		static TWeakObjectPtr<ANLSeatedFigure> Mum;
		auto Clear = [this, W, C](const FVector& D, float Max) { FHitResult Hit; FCollisionQueryParams Q(TEXT("NLFilm"), false, this); return W->LineTraceSingleByChannel(Hit, C + FVector(0, 0, 95.f) + D * 40.f, C + FVector(0, 0, 95.f) + D * Max, ECC_Visibility, Q) ? Hit.Distance + 40.f : Max; };
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Fwd);
		const float Far = FMath::Clamp(Clear(Fwd, 480.f) - 25.f, 150.f, 400.f), Behind = Clear(-Fwd, 200.f);
		UE_LOG(LogTemp, Log, TEXT("NLTrailer: child front %.0f behind %.0f left %.0f right %.0f"), Far, Behind, Clear(-Side, 300.f), Clear(Side, 300.f));
		SetActorLocation(C + Fwd * FMath::Max(Far, 200.f) + FVector(0, 0, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
		At(this, 3.f, [this, H]() { H->StartEventNow(); GetCharacterMovement()->DisableMovement(); });
		Hide();
		const float SideSign = Clear(-Side, 300.f) > Clear(Side, 300.f) ? -1.f : 1.f;
		const FTransform MT(FRotator(0.f, Fwd.Rotation().Yaw, 0.f), C - Fwd * FMath::Clamp(Behind - 45.f, 0.f, 70.f) + Side * SideSign * (Behind < 90.f ? 75.f : 30.f) + FVector(0, 0, GetDefault<ANLSeatedFigure>()->StandHipHeight));
		ANLSeatedFigure* F = W->SpawnActorDeferred<ANLSeatedFigure>(ANLSeatedFigure::StaticClass(), MT);
		F->bSeated = false;
		F->bReachRight = false;
		F->FinishSpawning(MT);
		if (UNLBodyRigComponent* R = F->FindComponentByClass<UNLBodyRigComponent>()) R->ApplyCreatureLook(GetDefault<UNLCreatureLooks>()->Mother);
		F->SetActorHiddenInGame(true);
		Mum = F;
		ACameraActor* Cam = Camera(this, 44.f, 0.9f);
		APointLight* L = Lamp(W, C + Fwd * 120.f + FVector(0, 0, 200.f) - Side * SideSign * 60.f, 1.2f, FLinearColor(0.75f, 0.82f, 1.f), 600.f);
		CameraFn = [Cam, C, Fwd, Side, SideSign, Far, L](float T, float)
		{
			const float S = T - 8.f, K = FMath::Clamp(S / 9.f, 0.f, 1.f);
			const FVector Loc = C + Fwd * FMath::Lerp(Far, Far * 0.62f, K) - Side * SideSign * 35.f + FVector(0, 0, 38.f);
			Place(Cam, Loc, C + FVector(0, 0, FMath::Lerp(78.f, 98.f, K)) + Side * SideSign * 22.f, T, 0.4f);
			// karanlık -> anne var -> karanlık -> yok -> karanlık -> anne eğilmiş, daha yakın
			const bool bDark = (S > 3.2f && S < 3.5f) || (S > 4.0f && S < 4.35f) || (S > 6.2f && S < 6.7f) || S > 8.3f;
			const bool bMum = (S > 3.35f && S < 4.15f) || S > 6.45f;
			L->PointLightComponent->SetIntensity(bDark ? 0.f : 1.2f * (FMath::PerlinNoise1D(T * 6.f) > -0.45f ? 1.f : 0.5f));
			if (ANLSeatedFigure* G = Mum.Get())
			{
				G->SetActorHiddenInGame(!bMum);
				if (UNLBodyRigComponent* R = G->FindComponentByClass<UNLBodyRigComponent>())
				{
					FNLBodyPoseInput& In = R->GetPoseInput();
					In.IdleArmHold = 0.f;
					In.HeavyAlpha = S > 6.f ? 1.f : 0.3f;
					In.HeavyPhase = 0.05f;
					In.FaceAlpha = 1.f;
					In.FaceTarget = Loc;
					In.MouthOpen = S > 7.f ? FMath::SmoothStep(7.f, 8.1f, S) : 0.f;
				}
			}
		};
		Rec(TEXT("ev2"), 8.f, 8.8f);
		Quit(this, 17.f);
	}
	else if (Scene == TEXT("Oda"))
	{
		// Kamera odası: masaya ve monitöre yaklaşma
		ANLSecurityDesk* D = Find<ANLSecurityDesk>(W);
		if (!D) return;
		const FVector M = D->GetMonitorLocation();
		const FTransform Seat = D->GetSeatTransform();
		const FVector Back = (Seat.GetLocation() - M).GetSafeNormal2D();
		SetActorLocation(Seat.GetLocation() + Back * 60.f + FVector(0, 0, 40.f), false, nullptr, ETeleportType::TeleportPhysics);
		ACameraActor* Cam = Camera(this, 60.f, 0.6f);
		Hide();
		CameraFn = [Cam, M, Back](float T, float)
		{
			const float K = FMath::Clamp((T - 7.f) / 5.f, 0.f, 1.f);
			Place(Cam, M + Back * FMath::Lerp(190.f, 75.f, K) + FVector(0, 0, FMath::Lerp(45.f, 6.f, K)), M, T, 0.5f);
		};
		Rec(TEXT("oda"), 7.f, 5.f);
		Quit(this, 12.3f);
	}
}

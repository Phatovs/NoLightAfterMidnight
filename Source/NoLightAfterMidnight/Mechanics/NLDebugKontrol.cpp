// NoLightAfterMidnight - Test komutları: oyun sonu ekranı, ses kaydı, benzin dökme, tamirden sonra yakalanma, yüzler
#include "NLPlayerCharacter.h"
#include "NLBodyRigComponent.h"
#include "NLCreatureLooks.h"
#include "NLDrowned.h"
#include "NLDrownedDirector.h"
#include "NLFuelCan.h"
#include "NLGameMode.h"
#include "NLGenerator.h"
#include "NLMother.h"
#include "NLRunner.h"
#include "Animation/SkeletalMeshActor.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/PointLight.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "NLMotherHouse.h"
#include "NavigationSystem.h"
#include "TimerManager.h"

namespace
{
	void KAt(ANLPlayerCharacter* P, float Time, TFunction<void()> Fn)
	{
		FTimerHandle H;
		P->GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(P, [Fn]() { Fn(); }), Time, false);
	}
	void KCmd(const TCHAR* Cmd)
	{
		UWorld* W = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		if (APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr) PC->ConsoleCommand(Cmd);
	}
	void KShot(const FString& Name)
	{
		UE_LOG(LogTemp, Log, TEXT("NLDebugShots: %s"), *Name);
		KCmd(TEXT("shot showui"));
	}
	// Seviye yeniden yüklense bile çalışır
	void KAfter(float Time, TFunction<void()> Fn)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Fn](float) { Fn(); return false; }), Time);
	}
}

void ANLPlayerCharacter::NLDebugRecord(float Seconds)
{
	// Oyunun gerçek ses çıkışını Saved/NLSes.wav dosyasına yazar
	FApp::SetUnfocusedVolumeMultiplier(1.f);
	UAudioMixerBlueprintLibrary::StartRecordingOutput(this, Seconds);
	KAfter(Seconds, []()
	{
		if (UWorld* W = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr)
			UAudioMixerBlueprintLibrary::StopRecordingOutput(W, EAudioRecordingExportType::WavFile, TEXT("NLSes"), FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()));
		UE_LOG(LogTemp, Log, TEXT("NLDebugRecord: saved"));
	});
}

void ANLPlayerCharacter::NLDebugGameOver(int32 Which)
{
	// Gerçek yakalanma -> oyun sonu ekranı -> aynı gecenin yeniden başlaması
	for (TActorIterator<ANLDrownedDirector> It(GetWorld()); It; ++It) if (Which != 1) It->SetActorTickEnabled(false);
	KAt(this, 6.f, [this, Which]()
	{
		if (Which == 0) { for (TActorIterator<ANLRunner> It(GetWorld()); It; ++It) { It->DoorKill(this); break; } }
		else if (Which == 1) { for (TActorIterator<ANLDrownedDirector> It(GetWorld()); It; ++It) { It->DebugAttack(); break; } }
		else if (ANLMother* M = ANLMother::GetOrSpawn(GetWorld()))
		{
			if (Which == 3) M->ScareAsChild(this, GetActorLocation() - FVector(0.f, 0.f, 90.f), 0.58f);
			else M->Attack(this, GetActorLocation(), FVector(1.e6f));
		}
		KAfter(1.f, []() { KShot(TEXT("caught")); });
		KAfter(3.6f, []() { KShot(TEXT("game over screen")); });
		KAfter(6.f, []() { KShot(TEXT("game over screen, later")); });
		KAfter(14.f, []()
		{
			UWorld* W = GEngine->GameViewport->GetWorld();
			const ANLGameMode* GM = W->GetAuthGameMode<ANLGameMode>();
			UE_LOG(LogTemp, Log, TEXT("NLDebugGameOver: restarted time=%.1f day=%d gameover=%d"), W->GetTimeSeconds(), GM ? GM->GetCurrentDay() : -1, GM ? int32(GM->IsGameOver()) : -1);
			KShot(TEXT("after restart"));
		});
		KAfter(15.5f, []() { KCmd(TEXT("quit")); });
	});
}

void ANLPlayerCharacter::NLDebugPour()
{
	// Bidonla jeneratörün yanında YERDE durup benzin döker; önce oyuncunun gözünden, sonra dışarıdan
	ANLGenerator* Gen = nullptr;
	for (TActorIterator<ANLGenerator> It(GetWorld()); It; ++It) { Gen = *It; break; }
	ANLFuelCan* Can = nullptr;
	for (TActorIterator<ANLFuelCan> It(GetWorld()); It; ++It) { Can = *It; break; }
	if (!Gen || !Can) { UE_LOG(LogTemp, Warning, TEXT("NLDebugPour: generator/can missing")); return; }
	auto Stand = [this, Gen]()
	{
		// Ağzın çevresinde, zemini ağızdan 40-220 cm aşağıda olan ilk boş yer
		const float HH = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		FVector Best = FVector::ZeroVector, Inlet = FVector::ZeroVector;
		for (int32 i = 0; i < 24 && Best.IsZero(); ++i)
		{
			const FVector Dir = FRotator(0.f, i * 15.f, 0.f).RotateVector(-Gen->GetActorRightVector());
			Inlet = Gen->GetPourPoint(Gen->GetActorLocation() + Dir * 500.f);
			for (float D : { 75.f, 95.f, 115.f })
			{
				const FVector P = Inlet + Dir * D;
				FHitResult Hit;
				FCollisionQueryParams Q(TEXT("NLPour"), false, this);
				if (!GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 30.f), P - FVector(0, 0, 260.f), ECC_Visibility, Q) || Hit.bStartPenetrating) continue;
				const float Below = Inlet.Z - Hit.ImpactPoint.Z;
				if (Below < 40.f || Below > 220.f) continue;
				const FVector C = Hit.ImpactPoint + FVector(0, 0, HH + 4.f);
				if (GetWorld()->OverlapBlockingTestByChannel(C, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, HH), Q)) continue;
				Best = C;
				break;
			}
		}
		UE_LOG(LogTemp, Log, TEXT("NLDebugPour: inlet=%s stand=%s"), *Inlet.ToCompactString(), *Best.ToCompactString());
		if (Best.IsZero()) return;
		SetActorLocation(Best, false, nullptr, ETeleportType::TeleportPhysics);
		if (Controller) Controller->SetControlRotation((Inlet - Best - FVector(0, 0, 60.f)).Rotation());
	};
	for (TActorIterator<ANLDrownedDirector> It(GetWorld()); It; ++It) It->SetActorTickEnabled(false);
	KAt(this, 3.f, [this, Can]() { SetActorLocation(Can->GetActorLocation() + FVector(80.f, 0, 60.f), false, nullptr, ETeleportType::TeleportPhysics); });
	KAt(this, 3.6f, [this, Can]() { Can->Interact(this); });
	KAt(this, 6.f, Stand);
	KAt(this, 7.f, [this, Gen]() { UE_LOG(LogTemp, Log, TEXT("NLDebugPour: fuel before=%.1f hasCan=%d"), Gen->GetFuelPercent(), int32(HasFuelCan())); Gen->Interact(this); });
	for (float T : { 0.4f, 0.8f, 1.2f, 1.7f, 2.3f }) KAt(this, 7.f + T, []() { KShot(TEXT("pour, first person")); });
	// İkinci tur: dışarıdan
	KAt(this, 11.f, [this, Gen]()
	{
		UE_LOG(LogTemp, Log, TEXT("NLDebugPour: fuel after=%.1f"), Gen->GetFuelPercent());
		const FVector F = GetActorForwardVector(), R = GetActorRightVector();
		ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>();
		const FVector At = GetActorLocation() - F * 60.f + R * 190.f + FVector(0, 0, 60.f);
		const FVector Look = GetActorLocation() + F * 45.f + FVector(0, 0, 20.f);
		Cam->SetActorLocationAndRotation(At, (Look - At).Rotation());
		Cam->GetCameraComponent()->SetFieldOfView(65.f);
		Cam->GetCameraComponent()->bConstrainAspectRatio = false;
		APointLight* L = GetWorld()->SpawnActor<APointLight>(At + FVector(0, 0, 60.f), FRotator::ZeroRotator);
		L->SetMobility(EComponentMobility::Movable);
		L->PointLightComponent->SetIntensityUnits(ELightUnits::Candelas);
		L->PointLightComponent->SetIntensity(20.f);
		if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->SetViewTarget(Cam);
		bHasFuelCan = true;
		const FVector Pour = Gen->GetPourPoint(GetActorLocation());
		PlayHandAction(ENLHandAction::Refuel, Pour, FRotator(0.f, GetActorRotation().Yaw, 0.f), 2.8f, 0.6f, []() {});
	});
	for (float T : { 0.5f, 0.9f, 1.3f, 1.8f, 2.4f }) KAt(this, 11.f + T, []() { KShot(TEXT("pour, outside")); });
	KAt(this, 14.4f, []() { KCmd(TEXT("quit")); });
}

void ANLPlayerCharacter::NLDebugRepairCaught()
{
	// Tamirde hata -> Runner bekler -> tamir bırakılır, oyuncu kaçmaz -> Runner koşar ve yakalar
	auto Gen = [this]() -> ANLGenerator* { for (TActorIterator<ANLGenerator> It(GetWorld()); It; ++It) return *It; return nullptr; };
	auto Runner = [this]() -> ANLRunner* { for (TActorIterator<ANLRunner> It(GetWorld()); It; ++It) return *It; return nullptr; };
	auto Report = [this, Runner](const TCHAR* Tag)
	{
		const ANLRunner* R = Runner();
		const ANLGameMode* GM = GetWorld()->GetAuthGameMode<ANLGameMode>();
		UE_LOG(LogTemp, Log, TEXT("NLRepairCaught %s: mode=%d chasing=%d hidden=%d dist=%.0f gameover=%d"), Tag, int32(Mode), R ? int32(R->IsChasing()) : -1,
			R ? int32(R->IsHidden()) : -1, R ? FVector::Dist(R->GetActorLocation(), GetActorLocation()) : -1.f, GM ? int32(GM->IsGameOver()) : -1);
	};
	for (TActorIterator<ANLDrownedDirector> It(GetWorld()); It; ++It) It->SetActorTickEnabled(false);
	KAt(this, 4.f, [this, Gen]()
	{
		ANLGenerator* G = Gen();
		if (!G) return;
		SetActorLocation(G->GetActorLocation() - G->GetActorRightVector() * 260.f + FVector(0, 0, 120.f), false, nullptr, ETeleportType::TeleportPhysics);
		G->BreakDown();
	});
	KAt(this, 5.f, [this, Gen]() { if (ANLGenerator* G = Gen()) G->Interact(this); });
	KAt(this, 6.f, [this, Report]() { Report(TEXT("repairing")); KShot(TEXT("repairing")); if (ANLGameMode* GM = GetWorld()->GetAuthGameMode<ANLGameMode>()) GM->RequestRunnerChase(this); });
	KAt(this, 8.5f, [this, Report, Gen, Runner]() { Report(TEXT("mistake made, still repairing")); KShot(TEXT("still repairing")); if (ANLGenerator* G = Gen()) G->CancelRepair(); });
	static FTimerHandle Watch;
	static bool bSeen, bCaught;
	bSeen = bCaught = false;
	GetWorldTimerManager().SetTimer(Watch, FTimerDelegate::CreateWeakLambda(this, [this, Runner, Report]()
	{
		ANLRunner* R = Runner();
		const ANLGameMode* GM = GetWorld()->GetAuthGameMode<ANLGameMode>();
		if (!R || !GM) return;
		if (R->IsChasing() && Controller && !bCaught)
		{
			Controller->SetControlRotation((R->GetActorLocation() + FVector(0, 0, 40.f) - FirstPersonCamera->GetComponentLocation()).Rotation());
			if (!bSeen && FVector::Dist(R->GetActorLocation(), GetActorLocation()) < 700.f) { bSeen = true; Report(TEXT("runner close")); KShot(TEXT("runner close")); }
		}
		if (GM->IsGameOver() && !bCaught)
		{
			bCaught = true;
			Report(TEXT("caught"));
			for (float T : { 0.2f, 0.6f, 1.1f }) KAfter(T, []() { KShot(TEXT("grabbed")); });
			KAfter(3.5f, []() { KShot(TEXT("game over")); });
			KAfter(4.5f, []() { KCmd(TEXT("quit")); });
		}
	}), 0.05f, true, 9.f);
	KAt(this, 50.f, [Report]() { Report(TEXT("never caught")); KCmd(TEXT("quit")); });
}

void ANLPlayerCharacter::NLDebugFaces(int32 Mouth)
{
	// Beş yüz yakından. Mouth 0: kapalı, 1: açık (çığlık)
	static const TCHAR* Names[] = { TEXT("Runner"), TEXT("Drowned"), TEXT("Mother"), TEXT("Saboteur"), TEXT("Child") };
	const UNLCreatureLooks* L = GetDefault<UNLCreatureLooks>();
	const TSoftObjectPtr<USkeletalMesh> Meshes[] = { L->Runner.Mesh, L->Drowned.Mesh, L->Mother.Mesh, L->Saboteur.Mesh, L->Child.Mesh };
	const FVector Origin = GetActorLocation() + FVector(0.f, 0.f, 4000.f);
	ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>();
	Cam->GetCameraComponent()->SetFieldOfView(30.f);
	Cam->GetCameraComponent()->bConstrainAspectRatio = false;
	if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->SetViewTarget(Cam);
	for (int32 i = 0; i < 5; ++i)
	{
		USkeletalMesh* M = Meshes[i].LoadSynchronous();
		if (!M) continue;
		const FVector At = Origin + FVector(0.f, i * 600.f, 0.f);
		ASkeletalMeshActor* A = GetWorld()->SpawnActor<ASkeletalMeshActor>(At, FRotator(0.f, 90.f, 0.f));
		USkeletalMeshComponent* C = A->GetSkeletalMeshComponent();
		UPoseableMeshComponent* P = NewObject<UPoseableMeshComponent>(A);
		P->SetupAttachment(C);
		P->RegisterComponent();
		P->SetSkinnedAssetAndUpdate(M);
		P->SetForcedLOD(1);
		P->bForceMipStreaming = true;
		for (float X : { -110.f, 110.f })
		{
			APointLight* Lamp = GetWorld()->SpawnActor<APointLight>(At + FVector(X * 0.8f - 90.f, X, 190.f), FRotator::ZeroRotator);
			Lamp->SetMobility(EComponentMobility::Movable);
			Lamp->PointLightComponent->SetIntensityUnits(ELightUnits::Candelas);
			Lamp->PointLightComponent->SetIntensity(X < 0.f ? 6.f : 2.5f);
			Lamp->PointLightComponent->SetAttenuationRadius(500.f);
		}
		for (int32 V = 0; V < 2; ++V)
		{
			const float T = 6.f + i * 1.6f + V * 0.8f;
			KAt(this, T, [Cam, P, V, Mouth]()
			{
				if (Mouth && P->GetBoneIndex(TEXT("jaw")) != INDEX_NONE) UNLBodyRigComponent::OpenJaw(P, Mouth * 0.5f);
				const FVector Head = P->GetBoneLocation(TEXT("head")) + FVector(0.f, 0.f, 3.f);
				const FVector Dir = V ? FVector(-0.75f, 0.62f, -0.05f) : FVector(-1.f, 0.f, 0.f);
				Cam->SetActorLocationAndRotation(Head + Dir * 75.f, (-Dir).Rotation());
			});
			KAt(this, T + 0.55f, [i, V]() { KShot(FString::Printf(TEXT("face %s %d"), Names[i], V)); });
		}
	}
	KAt(this, 14.8f, []() { KCmd(TEXT("quit")); });
}

void ANLPlayerCharacter::NLDebugRoutes(int32 Count, int32 Where)
{
	for (TActorIterator<ANLDrownedDirector> It(GetWorld()); It; ++It) It->SetActorTickEnabled(false);
	struct FRun { TWeakObjectPtr<ANLRunner> R; FVector From, Last; float Still = 0.f, Time = 0.f; bool bInside = false, bDone = false; };
	TSharedRef<TArray<FRun>> Runs = MakeShared<TArray<FRun>>();
	KAt(this, 2.f, [this, Count, Where, Runs]()
	{
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		ANLMotherHouse* House = nullptr;
		for (TActorIterator<ANLMotherHouse> It(GetWorld()); It; ++It) { House = *It; break; }
		FVector Place = GetActorLocation();
		if (Where == 1 && House) Place = House->GetChildLocation() + FVector(150.f, 0.f, 100.f);
		else for (TActorIterator<ANLGenerator> It(GetWorld()); It; ++It) { Place = It->GetActorLocation() - It->GetActorRightVector() * 260.f + FVector(0.f, 0.f, 120.f); break; }
		SetActorLocation(Place, false, nullptr, ETeleportType::TeleportPhysics);
		FNavLocation P;
		if (!Nav || !Nav->ProjectPointToNavigation(Place, P, FVector(200.f, 200.f, 400.f))) { UE_LOG(LogTemp, Warning, TEXT("NLRota: player is off the NavMesh")); return; }
		TArray<FVector> Starts;
		int32 Inside = 0;
		for (int32 i = 0; i < 4000 && Starts.Num() < Count; ++i)
		{
			FNavLocation Q;
			// Üçte biri evin içinden (oyuncu dışarıdayken)
			const bool bWantInside = Where == 0 && House && Inside < Count / 3 && i < 2000;
			if (!Nav->GetRandomReachablePointInRadius(bWantInside ? House->GetChildLocation() : P.Location, bWantInside ? 900.f : 2600.f, Q) || FVector::Dist2D(Q.Location, P.Location) < 700.f) continue;
			if (bWantInside && !House->IsInsideHouse(Q.Location + FVector(0.f, 0.f, 50.f))) continue;
			const bool bIn = House && House->IsInsideHouse(Q.Location + FVector(0.f, 0.f, 50.f));
			if (bIn && Inside >= Count / 3) continue;
			if (Starts.ContainsByPredicate([&Q](const FVector& V) { return FVector::Dist(V, Q.Location) < 150.f; })) continue;
			Inside += bIn ? 1 : 0;
			Starts.Add(Q.Location);
		}
		for (const FVector& L : Starts)
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ANLRunner* R = GetWorld()->SpawnActor<ANLRunner>(ANLRunner::StaticClass(), FTransform(FVector(0.f, 0.f, -20000.f)), SP);
			if (!R) continue;
			if (!R->GetController()) R->SpawnDefaultController();
			R->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			FRun& N = Runs->AddDefaulted_GetRef();
			N.R = R;
			N.From = N.Last = L;
			N.bInside = House && House->IsInsideHouse(L + FVector(0.f, 0.f, 50.f));
			R->StartChase(this, FTransform(L + FVector(0.f, 0.f, 92.f)));
		}
		UE_LOG(LogTemp, Log, TEXT("NLRota: %d runners, %d of them inside the house, player at %s"), Runs->Num(), Inside, *Place.ToCompactString());
	});
	static FTimerHandle Watch;
	GetWorldTimerManager().SetTimer(Watch, FTimerDelegate::CreateWeakLambda(this, [this, Runs]()
	{
		for (int32 i = 0; i < Runs->Num(); ++i)
		{
			FRun& N = (*Runs)[i];
			ANLRunner* R = N.R.Get();
			if (!R || N.bDone) continue;
			N.Time += 0.25f;
			const FVector L = R->GetActorLocation();
			if (FVector::Dist(L, GetActorLocation()) < 260.f)
			{
				N.bDone = true;
				R->StopChase();
				UE_LOG(LogTemp, Log, TEXT("NLRota: %02d arrived in %.1f s (from %s, inside=%d)"), i, N.Time, *N.From.ToCompactString(), int32(N.bInside));
				continue;
			}
			N.Still = FVector::Dist2D(L, N.Last) < 12.f ? N.Still + 0.25f : 0.f;
			N.Last = L;
			if (!FMath::IsNearlyEqual(N.Still, 1.5f, 0.01f)) continue;
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(NLRota), false, R);
			const FVector Dir = R->GetActorForwardVector();
			GetWorld()->SweepSingleByChannel(Hit, L + FVector(0.f, 0.f, 5.f), L + Dir * 60.f + FVector(0.f, 0.f, 5.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(33.f, 80.f), Q);
			UE_LOG(LogTemp, Warning, TEXT("NLRota: %02d STUCK at %s yaw %.0f after %.1f s (from %s, inside=%d) blocked by %s / %s start=%d normal=%s"), i, *L.ToCompactString(), R->GetActorRotation().Yaw, N.Time, *N.From.ToCompactString(), int32(N.bInside),
				*GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()), int32(Hit.bStartPenetrating), *Hit.ImpactNormal.ToCompactString());
		}
	}), 0.25f, true, 2.5f);
	KAt(this, 40.f, [this, Runs]()
	{
		int32 Done = 0;
		for (int32 i = 0; i < Runs->Num(); ++i)
		{
			const FRun& N = (*Runs)[i];
			Done += N.bDone ? 1 : 0;
			if (!N.bDone && N.R.IsValid()) UE_LOG(LogTemp, Warning, TEXT("NLRota: %02d NEVER arrived, at %s (from %s, inside=%d)"), i, *N.R->GetActorLocation().ToCompactString(), *N.From.ToCompactString(), int32(N.bInside));
		}
		UE_LOG(LogTemp, Log, TEXT("NLRota: %d of %d arrived"), Done, Runs->Num());
		KCmd(TEXT("quit"));
	});
}

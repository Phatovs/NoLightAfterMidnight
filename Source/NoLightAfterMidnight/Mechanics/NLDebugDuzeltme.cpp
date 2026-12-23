// NoLightAfterMidnight - Test komutları (oyuncu karakterinin Exec fonksiyonları): masa odağı, jeneratör paneli, jumpscare
#include "NLPlayerCharacter.h"
#include "NLBodyRigComponent.h"
#include "NLDrawer.h"
#include "NLDrowned.h"
#include "NLDrownedDirector.h"
#include "NLFuseBox.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "NLFlashlightCharger.h"
#include "NLFlashlightComponent.h"
#include "NLGenerator.h"
#include "NLLurker.h"
#include "NLMother.h"
#include "NLRunner.h"
#include "NLSaboteur.h"
#include "NLSecurityCamera.h"
#include "NLSecurityDesk.h"
#include "Camera/CameraComponent.h"
#include "Animation/SkeletalMeshActor.h"
#include "Camera/CameraActor.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInterface.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "AnimationRuntime.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/PointLight.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

extern bool GNLFilming;

namespace
{
	void NLAt(ANLPlayerCharacter* P, float Time, TFunction<void()> Fn)
	{
		FTimerHandle H;
		P->GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(P, [Fn]() { Fn(); }), Time, false);
	}
	void NLShot(ANLPlayerCharacter* P, const FString& Name)
	{
		if (GNLFilming) return;
		UE_LOG(LogTemp, Log, TEXT("NLDebugShots: %s"), *Name);
		if (APlayerController* PC = Cast<APlayerController>(P->GetController())) PC->ConsoleCommand(TEXT("shot showui"));
	}
	void NLQuit(ANLPlayerCharacter* P)
	{
		if (APlayerController* PC = Cast<APlayerController>(P->GetController())) PC->ConsoleCommand(TEXT("quit"));
	}
}

void ANLPlayerCharacter::NLDebugDesk()
{
	ANLSecurityDesk* Desk = nullptr;
	for (TActorIterator<ANLSecurityDesk> It(GetWorld()); It; ++It) { Desk = *It; break; }
	if (!Desk) { UE_LOG(LogTemp, Warning, TEXT("NLDebugDesk: no desk")); return; }
	TArray<ANLDrawer*> Drawers;
	for (TActorIterator<ANLDrawer> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), Desk->GetActorLocation()) < 180.f) Drawers.Add(*It);
	}
	FVector Mid = FVector::ZeroVector;
	for (ANLDrawer* D : Drawers) Mid += D->GetFrontPoint() / Drawers.Num();
	const FVector Out = -Desk->GetActorForwardVector();   // sandalye tarafı
	const FVector Side = Desk->GetActorRightVector();
	const float Eye = GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f + Desk->GetFloorZ();
	struct FCase { FVector Stand; FVector Aim; AActor* Want; FString Name; };
	TArray<FCase> Cases;
	// Duruşlar: önünde yakın/uzak, iki ucunda, iki köşesinde
	const TPair<FVector, FString> Stands[] = {
		{ Mid + Out * 95.f, TEXT("front") }, { Mid + Out * 150.f + Side * 60.f, TEXT("front-right") }, { Mid + Out * 150.f - Side * 60.f, TEXT("front-left") },
		{ Mid + Out * 75.f + Side * 130.f, TEXT("corner-right") }, { Mid + Out * 75.f - Side * 130.f, TEXT("corner-left") } };
	TArray<FBox> Sit;
	Desk->GetSitTargets(Sit);
	for (const TPair<FVector, FString>& S : Stands)
	{
		for (ANLDrawer* D : Drawers) Cases.Add({ S.Key, FVector::ZeroVector, D, S.Value });
		Cases.Add({ S.Key, Desk->GetMonitorLocation(), Desk, S.Value + TEXT(" monitor") });
		Cases.Add({ S.Key, Sit[0].GetCenter(), Desk, S.Value + TEXT(" chair") });
	}
	// Tablaya bakınca oturma seçilmemeli (qvio'nun ekran görüntüsündeki duruş)
	for (float X : { -1.f, 1.f })
	{
		Cases.Add({ Mid + Out * 45.f + Side * 145.f * X, Mid - Out * 35.f + Side * 55.f * X + FVector(0.f, 0.f, 28.f), nullptr, TEXT("table top") });
		Cases.Add({ Mid + Out * 45.f + Side * 145.f * X, Mid - Out * 20.f + FVector(0.f, 0.f, 28.f), nullptr, TEXT("table middle") });
	}
	// Her duruşta bir kez yerleş, sonra bütün bakışları aynı karede dene
	float T = 1.f;
	for (int32 Pass = 0; Pass < 2; ++Pass)   // 0: hepsi kapalı, 1: hepsi açık
	{
		NLAt(this, T, [Drawers, Pass]() { for (ANLDrawer* D : Drawers) D->SetOpen(Pass == 1, true); });
		T += 0.2f;
		for (int32 i = 0; i < Cases.Num(); )
		{
			int32 End = i + 1;
			while (End < Cases.Num() && Cases[End].Stand.Equals(Cases[i].Stand, 1.f)) ++End;
			TArray<FCase> Group(&Cases[i], End - i);
			i = End;
			NLAt(this, T, [this, Group, Eye, Mid]() { SetActorLocation(FVector(Group[0].Stand.X, Group[0].Stand.Y, Eye), false, nullptr, ETeleportType::TeleportPhysics); if (Controller) Controller->SetControlRotation((Mid - Group[0].Stand).Rotation() + FRotator(-30.f, 0.f, 0.f)); });
			NLAt(this, T + 0.9f, [this, Group, Pass, Desk]()
			{
				for (const FCase& C : Group)
				{
					const ANLDrawer* D = Cast<ANLDrawer>(C.Want);
					const FVector E = FirstPersonCamera->GetComponentLocation();
					const FVector Aim = D ? D->GetFrontPoint() : C.Aim;
					if (Controller) Controller->SetControlRotation((Aim - E).Rotation());
					UpdateFocus();
					AActor* F = GetFocusedActor();
					FHitResult Hit;
					FCollisionQueryParams Q(SCENE_QUERY_STAT(NLDebugDesk), false, this);
					GetWorld()->LineTraceSingleByChannel(Hit, E, E + (Aim - E).GetSafeNormal() * InteractDistance, ECC_Visibility, Q);
					const bool bOk = C.Want ? F == C.Want : F != Desk;
					UE_LOG(LogTemp, Log, TEXT("NLDebugDesk: %s [%s] want=%s got=%s '%s' %s | dist %.0f, line hits %s.%s"), Pass ? TEXT("open") : TEXT("closed"), *C.Name, *GetNameSafe(C.Want), *GetNameSafe(F), *GetCurrentInteractPrompt().ToString(), bOk ? TEXT("OK") : TEXT("WRONG"),
						FVector::Dist(E, Aim), *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()));
				}
			});
			// Ekran görüntüsü: grubun ilk bakışı
			NLAt(this, T + 0.95f, [this, Group]() { const ANLDrawer* D = Cast<ANLDrawer>(Group[0].Want); if (Controller) Controller->SetControlRotation(((D ? D->GetFrontPoint() : Group[0].Aim) - FirstPersonCamera->GetComponentLocation()).Rotation()); });
			NLAt(this, T + 1.7f, [this, Group]() { NLShot(this, Group[0].Name); });
			T += 2.1f;
		}
	}
	NLAt(this, T + 0.6f, [this]() { NLQuit(this); });
}

void ANLPlayerCharacter::NLDebugRepairPanel()
{
	ANLGenerator* G = nullptr;
	for (TActorIterator<ANLGenerator> It(GetWorld()); It; ++It) { G = *It; break; }
	if (!G) return;
	const FBox B = G->GetComponentsBoundingBox();
	auto Stand = [this, G, B](const FVector& Dir, float Along)
	{
		const FVector P = B.GetCenter() + Dir * (FMath::Abs(FVector::DotProduct(B.GetExtent(), Dir.GetAbs())) + 75.f) + G->GetActorForwardVector() * Along;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(NLDebugPanel), false, this);
		Q.AddIgnoredActor(G);
		GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 100.f), P - FVector(0, 0, 600.f), ECC_Visibility, Q);
		SetActorLocation(FVector(P.X, P.Y, (Hit.bBlockingHit ? Hit.ImpactPoint.Z : B.Min.Z) + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (Controller) Controller->SetControlRotation((B.GetCenter() - GetActorLocation()).Rotation());
	};
	const FVector Front = G->GetActorRightVector();
	NLAt(this, 0.6f, [G]() { G->BreakDown(); });
	NLAt(this, 0.8f, [Stand, Front]() { Stand(Front, 100.f); });
	NLAt(this, 1.6f, [this, G]() { UE_LOG(LogTemp, Log, TEXT("NLDebugRepairPanel: focus=%s"), *GetNameSafe(GetFocusedActor())); G->Interact(this); });
	NLAt(this, 3.0f, [this, G]() { UE_LOG(LogTemp, Log, TEXT("NLDebugRepairPanel: front panel=%d needle=%.2f zone=%.2f+%.2f"), G->IsRepairPanelInUse(), G->GetNeedlePosition(), G->GetZoneStart(), G->GetZoneWidth()); NLShot(this, TEXT("panel")); });
	// Doğru vuruş: ibre bölgedeyken SPACE
	TSharedRef<int32> Hits = MakeShared<int32>(0);
	FTimerHandle Poll;
	NLAt(this, 3.6f, [this, G, Hits]()
	{
		FTimerHandle H;
		GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, G, Hits]()
		{
			if (*Hits >= 2 || !G->IsBeingRepaired()) return;
			const float N = G->GetNeedlePosition();
			if (N > G->GetZoneStart() + 0.02f && N < G->GetZoneStart() + G->GetZoneWidth() - 0.02f) { ++*Hits; OnSpace(); UE_LOG(LogTemp, Log, TEXT("NLDebugRepairPanel: hit, progress %.2f"), G->GetRepairProgress()); }
		}), 0.01f, true);
	});
	NLAt(this, 9.f, [this]() { NLShot(this, TEXT("panel after hits")); });
	NLAt(this, 9.6f, [G]() { G->CancelRepair(); });
	NLAt(this, 9.8f, [Stand, Front]() { Stand(-Front, 0.f); });
	NLAt(this, 10.6f, [this, G]() { G->Interact(this); });
	NLAt(this, 11.8f, [this, G]() { UE_LOG(LogTemp, Log, TEXT("NLDebugRepairPanel: behind panel=%d (0 = HUD bar)"), G->IsRepairPanelInUse()); NLShot(this, TEXT("behind")); });
	NLAt(this, 12.8f, [this]() { NLQuit(this); });
}

void ANLPlayerCharacter::NLDebugScare(int32 Which)
{
	// Anne önce çığlık atar (0,9 sn): erken başlat ki yakalama aynı karelere denk gelsin
	NLAt(this, Which == 2 ? 6.1f : 7.f, [this, Which]()
	{
		if (Which == 0) { for (TActorIterator<ANLRunner> It(GetWorld()); It; ++It) { It->DoorKill(this); break; } }
		else if (Which == 1) { for (TActorIterator<ANLDrowned> It(GetWorld()); It; ++It) { It->PerformJumpscare(Cast<APlayerController>(GetController())); break; } }
		else if (Which == 4) { for (TActorIterator<ANLLurker> It(GetWorld()); It; ++It) { It->DebugAttack(); break; } }
		else if (ANLMother* M = ANLMother::GetOrSpawn(GetWorld())) 
		{
			if (Which == 3) M->ScareAsChild(this, GetActorLocation() - FVector(0.f, 0.f, 90.f), 0.58f);
			else M->Attack(this, GetActorLocation(), FVector(1.e6f));   // evin dışı yok: çığlıktan sonra doğrudan yakalar
		}
	});
	// Yüz ve eller kameraya göre nerede (cm: ileri, sağ, yukarı)
	for (float T : { 1.1f, 1.25f, 1.4f, 1.6f, 1.75f, 1.9f, 2.f, 2.2f }) NLAt(this, 6.f + T, [this, T]()
	{
		const FTransform Cam(Controller ? Controller->GetControlRotation() : FRotator::ZeroRotator, FirstPersonCamera->GetComponentLocation());
		for (TObjectIterator<UNLBodyRigComponent> It; It; ++It)
		{
			if (It->GetWorld() != GetWorld() || It->GetOwner() == this || FVector::Dist(It->GetSocketLocation(TEXT("head")), Cam.GetLocation()) > 200.f) continue;
			UE_LOG(LogTemp, Log, TEXT("NLDebugScare: %.2f %s scale=%.2f actorZ=%.1f pelvis=%s head=%s hand_l=%s hand_r=%s"), T, *It->GetOwner()->GetName(), It->GetComponentScale().Z, It->GetOwner()->GetActorLocation().Z - Cam.GetLocation().Z, *Cam.InverseTransformPosition(It->GetSocketLocation(TEXT("pelvis"))).ToCompactString(),
				*Cam.InverseTransformPosition(It->GetSocketLocation(TEXT("head"))).ToCompactString(), *Cam.InverseTransformPosition(It->GetSocketLocation(TEXT("hand_l"))).ToCompactString(), *Cam.InverseTransformPosition(It->GetSocketLocation(TEXT("hand_r"))).ToCompactString());
		}
		if (T == 1.25f || T == 1.6f || T == 2.2f) NLShot(this, TEXT("scare"));
	});
	NLAt(this, 8.6f, [this]() { NLQuit(this); });
}

void ANLPlayerCharacter::NLDebugAttacks(int32 Which)
{
	// 10-13: sırayla değil, oyundaki gibi rastgele
	const bool bRandom = Which >= 10;
	Which %= 10;
	const int32 Count = Which == 3 ? 4 : 6;
	for (TActorIterator<ANLDrownedDirector> It(GetWorld()); It; ++It) It->SetActorTickEnabled(false);
	for (int32 i = 0; i < Count; ++i)
	{
		const float Start = 5.f + i * 2.6f;
		NLAt(this, Start, [this, Which, i, bRandom]()
		{
			APlayerController* PC = Cast<APlayerController>(GetController());
			FNLJumpscareGrab::DebugNextAttack = bRandom ? INDEX_NONE : i;
			if (Which == 0) { for (TActorIterator<ANLRunner> It(GetWorld()); It; ++It) { It->BeginGrab(PC); break; } }
			else if (Which == 1) { for (TActorIterator<ANLDrowned> It(GetWorld()); It; ++It) { It->PerformJumpscare(PC); break; } }
			else if (ANLMother* M = ANLMother::GetOrSpawn(GetWorld())) M->DebugGrab(PC, Which == 3, 0.58f);
		});
		for (const float S : { 0.2f, 0.45f, 0.7f, 0.95f, 1.35f }) NLAt(this, Start + S, [this]() { NLShot(this, TEXT("attack")); });
	}
	NLAt(this, 5.6f + Count * 2.6f, [this]() { NLQuit(this); });
}

void ANLPlayerCharacter::NLDebugCamDrowned(int32 From, int32 To)
{
	static int32 Cam, Last, Step;
	static float Clock;
	static FTimerHandle Poll;
	Cam = From; Last = To; Step = 0; Clock = 0.f;
	NLAt(this, 1.f, [this]()
	{
		for (TActorIterator<ANLSecurityDesk> It(GetWorld()); It; ++It)
		{
			const FTransform Seat = It->GetSeatTransform();
			SetActorLocation(Seat.GetLocation() - Seat.GetRotation().GetForwardVector() * 60.f + FVector(0, 0, 20.f), false, nullptr, ETeleportType::TeleportPhysics);
			SitAtDesk(*It);
			// Kameralar jeneratöre / sigortaya ne kadar uzak (yürüyerek)
			for (int32 i = 0; i < It->GetCameras().Num(); ++i)
			{
				const ANLSecurityCamera* C = It->GetCameras()[i];
				if (!C) continue;
				FString S;
				auto Add = [&](AActor* A)
				{
					FNavLocation P;
					const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
					const FVector Spot = C->GetDrownedSpawnTransform().GetLocation();
					const bool bOn = Nav && Nav->ProjectPointToNavigation(A->GetComponentsBoundingBox().GetCenter(), P, FVector(300.f, 300.f, 500.f));
					const UNavigationPath* Path = bOn ? UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Spot, P.Location) : nullptr;
					S += FString::Printf(TEXT(" | %s path=%.0f%s"), *A->GetName(), Path && Path->IsValid() ? Path->GetPathLength() : -1.f, Path && Path->IsPartial() ? TEXT(" partial") : TEXT(""));
				};
				for (TActorIterator<ANLGenerator> G(GetWorld()); G; ++G) Add(*G);
				for (TActorIterator<ANLFuseBox> F(GetWorld()); F; ++F) Add(*F);
				UE_LOG(LogTemp, Log, TEXT("NLCamInfo %d '%s' at %s%s"), i, *C->GetLocationLabel().ToString(), *C->GetActorLocation().ToCompactString(), *S);
			}
			break;
		}
	});
	GetWorldTimerManager().SetTimer(Poll, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		Clock += 0.05f;
		ANLSecurityDesk* D = CurrentDesk.Get();
		ANLDrownedDirector* Dir = nullptr;
		for (TActorIterator<ANLDrownedDirector> It(GetWorld()); It; ++It) { Dir = *It; break; }
		if (!D || !Dir || !Dir->GetDrowned()) return;
		auto Next = [](int32 S) { Step = S; Clock = 0.f; };
		if (Step == 0)
		{
			if (Clock < (Cam == 0 ? 3.f : 1.f)) return;
			if (Cam > Last || !D->GetCameras().IsValidIndex(Cam)) { NLQuit(this); return; }
			if (D->GetActiveIndex() != Cam) D->SwitchToCamera(Cam);
			Dir->DebugAppear(Cam);
			Next(1);
		}
		else if (Step == 1) { if (Clock > 2.2f) { NLShot(this, FString::Printf(TEXT("cam %d coming"), Cam)); Next(2); } }
		else if (Step == 2) { if (Dir->GetDrowned()->HasArrived() || Clock > 22.f) Next(3); }
		else if (Step == 3) { if (Clock > 1.2f) { NLShot(this, FString::Printf(TEXT("cam %d waiting"), Cam)); Next(4); } }
		else if (Step == 4) { if (Clock > 2.9f) { NLShot(this, FString::Printf(TEXT("cam %d waiting 2"), Cam)); Next(5); } }
		else if (Step == 5) { if (Clock > 0.3f) { OnSpace(); UE_LOG(LogTemp, Log, TEXT("NLDebugCamDrowned: flash cam %d, state=%d"), Cam, int32(Dir->GetState())); Next(6); } }
		else if (Step == 6) { if (Clock > 0.6f) { NLShot(this, FString::Printf(TEXT("cam %d flashed"), Cam)); Next(7); } }
		else if (Step == 7) { if (Clock > (Cam == Last ? 7.f : 0.7f)) { NLShot(this, FString::Printf(TEXT("cam %d flashed 2"), Cam)); ++Cam; Next(0); } }
	}), 0.05f, true);
}

void ANLPlayerCharacter::NLDebugCamFlash(int32 Camera, int32 First, int32 Last)
{
	static int32 R, End, Cam, Step, Shots;
	static float Clock, Shot;
	static FTimerHandle Poll;
	static FVector LastPelvis;
	static float LastYaw;
	R = First; End = Last; Cam = Camera; Step = Shots = 0; Clock = 0.f;
	NLAt(this, 1.f, [this]()
	{
		for (TActorIterator<ANLSecurityDesk> It(GetWorld()); It; ++It)
		{
			const FTransform Seat = It->GetSeatTransform();
			SetActorLocation(Seat.GetLocation() - Seat.GetRotation().GetForwardVector() * 60.f + FVector(0, 0, 20.f), false, nullptr, ETeleportType::TeleportPhysics);
			SitAtDesk(*It);
			break;
		}
	});
	GetWorldTimerManager().SetTimer(Poll, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		const float Dt = 1.f / 30.f;
		Clock += Dt;
		ANLSecurityDesk* D = CurrentDesk.Get();
		ANLDrownedDirector* Dir = nullptr;
		for (TActorIterator<ANLDrownedDirector> It(GetWorld()); It; ++It) { Dir = *It; break; }
		if (!D || !Dir || !Dir->GetDrowned()) return;
		ANLDrowned* Dr = Dir->GetDrowned();
		const int32 Num = FMath::Max(1, D->GetCameras().Num());
		const int32 C = Cam >= 0 ? Cam : R % Num;
		const UNLBodyRigComponent* Rig = Dr->FindComponentByClass<UNLBodyRigComponent>();
		if (Step == 0)
		{
			if (Clock < (R == 0 ? 4.f : 0.6f)) return;
			if (R > End) { NLQuit(this); return; }
			if (D->GetActiveIndex() != C) D->SwitchToCamera(C);
			Dir->DebugStand(C);
			Dr->DebugNextReaction = R;
			Step = 1; Clock = 0.f;
		}
		else if (Step == 1 && Clock > 2.4f)
		{
			OnSpace();
			Step = 2; Clock = 0.f; Shot = 0.f; Shots = 0;
			LastPelvis = Rig->GetBoneLocation(TEXT("pelvis"));
			LastYaw = Dr->GetActorRotation().Yaw;
		}
		else if (Step == 2)
		{
			const bool bShown = Dr->IsShown();
			if (bShown)
			{
				const FVector P = Rig->GetBoneLocation(TEXT("pelvis"));
				const FVector Side = Rig->GetBoneLocation(TEXT("thigh_r")) - Rig->GetBoneLocation(TEXT("thigh_l"));
				const float Yaw = FVector::CrossProduct(Side, FVector::UpVector).Rotation().Yaw;
				const float Turn = Clock < 0.05f ? 0.f : FMath::Abs(FRotator::NormalizeAxis(Yaw - LastYaw));
				const float Ground = Dr->GetActorLocation().Z - Dr->GetSimpleCollisionHalfHeight();
				const float Low = FMath::Min(Rig->GetBoneLocation(TEXT("ball_l")).Z, Rig->GetBoneLocation(TEXT("ball_r")).Z) - Ground;
				FVector2D H(9.f, 9.f);
				D->GetCameras()[C]->ProjectToFeed(Rig->GetBoneLocation(TEXT("head")), H);
				UE_LOG(LogTemp, Log, TEXT("NLIsik r=%d cam=%d t=%.2f st=%d kalca=%.1f donus=%.1f ayak=%.1f kafa=(%.2f %.2f) aktorHiz=%.0f"), R, C + 1, Clock, int32(Dir->GetState()), FVector::Dist(P, LastPelvis), Turn, Low, H.X, H.Y, FVector::Dist2D(P, LastPelvis) / Dt);
				LastPelvis = P; LastYaw = Yaw;
			}
			if (Clock >= Shot && Shots < 16) { NLShot(this, FString::Printf(TEXT("isik %d"), R)); Shot += 0.5f; ++Shots; }
			if (Shots >= 16) { ++R; Step = 0; Clock = 0.f; if (Dr->IsShown()) Dr->Vanish(); }
		}
	}), 1.f / 30.f, true);
}

void ANLPlayerCharacter::NLDebugCamSaboteur(int32 Which)
{
	static FTimerHandle Poll;
	static float Clock;
	Clock = 0.f;
	NLAt(this, 1.f, [this]()
	{
		for (TActorIterator<ANLSecurityDesk> It(GetWorld()); It; ++It)
		{
			const FTransform Seat = It->GetSeatTransform();
			SetActorLocation(Seat.GetLocation() - Seat.GetRotation().GetForwardVector() * 60.f + FVector(0, 0, 20.f), false, nullptr, ETeleportType::TeleportPhysics);
			SitAtDesk(*It);
			break;
		}
	});
	NLAt(this, 3.5f, [this, Which]()
	{
		AActor* T = nullptr;
		if (Which == 0) { for (TActorIterator<ANLGenerator> It(GetWorld()); It; ++It) { T = *It; break; } }
		else for (TActorIterator<ANLFuseBox> It(GetWorld()); It; ++It) { T = *It; break; }
		ANLSecurityDesk* D = CurrentDesk.Get();
		if (!T || !D) return;
		// Hedefe en yakın kamera
		int32 Best = 0;
		for (int32 i = 0; i < D->GetCameras().Num(); ++i)
			if (D->GetCameras()[i] && FVector::Dist(D->GetCameras()[i]->GetActorLocation(), T->GetActorLocation()) < FVector::Dist(D->GetCameras()[Best]->GetActorLocation(), T->GetActorLocation())) Best = i;
		if (D->GetActiveIndex() != Best) D->SwitchToCamera(Best);
		UE_LOG(LogTemp, Log, TEXT("NLDebugCamSaboteur: %s watched by camera %d, %.0f cm away"), *T->GetName(), Best, FVector::Dist(D->GetCameras()[Best]->GetActorLocation(), T->GetActorLocation()));
		ANLSaboteur::RequestSabotage(GetWorld(), T, []() {});
		GetWorldTimerManager().SetTimer(Poll, FTimerDelegate::CreateWeakLambda(this, [this, Best]()
		{
			Clock += 1.3f;
			const ANLSaboteur* S = ANLSaboteur::Preload(GetWorld());
			const ANLSecurityDesk* Dk = CurrentDesk.Get();
			if (!S || !Dk || !S->IsBusy() || Clock > 75.f) { NLQuit(this); return; }
			const bool bSeen = Dk->GetCameras()[Best]->CanSee(S->GetActorLocation() + FVector(0.f, 0.f, 20.f), S);
			UE_LOG(LogTemp, Log, TEXT("NLDebugCamSaboteur: %.1f s state=%d on camera=%d"), Clock, S->GetDebugState(), bSeen ? 1 : 0);
			if (bSeen) NLShot(this, TEXT("saboteur on camera"));
		}), 1.3f, true);
	});
}

void ANLPlayerCharacter::NLDebugFollow(int32 Which)
{
	static TWeakObjectPtr<ACharacter> C;
	C = nullptr;
	if (Which == 1) C = ANLMother::GetOrSpawn(GetWorld());
	else for (TActorIterator<ANLRunner> It(GetWorld()); It; ++It) { C = *It; break; }
	if (!C.IsValid()) { UE_LOG(LogTemp, Warning, TEXT("NLDebugFollow: no creature")); return; }
	NLAt(this, 2.5f, [this, Which]()
	{
		if (Which == 1) CastChecked<ANLMother>(C.Get())->Attack(this, GetActorLocation(), FVector(100.f));
		else CastChecked<ANLRunner>(C.Get())->PrepareAmbush(this, 0.5f, 1200.f, 2600.f);
	});
	static FTimerHandle Follow;
	GetWorldTimerManager().SetTimer(Follow, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		APlayerController* PC = Cast<APlayerController>(GetController());
		if (!PC || !C.IsValid()) return;
		if (GetMode() == ENLPlayerMode::Dead) { if (PC->GetViewTarget() != this) PC->SetViewTarget(this); return; }
		if (C->IsHidden()) return;
		if (!DebugCamera) DebugCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity);
		const FVector L = C->GetActorLocation();
		const FVector Cam = L + C->GetActorForwardVector() * 210.f + C->GetActorRightVector() * 170.f + FVector(0.f, 0.f, 25.f);
		DebugCamera->SetActorLocationAndRotation(Cam, (L - Cam).Rotation());
		PC->SetViewTarget(DebugCamera);
	}), 0.016f, true);
	for (int32 i = 0; i < 12; ++i) NLAt(this, 3.6f + 0.23f * i, [this]()
	{
		UE_LOG(LogTemp, Log, TEXT("NLDebugFollow: speed=%.0f dist=%.0f dead=%d"), C.IsValid() ? C->GetVelocity().Size2D() : -1.f, C.IsValid() ? FVector::Dist(C->GetActorLocation(), GetActorLocation()) : -1.f, GetMode() == ENLPlayerMode::Dead ? 1 : 0);
		NLShot(this, TEXT("follow"));
	});
	NLAt(this, 7.f, [this]() { NLQuit(this); });
}

void ANLPlayerCharacter::NLDebugCreatures()
{
	// Bütün canavar modelleri yan yana: önden, arkadan
	NLAt(this, 1.f, [this]()
	{
		const FVector Eye = FirstPersonCamera->GetComponentLocation() + FVector(0.f, 0.f, 3000.f);
		SetActorLocation(GetActorLocation() + FVector(0.f, 0.f, 3000.f), false, nullptr, ETeleportType::TeleportPhysics);
		GetCharacterMovement()->DisableMovement();
		if (Controller) Controller->SetControlRotation(FRotator(0.f, 0.f, 0.f));
		int32 i = 0;
		for (const TCHAR* N : { TEXT("The_Forsaken_Mechanic"), TEXT("The_Hollow_Warden"), TEXT("The_Little_Withering"), TEXT("The_Withered_Revenant"), TEXT("The_Withered_Wraith") })
		{
			USkeletalMesh* M = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Animasyonlar/Karakterler/%s/SKM_%s.SKM_%s"), N, N, N));
			if (!M) { UE_LOG(LogTemp, Warning, TEXT("NLDebugCreatures: %s missing"), N); continue; }
			const FReferenceSkeleton& R = M->GetRefSkeleton();
			UE_LOG(LogTemp, Log, TEXT("NLDebugCreatures: %s bones=%d height=%.1f bottom=%.1f head=%s"), N, R.GetNum(), M->GetImportedBounds().BoxExtent.Z * 2.f, M->GetImportedBounds().GetBox().Min.Z,
				*FAnimationRuntime::GetComponentSpaceTransformRefPose(R, FMath::Max(0, R.FindBoneIndex(TEXT("head")))).GetLocation().ToCompactString());
			TArray<UTexture*> Used;
			if (M->GetMaterials().Num() && M->GetMaterials()[0].MaterialInterface) M->GetMaterials()[0].MaterialInterface->GetUsedTextures(Used);
			for (UTexture* T : Used) UE_LOG(LogTemp, Log, TEXT("NLDebugCreatures:   %s %.0fx%.0f"), *T->GetName(), T->GetSurfaceWidth(), T->GetSurfaceHeight());
			UE_LOG(LogTemp, Log, TEXT("NLDebugCreatures:   lods=%d tris=%d"), M->GetLODNum(), int32(M->GetResourceForRendering()->LODRenderData[0].GetTotalFaces()));
			for (int32 Back = 0; Back < 2; ++Back)
			{
				ASkeletalMeshActor* A = GetWorld()->SpawnActor<ASkeletalMeshActor>(Eye + FVector(Back ? -330.f : 330.f, (i - 2) * 115.f, -95.f), FRotator(0.f, 90.f, 0.f));
				A->GetSkeletalMeshComponent()->SetSkeletalMeshAsset(M);
			}
			++i;
		}
		for (float X : { 60.f, -500.f })
		{
			APointLight* L = GetWorld()->SpawnActor<APointLight>(Eye + FVector(X, 0.f, 60.f), FRotator::ZeroRotator);
			L->SetMobility(EComponentMobility::Movable);
			L->PointLightComponent->SetIntensityUnits(ELightUnits::Candelas);
			L->PointLightComponent->SetIntensity(60.f);
			L->PointLightComponent->SetAttenuationRadius(1500.f);
		}
	});
	NLAt(this, 5.f, [this]() { NLShot(this, TEXT("creatures front")); });
	NLAt(this, 5.3f, [this]() { if (Controller) Controller->SetControlRotation(FRotator(0.f, 180.f, 0.f)); });
	NLAt(this, 6.5f, [this]() { NLShot(this, TEXT("creatures back")); });
	NLAt(this, 7.3f, [this]() { NLQuit(this); });
}

void ANLPlayerCharacter::NLDebugCharger()
{
	ANLFlashlightCharger* C = nullptr;
	for (TActorIterator<ANLFlashlightCharger> It(GetWorld()); It; ++It) { C = *It; break; }
	if (!C) return;
	auto Report = [this](const TCHAR* Name)
	{
		UE_LOG(LogTemp, Log, TEXT("NLDebugCharger: %s focus=%s battery=%.2f"), Name, *GetNameSafe(GetFocusedActor()), Flashlight ? Flashlight->GetBatteryPercent() : -1.f);
		NLShot(this, Name);
	};
	NLAt(this, 0.8f, [this, C]()
	{
		const FVector P = C->GetActorLocation() + C->GetActorRightVector() * 95.f;
		SetActorLocation(FVector(P.X, P.Y, GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(NLDebugCharger), false, this);
		if (GetWorld()->LineTraceSingleByChannel(Hit, P, P - FVector(0, 0, 400.f), ECC_Visibility, Q)) SetActorLocation(Hit.ImpactPoint + FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f));
	});
	NLAt(this, 1.2f, [this, C]() { if (Controller) Controller->SetControlRotation((C->GetActorLocation() - FirstPersonCamera->GetComponentLocation()).Rotation()); });
	NLAt(this, 2.5f, [Report]() { Report(TEXT("before")); });
	NLAt(this, 3.0f, [this, C]() { if (GetFocusedActor() == C) C->Interact(this); });
	NLAt(this, 5.0f, [Report]() { Report(TEXT("docked")); });
	NLAt(this, 9.0f, [Report]() { Report(TEXT("docked 4 s later")); });
	NLAt(this, 9.5f, [this, C]() { if (GetFocusedActor() == C) C->Interact(this); });
	NLAt(this, 11.f, [Report]() { Report(TEXT("taken back")); });
	NLAt(this, 11.6f, [this]() { NLQuit(this); });
}

// ------------------------------------------------------------------ Kameralar: her birinin görüntüsü ve ışığı

void ANLPlayerCharacter::NLDebugCamFeeds()
{
	auto At = [this](float Time, TFunction<void()> Fn)
	{
		FTimerHandle H;
		GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [Fn]() { Fn(); }), Time, false);
	};
	auto Cmd = [this](const TCHAR* C) { if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->ConsoleCommand(C); };
	At(1.f, [this]()
	{
		for (TActorIterator<ANLSecurityDesk> It(GetWorld()); It; ++It)
		{
			const FTransform Seat = It->GetSeatTransform();
			SetActorLocation(Seat.GetLocation() - Seat.GetRotation().GetForwardVector() * 60.f + FVector(0, 0, 20.f), false, nullptr, ETeleportType::TeleportPhysics);
			SitAtDesk(*It);
			break;
		}
	});
	for (int32 i = 0; i < ANLSecurityDesk::MapCameraCount; ++i)
	{
		const float T0 = 4.5f + i * 4.f;
		At(T0, [this, i]()
		{
			ANLSecurityDesk* D = CurrentDesk.Get();
			if (!D || !D->GetCameras().IsValidIndex(i)) { UE_LOG(LogTemp, Warning, TEXT("NLTest camera %d: missing"), i + 1); return; }
			if (D->GetActiveIndex() != i) D->SwitchToCamera(i);
			const ANLSecurityCamera* C = D->GetCameras()[i];
			const FVector S = C->GetDrownedSpawnTransform().GetLocation();
			UE_LOG(LogTemp, Log, TEXT("NLTest camera %d '%s' at %s, drowned spot %s, %.0f cm away"), i + 1, *C->GetLocationLabel().ToString(),
				*C->GetActorLocation().ToCompactString(), *S.ToCompactString(), FVector::Dist2D(S, C->GetActorLocation()));
		});
		At(T0 + 0.3f, [this]() { if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->SetMouseLocation(500, 300); });
		At(T0 + 2.f, [Cmd]() { Cmd(TEXT("shot showui")); });
		At(T0 + 2.6f, [this]() { OnSpace(); });
		At(T0 + 2.9f, [Cmd]() { Cmd(TEXT("shot showui")); });
	}
	At(4.5f + ANLSecurityDesk::MapCameraCount * 4.f, [Cmd]() { Cmd(TEXT("quit")); });
}

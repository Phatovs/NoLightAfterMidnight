// NoLightAfterMidnight - Test komutları (oyuncu karakterinin Exec fonksiyonları): masa odağı, jeneratör paneli, jumpscare
#include "NLPlayerCharacter.h"
#include "NLBodyRigComponent.h"
#include "NLDrawer.h"
#include "NLDrowned.h"
#include "NLFlashlightCharger.h"
#include "NLFlashlightComponent.h"
#include "NLGenerator.h"
#include "NLLurker.h"
#include "NLMother.h"
#include "NLRunner.h"
#include "NLSecurityCamera.h"
#include "NLSecurityDesk.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

namespace
{
	void NLAt(ANLPlayerCharacter* P, float Time, TFunction<void()> Fn)
	{
		FTimerHandle H;
		P->GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(P, [Fn]() { Fn(); }), Time, false);
	}
	void NLShot(ANLPlayerCharacter* P, const FString& Name)
	{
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
	NLAt(this, 1.f, [this, Which]()
	{
		if (Which == 0) { for (TActorIterator<ANLRunner> It(GetWorld()); It; ++It) { It->DoorKill(this); break; } }
		else if (Which == 1) { for (TActorIterator<ANLDrowned> It(GetWorld()); It; ++It) { It->PerformJumpscare(Cast<APlayerController>(GetController())); break; } }
		else if (Which == 4) { for (TActorIterator<ANLLurker> It(GetWorld()); It; ++It) { It->DebugAttack(); break; } }
		else if (ANLMother* M = ANLMother::GetOrSpawn(GetWorld())) M->ScareAsChild(this, GetActorLocation() - FVector(0.f, 0.f, 90.f), Which == 3 ? 0.58f : 1.f);
	});
	// Yüz ve eller kameraya göre nerede (cm: ileri, sağ, yukarı)
	for (float T : { 1.1f, 1.25f, 1.4f, 1.6f, 1.75f, 1.9f, 2.f, 2.2f }) NLAt(this, T, [this, T]()
	{
		const FTransform Cam(Controller ? Controller->GetControlRotation() : FRotator::ZeroRotator, FirstPersonCamera->GetComponentLocation());
		for (TObjectIterator<UNLBodyRigComponent> It; It; ++It)
		{
			if (It->GetWorld() != GetWorld() || It->GetOwner() == this || FVector::Dist(It->GetSocketLocation(TEXT("head")), Cam.GetLocation()) > 200.f) continue;
			UE_LOG(LogTemp, Log, TEXT("NLDebugScare: %.2f %s scale=%.2f actorZ=%.1f pelvis=%s head=%s hand_l=%s hand_r=%s"), T, *It->GetOwner()->GetName(), It->GetComponentScale().Z, It->GetOwner()->GetActorLocation().Z - Cam.GetLocation().Z, *Cam.InverseTransformPosition(It->GetSocketLocation(TEXT("pelvis"))).ToCompactString(),
				*Cam.InverseTransformPosition(It->GetSocketLocation(TEXT("head"))).ToCompactString(), *Cam.InverseTransformPosition(It->GetSocketLocation(TEXT("hand_l"))).ToCompactString(), *Cam.InverseTransformPosition(It->GetSocketLocation(TEXT("hand_r"))).ToCompactString());
		}
		if (T == 1.25f || T == 1.6f || T == 2.f) NLShot(this, TEXT("scare"));
	});
	NLAt(this, 2.35f, [this]() { NLQuit(this); });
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

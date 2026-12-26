// Tek gecelik oynanışı baştan sona kendi kendine oynar (yalnız komut satırında -NLNightTest= varsa çalışır):
//   -NLNightTest=good      menü > NEW GAME > gece > bitiş > menü
//   -NLNightTest=slow      aynısı, ağırdan alan ve oyalanan oyuncu
//   -NLNightTest=drowned | runner | mother | lurker    o tehdide karşı bir şey yapmaz: ölür, aynı gece yeniden başlar, sonra çıkar
//   -NLNightTest=still     Koşucu kovalarken kıpırdamadan durur (duyulmamalı)
//   -NLNightTest=visit     Koşucu evdeyken klavyeyi kullanmaya devam eder (yakalanmalı)
//   -NLNightTest=window    kamerada ışık tutmaz, pencereye dayanınca dış lambayı yakar
//   -NLNightTest=spam      kamera ışığını durmadan yakar (hat çökmeli)
//   -NLNight=2             o geceden başla
//   UnrealEditor.exe <uproject> /Game/Levels/Lvl_MainMenu -game -NLNightTest=good [-NLShots]
#include "NLNightScript.h"
#include "NLDrowned.h"
#include "NLDrownedDirector.h"
#include "NLFuseBox.h"
#include "NLFuseBoxWidget.h"
#include "NLGameMode.h"
#include "NLGameSubsystem.h"
#include "NLGenerator.h"
#include "NLHideDoor.h"
#include "NLIntroDirector.h"
#include "NLLurker.h"
#include "NLMotherHouse.h"
#include "NLPlayerCharacter.h"
#include "NLRunner.h"
#include "NLSecurityCamera.h"
#include "NLSecurityDesk.h"
#include "NLSwingDoor.h"
#include "NLTeddyBear.h"
#include "NLWallSwitch.h"
#include "NLFlashlightComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/DelayedAutoRegister.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"

namespace NLNightTest
{
	static FString Kind;
	static int32 LastDay = 0;
	static int32 Phase = 0;         // 0 menü, 1 gece, 2 ölümden sonra, 3 bitiş
	static double Real0 = 0.0, LastShot = -100.0;
	static ENLNightBeat LastBeat = ENLNightBeat::Done;
	static float NextAct = 0.f, NextPath = 0.f, ProgressAt = 0.f, Strafe = 0.f, IdleUntil = -1.f, Frames = 0.f, FrameTime = 0.f;
	static FVector ProgressPos = FVector::ZeroVector, Goal = FVector::ZeroVector;
	static TArray<FVector> Route;
	static int32 RouteAt = 1;
	static bool bDied = false;
	static float DoorWait = 0.f;
	static FString LastHint;

	template <class T> static T* First(UWorld* W) { for (TActorIterator<T> It(W); It; ++It) return *It; return nullptr; }

	static void Say(const FString& S) { UE_LOG(LogTemp, Log, TEXT("NLTest NIGHT [%.1f s] %s"), FPlatformTime::Seconds() - Real0, *S); }

	// Oyuncu gibi yürür (NavMesh yolu, kapalı kapıyı açar, takılırsa yana kayar). Vardıysa true.
	static bool Walk(ANLPlayerCharacter* P, const FVector& To, float Reach)
	{
		UWorld* W = P->GetWorld();
		const float Now = W->GetTimeSeconds();
		const FVector L = P->GetActorLocation();
		if (FVector::Dist2D(L, To) < Reach && FMath::Abs(L.Z - To.Z) < 260.f) { Route.Reset(); return true; }
		if (Route.Num() == 0 || Now > NextPath || FVector::Dist(Goal, To) > 60.f)
		{
			NextPath = Now + 3.f;
			Goal = To;
			Route.Reset();
			RouteAt = 1;
			UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(W);
			FNavLocation A, B;
			if (Nav && Nav->ProjectPointToNavigation(L, A, FVector(70.f, 70.f, 300.f)) && Nav->ProjectPointToNavigation(To, B, FVector(220.f, 220.f, 300.f)))
			{
				if (UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(W, A.Location, B.Location)) Route = Path->PathPoints;
			}
		}
		FVector Next = To;
		while (Route.IsValidIndex(RouteAt) && FVector::Dist2D(Route[RouteAt], L) < 35.f) ++RouteAt;
		if (Route.IsValidIndex(RouteAt)) Next = Route[RouteAt];
		if (Now - ProgressAt > 0.8f)
		{
			if (FVector::Dist(ProgressPos, L) < 25.f)
			{
				for (TActorIterator<ANLSwingDoor> It(W); It; ++It)
				{
					const FVector C = It->GetComponentsBoundingBox(true).GetCenter();
					if (!It->IsOpen() && FVector::Dist2D(C, L) < 180.f && FMath::Abs(C.Z - L.Z) < 80.f) It->Interact(P);
				}
				for (TActorIterator<ANLHideDoor> It(W); It; ++It) { if (!It->IsOpen() && !It->IsHoldActive() && FVector::Dist2D(It->GetActorLocation(), L) < 260.f) It->Interact(P); }
				Strafe = Strafe > 0.f ? -1.f : 1.f;
				FHitResult H;
				FCollisionQueryParams Q(NAME_None, false, P);
				if (W->SweepSingleByChannel(H, L, L + (Next - L).GetSafeNormal2D() * 60.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 80.f), Q)) Say(FString::Printf(TEXT("blocked at %s by %s.%s"), *L.ToCompactString(), *GetNameSafe(H.GetActor()), *GetNameSafe(H.GetComponent())));
			}
			else { Strafe = 0.f; }
			static float LastSay = 0.f;
			if (Now - LastSay > 10.f || Now < LastSay) { LastSay = Now; Say(FString::Printf(TEXT("walking: at %s, to %s, %d points, next %s"), *L.ToCompactString(), *To.ToCompactString(), Route.Num(), *Next.ToCompactString())); }
			ProgressPos = L;
			ProgressAt = Now;
		}
		const FVector Fwd = (Next - L).GetSafeNormal2D();
		P->AddMovementInput(Strafe == 0.f ? Fwd : FVector(-Fwd.Y, Fwd.X, 0.f) * Strafe - Fwd * 0.3f, 1.f, true);
		if (AController* C = P->GetController()) C->SetControlRotation(FMath::RInterpTo(C->GetControlRotation(), FRotator(0.f, Fwd.Rotation().Yaw, 0.f), W->GetDeltaSeconds(), 4.f));
		return false;
	}

	static void Look(ANLPlayerCharacter* P, const FVector& At)
	{
		if (AController* C = P->GetController()) C->SetControlRotation((At - P->GetPawnViewLocation()).Rotation());
	}

	static void PlaySeated(UWorld* W, ANLPlayerCharacter* P, ANLSecurityDesk* Desk, float Now, bool bSlow)
	{
		// -NLWindowNow: oturur oturmaz Boğulmuş pencerede; -NLVisitNow: Koşucu eve gelir
		static bool bNow = FParse::Param(FCommandLine::Get(), TEXT("NLWindowNow")), bVisit = FParse::Param(FCommandLine::Get(), TEXT("NLVisitNow"));
		if (bNow) { bNow = false; if (ANLDrownedDirector* Dr = First<ANLDrownedDirector>(W)) Dr->ScriptSiege(0, 10.f, 30.f); NextAct = Now + 2.f; }
		if (bVisit) { bVisit = false; if (ANLRunner* R = First<ANLRunner>(W)) R->PrepareHouseVisit(P, Desk->GetActorLocation()); }
		if (Kind == TEXT("spam") && Now > NextAct) { const bool bOk = Desk->FlashActiveCamera(); Say(FString::Printf(TEXT("spam flash ok=%d"), bOk)); NextAct = Now + 2.2f; return; }
		ANLDrownedDirector* D = First<ANLDrownedDirector>(W);
		ANLLurker* Lu = First<ANLLurker>(W);
		if (Lu && Lu->GetState() == ENLLurkerState::Present)
		{
			if (Kind == TEXT("lurker")) return;
			const int32 Cam = Lu->GetCameraIndex();
			if (Desk->GetActiveIndex() != Cam) { if (Now > NextAct) { Desk->SwitchToCamera((Desk->GetActiveIndex() + 1) % Desk->GetCameras().Num()); NextAct = Now + (bSlow ? 2.f : 1.f); } return; }
			const FTransform V = Desk->GetActiveCamera()->GetViewTransform();
			const float Yaw = FRotator::NormalizeAxis((Lu->GetEyeLocation() - V.GetLocation()).Rotation().Yaw - V.Rotator().Yaw);
			if (FMath::Abs(Yaw) > 1.f) Desk->PanActiveCamera(FMath::Sign(Yaw), W->GetDeltaSeconds());
			return;
		}
		if (Now < NextAct) return;
		// Koşucu odadayken tuşlara dokunmaz
		{
			const ANLRunner* R = First<ANLRunner>(W);
			if (R && !R->IsHidden() && Kind != TEXT("visit") && FVector::Dist(R->GetActorLocation(), P->GetActorLocation()) < 750.f) return;
		}
		// Pencereye dayandı: kalkıp dış lambayı yakar
		if (D && D->IsAtWindow() && Kind != TEXT("drowned")) { P->StandUp(); NextAct = Now + 1.f; return; }
		if (D && D->IsAtCamera() && D->GetState() != ENLDrownedState::Flinching && D->GetCurrentCamera() == Desk->GetActiveCamera())
		{
			const ANLNightScript* S = ANLNightScript::Get(W);
			const bool bWait = Kind == TEXT("drowned") || Kind == TEXT("window") || (S && S->GetBeat() == ENLNightBeat::FirstSign);
			// Biraz bakar, sonra ışığı yakar
			if (!bWait && D->GetState() == ENLDrownedState::Watching) { const bool bOk = Desk->FlashActiveCamera(); Say(FString::Printf(TEXT("flash cam %d ok=%d"), Desk->GetActiveIndex() + 1, bOk)); NextAct = Now + 2.f; }
			else NextAct = Now + 0.6f;
			return;
		}
		Desk->NextCamera();
		NextAct = Now + (bSlow ? 3.2f : 1.8f);
	}

	static void PlayNight(UWorld* W, ANLGameMode* GM, ANLPlayerCharacter* P, const ANLNightScript* S)
	{
		const float Now = W->GetTimeSeconds();
		const bool bSlow = Kind == TEXT("slow");
		ANLSecurityDesk* Desk = First<ANLSecurityDesk>(W);
		ANLFuseBox* Fuse = First<ANLFuseBox>(W);
		ANLGenerator* Gen = First<ANLGenerator>(W);
		ANLRunner* Runner = First<ANLRunner>(W);
		ANLMotherHouse* House = First<ANLMotherHouse>(W);
		ANLHideDoor* Door = First<ANLHideDoor>(W);

		// Oyalanan oyuncu: başta 40 sn, sonra her olayda 15 sn hiçbir şey yapmaz (masada ve kapı tutarken hariç)
		if (S->GetBeat() != LastBeat)
		{
			LastBeat = S->GetBeat();
			Say(FString::Printf(TEXT("BEAT %d at %.1f s, clock %.2f"), int32(LastBeat), S->GetElapsed(), S->GetClock()));
			if (bSlow) IdleUntil = Now + (LastBeat == ENLNightBeat::Arrive ? 40.f : 15.f);
		}
		// -NLStartBeat=3 -NLStartTime=150: sıranın ortasından başla (uzun geceyi beklemeden bir olayı dene)
		static int32 StartBeat = -2;
		if (StartBeat == -2) { StartBeat = -1; FParse::Value(FCommandLine::Get(), TEXT("NLStartBeat="), StartBeat); }
		if (StartBeat >= 0 && S->GetElapsed() > 1.f)
		{
			float At = 150.f;
			FParse::Value(FCommandLine::Get(), TEXT("NLStartTime="), At);
			const_cast<ANLNightScript*>(S)->DebugJump(ENLNightBeat(StartBeat), At);
			StartBeat = -1;
		}
		if (S->GetHint() != LastHint) { LastHint = S->GetHint(); Say(FString::Printf(TEXT("hint: %s"), *LastHint)); }

		const ENLPlayerMode Mode = P->GetMode();
		if (Mode == ENLPlayerMode::HoldingDoor)
		{
			// Yavaş oyuncu ikinci kontrolü bir kez kaçırır
			static bool bMissed = false;
			if (bSlow && !bMissed && Door && Door->GetHoldProgress() > 0.2f)
			{
				if (Door->IsCheckWindowOpen() && Door->GetNeedlePosition() > Door->GetZoneStart() + Door->GetZoneWidth()) bMissed = true;
				return;
			}
			if (Door && Door->IsCheckWindowOpen() && Kind != TEXT("runner") && Door->GetNeedlePosition() > Door->GetZoneStart() + Door->GetZoneWidth() * 0.4f && Door->GetNeedlePosition() < Door->GetZoneStart() + Door->GetZoneWidth()) Door->HandleHoldInput();
			return;
		}
		if (Mode == ENLPlayerMode::Repairing)
		{
			if (Gen && Now > NextAct && Gen->GetNeedlePosition() > Gen->GetZoneStart() + 0.03f && Gen->GetNeedlePosition() < Gen->GetZoneStart() + Gen->GetZoneWidth() - 0.03f) { Gen->HandleRepairInput(); NextAct = Now + 0.4f; }
			return;
		}
		if (Mode == ENLPlayerMode::UsingFuseBox)
		{
			UNLFuseBoxWidget* Box = P->GetFuseBoxWidget();
			if (!Box || !Fuse || Now < NextAct) return;
			NextAct = Now + (bSlow ? 3.f : 1.5f);
			if (Fuse->AreFusesCorrect())
			{
				if (!Fuse->IsOn()) { Box->ToggleSwitch(); return; }
				P->CloseFuseBox();
				return;
			}
			for (int32 i = 0; i < ANLFuseBox::NumFuses; ++i)
			{
				if (Fuse->GetFuseInSlot(i) == Fuse->GetTargetFuse(i)) continue;
				for (int32 j = 0; j < ANLFuseBox::NumFuses; ++j)
				{
					if (Fuse->GetFuseInSlot(j) == Fuse->GetTargetFuse(i)) { if (Box->TryPickFuse(j)) Box->DropFuse(i); return; }
				}
			}
			return;
		}

		const bool bTripped = Fuse && !Fuse->IsPowerOk();
		const bool bCry = House && House->GetState() == ENLMotherState::Crying;
		const bool bGen = Gen && Gen->IsBroken();
		const bool bChase = Runner && Runner->IsChasing();
		if (Mode == ENLPlayerMode::Seated)
		{
			if (!P->IsAtMonitor()) return;
			if ((bTripped || bGen || bCry) && !(bCry && Kind == TEXT("mother"))) { if (S->GetBeatTime() > 0.f && NextAct < Now) { static float Seen = 0.f; if (Now - Seen > 30.f) { Seen = Now; NextAct = Now + 6.f; return; } P->StandUp(); NextAct = Now + 2.f; } return; }
			if (Desk) PlaySeated(W, P, Desk, Now, bSlow);
			return;
		}
		if (Mode != ENLPlayerMode::Walking || P->IsBusy() || P->IsInCinematic()) return;
		// Pencerede: dış lambanın anahtarına yürür
		if (const ANLDrownedDirector* Dr = First<ANLDrownedDirector>(W); Dr && Dr->IsAtWindow() && Kind != TEXT("drowned"))
		{
			// -NLWindowNow: düğmeye gitmeden önce 5 sn pencereye bakar (görüntü için)
			static float LookUntil = FParse::Param(FCommandLine::Get(), TEXT("NLWindowNow")) ? Now + 5.f : 0.f;
			if (Now < LookUntil) { if (const ANLDrowned* Who = First<ANLDrowned>(W)) Look(P, Who->GetActorLocation() + FVector(0.f, 0.f, 150.f)); return; }
			if (ANLWallSwitch* Sw = First<ANLWallSwitch>(W))
			{
				const FVector At = Sw->GetActorLocation() + Sw->GetActorForwardVector() * 60.f;
				if (Walk(P, FVector(At.X, At.Y, P->GetActorLocation().Z), 110.f) && Now > NextAct && Sw->CanInteract(P)) { Look(P, Sw->GetActorLocation()); Sw->Interact(P); Say(TEXT("presses the outside light")); NextAct = Now + 3.f; }
				return;
			}
		}
		if (Now < IdleUntil && !bChase && !bCry) return;
		if (P->GetFlashlight() && !P->GetFlashlight()->IsOn() && P->GetFlashlight()->GetBatteryPercent() > 0.2f && (bTripped || bGen)) P->GetFlashlight()->Toggle();

		if (bChase && Kind == TEXT("runner"))
		{
			// Gürültücü oyuncu: Koşucu'ya doğru yürür
			if (!Runner->IsHidden()) Walk(P, Runner->GetActorLocation(), 40.f);
			return;
		}
		// Eve gelen Koşucu ya da duran oyuncu: yakındaysa kıpırdamaz
		if (bChase && (Runner->IsVisitingHouse() || Kind == TEXT("still")))
		{
			if (!Runner->IsHidden() && FVector::Dist(Runner->GetActorLocation(), P->GetActorLocation()) < 900.f) return;
			if (Kind == TEXT("still")) return;
		}
		else if (bChase)
		{
			if (!Door) return;
			// Depoda: içeride dur, kapıyı kapat
			const FVector Inside = Fuse ? FMath::Lerp(Door->GetActorLocation(), Fuse->GetActorLocation(), 0.45f) : Door->GetActorLocation();
			if (Walk(P, FVector(Inside.X, Inside.Y, Door->GetActorLocation().Z + 90.f), 60.f) && Door->IsOpen() && Now > NextAct) { Look(P, Door->GetHandleGripLocation()); Door->Interact(P); Say(TEXT("shuts the shed door")); NextAct = Now + 3.f; }
			return;
		}
		// Depodan çıkarken önce kapıyı açar
		if (Door && !Door->IsOpen() && !bTripped && Fuse && FVector::Dist2D(P->GetActorLocation(), Fuse->GetActorLocation()) < 330.f && P->GetActorLocation().X > Door->GetActorLocation().X)
		{
			if (Now > NextAct) { Look(P, Door->GetHandleGripLocation()); Door->Interact(P); Say(TEXT("opens the shed door")); NextAct = Now + 2.f; DoorWait = Now + 1.6f; }
			return;
		}
		if (Now < DoorWait) return;
		// Kapı kanadının arkasına sıkıştıysa önce odanın ortasına
		if (Strafe != 0.f && Door && Fuse && !bTripped && P->GetActorLocation().X > Door->GetActorLocation().X && FVector::Dist2D(P->GetActorLocation(), Door->GetActorLocation()) < 260.f && P->GetActorLocation().Z < 400.f) DoorWait = -1.f;
		if (DoorWait == -1.f)
		{
			const FVector Mid = FMath::Lerp(Door->GetActorLocation(), Fuse->GetActorLocation(), 0.4f);
			if (!Walk(P, FVector(Mid.X, Door->GetActorLocation().Y, P->GetActorLocation().Z), 25.f)) return;
			DoorWait = 0.f;
			Strafe = 0.f;
		}
		if (bTripped)
		{
			if (Walk(P, Fuse->GetActorLocation(), 130.f) && Now > NextAct) { Look(P, Fuse->GetActorLocation()); Fuse->Interact(P); NextAct = Now + 2.f; }
			return;
		}
		if (bCry)
		{
			if (Kind == TEXT("mother")) return;
			if (House->IsHoldingTeddy())
			{
				const FVector C = House->GetChildLocation();
				if (Walk(P, C + FVector(0, 0, 90.f), 170.f) && Now > NextAct) { Look(P, C + FVector(0, 0, 50.f)); House->Interact(P); Say(TEXT("gives the teddy")); NextAct = Now + 1.5f; }
				return;
			}
			ANLTeddyBear* T = House->GetTeddy();
			AActor* Box = House->GetTeddyContainer();
			if (!T) return;
			const FVector At = Box ? Box->GetComponentsBoundingBox(true).GetCenter() : T->GetActorLocation();
			if (!Walk(P, FVector(At.X, At.Y, P->GetActorLocation().Z), 165.f) && FVector::Dist2D(P->GetActorLocation(), At) > 230.f) return;
			if (Now < NextAct) return;
			Look(P, T->GetActorLocation());
			if (Box && !ANLMotherHouse::IsContainerOpen(Box)) { ANLMotherHouse::OpenContainer(Box); Say(FString::Printf(TEXT("opens %s"), *Box->GetName())); NextAct = Now + (bSlow ? 9.f : 1.6f); }
			else { T->Interact(P); Say(FString::Printf(TEXT("takes the teddy: %d"), House->IsHoldingTeddy())); NextAct = Now + 1.5f; }
			return;
		}
		if (bGen)
		{
			const FBox B = Gen->GetComponentsBoundingBox();
			if (Walk(P, FVector(B.GetCenter().X, B.Max.Y + 90.f, P->GetActorLocation().Z), 110.f) && Now > NextAct) { Look(P, B.GetCenter()); Gen->Interact(P); NextAct = Now + 1.f; }
			return;
		}
		if (Desk && LastBeat == ENLNightBeat::Arrive && FParse::Param(FCommandLine::Get(), TEXT("NLSitNow"))) P->TeleportTo(Desk->GetSeatTransform().GetLocation() + FVector(0.f, 0.f, 40.f), P->GetActorRotation());
		if (Desk && Walk(P, Desk->GetSeatTransform().GetLocation(), 130.f) && Now > NextAct) { Desk->Interact(P); Say(TEXT("sits down")); NextAct = Now + 2.f; }
	}

	static bool Tick(float Delta)
	{
		UWorld* W = nullptr;
		for (const FWorldContext& C : GEngine->GetWorldContexts()) { if (C.WorldType == EWorldType::Game) W = C.World(); }
		if (!W || !W->HasBegunPlay()) return true;
		UNLGameSubsystem* Sub = UNLGameSubsystem::Get(W);
		APlayerController* PC = W->GetFirstPlayerController();
		if (!Sub || !PC) return true;
		ANLGameMode* GM = W->GetAuthGameMode<ANLGameMode>();
		ANLPlayerCharacter* P = Cast<ANLPlayerCharacter>(PC->GetPawn());
		const bool bMenu = W->GetMapName().Contains(TEXT("MainMenu"));
		const float T = W->GetTimeSeconds();
		const double Real = FPlatformTime::Seconds() - Real0;
		static const bool bShots = FParse::Param(FCommandLine::Get(), TEXT("NLShots"));
		static double ShotGap = -1.0;
		if (ShotGap < 0.0) { float G = 6.f; FParse::Value(FCommandLine::Get(), TEXT("NLShotGap="), G); ShotGap = G; }
		auto Quit = [&](const TCHAR* Why) { Say(FString::Printf(TEXT("END: %s"), Why)); PC->ConsoleCommand(TEXT("quit")); return false; };
		if (Real > 2400.0) return Quit(TEXT("TIMEOUT"));

		if (Phase == 0) { if (bMenu && T > 2.f) { int32 From = 1; FParse::Value(FCommandLine::Get(), TEXT("NLNight="), From); Say(FString::Printf(TEXT("menu, night %d"), From)); if (From > 1) { Sub->SaveProgress(From, Sub->GameLevel); Sub->ContinueGame(W); } else Sub->StartNewGame(W); Phase = 1; } return true; }
		if (bShots && !bMenu && Real - LastShot > (GM && GM->IsGameWon() ? FMath::Min(2.0, ShotGap) : ShotGap)) { LastShot = Real; PC->ConsoleCommand(TEXT("shot showui")); }

		if (GM && GM->IsGameOver() && !bDied) { bDied = true; Phase = 2; Say(FString::Printf(TEXT("DIED (%s) at %.1f s"), *Kind, GM->GetNightScript() ? GM->GetNightScript()->GetElapsed() : -1.f)); return true; }
		if (Phase == 2)
		{
			const ANLNightScript* S = GM ? GM->GetNightScript() : nullptr;
			if (GM && !GM->IsGameOver() && GM->IsDayActive() && S && S->GetElapsed() > 5.f && S->GetElapsed() < 30.f)
			{
				ANLIntroDirector* Intro = First<ANLIntroDirector>(W);
				Say(FString::Printf(TEXT("restarted: beat %d, day %d, intro %d, player %s, hint '%s'"), int32(S->GetBeat()), GM->GetCurrentDay(), Intro && Intro->IsPlaying(), P ? *P->GetActorLocation().ToCompactString() : TEXT("-"), *S->GetHint()));
				return Quit(TEXT("death and retry OK"));
			}
			return true;
		}
		if (GM && GM->IsGameWon()) { if (Phase != 3) { Phase = 3; Say(FString::Printf(TEXT("NIGHT WON at %.1f s, avg fps %.0f"), GM->GetNightScript() ? GM->GetNightScript()->GetElapsed() : -1.f, FrameTime > 0.f ? Frames / FrameTime : 0.f)); } return true; }
		if (Phase == 3) { if (bMenu && T > 2.f) { Say(FString::Printf(TEXT("back in the menu, saved progress %d"), Sub->HasProgress())); return Quit(TEXT("full run OK")); } return true; }
		if (GM && GM->GetCurrentDay() != LastDay) { LastDay = GM->GetCurrentDay(); LastBeat = ENLNightBeat::Done; Say(FString::Printf(TEXT("=== NIGHT %d of %d, saved night %d, player %s mode %d"), LastDay, GM->GetTotalDays(), Sub->GetSavedNight(), P ? *P->GetActorLocation().ToCompactString() : TEXT("-"), P ? int32(P->GetMode()) : -1)); }
		if (P && GM && GM->IsDayActive() && GM->GetNightScript()) { Frames += 1.f; FrameTime += Delta; PlayNight(W, GM, P, GM->GetNightScript()); }
		return true;
	}

	static FDelayedAutoRegisterHelper Register(EDelayedRegisterRunPhase::EndOfEngineInit, []()
	{
		if (!FParse::Value(FCommandLine::Get(), TEXT("NLNightTest="), Kind)) return;
		Real0 = FPlatformTime::Seconds();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick), 0.f);
	});
}

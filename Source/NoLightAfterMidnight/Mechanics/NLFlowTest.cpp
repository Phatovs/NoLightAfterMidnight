// Oyunun baştan sona akışını kendi kendine dener (yalnız komut satırında -NLFlowTest varsa çalışır):
// menü > NEW GAME > gemiyle geliş > fenerleri izleyerek masaya yürüme > ölüm ve tekrar > 2. gece > menü > CONTINUE > ... > 7. gece sonu > menü > yeni oyun.
//   UnrealEditor.exe <uproject> /Game/Levels/Lvl_MainMenu -game -NLFlowTest
#include "CoreMinimal.h"
#include "NLGameMode.h"
#include "NLGameSubsystem.h"
#include "NLIntroDirector.h"
#include "NLPlayerCharacter.h"
#include "NLSecurityDesk.h"
#include "NLSwingDoor.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"

#if !UE_BUILD_SHIPPING
namespace NLFlowTest
{
	static int32 Step = 0;
	static double StepStart = 0.0;
	static double LastShot = 0.0;
	static TArray<FVector> Route;
	static int32 RouteAt = 1;
	static FVector ProgressPos = FVector::ZeroVector;
	static float ProgressAt = 0.f, Strafe = 0.f;
	static int32 Stuck = 0;

	static void Next(const TCHAR* What)
	{
		UE_LOG(LogTemp, Log, TEXT("NLTest FLOW %d OK (%.1f s): %s"), Step, FPlatformTime::Seconds() - StepStart, What);
		++Step;
		StepStart = FPlatformTime::Seconds();
	}

	static bool Tick(float)
	{
		UWorld* W = nullptr;
		for (const FWorldContext& C : GEngine->GetWorldContexts()) { if (C.WorldType == EWorldType::Game) W = C.World(); }
		if (!W || !W->HasBegunPlay()) return true;
		UNLGameSubsystem* Sub = UNLGameSubsystem::Get(W);
		APlayerController* PC = W->GetFirstPlayerController();
		if (!Sub || !PC) return true;
		ANLGameMode* GM = W->GetAuthGameMode<ANLGameMode>();
		ANLPlayerCharacter* P = Cast<ANLPlayerCharacter>(PC->GetPawn());
		const FString Map = W->GetMapName();
		const bool bMenu = Map.Contains(TEXT("MainMenu"));
		const bool bMain = Map.EndsWith(TEXT("MainLevel"));
		const float T = W->GetTimeSeconds();
		const double Since = FPlatformTime::Seconds() - StepStart;
		ANLIntroDirector* Intro = TActorIterator<ANLIntroDirector>(W) ? *TActorIterator<ANLIntroDirector>(W) : nullptr;
		ANLSecurityDesk* Desk = TActorIterator<ANLSecurityDesk>(W) ? *TActorIterator<ANLSecurityDesk>(W) : nullptr;
		const int32 Day = GM ? GM->GetCurrentDay() : 0;
		auto Shot = [&]() { LastShot = FPlatformTime::Seconds(); PC->ConsoleCommand(TEXT("shot showui")); };

		if (Since > 120.0) { UE_LOG(LogTemp, Error, TEXT("NLTest FLOW stuck at step %d (%s, day %d)"), Step, *Map, Day); PC->ConsoleCommand(TEXT("quit")); return false; }
		switch (Step)
		{
		case 0: if (bMenu && T > 3.f) { Sub->DeleteProgress(); Sub->StartNewGame(W); Next(TEXT("menu, NEW GAME pressed")); } break;
		case 1: if (bMain && Intro && Intro->IsPlaying()) Next(TEXT("MainLevel opened, ship intro is playing")); break;
		case 2:
			if (Intro && !Intro->IsPlaying() && Day == 1 && T > 5.f && P)
			{
				UE_LOG(LogTemp, Log, TEXT("NLTest FLOW player at %s, saved %d"), *P->GetActorLocation().ToCompactString(), Sub->HasProgress());
				Next(TEXT("intro finished, night 1"));
				// Oyuncunun kendi yürüyüşüyle yol boyunca (direkler yolu kapatmıyor mu)
				Route.Reset();
				RouteAt = 1;
				UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(W);
				FNavLocation A, B;
				if (Nav && Desk && Nav->ProjectPointToNavigation(P->GetActorLocation(), A, FVector(200.f, 200.f, 300.f)) && Nav->ProjectPointToNavigation(Desk->GetSeatTransform().GetLocation(), B, FVector(200.f, 200.f, 300.f)))
				{
					if (UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(W, A.Location, B.Location))
					{
						Route = Path->PathPoints;
						UE_LOG(LogTemp, Log, TEXT("NLTest FLOW route: %d points, partial %d"), Route.Num(), Path->IsPartial());
					}
				}
			}
			break;
		case 3:
			if (!P || !Desk) break;
			if (Route.IsValidIndex(RouteAt))
			{
				const FVector To = Route[RouteAt] - P->GetActorLocation();
				if (To.Size2D() < 35.f) ++RouteAt;
				else
				{
					// Köşeye takılırsa (korkuluk direği) yana kayıp devam eder
					if (W->GetTimeSeconds() - ProgressAt > 0.8f)
					{
						if (FVector::Dist(ProgressPos, P->GetActorLocation()) < 25.f) { 
							// Önündeki kapalı kapıyı oyuncu gibi açar
							for (TActorIterator<ANLSwingDoor> It(W); It; ++It) { if (!It->IsOpen() && FVector::Dist2D(It->GetComponentsBoundingBox(true).GetCenter(), P->GetActorLocation()) < 180.f && FMath::Abs(It->GetComponentsBoundingBox(true).GetCenter().Z - P->GetActorLocation().Z) < 80.f) { UE_LOG(LogTemp, Log, TEXT("NLTest FLOW opens %s"), *It->GetName()); It->Interact(P); } }
							Strafe = Strafe > 0.f ? -1.f : 1.f; ++Stuck; UE_LOG(LogTemp, Log, TEXT("NLTest FLOW bump %d at %s"), Stuck, *P->GetActorLocation().ToCompactString()); }
						else Strafe = 0.f;
						ProgressPos = P->GetActorLocation();
						ProgressAt = W->GetTimeSeconds();
					}
					const FVector Fwd = To.GetSafeNormal2D();
					P->AddMovementInput(Strafe == 0.f ? Fwd : FVector(-Fwd.Y, Fwd.X, 0.f) * Strafe - Fwd * 0.3f, 1.f, true); 
					PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), FRotator(0.f, To.Rotation().Yaw, 0.f), W->GetDeltaSeconds(), 3.f));
				}
			}
			if (FPlatformTime::Seconds() - LastShot > 4.0) { UE_LOG(LogTemp, Log, TEXT("NLTest FLOW walking %s"), *P->GetActorLocation().ToCompactString()); Shot(); }
			if (FVector::Dist2D(P->GetActorLocation(), Desk->GetSeatTransform().GetLocation()) < 260.f && FMath::Abs(P->GetActorLocation().Z - Desk->GetActorLocation().Z) < 250.f)
			{
				Shot();
				Next(TEXT("walked from the dock to the desk"));
				P->Die();
				GM->TriggerGameOver(ENLGameOverReason::Runner, 1.f);
			}
			break;
		case 4:
			if (bMain && Day == 1 && !GM->IsGameOver() && T > 1.f && T < 60.f && Since > 2.0 && P && P->GetMode() == ENLPlayerMode::Walking)
			{
				UE_LOG(LogTemp, Log, TEXT("NLTest FLOW after death: intro playing %d, player at %s"), Intro && Intro->IsPlaying(), *P->GetActorLocation().ToCompactString());
				Next(TEXT("died, same night restarted"));
				PC->ConsoleCommand(TEXT("NLDebugEndDayIn 1"));
			}
			break;
		case 5: if (Day == 2 && T > 3.f) { Next(TEXT("night 2")); Sub->GoToMainMenu(W); } break;
		case 6:
			if (bMenu && T > 2.f) { UE_LOG(LogTemp, Log, TEXT("NLTest FLOW menu: progress %d, night %d"), Sub->HasProgress(), Sub->GetSavedNight()); Next(TEXT("back in the menu, CONTINUE pressed")); Sub->ContinueGame(W); }
			break;
		case 7:
			if (bMain && Day >= 2 && T > 2.f && Day < GM->GetTotalDays()) { if (Since > 1.0) { Shot(); UE_LOG(LogTemp, Log, TEXT("NLTest FLOW night %d, intro %d"), Day, Intro && Intro->IsPlaying()); StepStart = FPlatformTime::Seconds() + 14.0; PC->ConsoleCommand(TEXT("NLDebugEndDayIn 0.5")); } }
			else if (GM && Day == GM->GetTotalDays()) { Next(TEXT("last night")); PC->ConsoleCommand(TEXT("NLDebugEndDayIn 3")); }
			break;
		case 8:
			if (GM && GM->IsGameWon()) { if (FPlatformTime::Seconds() - LastShot > 1.6) Shot(); }
			if (bMenu && T > 2.f) { UE_LOG(LogTemp, Log, TEXT("NLTest FLOW menu after the ending: progress %d"), Sub->HasProgress()); Shot(); Next(TEXT("ending shown, back in the menu")); }
			break;
		case 9: if (Since > 1.0) { Next(TEXT("NEW GAME again")); Sub->StartNewGame(W); } break;
		case 10: if (bMain && Intro && Intro->IsPlaying() && T > 3.f) { Next(TEXT("intro plays again, skipping it")); Intro->Skip(); } break;
		case 11: if (Day == 1 && Intro && !Intro->IsPlaying() && Since > 2.0) { Shot(); UE_LOG(LogTemp, Log, TEXT("NLTest FLOW player at %s"), *P->GetActorLocation().ToCompactString()); Next(TEXT("skip works, night 1: ALL DONE")); } break;
		default: if (Since > 1.0) { PC->ConsoleCommand(TEXT("quit")); return false; } break;
		}
		return true;
	}

	static FDelayedAutoRegisterHelper Register(EDelayedRegisterRunPhase::EndOfEngineInit, []()
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("NLFlowTest"))) return;
		StepStart = FPlatformTime::Seconds();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick), 0.f);
	});
}
#endif

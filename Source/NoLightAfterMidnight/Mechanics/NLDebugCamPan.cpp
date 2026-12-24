#include "NLPlayerCharacter.h"
#include "NLSecurityCamera.h"
#include "NLSecurityDesk.h"
#include "EngineUtils.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TimerManager.h"

// NLDebugCamPan: beş kameranın görüntüsünü dururken ve dönerken çeker, iki halin FPS'ini yazar (log: NLCam)
void ANLPlayerCharacter::NLDebugCamPan()
{
	struct FRun { int32 Cam = -1; float T = 0.f; int32 N = 0; double Still = 0.0, Pan = 0.0; int32 NStill = 0, NPan = 0; bool bShotStill = false, bShotPan = false; };
	TSharedRef<FRun> R = MakeShared<FRun>();
	for (TActorIterator<ANLSecurityDesk> It(GetWorld()); It; ++It)
	{
		const FTransform Seat = It->GetSeatTransform();
		SetActorLocation(Seat.GetLocation() - Seat.GetRotation().GetForwardVector() * 60.f + FVector(0, 0, 20.f), false, nullptr, ETeleportType::TeleportPhysics);
		SitAtDesk(*It);
		break;
	}
	TSharedRef<TFunction<void()>> Step = MakeShared<TFunction<void()>>();
	*Step = [this, R, Step]()
	{
		ANLSecurityDesk* D = CurrentDesk.Get();
		APlayerController* PC = Cast<APlayerController>(GetController());
		if (!D || !PC) { if (++R->N < 2000) GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [Step]() { (*Step)(); })); return; }
		const float Dt = GetWorld()->GetDeltaSeconds();
		R->T += Dt;
		if (R->Cam < 0 ? R->T > 5.f : R->T > 7.f)
		{
			if (R->Cam >= 0)
			{
				const UTextureRenderTarget2D* RT = D->GetFeedRenderTarget();
				UE_LOG(LogTemp, Log, TEXT("NLCam %d: still %.1f fps, panning %.1f fps, feed %dx%d"), R->Cam + 1, R->NStill / FMath::Max(R->Still, 0.001), R->NPan / FMath::Max(R->Pan, 0.001), RT ? RT->SizeX : 0, RT ? RT->SizeY : 0);
			}
			*R = FRun{ R->Cam + 1 };
			if (!D->GetCameras().IsValidIndex(R->Cam)) 
			{
				// Kalkınca oda yeniden çizilmeli
				StandUp();
				FTimerHandle A, B;
				GetWorldTimerManager().SetTimer(A, FTimerDelegate::CreateWeakLambda(PC, [PC]() { PC->ConsoleCommand(TEXT("shot showui")); }), 3.f, false);
				GetWorldTimerManager().SetTimer(B, FTimerDelegate::CreateWeakLambda(PC, [PC]() { PC->ConsoleCommand(TEXT("quit")); }), 4.f, false);
				return;
			}
			if (D->GetActiveIndex() != R->Cam) D->SwitchToCamera(R->Cam);
			PC->SetMouseLocation(500, 300);
		}
		else if (R->Cam >= 0)
		{
			ANLSecurityCamera* C = D->GetCameras()[R->Cam];
			if (R->T > 1.5f && R->T < 3.f) { R->Still += Dt; ++R->NStill; }
			if (R->T > 3.f && !R->bShotStill) { R->bShotStill = true; PC->ConsoleCommand(TEXT("shot showui")); }
			// Sola, sonra sağa: 5.9'da tam hızla dönerken çek
			if (R->T > 3.8f) C->Pan(R->T < 4.8f ? -1.f : 1.f, Dt);
			if (R->T > 4.f && R->T < 5.8f) { R->Pan += Dt; ++R->NPan; }
			if (R->T > 5.9f && !R->bShotPan) { R->bShotPan = true; PC->ConsoleCommand(TEXT("shot showui")); }
		}
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [Step]() { (*Step)(); }));
	};
	(*Step)();
}

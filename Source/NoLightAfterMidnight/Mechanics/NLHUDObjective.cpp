// NoLightAfterMidnight - HUD: ilk gecenin hedefi
// Oyuncu rıhtıma indikten sonra ("DAY 1" yazısı kaybolunca) sol üstte küçük, soluk bir hedef yazısı belirir:
// (varsayılan "Get to the lighthouse."; level'e göre: masa > Objective Text). Güvenlik masasına yaklaşınca ya da masaya oturunca söner, bir daha çıkmaz.
// Asıl yön gösterenler oyun dünyasında: dönen fener ışığı, patika boyunca yanan fenerli direkler, rıhtım çıkışındaki tabela.
#include "NLHUDWidget.h"
#include "NLPlayerCharacter.h"
#include "NLGameMode.h"
#include "NLNightScript.h"
#include "Components/CanvasPanelSlot.h"
#include "NLSecurityDesk.h"
#include "Components/CanvasPanel.h"
#include "Components/TextBlock.h"
#include "EngineUtils.h"

void UNLHUDWidget::BuildObjective(UCanvasPanel* Root)
{
	ObjectiveText = MakeText(Root, TEXT("ObjectiveText"), TEXT("Get to the lighthouse."), 18, FVector2D(0, 0), FVector2D(0, 0), FVector2D(40, 36), FLinearColor(0.85f, 0.82f, 0.74f, 1.f));
	ObjectiveText->SetShadowOffset(FVector2D(1.f, 1.f));
	ObjectiveText->SetShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.8f));
	ObjectiveText->SetRenderOpacity(0.f);
	SetShown(ObjectiveText, false);
}

void UNLHUDWidget::TickObjective(float InDeltaTime, const ANLPlayerCharacter* Player, const ANLGameMode* GM)
{
	if (!ObjectiveText) return;
	// Tek gecelik oynanış: aynı yazı, sıradaki olayın kısa ipucunu gösterir
	if (const ANLNightScript* Script = GM ? GM->GetNightScript() : nullptr)
	{
		const FString Want = GetDefault<UNLNightSettings>()->bHints && GM->IsDayActive() && CenterMessageTimer <= 0.f ? Script->GetHint() : FString();
		const bool bSame = ObjectiveText->GetText().ToString().Equals(Want);
		// Yazı değişirken önce söner, sonra yenisi belirir
		if (!bSame && ObjectiveAlpha <= 0.f && !Want.IsEmpty()) ObjectiveText->SetText(FText::FromString(Want));
		const bool bShow = bSame && !Want.IsEmpty();
		ObjectiveAlpha = FMath::FInterpConstantTo(ObjectiveAlpha, bShow ? 1.f : 0.f, InDeltaTime, bShow ? 1.4f : 2.5f);
		ObjectiveText->SetRenderOpacity(ObjectiveAlpha * 0.9f);
		SetShown(ObjectiveText, ObjectiveAlpha > 0.001f);
		// Kamera ekranında sol üst teşhis panelinin: yazı üst ortaya geçer
		if (UCanvasPanelSlot* Slot_ = Cast<UCanvasPanelSlot>(ObjectiveText->Slot))
		{
			const bool bTop = Player && Player->IsAtMonitor();
			const FVector2D A = bTop ? FVector2D(0.5, 0.0) : FVector2D(0.0, 0.0);
			Slot_->SetAnchors(FAnchors(A.X, A.Y));
			Slot_->SetAlignment(A);
			Slot_->SetPosition(bTop ? FVector2D(0, 60) : FVector2D(40, 36));
		}
		return;
	}
	bool bWant = false;
	if (!bObjectiveDone && Player && GM && GM->GetCurrentDay() == 1 && GM->IsDayActive())
	{
		// "DAY 1" yazısı bitsin
		const float SinceStart = GM->GetDayProgress() * 600.f;
		const bool bAfterBanner = SinceStart > 0.f && CenterMessageTimer <= 0.f;
		const ANLSecurityDesk* Desk = nullptr;
		for (TActorIterator<ANLSecurityDesk> It(GetWorld()); It; ++It) { Desk = *It; break; }
		const bool bArrived = Player->GetMode() == ENLPlayerMode::Seated
			|| (Desk && FVector::Dist2D(Player->GetActorLocation(), Desk->GetActorLocation()) < 900.f);
		if (bArrived)
		{
			bObjectiveDone = true;
			UE_LOG(LogTemp, Log, TEXT("NLObjective: reached the desk"));
		}
		if (Desk && !Desk->ObjectiveText.IsEmpty() && !ObjectiveText->GetText().ToString().Equals(Desk->ObjectiveText)) ObjectiveText->SetText(FText::FromString(Desk->ObjectiveText));
		bWant = bAfterBanner && !bObjectiveDone && Player->GetMode() != ENLPlayerMode::Dead;
	}
	ObjectiveAlpha = FMath::FInterpConstantTo(ObjectiveAlpha, bWant ? 1.f : 0.f, InDeltaTime, bWant ? 0.7f : 1.2f);
	ObjectiveText->SetRenderOpacity(ObjectiveAlpha * 0.85f);
	SetShown(ObjectiveText, ObjectiveAlpha > 0.001f);
}

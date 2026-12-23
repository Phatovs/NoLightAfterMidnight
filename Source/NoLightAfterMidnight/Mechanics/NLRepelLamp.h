// NoLightAfterMidnight - Kovucu dış lamba: duvarın dış yüzünde, yaratıkları kovmak için kısa süre çok parlak yanar
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NLRepelLamp.generated.h"

class UStaticMeshComponent;
class USpotLightComponent;
class UMaterialInstanceDynamic;
class USoundBase;

/**
 * Duvarın dış yüzüne yerleştirin; aktörün ileri yönü (+X) ışığın bakacağı yön (dışarı).
 * Fire(Süre) ile yanar (genelde duvardaki ANLWallSwitch çağırır). Yanarken konisindeki Drowned kaçar.
 * Görünüş: yer tutucu projektör (gövde + parlayan cam). Housing/Lens mesh'leri Details panelinden değiştirilebilir.
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLRepelLamp : public AActor
{
	GENERATED_BODY()

public:
	ANLRepelLamp();
	virtual void Tick(float DeltaSeconds) override;

	// Duration sn boyunca yanar (yanıyorsa süreyi uzatır)
	UFUNCTION(BlueprintCallable, Category = "NL|RepelLamp") void Fire(float Duration);
	UFUNCTION(BlueprintPure, Category = "NL|RepelLamp") bool IsLit() const { return LitRemaining > 0.f; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> Housing;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> Lens;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USpotLightComponent> Light;

	UPROPERTY(EditAnywhere, Category = "NL|Light") float PeakIntensity = 60000.f;
	UPROPERTY(EditAnywhere, Category = "NL|Light") float RiseTime = 0.05f;
	UPROPERTY(EditAnywhere, Category = "NL|Light") float FadeTime = 0.25f;
	UPROPERTY(EditAnywhere, Category = "NL|Light") float Range = 2400.f;
	UPROPERTY(EditAnywhere, Category = "NL|Light") float ConeAngle = 38.f;
	UPROPERTY(EditAnywhere, Category = "NL|Light") FLinearColor LightColor = FLinearColor(1.f, 0.93f, 0.82f);
	// Yaratık bu kadar yanınca kaçar (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Rules") float RepelAfter = 0.15f;

	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> IgniteSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> BuzzLoop;

private:
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LensMID;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> BuzzAudio;
	float LitRemaining = 0.f;
	float LitElapsed = 0.f;
	float FadeElapsed = -1.f;
	bool bRepelled = false;
	void SetBrightness(float Alpha);
};

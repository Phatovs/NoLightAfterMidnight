// NoLightAfterMidnight - Elektrik şebekesi: Jeneratör -> Fuse -> Tüketiciler
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NLTypes.h"
#include "NLPowerSubsystem.generated.h"

class ANLGenerator;
class ANLFuseBox;
class USoundBase;
class USoundAttenuation;

/**
 * Tek bir doğruluk kaynağı: "Adada elektrik var mı?"
 * Elektrik = jeneratör çalışıyor (yakıt > 0 ve arızalı değil) VE fuse açık.
 * Durum değiştiğinde OnPowerChanged yayınlanır; kamera, ışık, şarj ve bilgisayar dinler.
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API UNLPowerSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void RegisterGenerator(ANLGenerator* InGenerator);
	void RegisterFuseBox(ANLFuseBox* InFuseBox);

	// Jeneratör/fuse durumu değişince çağrılır
	void RefreshPower();

	UFUNCTION(BlueprintPure, Category = "NL|Power")
	bool HasPower() const { return bHasPower; }

	UFUNCTION(BlueprintPure, Category = "NL|Power")
	ANLGenerator* GetGenerator() const { return Generator.Get(); }
	ANLFuseBox* GetFuseBox() const { return FuseBox.Get(); }

	UPROPERTY(BlueprintAssignable, Category = "NL|Power")
	FNLOnPowerChanged OnPowerChanged;

	// --- Ortak yük (sıralı geceler): kameralar, kamera ışıkları ve dış lamba aynı hattan beslenir ---
	// Yük 1'e ulaşınca hat birkaç saniye çöker: kameralar ve ev ışıkları söner, sonra kendiliğinden gelir. NLNightScript sürer.
	void ResetLoad(float InScale, float InBrownoutTime);
	void TickLoad(float DeltaSeconds, bool bCamerasInUse);
	void AddLoad(float Amount);
	UFUNCTION(BlueprintPure, Category = "NL|Power") float GetLoad() const { return Load; }
	UFUNCTION(BlueprintPure, Category = "NL|Power") bool IsBrownout() const { return BrownoutLeft > 0.f; }
	// Yükün kendiliğinden düşmesi (1/sn): masa boşken / kameralar izlenirken
	float LoadRecovery = 0.03f;
	float LoadRecoveryWatching = 0.012f;

	// --- Arıza kuralı: jeneratör arızası ve şalter atması aynı anda olmaz ---
	// Bir arıza sürerken (ya da bittikten sonra MinFailureGap sn boyunca) yenisi başlamaz.
	float MinFailureGap = 45.f;

	// Arızalı olan (bozuk jeneratör / atmış şalter) her karede çağırır
	void MarkFailureActive();
	// Yeni arıza başlayabilir mi? Başlayamıyorsa kaç sn beklemesi gerektiğini OutWait'e yazar.
	bool CanStartFailure(float& OutWait) const;

	// Arıza sesleri ekranda yazı yerine: adanın her yerinden duyulur ve yönü bellidir (jeneratör binası / sigorta kulübesi).
	// Uzaklaştıkça kısılır ama ~90 m'den bile duyulur.
	void PlayFarEvent(USoundBase* Sound, const FVector& Location, float Volume = 1.f);

private:
	TWeakObjectPtr<ANLGenerator> Generator;
	TWeakObjectPtr<ANLFuseBox> FuseBox;
	bool bHasPower = false;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> FarAttenuation;
	UPROPERTY(Transient) TObjectPtr<USoundBase> PowerDownSound;
	UPROPERTY(Transient) TObjectPtr<USoundBase> PowerUpSound;
	float LastFailureTime = -1000.f;
	bool bLoadActive = false;
	float Load = 0.f;
	float LoadScale = 1.f;
	float BrownoutTime = 7.f;
	float BrownoutLeft = 0.f;
};

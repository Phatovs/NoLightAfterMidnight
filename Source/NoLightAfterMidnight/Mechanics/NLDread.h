// NoLightAfterMidnight - Korkunun önden gelmesi: yaklaşan yaratığın uzaktan sesi, titreyen ev lambaları, tekleyen fener
// Yaratıklar Herald() ile haber verir (ses GERÇEK yerlerinden gelir); fener ve lambalar GetThreat() / GetLampLevel() okur.
// Level'e aktör koymak gerekmez.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NLDread.generated.h"

class USoundBase;
class USoundAttenuation;

UCLASS()
class NOLIGHTAFTERMIDNIGHT_API UNLDreadSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UNLDreadSubsystem* Get(const UObject* Context);
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UNLDreadSubsystem, STATGROUP_Tickables); }

	// Bir yaratık Location'da: oradan uzak bir ses gelir, ev lambaları LampSeconds boyunca titrer. Sound boşsa rastgele uzak ses.
	void Herald(const FVector& Location, float LampSeconds, USoundBase* Sound = nullptr, float Volume = 1.f);
	// Oyuncuya en yakın görünür yaratık: 0 = uzakta, 1 = dibinde
	float GetThreat() const { return Threat; }
	// Ev lambalarının ışık çarpanı (elektrik yok = 0, haber verilince titrer, yük artınca kısılır)
	float GetLampLevel() const { return LampLevel; }

	// Tehdit bu mesafede (cm) hissedilmeye başlar / en yüksek olur
	float FarDistance = 1400.f;
	float NearDistance = 350.f;

private:
	float Threat = 0.f;
	float ThreatTimer = 0.f;
	float LampLevel = 1.f;
	float LampBurst = 0.f;
	float LampStep = 0.f;
	int32 LastSound = INDEX_NONE;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> Sounds;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Attenuation;
	void UpdateThreat();
};

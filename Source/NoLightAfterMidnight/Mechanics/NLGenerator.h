// NoLightAfterMidnight - Jeneratör: yakıt, arıza, SPACE ile tamir mini oyunu
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NLInteractable.h"
#include "NLTypes.h"
#include "NLGenerator.generated.h"

class UStaticMeshComponent;
class UAudioComponent;
class USoundBase;
class UAnimMontage;
class UMaterialInstanceDynamic;
class ANLPlayerCharacter;

UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLGenerator : public AActor, public INLInteractable
{
	GENERATED_BODY()

public:
	ANLGenerator();
	virtual void Tick(float DeltaSeconds) override;

	// INLInteractable
	virtual void Interact(ANLPlayerCharacter* Player) override;
	virtual FText GetInteractPrompt(const ANLPlayerCharacter* Player) const override;

	UFUNCTION(BlueprintPure, Category = "NL|Generator")
	bool IsProducingPower() const { return Fuel > 0.f && !bBroken; }

	UFUNCTION(BlueprintPure, Category = "NL|Generator")
	bool IsBroken() const { return bBroken; }

	UFUNCTION(BlueprintPure, Category = "NL|Generator")
	float GetFuelPercent() const { return MaxFuel > 0.f ? Fuel / MaxFuel : 0.f; }

	UFUNCTION(BlueprintCallable, Category = "NL|Generator")
	void AddFuel(float Amount);

	// Benzin dökülürken bidonun kaldırılacağı nokta (From: oyuncunun konumu)
	FVector GetPourPoint(const FVector& From) const;

	// Test için: jeneratör bu kadar sn sonra bozulsun
	void SetBreakdownTimer(float Seconds) { BreakdownTimer = Seconds; }
	// Tek gecelik oynanış (NLNightScript): kendiliğinden bozulmaz; yakıt gece boyunca yeter
	void SetScripted() { bRandomBreakdowns = false; FuelDrainPerSecond = FMath::Min(FuelDrainPerSecond, 0.06f); Fuel = FMath::Max(Fuel, FMath::Min(StartFuel, MaxFuel)); }
	void ScriptBreakdown();

	// Jeneratörü hemen arızalandırır (zamanlayıcı da bunu çağırır)
	UFUNCTION(BlueprintCallable, Category = "NL|Generator")
	void BreakDown();

	// --- Tamir mini oyunu ---
	bool IsBeingRepaired() const { return RepairingPlayer.IsValid(); }
	void StartRepair(ANLPlayerCharacter* Player);
	void CancelRepair();
	// Oyuncu SPACE'e bastığında çağrılır
	void HandleRepairInput();

	float GetRepairProgress() const { return RequiredRepairHits > 0 ? (float)RepairHits / RequiredRepairHits : 1.f; }
	float GetNeedlePosition() const { return NeedlePos; }
	float GetZoneStart() const { return ZoneStart; }
	float GetZoneWidth() const { return ZoneWidth; }

	// Tamir barı jeneratörün üstündeki panelde mi gösteriliyor (değilse HUD çizer)
	bool IsRepairPanelInUse() const { return bPanelInUse; }
	// Tamir ederken bakılacak nokta: panel kullanılıyorsa panel, yoksa jeneratör
	FVector GetRepairLookPoint() const;

	UPROPERTY(BlueprintAssignable, Category = "NL|Generator")
	FNLOnSimpleEvent OnBrokeDown;

	UPROPERTY(BlueprintAssignable, Category = "NL|Generator")
	FNLOnSimpleEvent OnRepaired;

	UPROPERTY(BlueprintAssignable, Category = "NL|Generator")
	FNLOnSimpleEvent OnRepairMistake;

	UPROPERTY(BlueprintAssignable, Category = "NL|Generator")
	FNLOnSimpleEvent OnFuelEmpty;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NL|Components")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NL|Components")
	TObjectPtr<UAudioComponent> HumAudio;

	// Kontrol kutusundaki durum lambası (SM_NL_OldGenerator kontrol kutusu, yuva "MI_NL_GenLamp"): çalışırken yeşil, arızada kırmızı yanıp söner, yakıt yokken turuncu
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LampMID;
	// Lambanın etrafa vurduğu küçük renkli ışık (uzaktan da jeneratörün durumu anlaşılsın)
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<class UPointLightComponent> LampLight;
	void UpdateLamp();

	// ---- Yakıt ----
	UPROPERTY(EditAnywhere, Category = "NL|Fuel", meta = (ClampMin = "1"))
	float MaxFuel = 100.f;

	// Gün 1: %50 benzinle başlar
	UPROPERTY(EditAnywhere, Category = "NL|Fuel", meta = (ClampMin = "0"))
	float StartFuel = 50.f;

	// Saniyede düşen yakıt. 0.1 => %50 yakıt ~8 dakika
	UPROPERTY(EditAnywhere, Category = "NL|Fuel", meta = (ClampMin = "0"))
	float FuelDrainPerSecond = 0.1f;

	// ---- Arıza ----
	UPROPERTY(EditAnywhere, Category = "NL|Breakdown")
	bool bRandomBreakdowns = true;

	UPROPERTY(EditAnywhere, Category = "NL|Breakdown", meta = (ClampMin = "5"))
	float MinBreakdownInterval = 90.f;

	UPROPERTY(EditAnywhere, Category = "NL|Breakdown", meta = (ClampMin = "5"))
	float MaxBreakdownInterval = 180.f;

	// ---- Tamir ----
	// Kaç başarılı SPACE vuruşu gerekir
	UPROPERTY(EditAnywhere, Category = "NL|Repair", meta = (ClampMin = "1"))
	int32 RequiredRepairHits = 3;

	// İbre saniyede kaç "bar boyu" ilerler
	UPROPERTY(EditAnywhere, Category = "NL|Repair", meta = (ClampMin = "0.1"))
	float NeedleSpeed = 1.2f;

	// Doğru bölgenin genişliği (0-1)
	UPROPERTY(EditAnywhere, Category = "NL|Repair", meta = (ClampMin = "0.05", ClampMax = "0.9"))
	float ZoneWidth = 0.18f;

	// ---- Sesler ----
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> HumLoopSound;
	// Motor uğultusunun duyulduğu mesafe (cm, 5 m'den sonra kısılmaya başlar)
	UPROPERTY(EditAnywhere, Category = "NL|Audio") float HumHearDistance = 3500.f;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> EngineStartSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> EngineStopSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> BreakdownSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> RepairHitSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> RepairMistakeSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> RepairCompleteSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> RefuelSound;

	// ---- Oyuncu animasyonları ----
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimMontage> PlayerRepairMontage;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimMontage> PlayerRefuelMontage;
	// Benzin dökme hareketinin süresi (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float RefuelActionDuration = 2.8f;
	// Benzin ağzı (jeneratörün yerel koordinatı, cm). Sıfırsa kutunun üstü kullanılır; büyük bina gibi meshlerde elle ayarlayın.
	UPROPERTY(EditAnywhere, Category = "NL|Fuel") FVector FuelInletOffset = FVector::ZeroVector;

	// ---- Tamir paneli (SPACE barı jeneratörün üstündeki düz yüzeyde) ----
	// Kapalıysa ya da oyuncu paneli göremeyecek yerdeyse bar eskisi gibi ekranda çıkar
	UPROPERTY(EditAnywhere, Category = "NL|Repair Panel") bool bUseRepairPanel = false;
	// Panelin ortası ve yönü (jeneratöre göre, cm). Panelin +Y'si dışarı (oyuncuya), +X'i oyuncunun sağına bakar.
	UPROPERTY(EditAnywhere, Category = "NL|Repair Panel") FTransform RepairPanelTransform;
	// Barın eni ve boyu (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Repair Panel") FVector2D RepairPanelSize = FVector2D(54.f, 9.f);
	// Işıma çarpanı (gündüz de okunsun)
	UPROPERTY(EditAnywhere, Category = "NL|Repair Panel") float RepairPanelGlow = 1.f;
	// Boşsa M_NL_Glow. Color ve Intensity parametreleri olmalı
	UPROPERTY(EditAnywhere, Category = "NL|Repair Panel") TObjectPtr<class UMaterialInterface> RepairPanelMaterial;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneComponent> PanelRoot;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> PanelTrack;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> PanelZone;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> PanelNeedle;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PanelPips;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> PanelMIDs;

private:
	bool bPanelInUse = false;
	float PanelMistakeTimer = 0.f;
	bool CanSeePanel(const ANLPlayerCharacter* Player) const;
	void ShowPanel(bool bShow);
	void UpdatePanel(float DeltaSeconds);
	void PaintPanel(UStaticMeshComponent* C, const FLinearColor& Color, float Intensity);
	float Fuel = 0.f;
	bool bBroken = false;
	float BreakdownTimer = 0.f;

	TWeakObjectPtr<ANLPlayerCharacter> RepairingPlayer;
	int32 RepairHits = 0;
	float NeedlePos = 0.f;
	float NeedleDir = 1.f;
	float ZoneStart = 0.4f;

	void ScheduleNextBreakdown();
	void RandomizeZone();
	void NotifyPowerChanged(bool bPlayTransitionSounds);
	void FinishRepair();
};

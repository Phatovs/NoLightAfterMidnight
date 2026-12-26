// NoLightAfterMidnight - Güvenlik kamerası + altındaki savunma ışığı
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NLTypes.h"
#include "NLSecurityCamera.generated.h"

class USceneCaptureComponent2D;
class USpotLightComponent;
class UStaticMeshComponent;
class UArrowComponent;
class UTextureRenderTarget2D;
class UNLPowerConsumerComponent;
class USoundBase;
class UAudioComponent;

/**
 * Haritadaki 8 kameradan biri.
 * - SceneCapture: sadece aktif kamera görüntü çizer (performans).
 * - DefenseLight: SPACE ile yakılan güçlü parlama + yavaş sönme, 2 sn cooldown.
 * - DrownedSpawnPoint: Drowned'ın bu kamerada belireceği yer (ışık menzilinde).
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLSecurityCamera : public AActor
{
	GENERATED_BODY()

public:
	ANLSecurityCamera();
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "NL|Camera")
	FText GetCameraName() const { return CameraName; }

	// Ekranda "CAM 1 KİLER" gibi görünen yer adı. Boşsa CameraName kullanılır.
	UFUNCTION(BlueprintPure, Category = "NL|Camera")
	FText GetLocationLabel() const { return LocationLabel; }

	// Level'a elle konmuş kamera modelinin yerine geçer: model aynı yerde, aynı duruşta kalır (NLSecurityDesk çağırır, BeginPlay'den önce)
	void SetupFromModel(const UStaticMeshComponent* Model, const FTransform& ModelWorld);
	void SetNames(const FString& Name, const FString& Label) { CameraName = FText::FromString(Name); LocationLabel = FText::FromString(Label); }
	// Boğulmuş'un belireceği yeri kameranın önündeki zemine koyar
	void PlaceDrownedSpawn(const AActor* Ignore);

	// Masa bu kamerayı monitöre bağlar/çözer
	void SetNightVisionBoost(float EV);
	void SetFeedActive(bool bActive, UTextureRenderTarget2D* Target, UPrimitiveComponent* Screen = nullptr);

	// Işığı yakar. Elektrik yoksa veya cooldown sürüyorsa false döner.
	UFUNCTION(BlueprintCallable, Category = "NL|Camera")
	bool Flash();

	UFUNCTION(BlueprintPure, Category = "NL|Camera")
	float GetCooldownRemaining() const { return CooldownRemaining; }

	UFUNCTION(BlueprintPure, Category = "NL|Camera")
	float GetCooldownPercent() const { return FlashCooldown > 0.f ? CooldownRemaining / FlashCooldown : 0.f; }

	FTransform GetDrownedSpawnTransform() const;

	// Kamerayı yatayda döndürür (Direction -1 sola, +1 sağa); ortadan en fazla PanLimit kadar. Kamera ekranındaki oklar çağırır.
	UFUNCTION(BlueprintCallable, Category = "NL|Camera")
	void Pan(float Direction, float DeltaSeconds);

	UFUNCTION(BlueprintPure, Category = "NL|Camera")
	float GetPanYaw() const { return PanYaw; }

	UFUNCTION(BlueprintPure, Category = "NL|Camera")
	float GetPanLimit() const { return PanLimit; }

	// Masa bu kamerayı kontrol ediyor mu (aktif kamera + oyuncu masada). Kontrol bırakılınca kamera kendiliğinden ortaya döner.
	void SetControlled(bool bInControlled) { bControlled = bInControlled; }

	// Görüntü parazitinin şiddeti (0-1). Yaratıklar her karede yazar; yazılmazsa hızla söner.
	void SetInterference(float Amount) { InterferenceTarget = FMath::Max(InterferenceTarget, FMath::Clamp(Amount, 0.f, 1.f)); }
	UFUNCTION(BlueprintPure, Category = "NL|Camera") float GetInterference() const { return Interference; }

	// Görüntüde anlık "yanma" efekti (nişangahın ortasından). HUD GetBurnAlpha ile çizer.
	void TriggerBurn() { BurnElapsed = 0.f; }
	// 0 = yok; 0'dan büyükse efektin ilerlemesi (0..1)
	UFUNCTION(BlueprintPure, Category = "NL|Camera") float GetBurnProgress() const { return BurnElapsed >= 0.f ? FMath::Clamp(BurnElapsed / FMath::Max(BurnDuration, 0.05f), 0.f, 1.f) : 0.f; }
	UFUNCTION(BlueprintPure, Category = "NL|Camera") bool IsBurning() const { return BurnElapsed >= 0.f; }

	// Görüntünün çekildiği yer/yön ve yatay görüş açısı (yaratıkların nişan kontrolü için)
	FTransform GetViewTransform() const;
	float GetViewFOV() const;
	// Dönmemiş haldeki bakış yönü (kök + kameranın başlangıç yönü)
	FRotator GetBaseViewRotation() const;
	bool IsPowered() const;
	// Bu nokta kameranın (ortadaki, dönmemiş) görüntüsünde mi: menzil, açı ve arada engel yok
	bool CanSee(const FVector& Point, const AActor* Ignore = nullptr, float Range = 2200.f) const;
	// Noktanın (dönmemiş) görüntüdeki yeri: -1..1, sağ ve yukarı artı. Kameranın arkasındaysa false.
	bool ProjectToFeed(const FVector& Point, FVector2D& Out) const;
	// Yolun ne kadarı bu kamerada görünür (0..1); bStartSeen: yolun başı görüntünün içinde mi
	float GetSeenShare(const TArray<FVector>& Path, bool& bStartSeen, const AActor* Ignore = nullptr) const;
	// Oyuncu masada ve şu an bu kameraya bakıyor
	bool IsWatched() const { return bControlled; }

	UPROPERTY(BlueprintAssignable, Category = "NL|Camera")
	FNLOnCameraFlashed OnFlashed;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> CameraMesh;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneCaptureComponent2D> SceneCapture;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USpotLightComponent> DefenseLight;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UArrowComponent> DrownedSpawnPoint;
	// Gece görüşünün kızılötesi ışığı: izlenen kameradaki yaratığı (Boğulmuş, Sabotajcı) karanlıktan ayırır. Sadece oyuncu masadayken yanar.
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<class UPointLightComponent> InfraredLight;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UNLPowerConsumerComponent> PowerConsumer;

	UPROPERTY(EditAnywhere, Category = "NL|Camera") FText CameraName = FText::FromString(TEXT("Cam01"));
	UPROPERTY(EditAnywhere, Category = "NL|Camera") FText LocationLabel;

	// --- CCTV görünümü (gece görüşü: gri, kontrastlı, grenli) ---
	UPROPERTY(EditAnywhere, Category = "NL|CCTV") bool bApplyCCTVLook = true;
	UPROPERTY(EditAnywhere, Category = "NL|CCTV", meta = (ClampMin = "0", ClampMax = "1")) float CCTVSaturation = 0.f;
	UPROPERTY(EditAnywhere, Category = "NL|CCTV", meta = (ClampMin = "0", ClampMax = "3")) float CCTVContrast = 1.25f;
	// Karanlık yerleri açar (1 = kapalı): siluetler seçilsin
	UPROPERTY(EditAnywhere, Category = "NL|CCTV", meta = (ClampMin = "0.5", ClampMax = "2")) float CCTVGamma = 1.f;
	// Karanlık sahnede görüntüyü aydınlatır (gece görüşü hissi)
	UPROPERTY(EditAnywhere, Category = "NL|CCTV", meta = (ClampMin = "-5", ClampMax = "8")) float CCTVExposureBias = 1.f;
	// Gece görüşü (EV, 0 = kapalı): karanlık level'da görüntünün sabit pozlaması; kamera ışığı yanınca kendiliğinden kısılır
	UPROPERTY(EditAnywhere, Category = "NL|CCTV", meta = (ClampMin = "0", ClampMax = "8")) float NightVisionBoost = 0.f;
	UPROPERTY(EditAnywhere, Category = "NL|CCTV") FLinearColor CCTVTint = FLinearColor(0.95f, 1.f, 0.98f);
	UPROPERTY(EditAnywhere, Category = "NL|CCTV", meta = (ClampMin = "0", ClampMax = "1")) float CCTVFilmGrain = 0.1f;
	UPROPERTY(EditAnywhere, Category = "NL|CCTV", meta = (ClampMin = "0", ClampMax = "1")) float CCTVVignette = 0.35f;
	UPROPERTY(EditAnywhere, Category = "NL|CCTV", meta = (ClampMin = "0", ClampMax = "8")) float CCTVBloom = 0.8f;
	// Kenarlarda renk kayması (lens hatası)
	UPROPERTY(EditAnywhere, Category = "NL|CCTV", meta = (ClampMin = "0", ClampMax = "5")) float CCTVChromaticAberration = 0.2f;

	// --- Yatay dönme (ekrandaki sağ/sol oklar) ---
	// Ortadan sağa ve sola en fazla bu kadar döner (derece)
	UPROPERTY(EditAnywhere, Category = "NL|Pan", meta = (ClampMin = "0", ClampMax = "90")) float PanLimit = 35.f;
	// Dönme hızı (derece/sn)
	UPROPERTY(EditAnywhere, Category = "NL|Pan", meta = (ClampMin = "1")) float PanSpeed = 30.f;
	// Kameradan çıkınca ortaya dönüş hızı (derece/sn)
	UPROPERTY(EditAnywhere, Category = "NL|Pan", meta = (ClampMin = "1")) float ReturnSpeed = 25.f;
	// Yanma efektinin süresi (sn)
	UPROPERTY(EditAnywhere, Category = "NL|CCTV", meta = (ClampMin = "0.05")) float BurnDuration = 0.7f;

	// Kızılötesi ışığın şiddeti (cd); 0 = kapalı
	UPROPERTY(EditAnywhere, Category = "NL|CCTV", meta = (ClampMin = "0")) float InfraredIntensity = 2.2f;

	UPROPERTY(EditAnywhere, Category = "NL|Light") float FlashPeakIntensity = 80000.f;
	UPROPERTY(EditAnywhere, Category = "NL|Light") float FlashRiseTime = 0.06f;
	UPROPERTY(EditAnywhere, Category = "NL|Light") float FlashFadeTime = 1.6f;
	UPROPERTY(EditAnywhere, Category = "NL|Light") float FlashCooldown = 2.f;
	// Her parlamanın ortak hatta bindirdiği yük (0-1; 1 = hat çöker). Yalnız sıralı gecelerde.
	UPROPERTY(EditAnywhere, Category = "NL|Light") float FlashLoad = 0.2f;

	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> FlashSound;
	// Elektrik yokken / cooldown'dayken SPACE'e basılırsa
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> FlashFailSound;
	// Kamera dönerken çalan motor sesi (döngü). Boş bırakılabilir.
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> PanMotorLoop;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UAudioComponent> PanAudio;

	UFUNCTION()
	void HandlePowerChanged(bool bHasPower);

private:
	void ApplyCCTVLook();
	void UpdateInfrared();

	float FlashElapsed = -1.f;
	float CooldownRemaining = 0.f;
	bool bFeedActive = false;
	// Görüntünün gösterildiği monitör: ekranda değilse kamera çizmez (performans)
	TWeakObjectPtr<UPrimitiveComponent> FeedScreen;
	float CaptureCooldown = 0.f;
	void TickFeed(float DeltaSeconds);

	// Dönme: kameranın parçaları kökün etrafında Z ekseninde döner (başlangıç yerleri BeginPlay'de saklanır)
	float PanYaw = 0.f;
	float PanActiveTimer = 0.f;
	bool bControlled = false;
	float Interference = 0.f;
	float InterferenceTarget = 0.f;
	float BurnElapsed = -1.f;
	TArray<TPair<TWeakObjectPtr<USceneComponent>, FTransform>> PanBase;
	void ApplyPan();
};

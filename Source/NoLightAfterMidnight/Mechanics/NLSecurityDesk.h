// NoLightAfterMidnight - Masa + bilgisayar: kamera akışı ve harita
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NLInteractable.h"
#include "NLTypes.h"
#include "NLSecurityDesk.generated.h"

class ANLSecurityCamera;
class UCameraComponent;
class UStaticMeshComponent;
class UArrowComponent;
class UAudioComponent;
class UTextureRenderTarget2D;
class UMaterialInstanceDynamic;
class UNLPowerConsumerComponent;
class USoundBase;

/**
 * Oyuncu buraya oturur (E). Görüş masanın ViewCamera'sına yumuşakça geçer.
 * Monitör materyali aktif kameranın RenderTarget'ını gösterir.
 * Elektrik giderse monitör kararır, kamera değiştirme ve ışık çalışmaz.
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLSecurityDesk : public AActor, public INLInteractable
{
	GENERATED_BODY()

public:
	// Kamera ekranındaki haritada yer alan kamera sayısı (CAM01..CAM05)
	static constexpr int32 MapCameraCount = 5;

	ANLSecurityDesk();

	// İlk gecenin hedef yazısı (sol üst): masanın bu level'de nerede olduğunu söyler
	UPROPERTY(EditAnywhere, Category = "NL|Setup") FString ObjectiveText = TEXT("Get to the lighthouse.");

	virtual void Interact(ANLPlayerCharacter* Player) override;
	virtual FText GetInteractPrompt(const ANLPlayerCharacter* Player) const override;
	// Oturma işareti sandalyenin üstünde
	virtual bool GetMarkerPoint(FVector& OutPoint) const override;

	// Oturmak için bakılacak yerler: yalnız sandalye ve monitör (masanın kendisi değil; orası çekmecelerin)
	void GetSitTargets(TArray<FBox>& Out) const;
	bool IsMonitor(const UPrimitiveComponent* Comp) const;
	bool IsChair(const UPrimitiveComponent* Comp) const;
	float GetMonitorCaseRadius() const { return MonitorCaseRadius; }

	// Kameralar listesi boşsa level'daki kameraları bulup bağlar (BeginPlay sırası önemli olmasın diye herkes çağırabilir)
	void EnsureCameras();

	UFUNCTION(BlueprintCallable, Category = "NL|Desk") void SwitchToCamera(int32 Index);
	UFUNCTION(BlueprintCallable, Category = "NL|Desk") void NextCamera();
	UFUNCTION(BlueprintCallable, Category = "NL|Desk") void PreviousCamera();
	// Kamera ekranındaki sağ/sol ok: aktif kamerayı döndürür (Direction -1 sol, +1 sağ)
	UFUNCTION(BlueprintCallable, Category = "NL|Desk") void PanActiveCamera(float Direction, float DeltaSeconds);

	// SPACE: aktif kameranın altındaki ışığı yakar
	UFUNCTION(BlueprintCallable, Category = "NL|Desk") bool FlashActiveCamera();

	UFUNCTION(BlueprintPure, Category = "NL|Desk") ANLSecurityCamera* GetActiveCamera() const;
	UFUNCTION(BlueprintPure, Category = "NL|Desk") int32 GetActiveIndex() const { return ActiveIndex; }
	UFUNCTION(BlueprintPure, Category = "NL|Desk") bool IsPowered() const;

	const TArray<TObjectPtr<ANLSecurityCamera>>& GetCameras() const { return Cameras; }
	FTransform GetSeatTransform() const;
	float GetViewBlendTime() const { return ViewBlendTime; }

	// Oturma pozu için: kalçanın sandalyedeki yeri, zemin, masa yüksekliği ve bakılacak monitör
	FVector GetSitPelvisLocation() const;
	float GetFloorZ() const { return GetActorLocation().Z; }
	float GetDeskSurfaceHeight() const { return DeskSurfaceHeight; }
	FVector GetMonitorLocation() const;
	UTextureRenderTarget2D* GetFeedRenderTarget() const { return FeedRenderTarget; }

	void OnPlayerSeated();
	void OnPlayerLeft();

	UPROPERTY(BlueprintAssignable, Category = "NL|Desk")
	FNLOnCameraChanged OnActiveCameraChanged;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> DeskMesh;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> MonitorMesh;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UCameraComponent> ViewCamera;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UArrowComponent> SeatPoint;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> ChairSeat;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> ChairBack;

	// Sandalye oturağının zeminden yüksekliği ve masa üstü yüksekliği (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Desk") float SeatHeight = 48.f;
	UPROPERTY(EditAnywhere, Category = "NL|Desk") float DeskSurfaceHeight = 76.f;
	// Monitörün kasası ayrı bir modelse: ekranın bu kadar yakınına (cm) bakmak monitöre bakmak sayılır
	UPROPERTY(EditAnywhere, Category = "NL|Desk") float MonitorCaseRadius = 55.f;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UAudioComponent> MonitorAudio;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UNLPowerConsumerComponent> PowerConsumer;

	// Sahnedeki 5 kamerayı sırayla buraya ekleyin (CAM 01..CAM 05; kamera haritasındaki sırayla)
	UPROPERTY(EditInstanceOnly, Category = "NL|Desk") TArray<TObjectPtr<ANLSecurityCamera>> Cameras;

	// Liste boşsa: level'daki NLSecurityCamera'lar ve elle konmuş kamera modelleri (SM_Kamera, SM_NL_SecurityCam) oyun başında kendiliğinden bağlanır.
	// Aktörün adı KAM_ISKELE gibi başlıyorsa monitörde ISKELE yazar (yalnız editörden oynarken; paketlenmiş oyunda CAMERA 1..5)
	UPROPERTY(EditAnywhere, Category = "NL|Desk") bool bAutoFindCameras = true;

	// Boş bırakılırsa oyun başında otomatik oluşturulur
	UPROPERTY(EditAnywhere, Category = "NL|Desk") TObjectPtr<UTextureRenderTarget2D> FeedRenderTarget;
	UPROPERTY(EditAnywhere, Category = "NL|Desk") FIntPoint AutoFeedResolution = FIntPoint(1280, 720);
	UPROPERTY(EditAnywhere, Category = "NL|Desk") int32 MonitorMaterialIndex = 0;
	UPROPERTY(EditAnywhere, Category = "NL|Desk") FName FeedTextureParam = TEXT("FeedTexture");
	UPROPERTY(EditAnywhere, Category = "NL|Desk") FName PowerParam = TEXT("Power");
	UPROPERTY(EditAnywhere, Category = "NL|Desk") float ViewBlendTime = 0.8f;

	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> CameraSwitchSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> ComputerOnSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> ComputerOffSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> MonitorHumLoop;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> SitDownSound;

	UFUNCTION()
	void HandlePowerChanged(bool bHasPower);

private:
	int32 ActiveIndex = 0;
	bool bPlayerSeated = false;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MonitorMID;

	void RefreshFeed();
	bool bCamerasReady = false;
	// Kendiliğinden bağlanan kameraların gece görüşü kazancı (EV); gece level'ında yükselt
	UPROPERTY(EditAnywhere, Category = "NL|Desk", meta = (ClampMin = "0", ClampMax = "8")) float AutoCameraNightBoost = 0.f;
	ANLSecurityCamera* AdoptCameraModel(AActor* Model, class UStaticMeshComponent* ModelMesh, bool bLensAlongY);
};

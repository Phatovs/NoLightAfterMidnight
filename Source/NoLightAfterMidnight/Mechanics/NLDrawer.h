// NoLightAfterMidnight - E ile açılıp kapanan çekmece
// Orijin = çekmecenin kapalıyken durduğu yer. Açılınca Body, SlideOffset kadar (aktöre göre) kayar.
// İçine ayıcık saklanabilir (ANLMotherHouse > Teddy Containers): ayıcık Body'ye bağlanır, çekmeceyle birlikte gelir.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NLInteractable.h"
#include "NLDrawer.generated.h"

class UStaticMeshComponent;
class USoundBase;

UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLDrawer : public AActor, public INLInteractable
{
	GENERATED_BODY()

public:
	ANLDrawer();
	virtual void Tick(float DeltaSeconds) override;

	virtual void Interact(ANLPlayerCharacter* Player) override;
	virtual FText GetInteractPrompt(const ANLPlayerCharacter* Player) const override;

	// İşaret kulbun olduğu ön yüzde durur (üstte olsaydı masanın tablasında görünürdü)
	virtual bool GetMarkerPoint(FVector& OutPoint) const override;
	FVector GetFrontPoint() const;

	void SetOpen(bool bNewOpen, bool bInstant = false);
	bool IsOpen() const { return bOpen; }
	UStaticMeshComponent* GetBody() const { return Body; }

	// Açıkken kayma (cm, aktöre göre)
	UPROPERTY(EditAnywhere, Category = "NL|Drawer") FVector SlideOffset = FVector(40.f, 0.f, 0.f);
	UPROPERTY(EditAnywhere, Category = "NL|Drawer", meta = (ClampMin = "0.05")) float SlideTime = 0.55f;
	UPROPERTY(EditAnywhere, Category = "NL|Drawer") bool bStartOpen = false;

	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> OpenSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> CloseSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") float SoundVolume = 0.55f;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") float SoundPitch = 1.35f;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> Body;

private:
	void ApplySlide();
	bool bOpen = false;
	float Alpha = 0.f;   // 0 kapalı .. 1 açık
};

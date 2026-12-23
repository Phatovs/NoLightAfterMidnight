// NoLightAfterMidnight - Mekanik vitrini tabelası (MechanicsShowcase level'i)
// İki direk üstünde koyu tahta pano; önünde başlık, alt başlık, madde madde açıklama ve test satırı.
// Yazı Slate ile çizilir (Türkçe karakterler için TextRender yerine WidgetComponent), bir kez çizilip dondurulur.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NLShowcaseSign.generated.h"

class UStaticMeshComponent;
class UWidgetComponent;

UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLShowcaseSign : public AActor
{
	GENERATED_BODY()

public:
	ANLShowcaseSign();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	// Sol üstteki sıra numarası (0 = gösterme)
	UPROPERTY(EditAnywhere, Category = "NL|Showcase") int32 Number = 1;
	UPROPERTY(EditAnywhere, Category = "NL|Showcase") FText Title;
	UPROPERTY(EditAnywhere, Category = "NL|Showcase") FText Subtitle;
	// Her satır bir madde olur
	UPROPERTY(EditAnywhere, Category = "NL|Showcase", meta = (MultiLine = true)) FText Description;
	// En altta, nasıl denenir (konsol komutu, tuş)
	UPROPERTY(EditAnywhere, Category = "NL|Showcase", meta = (MultiLine = true)) FText TestHint;

	// Pano ölçüsü (cm): genişlik, yükseklik
	UPROPERTY(EditAnywhere, Category = "NL|Showcase") FVector2D BoardSize = FVector2D(340.f, 250.f);
	// Panonun alt kenarının yerden yüksekliği (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Showcase") float BoardBottom = 70.f;
	// Yazının parlaklığı (ışıksız çizilir; sahne pozlamasına göre ayarla)
	UPROPERTY(EditAnywhere, Category = "NL|Showcase") float Brightness = 1.f;
	// Piksel / cm (yazı keskinliği)
	UPROPERTY(EditAnywhere, Category = "NL|Showcase") float PixelsPerCm = 4.f;

	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> Board;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> PostLeft;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> PostRight;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UWidgetComponent> Text;

private:
	void Layout();
	void BuildText();
};

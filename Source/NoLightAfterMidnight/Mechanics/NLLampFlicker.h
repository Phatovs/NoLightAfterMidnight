// NoLightAfterMidnight - Level'a elle konmuş lambaları ara ara tekletir (eski elektrik tesisatı)
// Lambanın Tags listesine "NLFlicker" yazılır; bu aktör level'da bir kez durur, etiketli bütün ışıkları bulur.
// Her lamba ayrı zamanda tekler. Işık açısından ucuz: sadece parlaklık değişir.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NLLightStutter.h"
#include "NLLampFlicker.generated.h"

class ULightComponent;

UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLLampFlicker : public AActor
{
	GENERATED_BODY()

public:
	ANLLampFlicker();
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "NL|Flicker") FName LampTag = TEXT("NLFlicker");
	// İki tekleme arası (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Flicker") FVector2D Interval = FVector2D(9.f, 26.f);
	// Tekleme sırasında ışık en fazla bu orana kadar düşer (0 = tamamen söner)
	UPROPERTY(EditAnywhere, Category = "NL|Flicker", meta = (ClampMin = "0", ClampMax = "1")) float MinLevel = 0.1f;

protected:
	virtual void BeginPlay() override;

private:
	struct FLamp
	{
		TWeakObjectPtr<ULightComponent> Light;
		float Base = 0.f;
		float Last = 1.f;
		bool bStutter = true;
		FNLLightStutter Stutter;
	};
	TArray<FLamp> Lamps;
	// Evin bütün lambaları: elektrik kesilince söner, yaratık yaklaşınca titrer (NLDread)
	void AddLamp(ULightComponent* L, bool bStutter);
};

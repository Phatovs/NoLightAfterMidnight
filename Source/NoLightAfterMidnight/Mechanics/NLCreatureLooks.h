// NoLightAfterMidnight - Canavarların görünüşü: Project Settings > Game > NL Creature Looks
// Fab'dan (ya da başka yerden) alınan, UE4 / UE5 mankeni iskeletli bir model buraya seçilince o canavar oyunda onunla görünür.
// Animasyon, çarpışma, hız ve jumpscare aynı kalır; mankenin pozu modele kemik adlarıyla aktarılır.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "NLCreatureLooks.generated.h"

class USkeletalMesh;

USTRUCT()
struct FNLCreatureLook
{
	GENERATED_BODY()

	// Boşsa şimdiki manken kalır
	UPROPERTY(EditAnywhere, Category = "Look") TSoftObjectPtr<USkeletalMesh> Mesh;
	// Oyundaki boyu (cm); model bu boya ölçeklenir
	UPROPERTY(EditAnywhere, Category = "Look", meta = (ClampMin = "40", ClampMax = "320")) float Height = 185.f;
	// Çığlıkta ağız ne kadar açılır (modelde "jaw" kemiği varsa)
	UPROPERTY(EditAnywhere, Category = "Look", meta = (ClampMin = "0", ClampMax = "1.2")) float MouthOpen = 1.f;
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "NL Creature Looks"))
class NOLIGHTAFTERMIDNIGHT_API UNLCreatureLooks : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, Category = "Creatures") FNLCreatureLook Runner;
	UPROPERTY(Config, EditAnywhere, Category = "Creatures") FNLCreatureLook Drowned;
	UPROPERTY(Config, EditAnywhere, Category = "Creatures") FNLCreatureLook Mother;
	UPROPERTY(Config, EditAnywhere, Category = "Creatures") FNLCreatureLook Saboteur;
	// Annenin evinde ağlayan kız (ve onun jumpscare'i)
	UPROPERTY(Config, EditAnywhere, Category = "Creatures") FNLCreatureLook Child;
};

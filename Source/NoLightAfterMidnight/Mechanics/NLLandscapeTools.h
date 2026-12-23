#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NLLandscapeTools.generated.h"

class ALandscape;
class UMaterialInterface;

/**
 * Editör yardımcısı: ham yükseklik dosyasından (.r16, 16 bit, little-endian, satır satır) landscape oluşturur.
 * Level kurulum scriptleri (Scripts/nl_build_gameplaytest.py) Python'dan çağırır. Oyunda bir şey yapmaz.
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API UNLLandscapeTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * SizeVerts: kenar başına köşe sayısı (ör. 1009 = 8x8 parça, parça başına 2x2 alt bölüm, alt bölüm 63 kare).
	 * Location: landscape'in (0,0) köşesinin dünya konumu. Scale: köşe aralığı (X,Y) ve yükseklik ölçeği (Z, 100 = +-256 m).
	 */
	UFUNCTION(BlueprintCallable, Category = "NL|Editor", meta = (WorldContext = "WorldContextObject"))
	static ALandscape* CreateLandscapeFromRaw(UObject* WorldContextObject, const FString& RawFile, int32 SizeVerts,
		int32 SubsectionQuads, int32 SubsectionsPerComponent, FVector Location, FVector Scale, UMaterialInterface* Material);
};

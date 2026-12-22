#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "FPSBlockoutLibrary.generated.h"

class ALandscape;
class UMaterialInterface;

/** Editor helpers for building blockout levels from Python (the Landscape import API is C++ only). */
UCLASS()
class FPSANIMTEST_API UFPSBlockoutLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/**
	 * Creates a landscape (editor only) from a height grid. Heights are in centimetres, row-major (Y rows, X columns),
	 * size (ComponentsX * QuadsPerSection + 1) x (ComponentsY * QuadsPerSection + 1), one section per component.
	 * Location is the landscape's corner; Scale.X/Y = cm per quad, Scale.Z = vertical scale (100 -> 1 unit = 0.78 cm).
	 */
	UFUNCTION(BlueprintCallable, Category = "Blockout", meta = (WorldContext = "WorldContextObject"))
	static ALandscape* CreateLandscapeFromHeights(UObject* WorldContextObject, FVector Location, FVector Scale, int32 ComponentsX, int32 ComponentsY,
		int32 QuadsPerSection, const TArray<float>& HeightsCm, UMaterialInterface* Material);

	/**
	 * Same as CreateLandscapeFromHeights, plus paint layers: for every name in LayerNames a layer info asset
	 * LayerInfoFolder/LI_<Name> is found or created (save it afterwards), and its weights are imported.
	 * LayerWeights holds one 0..255 weight per vertex for each layer, layer after layer (same vertex order as HeightsCm).
	 * The landscape material should blend layers with the same names (LandscapeLayerBlend).
	 */
	UFUNCTION(BlueprintCallable, Category = "Blockout", meta = (WorldContext = "WorldContextObject"))
	static ALandscape* CreateLandscapeWithLayers(UObject* WorldContextObject, FVector Location, FVector Scale, int32 ComponentsX, int32 ComponentsY,
		int32 QuadsPerSection, const TArray<float>& HeightsCm, UMaterialInterface* Material, const TArray<FString>& LayerNames,
		const TArray<uint8>& LayerWeights, const FString& LayerInfoFolder);
};

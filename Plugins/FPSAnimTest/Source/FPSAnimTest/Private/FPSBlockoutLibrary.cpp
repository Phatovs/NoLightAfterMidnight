#include "FPSBlockoutLibrary.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeProxy.h"
#include "LandscapeLayerInfoObject.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "UObject/Package.h"
#include "AssetRegistry/AssetRegistryModule.h"

#if WITH_EDITOR
static ALandscape* SpawnAndImportLandscape(UWorld* World, FVector Location, FVector Scale, int32 SizeX, int32 SizeY, int32 QuadsPerSection,
	const TArray<float>& HeightsCm, UMaterialInterface* Material, TArray<FLandscapeImportLayerInfo>&& Layers)
{
	// landscape height: 32768 = 0, one unit = Scale.Z / 128 cm
	TArray<uint16> Data;
	Data.SetNumUninitialized(HeightsCm.Num());
	const float UnitsPerCm = 128.f / FMath::Max(1.f, (float)Scale.Z);
	for (int32 i = 0; i < HeightsCm.Num(); ++i)
	{
		Data[i] = (uint16)FMath::Clamp(FMath::RoundToInt(32768.f + HeightsCm[i] * UnitsPerCm), 0, 65535);
	}
	TMap<FGuid, TArray<uint16>> HeightDataPerLayers;
	HeightDataPerLayers.Add(FGuid(), MoveTemp(Data));
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayerDataPerLayers;
	MaterialLayerDataPerLayers.Add(FGuid(), MoveTemp(Layers));

	ALandscape* Landscape = World->SpawnActor<ALandscape>(Location, FRotator::ZeroRotator);
	if (!Landscape) return nullptr;
	Landscape->LandscapeMaterial = Material;
	Landscape->SetActorRelativeScale3D(Scale);
	Landscape->StaticLightingLOD = FMath::DivideAndRoundUp(FMath::CeilLogTwo((SizeX * SizeY) / (2048 * 2048) + 1), (uint32)2);
	Landscape->Import(FGuid::NewGuid(), 0, 0, SizeX - 1, SizeY - 1, 1, QuadsPerSection, HeightDataPerLayers, TEXT(""),
		MaterialLayerDataPerLayers, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
	if (ULandscapeInfo* Info = Landscape->GetLandscapeInfo()) Info->UpdateLayerInfoMap(Landscape);
	return Landscape;
}

static ULandscapeLayerInfoObject* GetOrCreateLayerInfo(const FString& Folder, const FString& Name)
{
	const FString AssetName = TEXT("LI_") + Name;
	const FString PackageName = Folder / AssetName;
	const FString ObjectPath = PackageName + TEXT(".") + AssetName;
	if (ULandscapeLayerInfoObject* Existing = LoadObject<ULandscapeLayerInfoObject>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		return Existing;
	}
	UPackage* Package = CreatePackage(*PackageName);
	ULandscapeLayerInfoObject* Info = NewObject<ULandscapeLayerInfoObject>(Package, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	Info->SetLayerName(FName(*Name), false);
	FAssetRegistryModule::AssetCreated(Info);
	Package->MarkPackageDirty();
	return Info;
}
#endif

ALandscape* UFPSBlockoutLibrary::CreateLandscapeFromHeights(UObject* WorldContextObject, FVector Location, FVector Scale, int32 ComponentsX, int32 ComponentsY,
	int32 QuadsPerSection, const TArray<float>& HeightsCm, UMaterialInterface* Material)
{
#if WITH_EDITOR
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	if (!World) return nullptr;
	const int32 SizeX = ComponentsX * QuadsPerSection + 1;
	const int32 SizeY = ComponentsY * QuadsPerSection + 1;
	if (HeightsCm.Num() != SizeX * SizeY)
	{
		UE_LOG(LogTemp, Error, TEXT("CreateLandscapeFromHeights: expected %d heights, got %d"), SizeX * SizeY, HeightsCm.Num());
		return nullptr;
	}
	return SpawnAndImportLandscape(World, Location, Scale, SizeX, SizeY, QuadsPerSection, HeightsCm, Material, TArray<FLandscapeImportLayerInfo>());
#else
	return nullptr;
#endif
}

ALandscape* UFPSBlockoutLibrary::CreateLandscapeWithLayers(UObject* WorldContextObject, FVector Location, FVector Scale, int32 ComponentsX, int32 ComponentsY,
	int32 QuadsPerSection, const TArray<float>& HeightsCm, UMaterialInterface* Material, const TArray<FString>& LayerNames,
	const TArray<uint8>& LayerWeights, const FString& LayerInfoFolder)
{
#if WITH_EDITOR
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	if (!World) return nullptr;
	const int32 SizeX = ComponentsX * QuadsPerSection + 1;
	const int32 SizeY = ComponentsY * QuadsPerSection + 1;
	const int32 NumVerts = SizeX * SizeY;
	if (HeightsCm.Num() != NumVerts || LayerWeights.Num() != NumVerts * LayerNames.Num())
	{
		UE_LOG(LogTemp, Error, TEXT("CreateLandscapeWithLayers: expected %d heights and %d weights, got %d and %d"),
			NumVerts, NumVerts * LayerNames.Num(), HeightsCm.Num(), LayerWeights.Num());
		return nullptr;
	}
	TArray<FLandscapeImportLayerInfo> Layers;
	for (int32 L = 0; L < LayerNames.Num(); ++L)
	{
		const FName LayerFName(*LayerNames[L]);
		FLandscapeImportLayerInfo Layer{LayerFName};
		Layer.LayerInfo = GetOrCreateLayerInfo(LayerInfoFolder, LayerNames[L]);
		Layer.LayerData.Append(LayerWeights.GetData() + L * NumVerts, NumVerts);
		Layers.Add(MoveTemp(Layer));
	}
	return SpawnAndImportLandscape(World, Location, Scale, SizeX, SizeY, QuadsPerSection, HeightsCm, Material, MoveTemp(Layers));
#else
	return nullptr;
#endif
}

#include "NLLandscapeTools.h"

#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"

#if WITH_EDITOR
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeProxy.h"
#endif

ALandscape* UNLLandscapeTools::CreateLandscapeFromRaw(UObject* WorldContextObject, const FString& RawFile, int32 SizeVerts,
	int32 SubsectionQuads, int32 SubsectionsPerComponent, FVector Location, FVector Scale, UMaterialInterface* Material)
{
#if WITH_EDITOR
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("NLLandscape: dunya yok"));
		return nullptr;
	}

	// Boyut kontrolü: (SizeVerts - 1) parça başına kare sayısına tam bölünmeli
	const int32 ComponentQuads = SubsectionQuads * SubsectionsPerComponent;
	if (SizeVerts < 2 || ComponentQuads <= 0 || (SizeVerts - 1) % ComponentQuads != 0)
	{
		UE_LOG(LogTemp, Error, TEXT("NLLandscape: gecersiz boyut %d (parca %d kare)"), SizeVerts, ComponentQuads);
		return nullptr;
	}

	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *RawFile) || Bytes.Num() != SizeVerts * SizeVerts * 2)
	{
		UE_LOG(LogTemp, Error, TEXT("NLLandscape: dosya okunamadi ya da boyutu yanlis: %s (%d bayt)"), *RawFile, Bytes.Num());
		return nullptr;
	}
	TArray<uint16> Heights;
	Heights.SetNumUninitialized(SizeVerts * SizeVerts);
	FMemory::Memcpy(Heights.GetData(), Bytes.GetData(), Bytes.Num());

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ALandscape* Landscape = World->SpawnActor<ALandscape>(Location, FRotator::ZeroRotator, Params);
	if (!Landscape)
	{
		return nullptr;
	}
	Landscape->SetActorRelativeScale3D(Scale);
	Landscape->LandscapeMaterial = Material;

	TMap<FGuid, TArray<uint16>> HeightPerLayer;
	HeightPerLayer.Add(FGuid(), MoveTemp(Heights));
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialPerLayer;
	MaterialPerLayer.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());

	Landscape->Import(FGuid::NewGuid(), 0, 0, SizeVerts - 1, SizeVerts - 1, SubsectionsPerComponent, SubsectionQuads,
		HeightPerLayer, nullptr, MaterialPerLayer, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());

	if (ULandscapeInfo* Info = Landscape->GetLandscapeInfo())
	{
		Info->UpdateLayerInfoMap(Landscape);
	}
	UE_LOG(LogTemp, Display, TEXT("NLLandscape: olusturuldu %dx%d, olcek %s"), SizeVerts, SizeVerts, *Scale.ToString());
	return Landscape;
#else
	return nullptr;
#endif
}

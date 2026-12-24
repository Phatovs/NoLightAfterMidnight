// NoLightAfterMidnight - Editör betikleri (Scripts/*.py) için küçük yardımcılar
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NLEditorTools.generated.h"

class USkeletalMesh;
class USkeleton;

UCLASS()
class NOLIGHTAFTERMIDNIGHT_API UNLEditorTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// Modele başka bir iskelet atar (Python'da bu alan salt okunur). Yalnız editörde çalışır.
	UFUNCTION(BlueprintCallable, Category = "NL|Editor")
	static bool SetMeshSkeleton(USkeletalMesh* Mesh, USkeleton* Skeleton);
};

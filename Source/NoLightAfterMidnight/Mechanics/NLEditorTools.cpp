#include "NLEditorTools.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"

bool UNLEditorTools::SetMeshSkeleton(USkeletalMesh* Mesh, USkeleton* Skeleton)
{
#if WITH_EDITOR
	if (!Mesh || !Skeleton) return false;
	Mesh->Modify();
	Mesh->SetSkeleton(Skeleton);
	return true;
#else
	return false;
#endif
}

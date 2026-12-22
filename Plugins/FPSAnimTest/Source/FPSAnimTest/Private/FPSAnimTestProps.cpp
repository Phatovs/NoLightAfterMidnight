#include "FPSAnimTestProps.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/ArrowComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

static UStaticMeshComponent* MakeShape(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, UStaticMesh* Mesh,
	const FVector& Loc, const FRotator& Rot, const FVector& Scale)
{
	UStaticMeshComponent* C = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
	C->SetupAttachment(Parent);
	C->SetStaticMesh(Mesh);
	C->SetRelativeLocation(Loc);
	C->SetRelativeRotation(Rot);
	C->SetRelativeScale3D(Scale);
	C->SetCollisionProfileName(TEXT("NoCollision"));
	C->SetCastShadow(true);
	return C;
}

AFPSAnimTestFlashlight::AFPSAnimTestFlashlight()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cyl(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	// engine cylinder: 100 cm tall along Z, 100 cm diameter -> rotate Z onto X
	Body = MakeShape(this, Root, TEXT("Body"), Cyl.Object, FVector(1.f, 0, 0), FRotator(-90.f, 0, 0), FVector(0.045f, 0.045f, 0.20f));
	Head = MakeShape(this, Root, TEXT("Head"), Cyl.Object, FVector(12.5f, 0, 0), FRotator(-90.f, 0, 0), FVector(0.065f, 0.065f, 0.06f));
	Beam = CreateDefaultSubobject<USpotLightComponent>(TEXT("Beam"));
	Beam->SetupAttachment(Root);
	Beam->SetRelativeLocation(FVector(16.f, 0, 0));
	Beam->SetIntensityUnits(ELightUnits::Lumens);
	Beam->SetIntensity(320.f);
	Beam->SetInnerConeAngle(10.f);
	Beam->SetOuterConeAngle(24.f);
	Beam->SetAttenuationRadius(2500.f);
	Beam->SetLightColor(FLinearColor(1.f, 0.93f, 0.8f));
	Beam->SetCastShadows(true);
	Beam->SetVisibility(false);
}

void AFPSAnimTestFlashlight::SetLightOn(bool bOn)
{
	Beam->SetVisibility(bOn);
}

AFPSAnimTestFuelCan::AFPSAnimTestFuelCan()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cyl(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	// body 34 (X) x 17 (Y) x 36 (Z), bottom at Z=0
	Body = MakeShape(this, Root, TEXT("Body"), Cube.Object, FVector(0, 0, 18.f), FRotator::ZeroRotator, FVector(0.34f, 0.17f, 0.36f));
	Body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Handle = MakeShape(this, Root, TEXT("Handle"), Cube.Object, FVector(0, 0, 39.f), FRotator::ZeroRotator, FVector(0.13f, 0.03f, 0.06f));
	Spout = MakeShape(this, Root, TEXT("Spout"), Cyl.Object, FVector(14.f, 0, 37.5f), FRotator(-35.f, 0, 0), FVector(0.035f, 0.035f, 0.06f));
	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Label->SetupAttachment(Root);
	Label->SetRelativeLocation(FVector(0, 0, 60.f));
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetWorldSize(8.f);
	Label->SetText(FText::FromString(TEXT("[E] Bidon")));
}

void AFPSAnimTestFuelCan::SetCarried(bool bInCarried)
{
	bCarried = bInCarried;
	Body->SetCollisionEnabled(bCarried ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	Label->SetVisibility(!bCarried);
}

AFPSAnimTestStation::AFPSAnimTestStation()
{
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Arrow = CreateDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	Arrow->SetupAttachment(Root);
	Arrow->SetHiddenInGame(true);
	Arrow->ArrowSize = 0.6f;
}

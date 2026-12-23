#include "NLTeddyBear.h"
#include "NLDefaults.h"
#include "NLMotherHouse.h"
#include "NLPlayerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"

ANLTeddyBear::ANLTeddyBear()
{
	// Varsayılan ses (Content/Audio/NL)
	NL_DEFAULT_SOUND(PickupSound, "teddy_squeak");
	NL_DEFAULT_SOUND(GiveSound, "teddy_squeak");

	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);

	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	auto Part = [this](const TCHAR* Name, const FVector& Loc, const FVector& Scale)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Root);
		C->SetStaticMesh(SphereFinder.Get());
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(Scale);
		return C;
	};
	// Yer tutucu: yere oturmuş küçük bir ayı (~38 cm), yüzü +X
	Body = Part(TEXT("Body"), FVector(0.f, 0.f, 13.f), FVector(0.2f, 0.22f, 0.24f));
	Head = Part(TEXT("Head"), FVector(1.f, 0.f, 30.f), FVector(0.16f));
	EarLeft = Part(TEXT("EarLeft"), FVector(0.f, -6.f, 37.5f), FVector(0.065f, 0.03f, 0.065f));
	EarRight = Part(TEXT("EarRight"), FVector(0.f, 6.f, 37.5f), FVector(0.065f, 0.03f, 0.065f));
	Muzzle = Part(TEXT("Muzzle"), FVector(7.5f, 0.f, 28.f), FVector(0.06f, 0.07f, 0.05f));
	ArmLeft = Part(TEXT("ArmLeft"), FVector(3.f, -11.f, 15.f), FVector(0.07f, 0.07f, 0.13f));
	ArmRight = Part(TEXT("ArmRight"), FVector(3.f, 11.f, 15.f), FVector(0.07f, 0.07f, 0.13f));
	LegLeft = Part(TEXT("LegLeft"), FVector(9.f, -6.f, 4.f), FVector(0.13f, 0.075f, 0.075f));
	LegRight = Part(TEXT("LegRight"), FVector(9.f, 6.f, 4.f), FVector(0.13f, 0.075f, 0.075f));

	// Sadece artı / görüş izleri değsin; oyuncuyu ya da anneyi itmesin
	for (UStaticMeshComponent* C : { Mesh.Get(), Body.Get(), Head.Get(), EarLeft.Get(), EarRight.Get(), Muzzle.Get(), ArmLeft.Get(), ArmRight.Get(), LegLeft.Get(), LegRight.Get() })
	{
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}
}

TArray<UStaticMeshComponent*> ANLTeddyBear::PlaceholderParts() const
{
	return { Body.Get(), Head.Get(), EarLeft.Get(), EarRight.Get(), Muzzle.Get(), ArmLeft.Get(), ArmRight.Get(), LegLeft.Get(), LegRight.Get() };
}

void ANLTeddyBear::BeginPlay()
{
	Super::BeginPlay();
	ApplyLook();
	if (Phase == EPhase::Hidden) Hide();
}

void ANLTeddyBear::SetModel(UStaticMesh* Model, float Yaw)
{
	if (!Model) return;
	Mesh->SetStaticMesh(Model);
	Mesh->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
	HeldScale = 1.15f;   // model yer tutucudan küçük (22 cm)
	ApplyLook();
	SetPartsCollision(Phase == EPhase::Placed);
}

void ANLTeddyBear::ApplyLook()
{
	// Model verildiyse yer tutucu gizlenir
	const bool bModel = Mesh->GetStaticMesh() != nullptr;
	for (UStaticMeshComponent* C : PlaceholderParts())
	{
		C->SetVisibility(!bModel);
		if (bModel) C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (!bModel)
	{
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			UMaterialInstanceDynamic* Fur = UMaterialInstanceDynamic::Create(Base, this);
			Fur->SetVectorParameterValue(TEXT("Color"), FurColor);
			UMaterialInstanceDynamic* Light = UMaterialInstanceDynamic::Create(Base, this);
			Light->SetVectorParameterValue(TEXT("Color"), FurColor * 2.2f);
			for (UStaticMeshComponent* C : PlaceholderParts()) C->SetMaterial(0, Fur);
			Muzzle->SetMaterial(0, Light);
		}
	}
}

void ANLTeddyBear::SetPartsCollision(bool bOn)
{
	// Eldeyken artıyı / görüş izlerini kesmesin
	SetActorEnableCollision(bOn);
	const bool bModel = Mesh->GetStaticMesh() != nullptr;
	Mesh->SetCollisionEnabled(bOn && bModel ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	for (UStaticMeshComponent* C : PlaceholderParts())
	{
		C->SetCollisionEnabled(bOn && !bModel ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
}

void ANLTeddyBear::Detach()
{
	if (GetAttachParentActor() || RootComponent->GetAttachParent())
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}
	Container = nullptr;
	SetActorScale3D(FVector(1.f));
	for (UStaticMeshComponent* C : PlaceholderParts()) C->SetCastShadow(true);
	Mesh->SetCastShadow(true);
}

void ANLTeddyBear::PlaceAt(const FVector& FloorLocation, float Yaw)
{
	Detach();
	Phase = EPhase::Placed;
	// Hafif yana devrik: unutulup atılmış gibi
	SetActorLocationAndRotation(FloorLocation, FRotator(0.f, Yaw, FMath::FRandRange(-14.f, 14.f)), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorHiddenInGame(false);
	SetPartsCollision(true);
}

void ANLTeddyBear::PlaceInside(AActor* InContainer, USceneComponent* Parent, const FVector& LocalOffset, const FRotator& LocalRotation)
{
	if (!Parent) return;
	Detach();
	Phase = EPhase::Placed;
	Container = InContainer;
	AttachToComponent(Parent, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	SetActorRelativeLocation(LocalOffset);
	SetActorRelativeRotation(LocalRotation);
	SetActorHiddenInGame(false);
	SetPartsCollision(true);
}

void ANLTeddyBear::AttachToHolder(USceneComponent* Camera)
{
	if (!Camera) return;
	Detach();
	Phase = EPhase::Held;
	SetPartsCollision(false);
	SetActorHiddenInGame(false);
	AttachToComponent(Camera, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	SetActorRelativeLocation(HeldOffset);
	SetActorRelativeRotation(HeldRotation);
	SetActorRelativeScale3D(FVector(HeldScale));
	// Kameranın dibinde: gölgesi yüzüne düşmesin
	for (UStaticMeshComponent* C : PlaceholderParts()) C->SetCastShadow(false);
	Mesh->SetCastShadow(false);
}

void ANLTeddyBear::GiveTo(const FVector& FloorLocation, float Yaw)
{
	Detach();
	Phase = EPhase::Given;
	SetActorLocationAndRotation(FloorLocation, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorHiddenInGame(false);
	SetPartsCollision(false);
	UGameplayStatics::PlaySoundAtLocation(this, GiveSound, FloorLocation, 0.8f, 0.9f);
}

void ANLTeddyBear::Hide()
{
	Detach();
	Phase = EPhase::Hidden;
	SetActorHiddenInGame(true);
	SetPartsCollision(false);
	// Gizlemek yetmez (gölge önbelleği): haritanın altına taşı
	SetActorLocation(FVector(GetActorLocation().X, GetActorLocation().Y, -20000.f), false, nullptr, ETeleportType::TeleportPhysics);
}

bool ANLTeddyBear::CanInteract(const ANLPlayerCharacter* Player) const
{
	const ANLMotherHouse* H = House.Get();
	if (Container.IsValid() && !ANLMotherHouse::IsContainerOpen(Container.Get())) return false;
	return Phase == EPhase::Placed && Player && (!H || H->CanPickUpTeddy(Player));
}

FText ANLTeddyBear::GetInteractPrompt(const ANLPlayerCharacter* Player) const
{
	if (Phase != EPhase::Placed) return FText::GetEmpty();
	return FText::FromString(TEXT("[E] Pick up the teddy bear"));
}

void ANLTeddyBear::Interact(ANLPlayerCharacter* Player)
{
	if (!CanInteract(Player)) return;
	UGameplayStatics::PlaySoundAtLocation(this, PickupSound, GetActorLocation());
	if (ANLMotherHouse* H = House.Get()) H->OnTeddyPickedUp(Player, this);
}

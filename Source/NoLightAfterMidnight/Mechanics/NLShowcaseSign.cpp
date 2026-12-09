#include "NLShowcaseSign.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "Brushes/SlateColorBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "TimerManager.h"

namespace
{
	// Pano renkleri: koyu is lekeli tahta üstünde kemik rengi yazı
	const FLinearColor BgColor(0.012f, 0.011f, 0.010f);
	const FLinearColor TitleColor(0.86f, 0.74f, 0.50f);
	const FLinearColor SubColor(0.42f, 0.40f, 0.36f);
	const FLinearColor BodyColor(0.78f, 0.76f, 0.70f);
	const FLinearColor HintColor(0.95f, 0.55f, 0.18f);
	const FLinearColor LineColor(0.30f, 0.22f, 0.12f);

	UStaticMeshComponent* MakePart(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Mat)
	{
		UStaticMeshComponent* C = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Parent);
		if (Mesh) C->SetStaticMesh(Mesh);
		if (Mat) C->SetMaterial(0, Mat);
		C->SetMobility(EComponentMobility::Static);
		return C;
	}
}

ANLShowcaseSign::ANLShowcaseSign()
{
	PrimaryActorTick.bCanEverTick = false;

	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> WoodFinder(TEXT("/Game/Environment/Materials/MI_NL_World_Wood.MI_NL_World_Wood"));
	UStaticMesh* Cube = CubeFinder.Get();
	UMaterialInterface* Wood = WoodFinder.Get();

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	RootComponent = Root;

	Board = MakePart(this, Root, TEXT("Board"), Cube, Wood);
	PostLeft = MakePart(this, Root, TEXT("PostLeft"), Cube, Wood);
	PostRight = MakePart(this, Root, TEXT("PostRight"), Cube, Wood);

	Text = CreateDefaultSubobject<UWidgetComponent>(TEXT("Text"));
	Text->SetupAttachment(Root);
	Text->SetWidgetSpace(EWidgetSpace::World);
	Text->SetBlendMode(EWidgetBlendMode::Opaque);
	Text->SetTwoSided(false);
	Text->SetCastShadow(false);
	Text->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Text->SetTickWhenOffscreen(false);

	Title = FText::FromString(TEXT("Mekanik"));
}

void ANLShowcaseSign::Layout()
{
	const float W = FMath::Max(BoardSize.X, 50.f);
	const float H = FMath::Max(BoardSize.Y, 50.f);
	const float Thick = 8.f;
	const float Zc = BoardBottom + H * 0.5f;

	Board->SetRelativeLocation(FVector(-Thick * 0.5f, 0.f, Zc));
	Board->SetRelativeScale3D(FVector(Thick, W + 12.f, H + 12.f) / 100.f);

	const float PostH = BoardBottom + H + 14.f;
	for (UStaticMeshComponent* P : { PostLeft.Get(), PostRight.Get() })
	{
		const float Side = P == PostLeft ? -1.f : 1.f;
		P->SetRelativeLocation(FVector(-Thick - 7.f, Side * (W * 0.5f - 24.f), PostH * 0.5f));
		P->SetRelativeScale3D(FVector(12.f, 12.f, PostH) / 100.f);
	}

	// Yazı panonun ön yüzünde (+X), panodan biraz küçük
	const float Ppc = FMath::Clamp(PixelsPerCm, 1.f, 8.f);
	Text->SetDrawSize(FVector2D(W * Ppc, H * Ppc));
	Text->SetRelativeLocation(FVector(0.6f, 0.f, Zc));
	Text->SetRelativeRotation(FRotator::ZeroRotator);
	Text->SetRelativeScale3D(FVector(1.f / Ppc));
	Text->SetTintColorAndOpacity(FLinearColor(Brightness, Brightness, Brightness, 1.f));
	Text->SetBackgroundColor(BgColor);
}

void ANLShowcaseSign::BuildText()
{
	const float Ppc = FMath::Clamp(PixelsPerCm, 1.f, 8.f);
	const float Px = Ppc / 4.f;   // yazı boyları 4 px/cm için verildi
	const float WrapAt = (BoardSize.X - 26.f) * Ppc;

	auto Font = [Px](const char* Face, float Size) { return FCoreStyle::GetDefaultFontStyle(Face, FMath::RoundToInt(Size * Px)); };
	static FSlateColorBrush BgBrush(BgColor);
	static FSlateColorBrush LineBrush(LineColor);

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

	// Başlık satırı: numara + başlık
	TSharedRef<SHorizontalBox> TitleRow = SNew(SHorizontalBox);
	if (Number > 0)
	{
		TitleRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 22.f * Px, 0.f)
		[
			SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%02d"), Number))).Font(Font("Bold", 58.f)).ColorAndOpacity(LineColor * 2.2f)
		];
	}
	// Uzun başlık panoya sığsın diye küçülür (kalın yazıda harf başına ~0,68 em)
	const float TitleRoom = (BoardSize.X - 26.f) * 4.f - 130.f;
	const float TitleSize = FMath::Clamp(TitleRoom / (FMath::Max(Title.ToString().Len(), 1) * 0.68f), 44.f, 74.f);
	TitleRow->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)
	[
		SNew(STextBlock).Text(Title).Font(Font("Bold", TitleSize)).ColorAndOpacity(TitleColor)
	];
	Box->AddSlot().AutoHeight()[TitleRow];

	if (!Subtitle.IsEmpty())
	{
		Box->AddSlot().AutoHeight().Padding(0.f, 2.f * Px, 0.f, 0.f)
		[
			SNew(STextBlock).Text(Subtitle).Font(Font("Italic", 30.f)).ColorAndOpacity(SubColor)
		];
	}

	// Ayraç çizgisi
	Box->AddSlot().AutoHeight().Padding(0.f, 14.f * Px, 0.f, 16.f * Px)
	[
		SNew(SBox).HeightOverride(4.f * Px)[SNew(SBorder).BorderImage(&LineBrush)]
	];

	// Maddeler: her satır bir madde
	TArray<FString> Lines;
	Description.ToString().ParseIntoArrayLines(Lines, true);
	for (const FString& L : Lines)
	{
		Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 9.f * Px)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 14.f * Px, 0.f)
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("•"))).Font(Font("Bold", 32.f)).ColorAndOpacity(TitleColor)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(STextBlock).Text(FText::FromString(L.TrimStartAndEnd())).Font(Font("Regular", 32.f)).ColorAndOpacity(BodyColor)
					.AutoWrapText(true).WrapTextAt(WrapAt - 40.f * Px).LineHeightPercentage(1.05f)
			]
		];
	}

	// Test satırı en altta
	Box->AddSlot().FillHeight(1.f)[SNullWidget::NullWidget];
	if (!TestHint.IsEmpty())
	{
		Box->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Text(TestHint).Font(Font("Bold", 28.f)).ColorAndOpacity(HintColor).AutoWrapText(true).WrapTextAt(WrapAt)
		];
	}

	Text->SetSlateWidget(
		SNew(SBorder).BorderImage(&BgBrush).Padding(FMargin(48.f * Px, 36.f * Px))
		[
			Box
		]);
}

void ANLShowcaseSign::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Layout();
	if (!IsRunningDedicatedServer()) BuildText();
}

void ANLShowcaseSign::BeginPlay()
{
	Super::BeginPlay();
	Layout();
	BuildText();
	// Yazı değişmez: birkaç kez çizilip dondurulur (her kare çizilmez)
	Text->SetManuallyRedraw(true);
	Text->RequestRedraw();
	FTimerHandle T;
	GetWorldTimerManager().SetTimer(T, [W = TWeakObjectPtr<UWidgetComponent>(Text)]() { if (W.IsValid()) W->RequestRedraw(); }, 0.5f, false);
	FTimerHandle T2;
	GetWorldTimerManager().SetTimer(T2, [W = TWeakObjectPtr<UWidgetComponent>(Text)]() { if (W.IsValid()) W->RequestRedraw(); }, 2.f, false);
}

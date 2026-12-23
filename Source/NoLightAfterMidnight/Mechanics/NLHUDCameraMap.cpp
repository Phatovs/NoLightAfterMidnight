// NoLightAfterMidnight - HUD: kamera ekranındaki kamera haritası ve sağ/sol dönme okları
// Harita: sağ altta 5 kamera kutusu + "YOU" (masa), aralarında kablolar. Fareyle tıklanan kameraya geçilir.
// Oklar: ekranın sol ve sağ ortasında ince, uzun açılı ok ( < > ). Farenin üstünde durması yeter (tıklama yok), kamera o yöne döner.
// Fare her karede okunur (sigorta kutusu ekranındaki gibi): tıklamalar oyuna gider, widget'lar tıklamayı yutmaz.
#include "NLHUDWidget.h"
#include "NLSecurityDesk.h"
#include "NLSecurityCamera.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "GameFramework/PlayerController.h"

namespace NLCamMap
{
	// Kamera dizilimi (çizimdeki gibi, piksel; harita sol üstü 0,0). Sıra: CAM01..CAM05, son eleman YOU (masa)
	struct FBox2DDef { float X0, Y0, X1, Y1; };
	static const FBox2DDef Boxes[ANLSecurityDesk::MapCameraCount + 1] =
	{
		{ 110, 287, 202, 337 },   // CAM01: masanın hemen önü
		{  13, 150, 116, 205 },   // CAM02
		{ 190,  13, 300,  80 },   // CAM03: en uzak
		{ 267, 385, 343, 450 },   // CAM04: masanın sağı
		{  87, 513, 187, 577 },   // CAM05: masanın arkası
		{  63, 375, 225, 457 },   // YOU
	};
	// Kablolar (x0, y0, x1, y1): yatay ya da dikey çizgiler
	static const FBox2DDef Wires[] =
	{
		{ 245,  80, 245, 100 }, {  63, 100, 245, 100 }, {  63, 100,  63, 150 },   // CAM03 - CAM02
		{  63, 205,  63, 222 }, {  63, 222, 157, 222 }, { 157, 222, 157, 287 },   // CAM02 - CAM01
		{ 140, 337, 140, 375 },                                                   // CAM01 - YOU
		{ 225, 417, 267, 417 },                                                   // YOU - CAM04
		{ 137, 457, 137, 513 },                                                   // YOU - CAM05
	};
	static constexpr float Scale = 0.78f;
	static constexpr float Width = 350.f, Height = 590.f;
	static constexpr float Wire = 4.f, Edge = 3.f;

	const FLinearColor Line(0.85f, 0.85f, 0.85f, 0.9f);
	const FLinearColor Fill(0.02f, 0.02f, 0.02f, 0.72f);
	const FLinearColor FillHover(0.3f, 0.3f, 0.3f, 0.85f);
	const FLinearColor FillActive(0.78f, 0.86f, 0.32f, 0.95f);
	const FLinearColor TextNormal(0.92f, 0.92f, 0.92f, 1.f);
	const FLinearColor TextActive(0.02f, 0.02f, 0.02f, 1.f);

	FSlateFontInfo Font(int32 Size)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), Size);
		F.LetterSpacing = 0;
		return F;
	}

	// Sağa bakan ince açılı ok ( > ): iki düz çizgi, simetrik. Piksel cinsinden çizgiye uzaklık.
	static constexpr int32 ChevronW = 64, ChevronH = 256;
	float ChevronDistance(float X, float Y)
	{
		const FVector2D Q(X, Y);
		const FVector2D Top(10.f, 8.f), Tip(54.f, ChevronH * 0.5f), Bottom(10.f, ChevronH - 8.f);
		auto Seg = [&Q](const FVector2D& A, const FVector2D& B)
		{
			const FVector2D AB = B - A;
			const float T = FMath::Clamp(FVector2D::DotProduct(Q - A, AB) / AB.SizeSquared(), 0.f, 1.f);
			return FVector2D::Distance(Q, A + AB * T);
		};
		return FMath::Min(Seg(Top, Tip), Seg(Tip, Bottom));
	}
}

UImage* UNLHUDWidget::MakePanArrow(UCanvasPanel* Cam, FName Name, bool bRight)
{
	using namespace NLCamMap;
	if (!PanArrowTexture)
	{
		PanArrowTexture = MakeProceduralTexture(ChevronW, ChevronH, [](int32 X, int32 Y)
		{
			// ~4 px kalınlık, yumuşak kenar
			const float D = ChevronDistance(X + 0.5f, Y + 0.5f);
			const float A = FMath::Clamp(1.f - (D - 1.6f) / 1.2f, 0.f, 1.f);
			return FColor(255, 255, 255, uint8(A * 255.f));
		}, false);
	}
	const FVector2D Size(PanArrowSize * ChevronW / ChevronH, PanArrowSize);
	UImage* Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
	if (PanArrowTexture)
	{
		FSlateBrush Brush;
		Brush.SetResourceObject(PanArrowTexture);
		Brush.ImageSize = Size;
		Img->SetBrush(Brush);
	}
	Img->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	if (!bRight) Img->SetRenderScale(FVector2D(-1.f, 1.f));
	UCanvasPanelSlot* S = Cam->AddChildToCanvas(Img);
	S->SetAnchors(FAnchors(bRight ? 1.f : 0.f, 0.5f));
	S->SetAlignment(FVector2D(bRight ? 1.f : 0.f, 0.5f));
	S->SetPosition(FVector2D(bRight ? -PanArrowMargin : PanArrowMargin, 0.f));
	S->SetSize(Size);
	return Img;
}

void UNLHUDWidget::BuildCameraMap(UCanvasPanel* Cam)
{
	using namespace NLCamMap;
	CameraMap = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CameraMap"));
	UCanvasPanelSlot* S = Cam->AddChildToCanvas(CameraMap);
	S->SetAnchors(FAnchors(1.f, 1.f));
	S->SetAlignment(FVector2D(1.f, 1.f));
	S->SetPosition(CameraMapOffset);
	S->SetSize(FVector2D(Width, Height) * Scale);

	// Başlık: aktif kamera (haritanın üstünde)
	CameraMapTitle = MakeText(Cam, TEXT("CameraMapTitle"), TEXT("CAM01"), 26, FVector2D(1, 1), FVector2D(0.5f, 1.f),
		FVector2D(CameraMapOffset.X - Width * Scale * 0.5f, CameraMapOffset.Y - Height * Scale - 12.f), TextNormal);
	CameraMapTitle->SetFont(Font(26));

	for (int32 i = 0; i < UE_ARRAY_COUNT(Wires); ++i)
	{
		const FBox2DDef& W = Wires[i];
		const FVector2D P(FMath::Min(W.X0, W.X1) * Scale - Wire * 0.5f, FMath::Min(W.Y0, W.Y1) * Scale - Wire * 0.5f);
		const FVector2D Sz(FMath::Abs(W.X1 - W.X0) * Scale + Wire, FMath::Abs(W.Y1 - W.Y0) * Scale + Wire);
		MakeRect(CameraMap, *FString::Printf(TEXT("MapWire%d"), i), P, Sz, Line);
	}

	MapButtons.Reset();
	for (int32 i = 0; i <= ANLSecurityDesk::MapCameraCount; ++i)
	{
		const bool bYou = i == ANLSecurityDesk::MapCameraCount;
		const FBox2DDef& B = Boxes[i];
		const FVector2D P(B.X0 * Scale, B.Y0 * Scale);
		const FVector2D Sz((B.X1 - B.X0) * Scale, (B.Y1 - B.Y0) * Scale);

		FMapButton Btn;
		Btn.Outline = MakeRect(CameraMap, *FString::Printf(TEXT("MapBoxEdge%d"), i), P, Sz, Line);
		Btn.Fill = MakeRect(CameraMap, *FString::Printf(TEXT("MapBoxFill%d"), i), P + FVector2D(Edge), Sz - FVector2D(Edge * 2.f), Fill);
		const FString Label = bYou ? TEXT("YOU") : FString::Printf(TEXT("CAM%02d"), i + 1);
		Btn.Label = MakeText(CameraMap, *FString::Printf(TEXT("MapBoxText%d"), i), Label, bYou ? 18 : 15,
			FVector2D(0, 0), FVector2D(0.5f, 0.5f), P + Sz * 0.5f, TextNormal);
		Btn.Label->SetFont(Font(bYou ? 18 : 15));
		if (!bYou) MapButtons.Add(Btn);
	}

	PanArrowLeft = MakePanArrow(Cam, TEXT("PanArrowLeft"), false);
	PanArrowRight = MakePanArrow(Cam, TEXT("PanArrowRight"), true);
}

void UNLHUDWidget::TickCameraControls(float InDeltaTime, ANLSecurityDesk* Desk)
{
	using namespace NLCamMap;
	APlayerController* PC = GetOwningPlayer();
	if (!Desk || !PC) return;

	// Fare ve widget'lar viewport piksellerinde karşılaştırılır (PC->SetMouseLocation ile yapılan testlerde de çalışır)
	float MX = 0.f, MY = 0.f;
	if (!PC->GetMousePosition(MX, MY)) MX = MY = -1.e6f;   // fare pencerenin dışında: kamera adı yine güncellensin
	const FVector2D Mouse(MX, MY);
	UObject* WorldCtx = this;
	auto Under = [&Mouse, WorldCtx](const UWidget* W)
	{
		if (!W) return false;
		const FGeometry& G = W->GetCachedGeometry();
		FVector2D P0, P1, V;
		USlateBlueprintLibrary::LocalToViewport(WorldCtx, G, FVector2D::ZeroVector, P0, V);
		USlateBlueprintLibrary::LocalToViewport(WorldCtx, G, G.GetLocalSize(), P1, V);
		return Mouse.X >= FMath::Min(P0.X, P1.X) && Mouse.X <= FMath::Max(P0.X, P1.X) && Mouse.Y >= FMath::Min(P0.Y, P1.Y) && Mouse.Y <= FMath::Max(P0.Y, P1.Y);
	};
	const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	const int32 Num = FMath::Min(Desk->GetCameras().Num(), ANLSecurityDesk::MapCameraCount);

	// Harita: tıklanan kameraya geç
	for (int32 i = 0; i < MapButtons.Num(); ++i)
	{
		FMapButton& Btn = MapButtons[i];
		const bool bExists = i < Num;
		const bool bActive = i == Desk->GetActiveIndex();
		const bool bHover = bExists && Under(Btn.Outline);
		if (bHover && bClick && !bActive) Desk->SwitchToCamera(i);
		if (Btn.Fill) Btn.Fill->SetColorAndOpacity(bActive ? FillActive : (bHover ? FillHover : Fill));
		if (Btn.Label) Btn.Label->SetColorAndOpacity(FSlateColor(bActive ? TextActive : TextNormal * FLinearColor(1, 1, 1, bExists ? 1.f : 0.3f)));
		if (Btn.Outline) Btn.Outline->SetColorAndOpacity(Line * FLinearColor(1, 1, 1, bExists ? 1.f : 0.3f));
	}
	if (CameraMapTitle)
	{
		const ANLSecurityCamera* Cam = Desk->GetActiveCamera();
		FString Title = FString::Printf(TEXT("CAM%02d"), Desk->GetActiveIndex() + 1);
		if (Cam && !Cam->GetLocationLabel().IsEmpty()) Title += TEXT("  ") + Cam->GetLocationLabel().ToUpper().ToString();
		CameraMapTitle->SetText(FText::FromString(Title));
	}

	// Oklar: üstünde durulduğu sürece döner; sınıra gelince ok söner
	const ANLSecurityCamera* Cam = Desk->GetActiveCamera();
	const float Yaw = Cam ? Cam->GetPanYaw() : 0.f;
	const float Limit = Cam ? Cam->GetPanLimit() : 0.f;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		UImage* Arrow = Side == 0 ? PanArrowLeft.Get() : PanArrowRight.Get();
		float& Hover = Side == 0 ? PanHoverLeft : PanHoverRight;
		const float Dir = Side == 0 ? -1.f : 1.f;
		const bool bAtLimit = Limit <= 0.f || (Dir < 0.f ? Yaw <= -Limit + 0.01f : Yaw >= Limit - 0.01f);
		const bool bHover = Under(Arrow);
		if (bHover) Desk->PanActiveCamera(Dir, InDeltaTime);
		Hover = FMath::FInterpTo(Hover, bHover ? 1.f : 0.f, InDeltaTime, 12.f);
		if (Arrow)
		{
			const float Alpha = bAtLimit ? 0.18f : FMath::Lerp(0.45f, 1.f, Hover);
			Arrow->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, Alpha));
			const float Sc = 1.f + 0.08f * Hover;
			Arrow->SetRenderScale(FVector2D(Dir * Sc, Sc));
		}
	}
}

// ------------------------------------------------------------------ Lurker: yanma efekti

void UNLHUDWidget::BuildBurnOverlay(UCanvasPanel* Cam)
{
	// Tüm ekrana sıcak parlama
	BurnFlash = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("BurnFlash"));
	BurnFlash->SetColorAndOpacity(FLinearColor(1.f, 0.8f, 0.55f, 0.f));
	BurnFlash->SetVisibility(ESlateVisibility::Collapsed);
	UCanvasPanelSlot* FS = Cam->AddChildToCanvas(BurnFlash);
	FS->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	FS->SetOffsets(FMargin(0.f));

	// Nişangahtan yayılan alev lekesi: ortası beyaz, dışa doğru turuncu-kırmızı, kenarı titrek
	FRandomStream Rng(911);
	const int32 N = 256;
	UTexture2D* Tex = MakeProceduralTexture(N, N, [&Rng, N](int32 X, int32 Y)
	{
		const float NX = (X + 0.5f) / N * 2.f - 1.f, NY = (Y + 0.5f) / N * 2.f - 1.f;
		const float Ang = FMath::Atan2(NY, NX);
		// Kenar alev dilleri gibi dalgalı
		const float Edge = 0.78f + 0.12f * FMath::Sin(Ang * 7.f) + 0.07f * FMath::Sin(Ang * 13.f + 1.3f) + Rng.FRandRange(-0.04f, 0.04f);
		const float R = FMath::Sqrt(NX * NX + NY * NY) / Edge;
		if (R >= 1.f) return FColor(0, 0, 0, 0);
		const FLinearColor Hot(1.f, 0.97f, 0.88f), Mid(1.f, 0.55f, 0.12f), Rim(0.55f, 0.08f, 0.02f);
		const FLinearColor C = R < 0.35f ? FLinearColor::LerpUsingHSV(Hot, Mid, R / 0.35f) : FLinearColor::LerpUsingHSV(Mid, Rim, (R - 0.35f) / 0.65f);
		const float A = FMath::Clamp((1.f - R) * 2.2f, 0.f, 1.f) * Rng.FRandRange(0.85f, 1.f);
		return C.ToFColor(true).WithAlpha(uint8(A * 255.f));
	}, false);

	BurnBlob = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("BurnBlob"));
	if (Tex)
	{
		FSlateBrush Brush;
		Brush.SetResourceObject(Tex);
		Brush.ImageSize = FVector2D(420.f, 420.f);
		BurnBlob->SetBrush(Brush);
	}
	BurnBlob->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	BurnBlob->SetVisibility(ESlateVisibility::Collapsed);
	UCanvasPanelSlot* BS = Cam->AddChildToCanvas(BurnBlob);
	BS->SetAnchors(FAnchors(0.5f, 0.5f));
	BS->SetAlignment(FVector2D(0.5f, 0.5f));
	BS->SetPosition(FVector2D(0.f, 0.f));
	BS->SetSize(FVector2D(420.f, 420.f));
}

void UNLHUDWidget::TickBurnOverlay(const ANLSecurityCamera* Cam)
{
	const bool bBurn = Cam && Cam->IsBurning();
	if (BurnFlash) BurnFlash->SetVisibility(bBurn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (BurnBlob) BurnBlob->SetVisibility(bBurn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bBurn) return;

	const float P = Cam->GetBurnProgress();
	const float Out = 1.f - FMath::Pow(1.f - P, 3.f);   // hızlı açılır, yavaş durur
	if (BurnFlash) BurnFlash->SetColorAndOpacity(FLinearColor(1.f, 0.78f, 0.5f, 0.45f * FMath::Pow(1.f - P, 4.f)));
	if (BurnBlob)
	{
		const float Flicker = FMath::FRandRange(0.92f, 1.08f);
		BurnBlob->SetRenderScale(FVector2D(FMath::Lerp(0.25f, 3.2f, Out) * Flicker));
		BurnBlob->SetRenderTransformAngle(FMath::FRandRange(-6.f, 6.f));
		BurnBlob->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, FMath::Pow(1.f - P, 1.4f)));
	}
}

#include "UI/UltimateSplashWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/Image.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "Rendering/DrawElements.h"

TSharedRef<SWidget> UUltimateSplashWidget::RebuildWidget()
{
	SetVisibility(ESlateVisibility::HitTestInvisible);

	UOverlay* RootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("SplashRootOverlay"));
	WidgetTree->RootWidget = RootOverlay;

	// 1. 全屏立绘层（ScaleToFill 保证 16:9 / 16:10 / 21:9 均铺满全屏且角色绝不拉伸变形）
	UScaleBox* SplashScaleBox = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("SplashScaleBox"));
	SplashScaleBox->SetStretch(EStretch::ScaleToFill);
	SplashScaleBox->SetStretchDirection(EStretchDirection::Both);
	if (UOverlaySlot* BgSlot = RootOverlay->AddChildToOverlay(SplashScaleBox)) {
		BgSlot->SetHorizontalAlignment(HAlign_Fill);
		BgSlot->SetVerticalAlignment(VAlign_Fill);
	}

	Image_Splash = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Image_Splash"));
	Image_Splash->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	SplashScaleBox->AddChild(Image_Splash);

	// 预生成 14 条高速流光速度线参数
	SparkLines.Reset();
	for (int32 i = 0; i < 14; ++i) {
		FSparkLine Line;
		Line.YNorm = FMath::FRandRange(0.10f, 0.90f);
		Line.StartX = FMath::FRandRange(-0.25f, 0.35f);
		Line.Length = FMath::FRandRange(180.0f, 460.0f);
		Line.Speed = FMath::FRandRange(1.4f, 2.6f);
		Line.Thickness = FMath::FRandRange(1.5f, 3.6f);
		Line.Delay = FMath::FRandRange(0.0f, 0.14f);
		SparkLines.Add(Line);
	}

	return Super::RebuildWidget();
}

void UUltimateSplashWidget::PlayUltimateSplash(
	UTexture2D* SplashTexture,
	const FText& CharacterName,
	const FText& SkillName,
	const FLinearColor& InThemeColor,
	float InDuration)
{
	ThemeColor = InThemeColor;
	Duration = FMath::Clamp(InDuration, 0.45f, 1.50f);
	Elapsed = 0.0f;
	bPlaying = true;

	if (IsValid(Image_Splash) && SplashTexture != nullptr) {
		Image_Splash->SetBrushFromTexture(SplashTexture, true);
		Image_Splash->SetRenderScale(FVector2D(1.22f, 1.22f));
		Image_Splash->SetRenderTranslation(FVector2D(0.0f, 0.0f));
	}

	if (IsValid(Text_CharacterName)) {
		Text_CharacterName->SetText(CharacterName);
		Text_CharacterName->SetColorAndOpacity(FSlateColor(FMath::Lerp(InThemeColor, FLinearColor::White, 0.35f)));
	}
	if (IsValid(Text_SkillName)) {
		const FText DisplaySkill = SkillName.IsEmpty()
			? FText::FromString(TEXT("终结技"))
			: SkillName;
		Text_SkillName->SetText(DisplaySkill);
	}
	if (IsValid(Border_TitleBlock)) {
		Border_TitleBlock->SetRenderTranslation(FVector2D(-90.0f, 0.0f));
		Border_TitleBlock->SetRenderOpacity(0.0f);
	}

	SetRenderOpacity(1.0f);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UUltimateSplashWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bPlaying)
		return;

	Elapsed += InDeltaTime;
	const float T = FMath::Clamp(Elapsed / FMath::Max(0.1f, Duration), 0.0f, 1.0f);

	// 1. 立绘三段动态缩放：0~16% 爆发急推(1.22 -> 1.04) | 16~72% 电影缓慢漂移(1.04 -> 1.00) | 72~100% 轻扩张淡出(1.00 -> 1.06)
	float ImgScale = 1.0f;
	if (T < 0.16f) {
		const float U = 1.0f - FMath::Pow(1.0f - T / 0.16f, 3.0f);
		ImgScale = FMath::Lerp(1.22f, 1.04f, U);
	}
	else if (T < 0.72f) {
		const float U = (T - 0.16f) / 0.56f;
		ImgScale = FMath::Lerp(1.04f, 1.00f, U);
	}
	else {
		const float U = (T - 0.72f) / 0.28f;
		ImgScale = FMath::Lerp(1.00f, 1.06f, U * U);
	}

	if (IsValid(Image_Splash)) {
		Image_Splash->SetRenderScale(FVector2D(ImgScale, ImgScale));
	}

	// 2. 左下角名牌平滑滑入并随主画面淡出
	if (IsValid(Border_TitleBlock)) {
		const float SlideT = FMath::Clamp((T - 0.05f) / 0.18f, 0.0f, 1.0f);
		const float SlideEase = 1.0f - FMath::Pow(1.0f - SlideT, 3.0f);
		Border_TitleBlock->SetRenderTranslation(FVector2D(FMath::Lerp(-90.0f, 0.0f, SlideEase), 0.0f));
		Border_TitleBlock->SetRenderOpacity(SlideEase);
	}

	// 3. 整体透明度：0~8% 极速亮起，72~100% 柔和闪光淡出，无缝露出背后 3D 二次确认画面
	float MasterAlpha = 1.0f;
	if (T < 0.07f) {
		MasterAlpha = FMath::Clamp(T / 0.07f, 0.0f, 1.0f);
	}
	else if (T > 0.72f) {
		const float OutU = (T - 0.72f) / 0.28f;
		MasterAlpha = FMath::Clamp(1.0f - OutU * OutU, 0.0f, 1.0f);
	}
	SetRenderOpacity(MasterAlpha);

	if (Elapsed >= Duration) {
		bPlaying = false;
		RemoveFromParent();
	}
}

int32 UUltimateSplashWidget::NativePaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	int32 OutLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (!bPlaying)
		return OutLayer;

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
	const float T = FMath::Clamp(Elapsed / FMath::Max(0.1f, Duration), 0.0f, 1.0f);

	// 1. 电影上下黑边（0~12% 切入，72~100% 收回）
	float BarFactor = 1.0f;
	if (T < 0.12f) {
		BarFactor = 1.0f - FMath::Pow(1.0f - T / 0.12f, 2.0f);
	}
	else if (T > 0.72f) {
		BarFactor = 1.0f - (T - 0.72f) / 0.28f;
	}
	const float BarH = Size.Y * 0.055f * FMath::Clamp(BarFactor, 0.0f, 1.0f);
	if (BarH > 1.0f) {
		const FLinearColor BarCol(0.01f, 0.01f, 0.02f, 0.92f);
		FSlateDrawElement::MakeBox(
			OutDrawElements, ++OutLayer,
			AllottedGeometry.ToPaintGeometry(FVector2D(Size.X, BarH), FSlateLayoutTransform(FVector2D(0.0f, 0.0f))),
			WhiteBrush, ESlateDrawEffect::None, BarCol);
		FSlateDrawElement::MakeBox(
			OutDrawElements, OutLayer,
			AllottedGeometry.ToPaintGeometry(FVector2D(Size.X, BarH), FSlateLayoutTransform(FVector2D(0.0f, Size.Y - BarH))),
			WhiteBrush, ESlateDrawEffect::None, BarCol);

		// 电影黑边内侧主题金光细线
		const FLinearColor TrimCol(ThemeColor.R, ThemeColor.G, ThemeColor.B, 0.78f * BarFactor);
		FSlateDrawElement::MakeBox(
			OutDrawElements, ++OutLayer,
			AllottedGeometry.ToPaintGeometry(FVector2D(Size.X, 2.0f), FSlateLayoutTransform(FVector2D(0.0f, BarH))),
			WhiteBrush, ESlateDrawEffect::None, TrimCol);
		FSlateDrawElement::MakeBox(
			OutDrawElements, OutLayer,
			AllottedGeometry.ToPaintGeometry(FVector2D(Size.X, 2.0f), FSlateLayoutTransform(FVector2D(0.0f, Size.Y - BarH - 2.0f))),
			WhiteBrush, ESlateDrawEffect::None, TrimCol);
	}

	// 2. 高速斜向主题流光速度线
	++OutLayer;
	for (const FSparkLine& Line : SparkLines) {
		const float LocalT = (Elapsed - Line.Delay) * Line.Speed;
		if (LocalT <= 0.0f || LocalT >= 1.35f)
			continue;
		const float X0 = (Line.StartX + LocalT * 1.15f) * Size.X;
		const float Y0 = Line.YNorm * Size.Y;
		const float Alpha = FMath::Sin(FMath::Clamp(LocalT / 1.35f, 0.0f, 1.0f) * PI) * 0.65f;
		const FLinearColor LineCol(
			FMath::Lerp(ThemeColor.R, 1.0f, 0.35f),
			FMath::Lerp(ThemeColor.G, 1.0f, 0.35f),
			FMath::Lerp(ThemeColor.B, 1.0f, 0.35f),
			Alpha);
		TArray<FVector2D> Pts = {
			FVector2D(X0, Y0),
			FVector2D(X0 + Line.Length, Y0 - Line.Length * 0.14f)
		};
		FSlateDrawElement::MakeLines(
			OutDrawElements, OutLayer, AllottedGeometry.ToPaintGeometry(),
			Pts, ESlateDrawEffect::None, LineCol, true, Line.Thickness);
	}

	// 3. 入场瞬间（0~0.16s）白金高光闪屏爆发 + 退场瞬间（0.70~0.88s）柔和柔光闪切
	float FlashAlpha = 0.0f;
	if (T < 0.18f) {
		FlashAlpha = FMath::Pow(1.0f - T / 0.18f, 2.2f) * 0.68f;
	}
	else if (T > 0.68f && T < 0.90f) {
		const float U = (T - 0.68f) / 0.22f;
		FlashAlpha = FMath::Sin(U * PI) * 0.22f;
	}
	if (FlashAlpha > 0.005f) {
		const FLinearColor FlashCol(
			FMath::Lerp(1.0f, ThemeColor.R, 0.22f),
			FMath::Lerp(1.0f, ThemeColor.G, 0.22f),
			FMath::Lerp(1.0f, ThemeColor.B, 0.22f),
			FlashAlpha);
		FSlateDrawElement::MakeBox(
			OutDrawElements, ++OutLayer,
			AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2D::ZeroVector)),
			WhiteBrush, ESlateDrawEffect::None, FlashCol);
	}

	return OutLayer + 1;
}

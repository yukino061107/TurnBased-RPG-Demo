#include "UI/FireflyDiveZoneWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	void DrawArcPolyline(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geom,
		const FVector2D& Center,
		float Radius,
		float StartAngleRad,
		float EndAngleRad,
		int32 Segments,
		const FLinearColor& Color,
		float Thickness)
	{
		if (Segments < 2 || Radius <= 1.0f || Color.A <= 0.001f)
			return;

		TArray<FVector2D> Points;
		Points.Reserve(Segments + 1);
		for (int32 i = 0; i <= Segments; ++i) {
			const float T = static_cast<float>(i) / static_cast<float>(Segments);
			const float Angle = FMath::Lerp(StartAngleRad, EndAngleRad, T);
			Points.Add(Center + FVector2D(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius));
		}

		FSlateDrawElement::MakeLines(
			OutDrawElements,
			LayerId,
			Geom.ToPaintGeometry(),
			Points,
			ESlateDrawEffect::None,
			Color,
			true,
			Thickness
		);
	}

	void DrawFullRing(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geom,
		const FVector2D& Center,
		float Radius,
		int32 Segments,
		const FLinearColor& Color,
		float Thickness)
	{
		DrawArcPolyline(OutDrawElements, LayerId, Geom, Center, Radius, 0.0f, UE_TWO_PI, Segments, Color, Thickness);
	}

	void DrawGlowDot(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geom,
		const FVector2D& Pos,
		float Radius,
		const FLinearColor& CoreColor,
		const FLinearColor& HaloColor)
	{
		const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
		if (!WhiteBrush)
			return;

		// 用十字叠加星芒近似柔光火花端头
		TArray<FVector2D> HLine = { Pos - FVector2D(Radius * 1.6f, 0.f), Pos + FVector2D(Radius * 1.6f, 0.f) };
		TArray<FVector2D> VLine = { Pos - FVector2D(0.f, Radius * 1.6f), Pos + FVector2D(0.f, Radius * 1.6f) };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geom.ToPaintGeometry(), HLine, ESlateDrawEffect::None, HaloColor, true, Radius * 0.7f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geom.ToPaintGeometry(), VLine, ESlateDrawEffect::None, HaloColor, true, Radius * 0.7f);
		DrawFullRing(OutDrawElements, LayerId + 1, Geom, Pos, Radius * 0.45f, 16, CoreColor, Radius * 0.55f);
	}
}

void UFireflyDiveZoneWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!IsValid(WidgetTree) || IsDesignTime())
		return;

	UOverlay* RootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("FireflyDiveZoneRoot"));
	WidgetTree->RootWidget = RootOverlay;
	RootOverlay->SetVisibility(ESlateVisibility::HitTestInvisible);

	// 中央对称蝶翼徽记贴图（透明底、无静态外环，外圈进度光弧由 NativePaint 动态绘制）
	Img_DiveEmblem = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Img_DiveEmblem"));
	const FString FilePath = FPaths::Combine(FPaths::ProjectDir(), TEXT("Assets_Export/ExploreHUD_Icons/T_Explore_FireflyDiveZone.png"));
	DiveZoneTexture = FImageUtils::ImportFileAsTexture2D(FilePath);
	if (IsValid(DiveZoneTexture)) {
		Img_DiveEmblem->SetBrushFromTexture(DiveZoneTexture, false);
	}
	else {
		UE_LOG(LogTemp, Warning, TEXT("[FireflyDiveZone] 缺少地面范围贴图: %s"), *FilePath);
	}
	if (UOverlaySlot* ImgSlot = RootOverlay->AddChildToOverlay(Img_DiveEmblem)) {
		ImgSlot->SetHorizontalAlignment(HAlign_Fill);
		ImgSlot->SetVerticalAlignment(VAlign_Fill);
		ImgSlot->SetPadding(FMargin(88.0f));
	}

	UpdateCountdownVisual(0.0f, 0.0f);
}

void UFireflyDiveZoneWidget::UpdateCountdownBrightness(float Progress)
{
	UpdateCountdownVisual(Progress, CurrentElapsed);
}

void UFireflyDiveZoneWidget::UpdateCountdownVisual(float Progress, float ElapsedSeconds)
{
	CurrentProgress = FMath::Clamp(Progress, 0.0f, 1.0f);
	CurrentElapsed = ElapsedSeconds;
	ImpactBurstAlpha = -1.0f;

	// 中央蝶翼徽记亮度曲线：
	// 0.0 = 深暗红（原版 00:02） -> 0.5 = 暖暗金（00:03~00:04） -> 1.0 = 炽烈耀眼金黄（00:05~00:06）
	const float Ease = FMath::Pow(CurrentProgress, 1.25f);
	float Pulse = 1.0f;
	if (CurrentProgress > 0.78f) {
		Pulse = 1.0f + 0.14f * FMath::Sin(CurrentElapsed * 22.0f);
	}

	if (IsValid(Img_DiveEmblem)) {
		const FLinearColor DarkCrimson(0.42f, 0.085f, 0.035f, 0.88f);
		const FLinearColor WarmGold(1.35f, 0.68f, 0.16f, 0.96f);
		const FLinearColor BlazingYellow(3.60f, 2.35f, 0.62f, 1.0f);

		const FLinearColor EmblemTint = (Ease < 0.5f)
			? FMath::Lerp(DarkCrimson, WarmGold, Ease * 2.0f)
			: FMath::Lerp(WarmGold, BlazingYellow, (Ease - 0.5f) * 2.0f);

		const FLinearColor FinalTint = EmblemTint * Pulse;
		Img_DiveEmblem->SetColorAndOpacity(FLinearColor(FinalTint.R, FinalTint.G, FinalTint.B, FMath::Clamp(EmblemTint.A, 0.0f, 1.0f)));
	}

	InvalidateLayoutAndVolatility();
}

void UFireflyDiveZoneWidget::UpdateImpactBurst(float BurstAlpha)
{
	ImpactBurstAlpha = FMath::Clamp(BurstAlpha, 0.0f, 1.0f);
	CurrentProgress = 1.0f;

	if (IsValid(Img_DiveEmblem)) {
		const float Fade = 1.0f - FMath::Pow(ImpactBurstAlpha, 1.6f);
		Img_DiveEmblem->SetColorAndOpacity(FLinearColor(4.2f, 2.8f, 0.95f, Fade));
	}

	InvalidateLayoutAndVolatility();
}

int32 UFireflyDiveZoneWidget::NativePaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FVector2D Center = Size * 0.5f;
	const float HalfMin = FMath::Min(Size.X, Size.Y) * 0.5f;
	const float OuterRingR = HalfMin * 0.86f;
	const float InnerRingR = HalfMin * 0.77f;
	const float Ease = FMath::Pow(CurrentProgress, 1.25f);
	const float BurstFade = (ImpactBurstAlpha >= 0.0f) ? (1.0f - ImpactBurstAlpha) : 1.0f;

	// =========================================================================
	// 1. 底层：柔和暗红焦土领域光晕（多层递减软环，彻底告别生硬实心圆边）
	// =========================================================================
	const int32 SoftWashBands = 8;
	for (int32 b = 0; b < SoftWashBands; ++b) {
		const float T = static_cast<float>(b) / static_cast<float>(SoftWashBands - 1);
		const float BandR = FMath::Lerp(HalfMin * 0.14f, OuterRingR * 0.96f, T);
		const float BandThickness = (OuterRingR / static_cast<float>(SoftWashBands)) * 1.45f;
		const float AlphaFalloff = (1.0f - T * 0.72f) * FMath::Lerp(0.18f, 0.30f, Ease) * BurstFade;
		const FLinearColor WashColor = FMath::Lerp(
			FLinearColor(0.28f, 0.025f, 0.006f, AlphaFalloff),
			FLinearColor(0.68f, 0.16f, 0.025f, AlphaFalloff),
			Ease
		);
		DrawFullRing(OutDrawElements, LayerId, AllottedGeometry, Center, BandR, 56, WashColor, BandThickness);
	}

	// =========================================================================
	// 2. 中层：先让 UImage（中央蝶翼徽记）正常绘制在暗红光晕之上
	// =========================================================================
	int32 NextLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);

	// =========================================================================
	// 3. 外圈底环轨道（原版 00:02 的沉稳暗红双细环）
	// =========================================================================
	const FLinearColor DimTrackOuter(0.55f, 0.13f, 0.04f, 0.58f * BurstFade);
	const FLinearColor DimTrackInner(0.42f, 0.09f, 0.03f, 0.42f * BurstFade);
	DrawFullRing(OutDrawElements, NextLayer + 1, AllottedGeometry, Center, OuterRingR, 96, DimTrackOuter, 3.5f);
	DrawFullRing(OutDrawElements, NextLayer + 1, AllottedGeometry, Center, InnerRingR, 96, DimTrackInner, 2.0f);

	// =========================================================================
	// 4. 外围流动炽焰气流弧带（随时间缓慢环绕旋转，还原视频外圈火焰气浪）
	// =========================================================================
	const float SwirlBase = CurrentElapsed * 1.35f;
	for (int32 s = 0; s < 3; ++s) {
		const float StartA = SwirlBase + s * (UE_TWO_PI / 3.0f);
		const float SpanA = 1.05f + 0.35f * Ease;
		const float SwirlR = OuterRingR + 14.0f + s * 9.0f;
		const FLinearColor SwirlGlow(1.45f, 0.48f, 0.08f, (0.28f + 0.32f * Ease) * BurstFade);
		DrawArcPolyline(OutDrawElements, NextLayer + 2, AllottedGeometry, Center, SwirlR, StartA, StartA + SpanA, 28, SwirlGlow, 7.0f);
		DrawArcPolyline(OutDrawElements, NextLayer + 3, AllottedGeometry, Center, SwirlR, StartA + 0.15f, StartA + SpanA - 0.15f, 24, FLinearColor(2.4f, 1.35f, 0.35f, (0.35f + 0.45f * Ease) * BurstFade), 2.5f);
	}

	// =========================================================================
	// 5. 核心倒计时进度光弧：从正上方 12 点钟（-PI/2）向左右两侧对称展开直至 6 点钟合拢！
	// =========================================================================
	const float TopAngle = -UE_HALF_PI;
	// 刚升空时自带一小段 12 点钟炽亮引信弧（还原视频 00:02），随后一路对称延展到 PI（闭环）
	const float HalfSpan = FMath::Lerp(0.16f, UE_PI, CurrentProgress);
	const int32 ArcSegs = FMath::Clamp(FMath::RoundToInt(HalfSpan * 28.0f), 10, 64);

	const FLinearColor OuterAura = FMath::Lerp(
		FLinearColor(1.25f, 0.36f, 0.06f, 0.55f),
		FLinearColor(2.80f, 1.15f, 0.22f, 0.85f),
		Ease
	) * BurstFade;
	const FLinearColor MidFlame = FMath::Lerp(
		FLinearColor(2.00f, 0.82f, 0.18f, 0.90f),
		FLinearColor(3.60f, 1.85f, 0.42f, 1.0f),
		Ease
	) * BurstFade;
	const FLinearColor HotCore = FMath::Lerp(
		FLinearColor(2.60f, 1.85f, 0.90f, 0.95f),
		FLinearColor(4.20f, 3.30f, 1.65f, 1.0f),
		Ease
	) * BurstFade;

	// 右半弧（顺时针：Top -> Right -> Bottom）
	DrawArcPolyline(OutDrawElements, NextLayer + 4, AllottedGeometry, Center, OuterRingR, TopAngle, TopAngle + HalfSpan, ArcSegs, OuterAura, 22.0f);
	DrawArcPolyline(OutDrawElements, NextLayer + 5, AllottedGeometry, Center, OuterRingR, TopAngle, TopAngle + HalfSpan, ArcSegs, MidFlame, 9.5f);
	DrawArcPolyline(OutDrawElements, NextLayer + 6, AllottedGeometry, Center, OuterRingR, TopAngle, TopAngle + HalfSpan, ArcSegs, HotCore, 3.8f);

	// 左半弧（逆时针：Top -> Left -> Bottom）
	DrawArcPolyline(OutDrawElements, NextLayer + 4, AllottedGeometry, Center, OuterRingR, TopAngle - HalfSpan, TopAngle, ArcSegs, OuterAura, 22.0f);
	DrawArcPolyline(OutDrawElements, NextLayer + 5, AllottedGeometry, Center, OuterRingR, TopAngle - HalfSpan, TopAngle, ArcSegs, MidFlame, 9.5f);
	DrawArcPolyline(OutDrawElements, NextLayer + 6, AllottedGeometry, Center, OuterRingR, TopAngle - HalfSpan, TopAngle, ArcSegs, HotCore, 3.8f);

	// 同步点亮内细环进度弧
	DrawArcPolyline(OutDrawElements, NextLayer + 5, AllottedGeometry, Center, InnerRingR, TopAngle - HalfSpan, TopAngle + HalfSpan, ArcSegs * 2, MidFlame * 0.72f, 3.2f);

	// 左右两个推进端头的炽亮火花节点（复刻视频 00:03~00:05 弧线尖端耀眼亮斑）
	if (ImpactBurstAlpha < 0.0f) {
		const FVector2D RightTip = Center + FVector2D(FMath::Cos(TopAngle + HalfSpan), FMath::Sin(TopAngle + HalfSpan)) * OuterRingR;
		const FVector2D LeftTip = Center + FVector2D(FMath::Cos(TopAngle - HalfSpan), FMath::Sin(TopAngle - HalfSpan)) * OuterRingR;
		const float TipSize = FMath::Lerp(10.0f, 18.0f, Ease);
		DrawGlowDot(OutDrawElements, NextLayer + 7, AllottedGeometry, RightTip, TipSize, HotCore, OuterAura);
		DrawGlowDot(OutDrawElements, NextLayer + 7, AllottedGeometry, LeftTip, TipSize, HotCore, OuterAura);
	}

	// =========================================================================
	// 6. 下落砸地瞬间：向外高速扩散的金焰冲击波环（复刻视频 00:06 -> 00:07）
	// =========================================================================
	if (ImpactBurstAlpha >= 0.0f) {
		const float WaveR = FMath::Lerp(HalfMin * 0.15f, HalfMin * 0.98f, FMath::Pow(ImpactBurstAlpha, 0.55f));
		const float WaveFade = 1.0f - ImpactBurstAlpha;
		DrawFullRing(OutDrawElements, NextLayer + 8, AllottedGeometry, Center, WaveR, 72, FLinearColor(3.2f, 1.35f, 0.25f, 0.85f * WaveFade), 36.0f * WaveFade + 6.0f);
		DrawFullRing(OutDrawElements, NextLayer + 9, AllottedGeometry, Center, WaveR, 72, FLinearColor(4.5f, 3.6f, 1.8f, WaveFade), 12.0f * WaveFade + 2.0f);
	}

	return NextLayer + 10;
}

void UFireflyDiveBeamWidget::SetBeamProgress(float InAlpha)
{
	BeamAlpha = FMath::Clamp(InAlpha, 0.0f, 1.0f);
	InvalidateLayoutAndVolatility();
}

int32 UFireflyDiveBeamWidget::NativePaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const float CenterX = Size.X * 0.5f;
	const float Fade = 1.0f - FMath::Pow(BeamAlpha, 1.5f);
	if (Fade <= 0.01f)
		return LayerId;

	// 刚砸下时宽厚耀眼，随后迅速向外爆燃并收窄消散
	const float WidthScale = FMath::Lerp(1.15f, 0.25f, BeamAlpha);
	const TArray<FVector2D> BeamLine = { FVector2D(CenterX, 0.0f), FVector2D(CenterX, Size.Y) };

	// 3 层叠加竖直金焰光柱：外宽橙红柔光 + 中层炽烈金黄 + 内芯炽白
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId,     AllottedGeometry.ToPaintGeometry(), BeamLine, ESlateDrawEffect::None, FLinearColor(2.6f, 0.72f, 0.10f, 0.48f * Fade), true, Size.X * 0.42f * WidthScale);
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), BeamLine, ESlateDrawEffect::None, FLinearColor(3.8f, 2.05f, 0.35f, 0.85f * Fade), true, Size.X * 0.24f * WidthScale);
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), BeamLine, ESlateDrawEffect::None, FLinearColor(5.0f, 4.40f, 2.20f, 0.98f * Fade), true, Size.X * 0.11f * WidthScale);

	// 底部爆裂火焰羽翼散射线（模拟落地四散烈焰）
	const FVector2D BasePos(CenterX, Size.Y * 0.94f);
	for (int32 k = -2; k <= 2; ++k) {
		if (k == 0) continue;
		const float SpreadX = k * Size.X * (0.14f + 0.18f * BeamAlpha);
		const float LiftY = Size.Y * (0.18f + 0.12f * FMath::Abs(k) * 0.5f);
		const TArray<FVector2D> Flare = { BasePos, BasePos + FVector2D(SpreadX, -LiftY) };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 3, AllottedGeometry.ToPaintGeometry(), Flare, ESlateDrawEffect::None, FLinearColor(3.4f, 1.35f, 0.20f, 0.75f * Fade), true, 14.0f * Fade + 2.0f);
	}

	return LayerId + 4;
}

void UExploreHitVFXWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	Elapsed += InDeltaTime;
	InvalidateLayoutAndVolatility();
}

int32 UExploreHitVFXWidget::NativePaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	const float T = FMath::Clamp(Elapsed / FMath::Max(0.05f, Duration), 0.0f, 1.0f);
	const float Fade = 1.0f - FMath::Pow(T, 1.4f);
	if (Fade <= 0.01f)
		return LayerId;

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FVector2D Center = Size * 0.5f;
	const float MaxR = FMath::Min(Size.X, Size.Y) * 0.5f;

	// 1. 高速扩张的炽橙/金白冲击波环
	const float RingR = FMath::Lerp(MaxR * 0.14f, MaxR * 0.92f, FMath::Pow(T, 0.52f));
	DrawFullRing(OutDrawElements, LayerId,     AllottedGeometry, Center, RingR, 40, FLinearColor(1.0f, 0.52f, 0.14f, 0.72f * Fade), 12.0f * Fade + 2.0f);
	DrawFullRing(OutDrawElements, LayerId + 1, AllottedGeometry, Center, RingR * 0.88f, 36, FLinearColor(1.0f, 0.95f, 0.78f, 0.92f * Fade), 4.5f * Fade + 1.0f);

	// 2. 斜向锐利斩击十字星芒（主斩击线 + 副十字线）
	const float SlashLen = MaxR * FMath::Lerp(0.45f, 1.02f, FMath::Pow(T, 0.45f));
	const float Angles[2] = { FMath::DegreesToRadians(-32.0f), FMath::DegreesToRadians(58.0f) };
	for (int32 i = 0; i < 2; ++i) {
		const FVector2D Dir(FMath::Cos(Angles[i]), FMath::Sin(Angles[i]));
		const float Len = (i == 0) ? SlashLen : SlashLen * 0.65f;
		const TArray<FVector2D> Line = { Center - Dir * Len, Center + Dir * Len };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), Line, ESlateDrawEffect::None, FLinearColor(1.0f, 0.62f, 0.18f, 0.80f * Fade), true, (i == 0 ? 15.0f : 9.0f) * Fade + 2.0f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 3, AllottedGeometry.ToPaintGeometry(), Line, ESlateDrawEffect::None, FLinearColor(1.0f, 0.98f, 0.90f, 0.98f * Fade), true, (i == 0 ? 5.5f : 3.2f) * Fade + 1.0f);
	}

	// 3. 6 条向外飞溅的击中火花射线
	for (int32 k = 0; k < 6; ++k) {
		const float Ang = k * (UE_TWO_PI / 6.0f) + 0.35f;
		const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
		const float R0 = MaxR * FMath::Lerp(0.18f, 0.56f, T);
		const float R1 = MaxR * FMath::Lerp(0.38f, 0.96f, FMath::Pow(T, 0.65f));
		const TArray<FVector2D> Spark = { Center + Dir * R0, Center + Dir * R1 };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 4, AllottedGeometry.ToPaintGeometry(), Spark, ESlateDrawEffect::None, FLinearColor(1.0f, 0.84f, 0.36f, 0.90f * Fade), true, 3.8f * Fade + 1.0f);
	}

	return LayerId + 5;
}

namespace
{
	void DrawFivePointStar(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geom,
		const FVector2D& Center,
		float OuterR,
		float InnerR,
		float RotRad,
		const FLinearColor& GlowCol,
		const FLinearColor& CoreCol)
	{
		TArray<FVector2D> Pts;
		Pts.Reserve(11);
		for (int32 i = 0; i <= 10; ++i) {
			const float R = (i % 2 == 0) ? OuterR : InnerR;
			const float Ang = RotRad - UE_HALF_PI + i * (UE_PI / 5.0f);
			Pts.Add(Center + FVector2D(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geom.ToPaintGeometry(), Pts, ESlateDrawEffect::None, GlowCol, true, 6.0f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, Geom.ToPaintGeometry(), Pts, ESlateDrawEffect::None, CoreCol, true, 2.4f);
	}
}

void UStelleTechniquePartyVFXWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!IsValid(WidgetTree) || IsDesignTime())
		return;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("StellePartyRoot"));
	WidgetTree->RootWidget = Root;
	Root->SetVisibility(ESlateVisibility::HitTestInvisible);

	Border_Banner = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Border_Banner"));
	Border_Banner->SetBrush(FSlateRoundedBoxBrush(
		FLinearColor(0.02f, 0.02f, 0.04f, 0.68f),
		12.0f,
		FLinearColor(1.0f, 0.84f, 0.36f, 0.72f),
		1.2f
	));
	Border_Banner->SetPadding(FMargin(16.0f, 5.0f));
	Border_Banner->SetHorizontalAlignment(HAlign_Center);
	Border_Banner->SetVerticalAlignment(VAlign_Center);

	Text_Banner = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Text_Banner"));
	FSlateFontInfo Font = Text_Banner->GetFont();
	Font.Size = 16;
	Font.OutlineSettings.OutlineSize = 2;
	Font.OutlineSettings.OutlineColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.92f);
	Text_Banner->SetFont(Font);
	Text_Banner->SetText(FText::FromString(TEXT("✦ 击破特攻提高")));
	Text_Banner->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.96f, 0.84f, 1.0f)));
	Border_Banner->SetContent(Text_Banner);

	if (UCanvasPanelSlot* BannerSlot = Root->AddChildToCanvas(Border_Banner)) {
		BannerSlot->SetAnchors(FAnchors(0.5f, 0.56f));
		BannerSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		BannerSlot->SetAutoSize(true);
		BannerSlot->SetPosition(FVector2D::ZeroVector);
	}
}

void UStelleTechniquePartyVFXWidget::SetupBannerText(const FText& InText)
{
	if (IsValid(Text_Banner) && !InText.IsEmpty()) {
		Text_Banner->SetText(InText);
	}
}

void UStelleTechniquePartyVFXWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	Elapsed += InDeltaTime;

	const float T = FMath::Clamp(Elapsed / FMath::Max(0.1f, Duration), 0.0f, 1.0f);
	if (IsValid(Border_Banner)) {
		const float FadeIn = FMath::Clamp(T / 0.14f, 0.0f, 1.0f);
		const float FadeOut = (T > 0.68f) ? FMath::Clamp(1.0f - (T - 0.68f) / 0.32f, 0.0f, 1.0f) : 1.0f;
		Border_Banner->SetRenderOpacity(FadeIn * FadeOut);
		Border_Banner->SetRenderTranslation(FVector2D(0.0f, -26.0f * FMath::Pow(T, 0.7f)));
	}
	InvalidateLayoutAndVolatility();
}

int32 UStelleTechniquePartyVFXWidget::NativePaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	const float T = FMath::Clamp(Elapsed / FMath::Max(0.1f, Duration), 0.0f, 1.0f);
	const float Fade = (T > 0.62f) ? FMath::Clamp(1.0f - (T - 0.62f) / 0.38f, 0.0f, 1.0f) : FMath::Clamp(T / 0.10f, 0.0f, 1.0f);
	const FVector2D Size = AllottedGeometry.GetLocalSize();

	// 1. 7 颗带垂直金光拖尾的垂落五角星（复刻原版 00:01 -> 00:05 漫天落星）
	struct FStarSeed { float XFrac; float Delay; float Speed; float Radius; float Spin; };
	static const FStarSeed Stars[] = {
		{ 0.18f, 0.00f, 0.95f, 15.0f,  2.2f },
		{ 0.31f, 0.08f, 0.80f, 11.5f, -1.8f },
		{ 0.44f, 0.02f, 1.05f, 17.5f,  1.5f },
		{ 0.58f, 0.10f, 0.88f, 13.0f, -2.5f },
		{ 0.70f, 0.04f, 1.00f, 16.5f,  2.0f },
		{ 0.82f, 0.12f, 0.85f, 12.0f, -1.6f },
		{ 0.26f, 0.16f, 0.92f, 10.0f,  2.8f },
	};

	for (const FStarSeed& S : Stars) {
		const float LocalT = FMath::Clamp((T - S.Delay) / FMath::Max(0.2f, 1.0f - S.Delay), 0.0f, 1.0f);
		if (LocalT <= 0.0f)
			continue;
		const float X = Size.X * S.XFrac + FMath::Sin(LocalT * 5.0f + S.XFrac * 12.0f) * 10.0f;
		const float Y = Size.Y * FMath::Lerp(0.06f, 0.90f, FMath::Pow(LocalT, 0.78f) * S.Speed);
		const float StarFade = Fade * (1.0f - FMath::Pow(LocalT, 2.2f));
		const float Twinkle = 0.82f + 0.28f * FMath::Sin(Elapsed * 14.0f + S.XFrac * 20.0f);

		// 垂直淡金下落流光拖尾（视频 00:01 / 00:07）
		const float TrailLen = FMath::Lerp(120.0f, 40.0f, LocalT);
		const TArray<FVector2D> Trail = { FVector2D(X, FMath::Max(0.0f, Y - TrailLen)), FVector2D(X, Y - S.Radius * 0.6f) };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Trail, ESlateDrawEffect::None, FLinearColor(1.0f, 0.84f, 0.34f, 0.38f * StarFade), true, 3.0f);

		// 璀璨金色五角星本体
		DrawFivePointStar(
			OutDrawElements,
			LayerId + 1,
			AllottedGeometry,
			FVector2D(X, Y),
			S.Radius * Twinkle,
			S.Radius * 0.44f * Twinkle,
			LocalT * S.Spin,
			FLinearColor(1.0f, 0.76f, 0.18f, 0.62f * StarFade),
			FLinearColor(1.0f, 0.98f, 0.72f, 0.98f * StarFade)
		);
	}

	// 2. 10 条彩色波浪彩带纸屑（青蓝 / 暖金 / 珊瑚红，复刻视频 00:01 -> 00:08）
	static const FLinearColor RibbonCols[3] = {
		FLinearColor(0.24f, 0.86f, 0.95f, 0.92f),
		FLinearColor(1.00f, 0.82f, 0.28f, 0.92f),
		FLinearColor(0.98f, 0.42f, 0.32f, 0.90f),
	};
	for (int32 r = 0; r < 10; ++r) {
		const float Seed = static_cast<float>(r) * 0.37f;
		const float LocalT = FMath::Clamp((T - (r % 3) * 0.05f) / 0.92f, 0.0f, 1.0f);
		const float BaseX = Size.X * (0.14f + 0.72f * (static_cast<float>(r) / 9.0f));
		const float BaseY = Size.Y * FMath::Lerp(0.10f, 0.88f, FMath::Pow(LocalT, 0.82f));
		TArray<FVector2D> WavePts;
		WavePts.Reserve(7);
		for (int32 p = 0; p < 7; ++p) {
			const float frac = static_cast<float>(p) / 6.0f;
			const float wx = BaseX + FMath::Sin(frac * 6.5f + Elapsed * 7.0f + Seed * 8.0f) * 8.5f;
			const float wy = BaseY + (frac - 0.5f) * 34.0f;
			WavePts.Add(FVector2D(wx, wy));
		}
		FLinearColor C = RibbonCols[r % 3];
		C.A *= Fade * (1.0f - LocalT * 0.65f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), WavePts, ESlateDrawEffect::None, C, true, 3.2f);
	}

	return Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 4, InWidgetStyle, bParentEnabled);
}

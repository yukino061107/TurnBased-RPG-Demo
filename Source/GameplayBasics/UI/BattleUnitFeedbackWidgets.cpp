#include "UI/BattleUnitFeedbackWidgets.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Rendering/DrawElements.h"

namespace
{
	void DrawReticleArc(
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
		TArray<FVector2D> Pts;
		Pts.Reserve(Segments + 1);
		for (int32 i = 0; i <= Segments; ++i) {
			const float T = static_cast<float>(i) / static_cast<float>(Segments);
			const float Angle = FMath::Lerp(StartAngleRad, EndAngleRad, T);
			Pts.Add(Center + FVector2D(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geom.ToPaintGeometry(), Pts, ESlateDrawEffect::None, Color, true, Thickness);
	}
}

// ============================================================================
// 1. UBattleUnitOverheadWidget（敌方头顶血条 + 扣血残影）
// ============================================================================
void UBattleUnitOverheadWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!IsValid(WidgetTree) || IsDesignTime())
		return;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("OverheadRoot"));
	WidgetTree->RootWidget = Root;
	Root->SetVisibility(ESlateVisibility::HitTestInvisible);

	// 顶部极简 Buff 角标（平时隐藏，有 Buff 时在血条上方显示如 "BUFF x2"）
	Text_BuffBadge = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Text_BuffBadge"));
	{
		FSlateFontInfo Font = Text_BuffBadge->GetFont();
		Font.Size = 11;
		Font.OutlineSettings.OutlineSize = 1;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.92f);
		Text_BuffBadge->SetFont(Font);
		Text_BuffBadge->SetJustification(ETextJustify::Center);
		Text_BuffBadge->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.82f, 0.38f, 1.0f)));
		Text_BuffBadge->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* BadgeSlot = Root->AddChildToCanvas(Text_BuffBadge)) {
			BadgeSlot->SetAnchors(FAnchors(0.5f, 0.0f));
			BadgeSlot->SetAlignment(FVector2D(0.5f, 0.0f));
			BadgeSlot->SetPosition(FVector2D(0.0f, 2.0f));
			BadgeSlot->SetSize(FVector2D(120.0f, 16.0f));
		}
	}

	// 血条外框（黑底细描边）
	UBorder* BarFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BarFrame"));
	BarFrame->SetBrush(FSlateRoundedBoxBrush(
		FLinearColor(0.02f, 0.02f, 0.03f, 0.85f),
		2.0f,
		FLinearColor(0.0f, 0.0f, 0.0f, 0.95f),
		1.2f
	));
	BarFrame->SetPadding(FMargin(1.5f));
	if (UCanvasPanelSlot* FrameSlot = Root->AddChildToCanvas(BarFrame)) {
		FrameSlot->SetAnchors(FAnchors(0.5f, 0.0f));
		FrameSlot->SetAlignment(FVector2D(0.5f, 0.0f));
		FrameSlot->SetPosition(FVector2D(0.0f, 20.0f));
		FrameSlot->SetSize(FVector2D(112.0f, 11.0f));
	}

	UOverlay* BarOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("BarOverlay"));
	BarFrame->SetContent(BarOverlay);

	// 滞后白黄残影血条
	Progress_Trail = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("Progress_Trail"));
	{
		FProgressBarStyle Style = Progress_Trail->GetWidgetStyle();
		Style.BackgroundImage = FSlateRoundedBoxBrush(FLinearColor(0.08f, 0.04f, 0.05f, 0.72f), 1.5f);
		Style.FillImage = FSlateRoundedBoxBrush(FLinearColor(1.0f, 0.92f, 0.72f, 0.95f), 1.5f);
		Progress_Trail->SetWidgetStyle(Style);
		Progress_Trail->SetFillColorAndOpacity(FLinearColor::White);
		Progress_Trail->SetPercent(1.0f);
		if (UOverlaySlot* TrailSlot = BarOverlay->AddChildToOverlay(Progress_Trail)) {
			TrailSlot->SetHorizontalAlignment(HAlign_Fill);
			TrailSlot->SetVerticalAlignment(VAlign_Fill);
		}
	}

	// 主猩红血条
	Progress_HP = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("Progress_HP"));
	{
		FProgressBarStyle Style = Progress_HP->GetWidgetStyle();
		Style.BackgroundImage = FSlateRoundedBoxBrush(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f), 1.5f);
		Style.FillImage = FSlateRoundedBoxBrush(FLinearColor(0.92f, 0.22f, 0.24f, 1.0f), 1.5f);
		Progress_HP->SetWidgetStyle(Style);
		Progress_HP->SetFillColorAndOpacity(FLinearColor::White);
		Progress_HP->SetPercent(1.0f);
		if (UOverlaySlot* HpSlot = BarOverlay->AddChildToOverlay(Progress_HP)) {
			HpSlot->SetHorizontalAlignment(HAlign_Fill);
			HpSlot->SetVerticalAlignment(VAlign_Fill);
		}
	}
}

void UBattleUnitOverheadWidget::UpdateHealthBar(float InCurrentHP, float InMaxHP, int32 BuffCount)
{
	TargetPercent = (InMaxHP > 0.0f) ? FMath::Clamp(InCurrentHP / InMaxHP, 0.0f, 1.0f) : 0.0f;
	if (!bInitializedPercent || TargetPercent > TrailPercent) {
		TrailPercent = TargetPercent;
		bInitializedPercent = true;
	}

	if (IsValid(Progress_HP))
		Progress_HP->SetPercent(TargetPercent);
	if (IsValid(Progress_Trail))
		Progress_Trail->SetPercent(TrailPercent);

	if (IsValid(Text_BuffBadge)) {
		if (BuffCount > 0) {
			Text_BuffBadge->SetText(FText::FromString(FString::Printf(TEXT("状态 ×%d"), BuffCount)));
			Text_BuffBadge->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else {
			Text_BuffBadge->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UBattleUnitOverheadWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (TrailPercent > TargetPercent + 0.002f) {
		TrailPercent = FMath::FInterpTo(TrailPercent, TargetPercent, InDeltaTime, 5.5f);
		if (IsValid(Progress_Trail))
			Progress_Trail->SetPercent(TrailPercent);
	}
}

// ============================================================================
// 2. UBattleTargetReticleWidget（胸口旋转红橙锁定准星）
// ============================================================================
void UBattleTargetReticleWidget::SetReticleMode(int32 InMode, bool bIsAllyTarget)
{
	ReticleMode = FMath::Clamp(InMode, 0, 2);
	bAllyTheme = bIsAllyTarget;
	SetVisibility(ReticleMode > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	InvalidateLayoutAndVolatility();
}

void UBattleTargetReticleWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (ReticleMode > 0) {
		AnimTime += InDeltaTime;
		InvalidateLayoutAndVolatility();
	}
}

int32 UBattleTargetReticleWidget::NativePaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	if (ReticleMode <= 0)
		return LayerId;

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FVector2D Center = Size * 0.5f;
	const float BaseR = FMath::Min(Size.X, Size.Y) * 0.5f;
	const bool bPrimary = (ReticleMode == 2);

	const float Breath = 1.0f + 0.06f * FMath::Sin(AnimTime * 5.2f);
	const float OuterR = BaseR * (bPrimary ? 0.72f : 0.56f) * Breath;
	const float InnerR = OuterR * 0.58f;
	const float Rot = AnimTime * (bPrimary ? 1.1f : -0.75f);

	FLinearColor OuterGlow;
	FLinearColor MainRing;
	FLinearColor CoreWhite;
	if (bAllyTheme) {
		// 友方增益/治疗技能专属清澈青蓝色准星（复刻原版图 2）
		OuterGlow = bPrimary
			? FLinearColor(0.14f, 0.85f, 1.0f, 0.48f)
			: FLinearColor(0.18f, 0.80f, 1.0f, 0.36f);
		MainRing = bPrimary
			? FLinearColor(0.28f, 0.96f, 1.0f, 0.98f)
			: FLinearColor(0.26f, 0.90f, 1.0f, 0.86f);
		CoreWhite = FLinearColor(0.88f, 0.98f, 1.0f, 0.96f);
	}
	else {
		OuterGlow = bPrimary
			? FLinearColor(1.0f, 0.24f, 0.14f, 0.45f)
			: FLinearColor(1.0f, 0.42f, 0.18f, 0.30f);
		MainRing = bPrimary
			? FLinearColor(1.0f, 0.34f, 0.22f, 0.96f)
			: FLinearColor(1.0f, 0.50f, 0.28f, 0.78f);
		CoreWhite = bPrimary
			? FLinearColor(1.0f, 0.94f, 0.86f, 0.96f)
			: FLinearColor(1.0f, 0.86f, 0.72f, 0.72f);
	}

	// 4 段旋转外弧（形成崩铁风格科技感断环瞄准圈）
	for (int32 k = 0; k < 4; ++k) {
		const float A0 = Rot + k * UE_HALF_PI + 0.16f;
		const float A1 = Rot + (k + 1) * UE_HALF_PI - 0.16f;
		DrawReticleArc(OutDrawElements, LayerId, AllottedGeometry, Center, OuterR, A0, A1, 14, OuterGlow, bPrimary ? 8.0f : 6.0f);
		DrawReticleArc(OutDrawElements, LayerId + 1, AllottedGeometry, Center, OuterR, A0, A1, 14, MainRing, bPrimary ? 2.8f : 2.2f);
	}

	// 内细圆环
	DrawReticleArc(OutDrawElements, LayerId + 1, AllottedGeometry, Center, InnerR, 0.0f, UE_TWO_PI, 32, CoreWhite * 0.82f, bPrimary ? 2.0f : 1.5f);

	// 4 个向心瞄准刻度指针（主目标更锐利醒目）
	const float TickIn = InnerR * 0.65f;
	const float TickOut = OuterR * 1.18f;
	for (int32 k = 0; k < 4; ++k) {
		const float Ang = -Rot * 0.5f + k * UE_HALF_PI + UE_PI * 0.25f;
		const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
		TArray<FVector2D> TickPts = { Center + Dir * TickIn, Center + Dir * TickOut };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), TickPts, ESlateDrawEffect::None, CoreWhite, true, bPrimary ? 2.6f : 1.8f);
	}

	// 中心准星十字红点
	if (bPrimary) {
		DrawReticleArc(OutDrawElements, LayerId + 3, AllottedGeometry, Center, 4.5f, 0.0f, UE_TWO_PI, 16, CoreWhite, 3.0f);
	}

	return LayerId + 4;
}

// ============================================================================
// 3. UBattleFloatingTextWidget（3D 弹跳伤害 / 暴击 / 治疗飘字）
// ============================================================================
void UBattleFloatingTextWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!IsValid(WidgetTree) || IsDesignTime())
		return;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("FloatingRoot"));
	WidgetTree->RootWidget = Root;
	Root->SetVisibility(ESlateVisibility::HitTestInvisible);

	Text_Value = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Text_Value"));
	FSlateFontInfo Font = Text_Value->GetFont();
	Font.Size = 30;
	Font.OutlineSettings.OutlineSize = 3;
	Font.OutlineSettings.OutlineColor = FLinearColor(0.02f, 0.02f, 0.04f, 0.95f);
	Text_Value->SetFont(Font);
	Text_Value->SetJustification(ETextJustify::Center);

	if (UCanvasPanelSlot* TextSlot = Root->AddChildToCanvas(Text_Value)) {
		TextSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		TextSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		TextSlot->SetPosition(FVector2D::ZeroVector);
		TextSlot->SetSize(FVector2D(240.0f, 64.0f));
	}
}

void UBattleFloatingTextWidget::SetupFloatingNumber(float Amount, bool bIsHeal, bool bIsHeavy)
{
	Elapsed = 0.0f;
	Lifetime = bIsHeavy ? 1.02f : 0.86f;
	BaseFontScale = bIsHeavy ? 1.28f : 1.0f;
	DriftX = FMath::FRandRange(-28.0f, 28.0f);

	const int32 Rounded = FMath::Max(1, FMath::RoundToInt(Amount));
	if (IsValid(Text_Value)) {
		Text_Value->SetText(FText::FromString(bIsHeal
			? FString::Printf(TEXT("+%d"), Rounded)
			: FString::Printf(TEXT("%d"), Rounded)));

		FLinearColor Col(1.0f, 0.97f, 0.92f, 1.0f);
		if (bIsHeal) {
			Col = FLinearColor(0.32f, 0.98f, 0.58f, 1.0f);
		}
		else if (bIsHeavy) {
			Col = FLinearColor(1.0f, 0.78f, 0.24f, 1.0f);
		}
		Text_Value->SetColorAndOpacity(FSlateColor(Col));
		Text_Value->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		Text_Value->SetRenderScale(FVector2D(0.5f, 0.5f));
	}
}

void UBattleFloatingTextWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	Elapsed += InDeltaTime;
	const float T = FMath::Clamp(Elapsed / FMath::Max(0.1f, Lifetime), 0.0f, 1.0f);

	if (IsValid(Text_Value)) {
		// 0~0.16 快速弹大，0.16~0.34 回弹定型，之后平滑上飘并淡出
		float Scale = BaseFontScale;
		if (T < 0.16f) {
			Scale = BaseFontScale * FMath::Lerp(0.55f, 1.38f, T / 0.16f);
		}
		else if (T < 0.34f) {
			Scale = BaseFontScale * FMath::Lerp(1.38f, 1.0f, (T - 0.16f) / 0.18f);
		}

		const float RiseY = -FMath::Pow(T, 0.65f) * 76.0f;
		const float MoveX = DriftX * FMath::Pow(T, 0.75f);
		const float Opacity = (T > 0.62f) ? FMath::Clamp(1.0f - (T - 0.62f) / 0.38f, 0.0f, 1.0f) : 1.0f;

		Text_Value->SetRenderScale(FVector2D(Scale, Scale));
		Text_Value->SetRenderTranslation(FVector2D(MoveX, RiseY));
		Text_Value->SetRenderOpacity(Opacity);
	}
}

// ============================================================================
// UBattleDeathDissolveWidget — 阵亡倒地灵光粒子消散特效
// ============================================================================

TSharedRef<SWidget> UBattleDeathDissolveWidget::RebuildWidget()
{
	Motes.Reset();
	for (int32 i = 0; i < 18; ++i) {
		FMote M;
		M.XNorm = FMath::FRandRange(-0.42f, 0.42f);
		M.YStart = FMath::FRandRange(0.08f, 0.42f);
		M.RiseDist = FMath::FRandRange(65.0f, 150.0f);
		M.DriftX = FMath::FRandRange(-28.0f, 28.0f);
		M.Size = FMath::FRandRange(4.0f, 9.5f);
		M.Delay = FMath::FRandRange(0.0f, 0.22f);
		M.Color = (i % 3 == 0)
			? FLinearColor(1.0f, 0.86f, 0.45f, 1.0f)   // 星金光屑
			: FLinearColor(0.42f, 0.90f, 1.0f, 1.0f);  // 虚数冰蓝灵光
		Motes.Add(M);
	}
	Elapsed = 0.0f;
	return SNew(SBox).WidthOverride(260.0f).HeightOverride(240.0f);
}

void UBattleDeathDissolveWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	Elapsed += InDeltaTime;
}

int32 UBattleDeathDissolveWidget::NativePaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	int32 OutLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FVector2D Center = Size * 0.5f;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
	const float GlobalT = FMath::Clamp(Elapsed / FMath::Max(0.1f, Duration), 0.0f, 1.0f);

	// 1. 底部扩散光环（前 0.35s 闪亮扩散消散）
	if (GlobalT < 0.55f) {
		const float RingT = GlobalT / 0.55f;
		const float RingAlpha = FMath::Sin(RingT * PI) * 0.65f;
		const float Rx = FMath::Lerp(28.0f, 108.0f, RingT);
		const float Ry = Rx * 0.30f;
		const FVector2D RingCenter(Center.X, Size.Y * 0.72f);
		const int32 Segs = 28;
		TArray<FVector2D> Pts;
		Pts.Reserve(Segs + 1);
		for (int32 s = 0; s <= Segs; ++s) {
			const float A = (static_cast<float>(s) / Segs) * 2.0f * PI;
			Pts.Add(RingCenter + FVector2D(FMath::Cos(A) * Rx, FMath::Sin(A) * Ry));
		}
		FSlateDrawElement::MakeLines(
			OutDrawElements, ++OutLayer, AllottedGeometry.ToPaintGeometry(),
			Pts, ESlateDrawEffect::None, FLinearColor(0.55f, 0.92f, 1.0f, RingAlpha), true, 2.2f);
	}

	// 2. 向上飘散的菱形光屑粒子
	for (const FMote& M : Motes) {
		const float LocalT = FMath::Clamp((Elapsed - M.Delay) / FMath::Max(0.15f, Duration - M.Delay), 0.0f, 1.0f);
		if (LocalT <= 0.0f || LocalT >= 1.0f)
			continue;

		const float Alpha = (LocalT < 0.20f)
			? (LocalT / 0.20f)
			: FMath::Clamp(1.0f - (LocalT - 0.20f) / 0.80f, 0.0f, 1.0f);

		const float Px = Center.X + M.XNorm * Size.X + M.DriftX * LocalT;
		const float Py = Size.Y * (0.55f + M.YStart * 0.5f) - M.RiseDist * FMath::Pow(LocalT, 0.72f);
		const float CurSize = M.Size * FMath::Lerp(1.15f, 0.35f, LocalT);

		const FLinearColor Col(M.Color.R, M.Color.G, M.Color.B, Alpha * 0.95f);
		// 十字星芒 + 菱形核心
		TArray<FVector2D> HLine = { FVector2D(Px - CurSize, Py), FVector2D(Px + CurSize, Py) };
		TArray<FVector2D> VLine = { FVector2D(Px, Py - CurSize * 1.4f), FVector2D(Px, Py + CurSize * 1.4f) };
		FSlateDrawElement::MakeLines(OutDrawElements, OutLayer + 1, AllottedGeometry.ToPaintGeometry(), HLine, ESlateDrawEffect::None, Col, true, 1.6f);
		FSlateDrawElement::MakeLines(OutDrawElements, OutLayer + 1, AllottedGeometry.ToPaintGeometry(), VLine, ESlateDrawEffect::None, Col, true, 1.6f);

		const float Core = CurSize * 0.55f;
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			OutLayer + 2,
			AllottedGeometry.ToPaintGeometry(FVector2D(Core, Core), FSlateLayoutTransform(FVector2D(Px - Core * 0.5f, Py - Core * 0.5f))),
			WhiteBrush,
			ESlateDrawEffect::None,
			FLinearColor(1.0f, 1.0f, 1.0f, Alpha)
		);
	}

	return OutLayer + 3;
}

#include "UI/ExploreEnemyAlertWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Border.h"
#include "Components/SizeBox.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/SlateTypes.h"
#include "Materials/MaterialInstanceDynamic.h"

void UExploreEnemyAlertWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!IsValid(WidgetTree) || IsDesignTime())
		return;
	if (Img_AlertRing == nullptr && ProgressBar_Alert == nullptr && Txt_AlertExclamation == nullptr && Img_AlertExclamation == nullptr)
		BuildDefaultAlertLayout();
}

void UExploreEnemyAlertWidget::BuildDefaultAlertLayout()
{
	auto* RootBox = WidgetTree->ConstructWidget<USizeBox>();
	RootBox->SetWidthOverride(76.f);
	RootBox->SetHeightOverride(76.f);
	WidgetTree->RootWidget = RootBox;

	auto* RootOverlay = WidgetTree->ConstructWidget<UOverlay>();
	RootBox->SetContent(RootOverlay);

	// 1. 警戒读条容器：黑底圆角槽 + 自底向上黄→红进度填充 + 居中 "?" 问号
	auto* AlertCircle = WidgetTree->ConstructWidget<UBorder>();
	AlertCircle->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.04f, 0.045f, 0.07f, 0.85f), 28.f, FLinearColor(1.f, 0.88f, 0.35f, 0.9f), 2.f));
	AlertCircle->SetPadding(FMargin(4.f));
	AlertCircle->SetHorizontalAlignment(HAlign_Fill);
	AlertCircle->SetVerticalAlignment(VAlign_Fill);
	Panel_AlertFillContainer = AlertCircle;

	auto* FillOverlay = WidgetTree->ConstructWidget<UOverlay>();
	ProgressBar_Alert = WidgetTree->ConstructWidget<UProgressBar>();
	ProgressBar_Alert->SetBarFillType(EProgressBarFillType::BottomToTop);
	{
		FProgressBarStyle Style = ProgressBar_Alert->GetWidgetStyle();
		Style.BackgroundImage = FSlateRoundedBoxBrush(FLinearColor(0.08f, 0.08f, 0.12f, 0.7f), 24.f);
		Style.FillImage = FSlateRoundedBoxBrush(FLinearColor::White, 24.f);
		ProgressBar_Alert->SetWidgetStyle(Style);
	}
	if (UOverlaySlot* BarSlot = FillOverlay->AddChildToOverlay(ProgressBar_Alert)) {
		BarSlot->SetHorizontalAlignment(HAlign_Fill);
		BarSlot->SetVerticalAlignment(VAlign_Fill);
	}

	Txt_AlertQuestion = WidgetTree->ConstructWidget<UTextBlock>();
	{
		FSlateFontInfo Font = Txt_AlertQuestion->GetFont();
		Font.Size = 28;
		Font.OutlineSettings.OutlineSize = 2;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.95f);
		Txt_AlertQuestion->SetFont(Font);
		Txt_AlertQuestion->SetText(FText::FromString(TEXT("?")));
		Txt_AlertQuestion->SetJustification(ETextJustify::Center);
		Txt_AlertQuestion->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	}
	if (UOverlaySlot* QSlot = FillOverlay->AddChildToOverlay(Txt_AlertQuestion)) {
		QSlot->SetHorizontalAlignment(HAlign_Center);
		QSlot->SetVerticalAlignment(VAlign_Center);
	}
	AlertCircle->SetContent(FillOverlay);

	auto* CircleSize = WidgetTree->ConstructWidget<USizeBox>();
	CircleSize->SetWidthOverride(56.f);
	CircleSize->SetHeightOverride(56.f);
	CircleSize->SetContent(AlertCircle);
	if (UOverlaySlot* CSlot = RootOverlay->AddChildToOverlay(CircleSize)) {
		CSlot->SetHorizontalAlignment(HAlign_Center);
		CSlot->SetVerticalAlignment(VAlign_Center);
	}

	// 2. 追击态弹出亮红大号感叹号 "!"
	Txt_AlertExclamation = WidgetTree->ConstructWidget<UTextBlock>();
	{
		FSlateFontInfo Font = Txt_AlertExclamation->GetFont();
		Font.Size = 44;
		Font.OutlineSettings.OutlineSize = 3;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.05f, 0.f, 0.f, 0.98f);
		Txt_AlertExclamation->SetFont(Font);
		Txt_AlertExclamation->SetText(FText::FromString(TEXT("!")));
		Txt_AlertExclamation->SetJustification(ETextJustify::Center);
		Txt_AlertExclamation->SetColorAndOpacity(FSlateColor(AlertFullColor));
		Txt_AlertExclamation->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	}
	if (UOverlaySlot* ESlot = RootOverlay->AddChildToOverlay(Txt_AlertExclamation)) {
		ESlot->SetHorizontalAlignment(HAlign_Center);
		ESlot->SetVerticalAlignment(VAlign_Center);
	}
}

void UExploreEnemyAlertWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (Img_AlertRing != nullptr)
	{
		AlertRingMID = Img_AlertRing->GetDynamicMaterial();
	}

	// 默认初始处于 Idle，隐藏头顶警戒控件
	SetVisibility(ESlateVisibility::Collapsed);
}

void UExploreEnemyAlertWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!bIsPopAnimating)
	{
		return;
	}

	CurrentPopScale = FMath::FInterpTo(CurrentPopScale, 1.0f, InDeltaTime, PopRecoverSpeed);
	const FVector2D ScaleVec(CurrentPopScale, CurrentPopScale);

	if (Txt_AlertExclamation != nullptr)
	{
		Txt_AlertExclamation->SetRenderScale(ScaleVec);
	}
	if (Img_AlertExclamation != nullptr)
	{
		Img_AlertExclamation->SetRenderScale(ScaleVec);
	}

	if (FMath::IsNearlyEqual(CurrentPopScale, 1.0f, 0.01f))
	{
		CurrentPopScale = 1.0f;
		bIsPopAnimating = false;
		if (Txt_AlertExclamation != nullptr)
		{
			Txt_AlertExclamation->SetRenderScale(FVector2D(1.0f, 1.0f));
		}
		if (Img_AlertExclamation != nullptr)
		{
			Img_AlertExclamation->SetRenderScale(FVector2D(1.0f, 1.0f));
		}
	}
}

void UExploreEnemyAlertWidget::RefreshAlertVisual(EExploreEnemyAlertState NewState, float AlertProgress)
{
	const EExploreEnemyAlertState PrevState = CachedState;
	CachedState = NewState;

	const float ClampedProgress = FMath::Clamp(AlertProgress, 0.0f, 1.0f);

	if (NewState == EExploreEnemyAlertState::Idle)
	{
		bIsPopAnimating = false;
		CurrentPopScale = 1.0f;
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	SetVisibility(ESlateVisibility::HitTestInvisible);

	const bool bIsChasing = (NewState == EExploreEnemyAlertState::Chasing);
	const FLinearColor BarColor = FMath::Lerp(AlertStartColor, AlertFullColor, bIsChasing ? 1.0f : ClampedProgress);

	// 1. 更新圆形进度圈（警戒中显示并填充 0~1；追击时隐藏圆环突出红色感叹号）
	if (Img_AlertRing != nullptr)
	{
		Img_AlertRing->SetVisibility(bIsChasing ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
		if (AlertRingMID == nullptr)
		{
			AlertRingMID = Img_AlertRing->GetDynamicMaterial();
		}
		if (AlertRingMID != nullptr)
		{
			AlertRingMID->SetScalarParameterValue(AlertPercentParamName, ClampedProgress);
		}
		Img_AlertRing->SetColorAndOpacity(BarColor);
	}

	// 2. 可选备用线性/底向顶进度条与问号容器
	if (Panel_AlertFillContainer != nullptr)
	{
		Panel_AlertFillContainer->SetVisibility(bIsChasing ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
	if (ProgressBar_Alert != nullptr)
	{
		ProgressBar_Alert->SetVisibility(bIsChasing ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
		ProgressBar_Alert->SetPercent(ClampedProgress);
		ProgressBar_Alert->SetFillColorAndOpacity(BarColor);
	}

	// 3. 满格追击时弹出红色感叹号
	const ESlateVisibility ExclamationVis = bIsChasing ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	if (Txt_AlertExclamation != nullptr)
	{
		Txt_AlertExclamation->SetVisibility(ExclamationVis);
		Txt_AlertExclamation->SetColorAndOpacity(FSlateColor(AlertFullColor));
	}
	if (Img_AlertExclamation != nullptr)
	{
		Img_AlertExclamation->SetVisibility(ExclamationVis);
		Img_AlertExclamation->SetColorAndOpacity(AlertFullColor);
	}

	// 首次进入追击态，触发一次感叹号弹跳放大效果
	if (bIsChasing && PrevState != EExploreEnemyAlertState::Chasing)
	{
		CurrentPopScale = PopInitialScale;
		bIsPopAnimating = true;
		const FVector2D InitScale(CurrentPopScale, CurrentPopScale);
		if (Txt_AlertExclamation != nullptr)
		{
			Txt_AlertExclamation->SetRenderScale(InitScale);
		}
		if (Img_AlertExclamation != nullptr)
		{
			Img_AlertExclamation->SetRenderScale(InitScale);
		}
		BP_OnExclamationPopped();
	}
}

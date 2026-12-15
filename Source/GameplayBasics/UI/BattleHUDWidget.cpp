#include "UI/BattleHUDWidget.h"
#include "UI/TurnOrderItemWidget.h"
#include "UI/AllyStatusCardWidget.h"
#include "Battle/BattleManager.h"
#include "Battle/BattleUnit.h"
#include "Explore/GameplayPlayerController.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Data/BattleUnitDataAsset.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/SlateTypes.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "UI/BattleDetailOverlayWidget.h"
#include "Data/SkillDataAsset.h"
#include "Components/Widget.h"
#include "Audio/GameplayAudioSubsystem.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBox.h"

namespace
{
	struct FBattleUnitArtInfo
	{
		const TCHAR* AssetName;
		const TCHAR* Suffix;
		const TCHAR* ElementIconName;
		const TCHAR* NormalTag;
		const TCHAR* CombatTag;
		const TCHAR* UltimateTag;
	};

	const FBattleUnitArtInfo& GetBattleUnitArtInfo(const UBattleUnitDataAsset* Data)
	{
		static const FBattleUnitArtInfo Table[] = {
			{ TEXT("DA_Unit_Ally_Buffer"),    TEXT("Xing"),    TEXT("Imaginary"), TEXT("单攻"), TEXT("弹射"), TEXT("辅助") },
			{ TEXT("DA_Unit_Ally_SingleDPS"), TEXT("Firefly"), TEXT("Fire"),      TEXT("单攻"), TEXT("单攻"), TEXT("强化") },
			{ TEXT("DA_Unit_Ally_AOEDPS"),    TEXT("Acheron"), TEXT("Lightning"), TEXT("单攻"), TEXT("扩散"), TEXT("群攻") },
			{ TEXT("DA_Unit_Ally_Healer"),    TEXT("Hyacine"), TEXT("Wind"),      TEXT("单攻"), TEXT("回复"), TEXT("回复") }
		};
		static const FBattleUnitArtInfo Empty = { TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT("") };
		if (IsValid(Data)) {
			for (const auto& Row : Table) {
				if (Data->GetFName() == FName(Row.AssetName))
					return Row;
			}
		}
		return Empty;
	}

	FText ResolveSkillShortTag(const USkillDataAsset* Skill, const TCHAR* DefaultArtTag = nullptr)
	{
		if (Skill != nullptr && !Skill->SkillTag.IsEmpty())
			return Skill->SkillTag;
		if (DefaultArtTag != nullptr && *DefaultArtTag != TEXT('\0'))
			return FText::FromString(DefaultArtTag);
		if (Skill == nullptr)
			return FText::GetEmpty();

		if (Skill->EffectType == ESkillEffectType::Heal)
			return FText::FromString(TEXT("回复"));
		if (Skill->EffectType == ESkillEffectType::Buff)
			return (Skill->TargetType == ESkillTargetType::Self)
				? FText::FromString(TEXT("强化"))
				: FText::FromString(TEXT("辅助"));
		if (Skill->TargetType == ESkillTargetType::AllEnemies)
			return FText::FromString(TEXT("群攻"));
		return FText::FromString(TEXT("单攻"));
	}

	void ApplyOptionalImageTexture(UImage* TargetImage, UTexture2D* Texture)
	{
		if (TargetImage == nullptr)
			return;
		if (Texture != nullptr) {
			TargetImage->SetBrushFromTexture(Texture, false);
			TargetImage->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else {
			TargetImage->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	void PlaceCanvasChild(UCanvasPanel* Panel, UWidget* Child, FVector2D Pos, FVector2D Size,
		FVector2D Anchor = FVector2D::ZeroVector, FVector2D Pivot = FVector2D::ZeroVector, bool bAutoSize = false)
	{
		if (!IsValid(Panel) || !IsValid(Child))
			return;
		if (UCanvasPanelSlot* CanvasSlot = Panel->AddChildToCanvas(Child)) {
			CanvasSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
			CanvasSlot->SetAlignment(Pivot);
			CanvasSlot->SetPosition(Pos);
			CanvasSlot->SetAutoSize(bAutoSize);
			if (!bAutoSize)
				CanvasSlot->SetSize(Size);
		}
	}
}

// =================================================================================================
// UBattleToolbarIconWidget：右上角三联胶囊工具栏（加速 / 自动战斗 / 暂停）矢量图标控件
// =================================================================================================

void UBattleToolbarIconWidget::SetupIcon(EBattleToolbarIconKind InKind, bool bInActive)
{
	IconKind = InKind;
	bIsActive = bInActive;
}

void UBattleToolbarIconWidget::SetActive(bool bInActive)
{
	bIsActive = bInActive;
}

TSharedRef<SWidget> UBattleToolbarIconWidget::RebuildWidget()
{
	return SNew(SBox)
		.WidthOverride(74.0f)
		.HeightOverride(38.0f);
}

int32 UBattleToolbarIconWidget::NativePaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	const int32 BaseLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	if (LocalSize.X <= 4.0f || LocalSize.Y <= 4.0f)
	{
		return BaseLayer;
	}

	const float CX = LocalSize.X * 0.5f;
	const float CY = LocalSize.Y * 0.5f;
	const FLinearColor ActiveWhite(0.98f, 0.98f, 1.0f, 0.98f);
	const FLinearColor InactiveSilver(0.62f, 0.64f, 0.68f, 0.88f);
	const FLinearColor GoldStarColor(0.96f, 0.82f, 0.46f, 1.0f);
	const FLinearColor GlyphColor = (IconKind == EBattleToolbarIconKind::Pause)
		? (bIsActive ? GoldStarColor : ActiveWhite)
		: (bIsActive ? ActiveWhite : InactiveSilver);

	int32 CurrentLayer = BaseLayer + 1;

	// 激活态细线方框 + 底部居中金色四角星（1:1 复刻崩铁加速/自动战斗高亮样式）
	if (bIsActive)
	{
		const float L = 8.0f;
		const float R = LocalSize.X - 8.0f;
		const float T = 3.0f;
		const float B = LocalSize.Y - 4.0f;
		const TArray<FVector2D> FramePts = {
			FVector2D(L, T), FVector2D(R, T), FVector2D(R, B), FVector2D(L, B), FVector2D(L, T)
		};
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			CurrentLayer++,
			AllottedGeometry.ToPaintGeometry(),
			FramePts,
			ESlateDrawEffect::None,
			FLinearColor(0.86f, 0.88f, 0.92f, 0.72f),
			true,
			1.4f);

		// 底部居中金色四角星（横向尖 + 纵向尖 + 核心菱形）
		const FVector2D StarCenter(CX, B);
		const TArray<FVector2D> StarPts = {
			StarCenter + FVector2D(0.0f, -5.0f),
			StarCenter + FVector2D(1.8f, -1.6f),
			StarCenter + FVector2D(5.5f, 0.0f),
			StarCenter + FVector2D(1.8f, 1.6f),
			StarCenter + FVector2D(0.0f, 5.0f),
			StarCenter + FVector2D(-1.8f, 1.6f),
			StarCenter + FVector2D(-5.5f, 0.0f),
			StarCenter + FVector2D(-1.8f, -1.6f),
			StarCenter + FVector2D(0.0f, -5.0f)
		};
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			CurrentLayer++,
			AllottedGeometry.ToPaintGeometry(),
			StarPts,
			ESlateDrawEffect::None,
			GoldStarColor,
			true,
			1.6f);
		if (const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox")))
		{
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				CurrentLayer++,
				AllottedGeometry.ToPaintGeometry(FVector2f(4.0f, 4.0f), FSlateLayoutTransform(FVector2f(StarCenter.X - 2.0f, StarCenter.Y - 2.0f))),
				WhiteBrush,
				ESlateDrawEffect::None,
				GoldStarColor);
		}
	}

	switch (IconKind)
	{
	case EBattleToolbarIconKind::Speed:
	{
		// 双右向空心三角（>> 崩铁二倍速图标）
		const float HalfH = 8.0f;
		const float TriW = 11.5f;
		const float LeftX = CX - 11.5f;
		const TArray<FVector2D> Tri1 = {
			FVector2D(LeftX, CY - HalfH),
			FVector2D(LeftX + TriW, CY),
			FVector2D(LeftX, CY + HalfH),
			FVector2D(LeftX, CY - HalfH)
		};
		const float RightX = LeftX + 10.5f;
		const TArray<FVector2D> Tri2 = {
			FVector2D(RightX, CY - HalfH),
			FVector2D(RightX + TriW, CY),
			FVector2D(RightX, CY + HalfH),
			FVector2D(RightX, CY - HalfH)
		};
		FSlateDrawElement::MakeLines(OutDrawElements, CurrentLayer, AllottedGeometry.ToPaintGeometry(), Tri1, ESlateDrawEffect::None, GlyphColor, true, 2.1f);
		FSlateDrawElement::MakeLines(OutDrawElements, CurrentLayer + 1, AllottedGeometry.ToPaintGeometry(), Tri2, ESlateDrawEffect::None, GlyphColor, true, 2.1f);
		CurrentLayer += 2;
		break;
	}
	case EBattleToolbarIconKind::AutoBattle:
	{
		// 横向沙漏/蝴蝶结循环符号（崩铁自动战斗经典图标）
		const float HalfW = 13.0f;
		const float HalfH = 7.0f;
		const TArray<FVector2D> BowtiePts = {
			FVector2D(CX - HalfW, CY - HalfH),
			FVector2D(CX - HalfW, CY + HalfH),
			FVector2D(CX + HalfW, CY - HalfH),
			FVector2D(CX + HalfW, CY + HalfH),
			FVector2D(CX - HalfW, CY - HalfH)
		};
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			CurrentLayer++,
			AllottedGeometry.ToPaintGeometry(),
			BowtiePts,
			ESlateDrawEffect::None,
			GlyphColor,
			true,
			2.1f);
		break;
	}
	case EBattleToolbarIconKind::Pause:
	{
		// 双实心竖条（|| 暂停图标）
		if (const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox")))
		{
			const float BarW = 4.0f;
			const float BarH = 16.0f;
			const float Gap = 4.5f;
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				CurrentLayer,
				AllottedGeometry.ToPaintGeometry(FVector2f(BarW, BarH), FSlateLayoutTransform(FVector2f(CX - Gap - BarW, CY - BarH * 0.5f))),
				WhiteBrush,
				ESlateDrawEffect::None,
				GlyphColor);
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				CurrentLayer,
				AllottedGeometry.ToPaintGeometry(FVector2f(BarW, BarH), FSlateLayoutTransform(FVector2f(CX + Gap, CY - BarH * 0.5f))),
				WhiteBrush,
				ESlateDrawEffect::None,
				GlyphColor);
			++CurrentLayer;
		}
		break;
	}
	}

	return CurrentLayer;
}

UTexture2D* UBattleHUDWidget::ResolveTexture(UTexture2D* Configured, const FString& RelativePath)
{
	if (IsValid(Configured))
		return Configured;
	if (RelativePath.IsEmpty())
		return nullptr;
	if (const auto* Cached = RuntimeTextures.Find(RelativePath))
		return Cached->Get();
	const FString File = FPaths::Combine(FPaths::ProjectDir(), TEXT("Assets_Export"), RelativePath + TEXT(".png"));
	UTexture2D* Tex = FImageUtils::ImportFileAsTexture2D(File);
	RuntimeTextures.Add(RelativePath, Tex);
	return Tex;
}

void UBattleHUDWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!IsValid(WidgetTree) || IsDesignTime())
		return;
	if (Box_SkillPointStars == nullptr || Img_NormalAttackIcon == nullptr)
		BuildBattleHUDLayout();
	SPTexture_Full = ResolveTexture(SPTexture_Full, TEXT("BattleHUD_Icons/T_SP_Full"));
	SPTexture_Empty = ResolveTexture(SPTexture_Empty, TEXT("BattleHUD_Icons/T_SP_Empty"));
	SPTexture_GainPreview = ResolveTexture(SPTexture_GainPreview, TEXT("BattleHUD_Icons/T_SP_GainPreview"));
	SPTexture_CostPreview = ResolveTexture(SPTexture_CostPreview, TEXT("BattleHUD_Icons/T_SP_CostPreview"));
	SelectedSkillFrameTexture = ResolveTexture(SelectedSkillFrameTexture, TEXT("BattleHUD_Icons/T_Battle_SkillFrame_Selected"));
}

void UBattleHUDWidget::BuildBattleHUDLayout()
{
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	const FLinearColor Gold(0.95f, 0.78f, 0.35f, 1.f);
	const FVector2D Center(0.5, 0.5);

	auto MakeText = [&](const FText& Value, int32 Size, ETextJustify::Type Justify = ETextJustify::Left) {
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Font.OutlineSettings.OutlineSize = Size >= 18 ? 2 : 1;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.9f);
		Text->SetFont(Font);
		Text->SetText(Value);
		Text->SetJustification(Justify);
		Text->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		return Text;
	};

	auto MakeTransparentButton = [&]() {
		auto* Btn = WidgetTree->ConstructWidget<UButton>();
		FButtonStyle Style = Btn->GetStyle();
		FSlateBrush Empty;
		Empty.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.Normal = Empty;
		Style.Hovered = Empty;
		Style.Pressed = Empty;
		Style.Disabled = Empty;
		Style.NormalPadding = FMargin(0.f);
		Style.PressedPadding = FMargin(0.f);
		Btn->SetStyle(Style);
		return Btn;
	};

	auto MakeKeyBadge = [&](const TCHAR* KeyText, float Width, float Height) {
		auto* Frame = WidgetTree->ConstructWidget<UBorder>();
		Frame->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.01f, 0.012f, 0.02f, 0.96f), Height * 0.5f, Gold, 1.4f));
		Frame->SetHorizontalAlignment(HAlign_Center);
		Frame->SetVerticalAlignment(VAlign_Center);
		Frame->SetPadding(FMargin(0.f));
		auto* Label = MakeText(FText::FromString(KeyText), FCString::Strlen(KeyText) > 1 ? 12 : 16, ETextJustify::Center);
		Label->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.88f, 0.56f, 1.f)));
		Frame->SetContent(Label);
		auto* Box = WidgetTree->ConstructWidget<USizeBox>();
		Box->SetWidthOverride(Width);
		Box->SetHeightOverride(Height);
		Box->SetContent(Frame);
		return Box;
	};

	// 1. 左上角行动条
	TurnOrderListBox = WidgetTree->ConstructWidget<UVerticalBox>();
	PlaceCanvasChild(Root, TurnOrderListBox, {26.f, 32.f}, {220.f, 600.f}, {0.f, 0.f}, {0.f, 0.f}, true);

	// 2. 顶部回合提示（轻量居中）
	Text_TurnInfo = MakeText(FText::GetEmpty(), 15, ETextJustify::Center);
	Text_TurnInfo->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.94f, 0.88f, 0.85f)));
	PlaceCanvasChild(Root, Text_TurnInfo, {0.f, 18.f}, {520.f, 28.f}, {0.5f, 0.f}, {0.5f, 0.f});

	// 3. 右上角三联胶囊控制条（二倍速 >> | 自动战斗 ∞ | 暂停 ||，复刻星铁原版样式）
	auto* ToolbarPill = WidgetTree->ConstructWidget<UBorder>();
	ToolbarPill->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.03f, 0.032f, 0.045f, 0.76f), 20.f, FLinearColor(0.88f, 0.90f, 0.95f, 0.34f), 1.2f));
	ToolbarPill->SetPadding(FMargin(10.f, 4.f));
	auto* ToolbarRow = WidgetTree->ConstructWidget<UHorizontalBox>();

	auto BuildToolbarButton = [&](EBattleToolbarIconKind Kind, const TCHAR* TooltipText,
		TObjectPtr<UButton>& OutBtn, TObjectPtr<UBattleToolbarIconWidget>& OutIcon)
	{
		OutBtn = MakeTransparentButton();
		OutBtn->SetToolTipText(FText::FromString(TooltipText));
		OutIcon = WidgetTree->ConstructWidget<UBattleToolbarIconWidget>();
		OutIcon->SetupIcon(Kind, false);
		OutBtn->SetContent(OutIcon);
		if (UButtonSlot* BtnSlot = Cast<UButtonSlot>(OutBtn->GetContentSlot())) {
			BtnSlot->SetPadding(FMargin(0.f));
			BtnSlot->SetHorizontalAlignment(HAlign_Center);
			BtnSlot->SetVerticalAlignment(VAlign_Center);
		}
		if (UHorizontalBoxSlot* RowSlot = ToolbarRow->AddChildToHorizontalBox(OutBtn)) {
			RowSlot->SetPadding(FMargin(6.f, 0.f));
			RowSlot->SetVerticalAlignment(VAlign_Center);
		}
	};

	BuildToolbarButton(EBattleToolbarIconKind::Speed, TEXT("二倍速切换 (B)"), Btn_SpeedToggle, Icon_SpeedToggle);
	BuildToolbarButton(EBattleToolbarIconKind::AutoBattle, TEXT("自动战斗切换 (V)"), Btn_AutoBattleToggle, Icon_AutoBattleToggle);
	BuildToolbarButton(EBattleToolbarIconKind::Pause, TEXT("暂停战斗 (Esc)"), Btn_PauseBattle, Icon_PauseBattle);
	ToolbarPill->SetContent(ToolbarRow);
	PlaceCanvasChild(Root, ToolbarPill, {-44.f, 18.f}, {286.f, 46.f}, {1.f, 0.f}, {1.f, 0.f}, true);

	// 3b. 右上角选中目标信息卡（顺移至三联胶囊条下方，层次分明不遮挡）
	auto* TargetBorder = WidgetTree->ConstructWidget<UBorder>();
	TargetBorder->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.03f, 0.035f, 0.055f, 0.78f), 6.f, FLinearColor(0.9f, 0.35f, 0.38f, 0.65f), 1.f));
	TargetBorder->SetPadding(FMargin(16.f, 10.f));
	auto* TargetVBox = WidgetTree->ConstructWidget<UVerticalBox>();
	auto* TargetHead = WidgetTree->ConstructWidget<UHorizontalBox>();
	Text_SelectedTargetName = MakeText(FText::FromString(TEXT("当前目标")), 18, ETextJustify::Left);
	if (UHorizontalBoxSlot* NameSlot = TargetHead->AddChildToHorizontalBox(Text_SelectedTargetName)) {
		NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		NameSlot->SetVerticalAlignment(VAlign_Center);
		NameSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));
	}
	Text_SelectedTargetHP = MakeText(FText::GetEmpty(), 15, ETextJustify::Right);
	Text_SelectedTargetHP->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.85f, 0.86f, 1.f)));
	if (UHorizontalBoxSlot* HPSlot = TargetHead->AddChildToHorizontalBox(Text_SelectedTargetHP)) {
		HPSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (UVerticalBoxSlot* HeadSlot = TargetVBox->AddChildToVerticalBox(TargetHead))
		HeadSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));

	Progress_SelectedTargetHP = WidgetTree->ConstructWidget<UProgressBar>();
	{
		FProgressBarStyle BarStyle = Progress_SelectedTargetHP->GetWidgetStyle();
		BarStyle.BackgroundImage = FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.02f, 0.03f, 0.85f), 2.f);
		BarStyle.FillImage = FSlateRoundedBoxBrush(FLinearColor(0.92f, 0.36f, 0.42f, 1.f), 2.f);
		Progress_SelectedTargetHP->SetWidgetStyle(BarStyle);
		Progress_SelectedTargetHP->SetFillColorAndOpacity(FLinearColor::White);
	}
	auto* TargetHPSize = WidgetTree->ConstructWidget<USizeBox>();
	TargetHPSize->SetHeightOverride(10.f);
	TargetHPSize->SetContent(Progress_SelectedTargetHP);
	TargetVBox->AddChildToVerticalBox(TargetHPSize);
	TargetBorder->SetContent(TargetVBox);
	PlaceCanvasChild(Root, TargetBorder, {-44.f, 78.f}, {476.f, 66.f}, {1.f, 0.f}, {1.f, 0.f});

	// 4. 左下角战况详情按钮
	Btn_DetailOverlay = MakeTransparentButton();
	auto* DetailPill = WidgetTree->ConstructWidget<UBorder>();
	DetailPill->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.03f, 0.035f, 0.06f, 0.78f), 18.f, FLinearColor(1.f, 1.f, 1.f, 0.3f), 1.f));
	DetailPill->SetPadding(FMargin(8.f, 5.f, 14.f, 5.f));
	auto* DetailRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UHorizontalBoxSlot* KeySlot = DetailRow->AddChildToHorizontalBox(MakeKeyBadge(TEXT("C"), 26.f, 26.f))) {
		KeySlot->SetVerticalAlignment(VAlign_Center);
		KeySlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
	}
	if (UTexture2D* DetailTex = ResolveTexture(nullptr, TEXT("BattleHUD_Icons/T_Battle_DetailIcon"))) {
		auto* DetailIcon = WidgetTree->ConstructWidget<UImage>();
		DetailIcon->SetBrushFromTexture(DetailTex, false);
		DetailIcon->SetDesiredSizeOverride(FVector2D(24.f, 24.f));
		if (UHorizontalBoxSlot* IconSlot = DetailRow->AddChildToHorizontalBox(DetailIcon)) {
			IconSlot->SetVerticalAlignment(VAlign_Center);
			IconSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
		}
	}
	auto* DetailLabel = MakeText(FText::FromString(TEXT("战况详情")), 15, ETextJustify::Center);
	if (UHorizontalBoxSlot* LblSlot = DetailRow->AddChildToHorizontalBox(DetailLabel))
		LblSlot->SetVerticalAlignment(VAlign_Center);
	DetailPill->SetContent(DetailRow);
	Btn_DetailOverlay->SetContent(DetailPill);
	PlaceCanvasChild(Root, Btn_DetailOverlay, {32.f, -288.f}, {154.f, 40.f}, {0.f, 1.f}, {0.f, 1.f}, true);

	// 5. 底部 4 张我方状态卡
	AllyCardsBox = WidgetTree->ConstructWidget<UHorizontalBox>();
	PlaceCanvasChild(Root, AllyCardsBox, {104.f, -22.f}, {1220.f, 226.f}, {0.f, 1.f}, {0.f, 1.f}, true);

	// 6. 右下角操作区（5 颗星形 SP + 普攻/战技圆盘 + 终结技极简大圆确认）
	auto* ActionCanvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	PlaceCanvasChild(Root, ActionCanvas, {-48.f, -28.f}, {540.f, 340.f}, {1.f, 1.f}, {1.f, 1.f});

	// 6a. 战技点区（数字 / 5 颗星）
	auto* SPRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Text_SkillPoints = MakeText(FText::FromString(TEXT("3")), 34, ETextJustify::Right);
	if (UHorizontalBoxSlot* NumSlot = SPRow->AddChildToHorizontalBox(Text_SkillPoints)) {
		NumSlot->SetVerticalAlignment(VAlign_Center);
		NumSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
	}
	auto* SlashText = MakeText(FText::FromString(TEXT("/")), 24, ETextJustify::Center);
	SlashText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.5f)));
	if (UHorizontalBoxSlot* SlashSlot = SPRow->AddChildToHorizontalBox(SlashText)) {
		SlashSlot->SetVerticalAlignment(VAlign_Center);
		SlashSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
	}
	Box_SkillPointStars = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UHorizontalBoxSlot* StarsSlot = SPRow->AddChildToHorizontalBox(Box_SkillPointStars))
		StarsSlot->SetVerticalAlignment(VAlign_Center);
	PlaceCanvasChild(ActionCanvas, SPRow, {0.f, 244.f}, {230.f, 44.f}, {0.f, 0.f}, {0.f, 0.f}, true);

	// 6b. 常规普攻/战技容器
	auto* NormalPanel = WidgetTree->ConstructWidget<UCanvasPanel>();
	Panel_NormalActionButtons = NormalPanel;
	PlaceCanvasChild(ActionCanvas, NormalPanel, {0.f, 0.f}, {540.f, 340.f});

	auto BuildSkillButton = [&](UCanvasPanel* Parent, FVector2D CenterPos, float Diameter, const TCHAR* KeyText, float KeyWidth,
		TObjectPtr<UButton>& OutBtn, TObjectPtr<UImage>& OutIcon, TObjectPtr<UImage>& OutRing,
		TObjectPtr<UImage>& OutElem, TObjectPtr<UTextBlock>& OutTag)
	{
		OutBtn = MakeTransparentButton();
		OutBtn->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));

		auto* BtnSize = WidgetTree->ConstructWidget<USizeBox>();
		BtnSize->SetWidthOverride(Diameter);
		BtnSize->SetHeightOverride(Diameter);

		auto* BtnOverlay = WidgetTree->ConstructWidget<UOverlay>();

		OutIcon = WidgetTree->ConstructWidget<UImage>();
		OutIcon->SetDesiredSizeOverride(FVector2D(Diameter - 16.f, Diameter - 16.f));
		if (UOverlaySlot* IconSlot = BtnOverlay->AddChildToOverlay(OutIcon)) {
			IconSlot->SetHorizontalAlignment(HAlign_Fill);
			IconSlot->SetVerticalAlignment(VAlign_Fill);
			IconSlot->SetPadding(FMargin(8.f));
		}

		OutRing = WidgetTree->ConstructWidget<UImage>();
		OutRing->SetDesiredSizeOverride(FVector2D(Diameter + 8.f, Diameter + 8.f));
		if (UOverlaySlot* RingSlot = BtnOverlay->AddChildToOverlay(OutRing)) {
			RingSlot->SetHorizontalAlignment(HAlign_Fill);
			RingSlot->SetVerticalAlignment(VAlign_Fill);
			RingSlot->SetPadding(FMargin(-4.f));
		}

		if (UOverlaySlot* KeySlot = BtnOverlay->AddChildToOverlay(MakeKeyBadge(KeyText, KeyWidth, 30.f))) {
			KeySlot->SetHorizontalAlignment(HAlign_Right);
			KeySlot->SetVerticalAlignment(VAlign_Top);
			KeySlot->SetPadding(FMargin(0.f, 8.f, 8.f, 0.f));
		}

		// 底部胶囊（元素图标 + 技能短标签）
		auto* Pill = WidgetTree->ConstructWidget<UBorder>();
		Pill->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.01f, 0.012f, 0.02f, 0.9f), 13.f, FLinearColor(1.f, 1.f, 1.f, 0.18f), 1.f));
		Pill->SetPadding(FMargin(8.f, 2.f, 10.f, 2.f));
		auto* PillRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		OutElem = WidgetTree->ConstructWidget<UImage>();
		OutElem->SetDesiredSizeOverride(FVector2D(20.f, 20.f));
		if (UHorizontalBoxSlot* ElSlot = PillRow->AddChildToHorizontalBox(OutElem)) {
			ElSlot->SetVerticalAlignment(VAlign_Center);
			ElSlot->SetPadding(FMargin(0.f, 0.f, 4.f, 0.f));
		}
		OutTag = MakeText(FText::GetEmpty(), 15, ETextJustify::Center);
		if (UHorizontalBoxSlot* TagSlot = PillRow->AddChildToHorizontalBox(OutTag))
			TagSlot->SetVerticalAlignment(VAlign_Center);
		Pill->SetContent(PillRow);

		if (UOverlaySlot* PillSlot = BtnOverlay->AddChildToOverlay(Pill)) {
			PillSlot->SetHorizontalAlignment(HAlign_Center);
			PillSlot->SetVerticalAlignment(VAlign_Bottom);
			PillSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
		}

		BtnSize->SetContent(BtnOverlay);
		OutBtn->SetContent(BtnSize);
		if (UButtonSlot* BtnSlot = Cast<UButtonSlot>(OutBtn->GetContentSlot())) {
			BtnSlot->SetPadding(FMargin(0.f));
			BtnSlot->SetHorizontalAlignment(HAlign_Fill);
			BtnSlot->SetVerticalAlignment(VAlign_Fill);
		}
		PlaceCanvasChild(Parent, OutBtn, CenterPos, {Diameter, Diameter}, {0.f, 0.f}, Center);
	};

	BuildSkillButton(NormalPanel, {298.f, 232.f}, 156.f, TEXT("Q"), 30.f,
		Btn_NormalAttack, Img_NormalAttackIcon, Img_NormalAttackRing, Img_NormalElement, Text_NormalTag);
	BuildSkillButton(NormalPanel, {454.f, 114.f}, 156.f, TEXT("E"), 30.f,
		Btn_CombatSkill, Img_CombatSkillIcon, Img_CombatSkillRing, Img_CombatElement, Text_CombatTag);

	// 6c. 终结技二次确认容器（极简大圆 + 旁侧小 × 取消按钮）
	auto* UltPanel = WidgetTree->ConstructWidget<UCanvasPanel>();
	Panel_UltimateConfirm = UltPanel;
	PlaceCanvasChild(ActionCanvas, UltPanel, {0.f, 0.f}, {540.f, 340.f});

	TObjectPtr<UImage> UltRing = nullptr;
	BuildSkillButton(UltPanel, {408.f, 184.f}, 200.f, TEXT("Space"), 60.f,
		Btn_ConfirmUltimate, Img_UltimateConfirmIcon, UltRing, Img_UltimateConfirmElement, Text_UltimateConfirmTag);
	if (UltRing != nullptr) {
		if (UTexture2D* RingTex = ResolveTexture(SelectedSkillFrameTexture, TEXT("BattleHUD_Icons/T_Battle_SkillFrame_Selected")))
			UltRing->SetBrushFromTexture(RingTex, false);
		UltRing->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	Btn_CancelUltimate = MakeTransparentButton();
	auto* CancelCircle = WidgetTree->ConstructWidget<UBorder>();
	CancelCircle->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.05f, 0.055f, 0.08f, 0.9f), 22.f, FLinearColor(1.f, 1.f, 1.f, 0.45f), 1.5f));
	CancelCircle->SetHorizontalAlignment(HAlign_Center);
	CancelCircle->SetVerticalAlignment(VAlign_Center);
	CancelCircle->SetContent(MakeText(FText::FromString(TEXT("×")), 22, ETextJustify::Center));
	Btn_CancelUltimate->SetContent(CancelCircle);
	PlaceCanvasChild(UltPanel, Btn_CancelUltimate, {282.f, 236.f}, {44.f, 44.f}, {0.f, 0.f}, Center);

	Text_UltimateConfirmTitle = MakeText(FText::GetEmpty(), 16, ETextJustify::Right);
	PlaceCanvasChild(UltPanel, Text_UltimateConfirmTitle, {20.f, 20.f}, {480.f, 26.f});
	Text_UltimateConfirmDesc = MakeText(FText::GetEmpty(), 14, ETextJustify::Right);
	Text_UltimateConfirmDesc->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.92f, 0.72f, 0.9f)));
	PlaceCanvasChild(UltPanel, Text_UltimateConfirmDesc, {20.f, 48.f}, {480.f, 24.f});

	// 6d. 操作提示文本
	Txt_ActionHint = MakeText(FText::GetEmpty(), 14, ETextJustify::Right);
	Txt_ActionHint->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.94f, 0.76f, 0.95f)));
	PlaceCanvasChild(Root, Txt_ActionHint, {-48.f, -6.f}, {520.f, 24.f}, {1.f, 1.f}, {1.f, 1.f});

	// 7. 中央胜负横幅与返回箱庭按钮
	Text_BattleResult = MakeText(FText::GetEmpty(), 46, ETextJustify::Center);
	Text_BattleResult->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.88f, 0.48f, 1.f)));
	PlaceCanvasChild(Root, Text_BattleResult, {0.f, -40.f}, {600.f, 70.f}, {0.5f, 0.5f}, Center);

	Btn_ReturnToExplore = MakeTransparentButton();
	auto* ReturnPill = WidgetTree->ConstructWidget<UBorder>();
	ReturnPill->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.06f, 0.07f, 0.11f, 0.92f), 10.f, Gold, 1.5f));
	ReturnPill->SetPadding(FMargin(28.f, 10.f));
	ReturnPill->SetHorizontalAlignment(HAlign_Center);
	ReturnPill->SetVerticalAlignment(VAlign_Center);
	ReturnPill->SetContent(MakeText(FText::FromString(TEXT("返回箱庭")), 20, ETextJustify::Center));
	Btn_ReturnToExplore->SetContent(ReturnPill);
	PlaceCanvasChild(Root, Btn_ReturnToExplore, {0.f, 46.f}, {200.f, 52.f}, {0.5f, 0.5f}, Center, true);

	// 8. 全屏战斗暂停遮罩面板（默认 Collapsed，点击暂停或按 Esc 呼出）
	auto* PauseBackdrop = WidgetTree->ConstructWidget<UBorder>();
	PauseBackdrop->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.015f, 0.018f, 0.03f, 0.76f), 0.f));
	PauseBackdrop->SetHorizontalAlignment(HAlign_Center);
	PauseBackdrop->SetVerticalAlignment(VAlign_Center);
	Panel_PauseOverlay = PauseBackdrop;

	auto* PauseCard = WidgetTree->ConstructWidget<UBorder>();
	PauseCard->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.045f, 0.052f, 0.082f, 0.96f), 14.f, Gold, 1.6f));
	PauseCard->SetPadding(FMargin(44.f, 34.f));

	auto* PauseVBox = WidgetTree->ConstructWidget<UVerticalBox>();
	auto* PauseTitle = MakeText(FText::FromString(TEXT("战斗已暂停")), 28, ETextJustify::Center);
	PauseTitle->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.93f, 0.72f, 1.f)));
	if (UVerticalBoxSlot* TitleSlot = PauseVBox->AddChildToVerticalBox(PauseTitle)) {
		TitleSlot->SetHorizontalAlignment(HAlign_Center);
		TitleSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
	}

	Text_PauseStatus = MakeText(FText::FromString(TEXT("1x 原速  |  手动战斗")), 15, ETextJustify::Center);
	Text_PauseStatus->SetColorAndOpacity(FSlateColor(FLinearColor(0.84f, 0.87f, 0.94f, 0.88f)));
	if (UVerticalBoxSlot* StatusSlot = PauseVBox->AddChildToVerticalBox(Text_PauseStatus)) {
		StatusSlot->SetHorizontalAlignment(HAlign_Center);
		StatusSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 26.f));
	}

	auto MakePauseButton = [&](const TCHAR* Label, const FLinearColor& BorderColor, const FLinearColor& FillColor, TObjectPtr<UButton>& OutBtn) {
		OutBtn = MakeTransparentButton();
		auto* Pill = WidgetTree->ConstructWidget<UBorder>();
		Pill->SetBrush(FSlateRoundedBoxBrush(FillColor, 10.f, BorderColor, 1.5f));
		Pill->SetPadding(FMargin(36.f, 12.f));
		Pill->SetHorizontalAlignment(HAlign_Center);
		Pill->SetVerticalAlignment(VAlign_Center);
		Pill->SetContent(MakeText(FText::FromString(Label), 18, ETextJustify::Center));
		auto* SizeBox = WidgetTree->ConstructWidget<USizeBox>();
		SizeBox->SetWidthOverride(280.f);
		SizeBox->SetContent(Pill);
		OutBtn->SetContent(SizeBox);
		if (UVerticalBoxSlot* BtnSlot = PauseVBox->AddChildToVerticalBox(OutBtn)) {
			BtnSlot->SetHorizontalAlignment(HAlign_Center);
			BtnSlot->SetPadding(FMargin(0.f, 6.f));
		}
	};

	MakePauseButton(TEXT("继续战斗 (Esc)"), Gold, FLinearColor(0.10f, 0.11f, 0.17f, 0.95f), Btn_ResumeBattle);
	MakePauseButton(TEXT("撤退并返回箱庭"), FLinearColor(0.85f, 0.36f, 0.38f, 0.80f), FLinearColor(0.12f, 0.05f, 0.06f, 0.92f), Btn_RetreatBattle);

	PauseCard->SetContent(PauseVBox);
	PauseBackdrop->SetContent(PauseCard);
	if (UCanvasPanelSlot* PauseSlot = Root->AddChildToCanvas(PauseBackdrop)) {
		PauseSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		PauseSlot->SetOffsets(FMargin(0.f));
		PauseSlot->SetZOrder(50);
	}
	PauseBackdrop->SetVisibility(ESlateVisibility::Collapsed);
}

void UBattleHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();

	//绑定右下角技能按钮
	if (Btn_NormalAttack != nullptr)
		Btn_NormalAttack->OnClicked.AddUniqueDynamic(this, &UBattleHUDWidget::HandleNormalAttackClicked);
	if (Btn_CombatSkill != nullptr)
		Btn_CombatSkill->OnClicked.AddUniqueDynamic(this, &UBattleHUDWidget::HandleCombatSkillClicked);

	if (Btn_DetailOverlay != nullptr)
		Btn_DetailOverlay->OnClicked.AddUniqueDynamic(this, &UBattleHUDWidget::HandleDetailOverlayButtonClicked);
	if (Btn_ConfirmUltimate != nullptr)
		Btn_ConfirmUltimate->OnClicked.AddUniqueDynamic(this, &UBattleHUDWidget::HandleConfirmUltimateClicked);
	if (Btn_CancelUltimate != nullptr)
		Btn_CancelUltimate->OnClicked.AddUniqueDynamic(this, &UBattleHUDWidget::HandleCancelUltimateClicked);

	if (Panel_NormalActionButtons != nullptr)
		Panel_NormalActionButtons->SetVisibility(ESlateVisibility::Visible);
	if (Panel_UltimateConfirm != nullptr)
		Panel_UltimateConfirm->SetVisibility(ESlateVisibility::Collapsed);

	if (Btn_ReturnToExplore != nullptr) {
		Btn_ReturnToExplore->OnClicked.AddUniqueDynamic(this, &UBattleHUDWidget::HandleReturnToExploreClicked);
		Btn_ReturnToExplore->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (Btn_SpeedToggle != nullptr)
		Btn_SpeedToggle->OnClicked.AddUniqueDynamic(this, &UBattleHUDWidget::HandleSpeedToggleClicked);
	if (Btn_AutoBattleToggle != nullptr)
		Btn_AutoBattleToggle->OnClicked.AddUniqueDynamic(this, &UBattleHUDWidget::HandleAutoBattleToggleClicked);
	if (Btn_PauseBattle != nullptr)
		Btn_PauseBattle->OnClicked.AddUniqueDynamic(this, &UBattleHUDWidget::HandlePauseButtonClicked);
	if (Btn_ResumeBattle != nullptr)
		Btn_ResumeBattle->OnClicked.AddUniqueDynamic(this, &UBattleHUDWidget::HandleResumeBattleClicked);
	if (Btn_RetreatBattle != nullptr)
		Btn_RetreatBattle->OnClicked.AddUniqueDynamic(this, &UBattleHUDWidget::HandleRetreatBattleClicked);
	SetPauseOverlayVisible(false);

	//获取 BattleManager 并初始化
	AGameplayPlayerController* PC = Cast<AGameplayPlayerController>(GetOwningPlayer());
	if (IsValid(PC) && IsValid(PC->GetBattleManager()))
		InitializeWithBattleManager(PC->GetBattleManager());
}

void UBattleHUDWidget::NativeDestruct()
{
	if (Btn_NormalAttack != nullptr)
	    Btn_NormalAttack->OnClicked.RemoveDynamic(this, &UBattleHUDWidget::HandleNormalAttackClicked);
	if (Btn_CombatSkill != nullptr)
		Btn_CombatSkill->OnClicked.RemoveDynamic(this, &UBattleHUDWidget::HandleCombatSkillClicked);

	if (Btn_DetailOverlay != nullptr)
		Btn_DetailOverlay->OnClicked.RemoveDynamic(this, &UBattleHUDWidget::HandleDetailOverlayButtonClicked);
	if (Btn_ConfirmUltimate != nullptr)
		Btn_ConfirmUltimate->OnClicked.RemoveDynamic(this, &UBattleHUDWidget::HandleConfirmUltimateClicked);
	if (Btn_CancelUltimate != nullptr)
		Btn_CancelUltimate->OnClicked.RemoveDynamic(this, &UBattleHUDWidget::HandleCancelUltimateClicked);

	if (Btn_ReturnToExplore != nullptr)
		Btn_ReturnToExplore->OnClicked.RemoveDynamic(this, &UBattleHUDWidget::HandleReturnToExploreClicked);

	if (Btn_SpeedToggle != nullptr)
		Btn_SpeedToggle->OnClicked.RemoveDynamic(this, &UBattleHUDWidget::HandleSpeedToggleClicked);
	if (Btn_AutoBattleToggle != nullptr)
		Btn_AutoBattleToggle->OnClicked.RemoveDynamic(this, &UBattleHUDWidget::HandleAutoBattleToggleClicked);
	if (Btn_PauseBattle != nullptr)
		Btn_PauseBattle->OnClicked.RemoveDynamic(this, &UBattleHUDWidget::HandlePauseButtonClicked);
	if (Btn_ResumeBattle != nullptr)
		Btn_ResumeBattle->OnClicked.RemoveDynamic(this, &UBattleHUDWidget::HandleResumeBattleClicked);
	if (Btn_RetreatBattle != nullptr)
		Btn_RetreatBattle->OnClicked.RemoveDynamic(this, &UBattleHUDWidget::HandleRetreatBattleClicked);

	HideUltimateConfirmPanel();

	if (IsValid(DetailOverlayInstance)) {
		CloseDetailOverlay();
		DetailOverlayInstance->OnOverlayClosed.RemoveDynamic(this, &UBattleHUDWidget::HandleDetailOverlayClosed);
		DetailOverlayInstance->OnInspectedUnitChanged.RemoveDynamic(this, &UBattleHUDWidget::HandleDetailOverlayInspectedUnitChanged);
		DetailOverlayInstance->RemoveFromParent();
		DetailOverlayInstance = nullptr;
	}

	for (auto& Card : AllyCardWidgets) {
		if (IsValid(Card))
			Card->OnAllyCardUltimateClicked.RemoveDynamic(this, &UBattleHUDWidget::HandleAllyUltimateClicked);
	}
	AllyCardWidgets.Reset();
	UnbindBattleManager();

	Super::NativeDestruct();
}

//初始化并绑定战斗管理器
void UBattleHUDWidget::InitializeWithBattleManager(ABattleManager* InBattleManager)
{
	UnbindBattleManager();
	BattleManager = InBattleManager;
	if (!IsValid(BattleManager))
		return;

	BattleManager->OnBattlePhaseChanged.AddUniqueDynamic(this, &UBattleHUDWidget::HandleBattlePhaseChanged);
	BattleManager->OnTurnStarted.AddUniqueDynamic(this, &UBattleHUDWidget::HandleTurnStarted);
	BattleManager->OnActionOrderUpdated.AddUniqueDynamic(this, &UBattleHUDWidget::HandleActionOrderUpdated);
	BattleManager->OnSkillPointsChanged.AddUniqueDynamic(this, &UBattleHUDWidget::HandleSkillPointsChanged);
	BattleManager->OnSelectedTargetChanged.AddUniqueDynamic(this, &UBattleHUDWidget::HandleSelectedTargetChanged);
	BattleManager->OnSkillExecuted.AddUniqueDynamic(this, &UBattleHUDWidget::HandleSkillExecuted);
	BattleManager->OnUltimateQueueChanged.AddUniqueDynamic(this, &UBattleHUDWidget::HandleUltimateQueueChanged);
	BattleManager->OnUltimateConfirmStarted.AddUniqueDynamic(this, &UBattleHUDWidget::HandleUltimateConfirmStarted);
	BattleManager->OnBattleEnded.AddUniqueDynamic(this, &UBattleHUDWidget::HandleBattleEnded);
	BattleManager->OnActionSelectionChanged.AddUniqueDynamic(this, &UBattleHUDWidget::HandleActionSelectionChanged);
	BattleManager->OnBattleAssistStateChanged.AddUniqueDynamic(this, &UBattleHUDWidget::HandleBattleAssistStateChanged);

	RefreshAllUI();
}

//解绑所有的 BattleManager 委托与按钮委托
void UBattleHUDWidget::UnbindBattleManager()
{
	if (IsValid(BattleManager)) {
		BattleManager->OnBattlePhaseChanged.RemoveDynamic(this, &UBattleHUDWidget::HandleBattlePhaseChanged);
		BattleManager->OnTurnStarted.RemoveDynamic(this, &UBattleHUDWidget::HandleTurnStarted);
		BattleManager->OnActionOrderUpdated.RemoveDynamic(this, &UBattleHUDWidget::HandleActionOrderUpdated);
		BattleManager->OnSkillPointsChanged.RemoveDynamic(this, &UBattleHUDWidget::HandleSkillPointsChanged);
		BattleManager->OnSelectedTargetChanged.RemoveDynamic(this, &UBattleHUDWidget::HandleSelectedTargetChanged);
		BattleManager->OnSkillExecuted.RemoveDynamic(this, &UBattleHUDWidget::HandleSkillExecuted);
		BattleManager->OnUltimateQueueChanged.RemoveDynamic(this, &UBattleHUDWidget::HandleUltimateQueueChanged);
		BattleManager->OnUltimateConfirmStarted.RemoveDynamic(this, &UBattleHUDWidget::HandleUltimateConfirmStarted);
		BattleManager->OnBattleEnded.RemoveDynamic(this, &UBattleHUDWidget::HandleBattleEnded);
		BattleManager->OnActionSelectionChanged.RemoveDynamic(this, &UBattleHUDWidget::HandleActionSelectionChanged);
		BattleManager->OnBattleAssistStateChanged.RemoveDynamic(this, &UBattleHUDWidget::HandleBattleAssistStateChanged);

		BattleManager = nullptr;

		//仅隐藏面板，不可触发战斗状态取消
		HideUltimateConfirmPanel();
		CloseDetailOverlay();
		RefreshDetailOverlayButton();

	}
}

//刷新整个战斗界面
void UBattleHUDWidget::RefreshAllUI()
{
	RebuildAllyStatusCards();
	RefreshTurnOrder();
	RefreshSkillPoints();
	RefreshSelectedTarget();
	RefreshActionControls();
	RefreshBattleResultBanner();

	RefreshUltimateConfirmPanel();
	RefreshTopRightToolbar();
}

//重建底部4张我方状态卡
void UBattleHUDWidget::RebuildAllyStatusCards()
{
	if (!IsValid(BattleManager) || AllyCardsBox == nullptr || AllyStatusCardClass == nullptr)
		return;

	for (auto& Card : AllyCardWidgets) {
		if (IsValid(Card))
			Card->OnAllyCardUltimateClicked.RemoveDynamic(this, &UBattleHUDWidget::HandleAllyUltimateClicked);
	}
	AllyCardWidgets.Reset();
	AllyCardsBox->ClearChildren();

	int32 AllyShortcut = 0;
	for (auto& BattleSlot : BattleManager->BattleSlots) {
		if (BattleSlot.Team == EBattleTeam::Ally) {
			++AllyShortcut;
			UAllyStatusCardWidget* Card = CreateWidget<UAllyStatusCardWidget>(GetOwningPlayer(), AllyStatusCardClass);
			if (IsValid(Card)) {
				Card->SetShortcutNumber(AllyShortcut);
				Card->BindUnit(BattleSlot.Unit);
				Card->OnAllyCardUltimateClicked.AddUniqueDynamic(this, &UBattleHUDWidget::HandleAllyUltimateClicked);
				AllyCardWidgets.Add(Card);
				if (UHorizontalBoxSlot* CardSlot = AllyCardsBox->AddChildToHorizontalBox(Card))
					CardSlot->SetPadding(FMargin(0.f, 0.f, 22.f, 0.f));
			}
		}
	}
}

//刷新左上角行动条
void UBattleHUDWidget::RefreshTurnOrder()
{
	if (!IsValid(BattleManager) || TurnOrderListBox == nullptr || TurnOrderItemClass == nullptr)
		return;

	TurnOrderListBox->ClearChildren();
	if (BattleManager->IsBattleEnded()) {
		DisplayedUltimate.Reset();
		return;
	}

	UHorizontalBox* QueueStrip = nullptr;
	for (const int32 QueuedSlotIndex : BattleManager->GetQueuedUltimateSlots()) {
		if (!BattleManager->BattleSlots.IsValidIndex(QueuedSlotIndex))
			continue;
		ABattleUnit* Unit = BattleManager->BattleSlots[QueuedSlotIndex].Unit;
		if (!IsValid(Unit) || !Unit->CanCastUltimate())
			continue;
		if (!QueueStrip)
			QueueStrip = NewObject<UHorizontalBox>(this);

		USizeBox* BadgeSize = NewObject<USizeBox>(this);
		BadgeSize->SetWidthOverride(50.f);
		BadgeSize->SetHeightOverride(50.f);
		UBorder* Background = NewObject<UBorder>(this);
		Background->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.05f, 0.055f, 0.095f, 0.94f), 6.f, FLinearColor(0.95f, 0.78f, 0.35f, 0.95f), 1.8f));
		Background->SetPadding(FMargin(2.f));
		Background->SetClipping(EWidgetClipping::ClipToBounds);
		BadgeSize->SetContent(Background);

		UTexture2D* QueuedPortrait = (IsValid(Unit->UnitData) && IsValid(Unit->UnitData->Portrait))
			? Unit->UnitData->Portrait.Get()
			: nullptr;
		if (QueuedPortrait == nullptr && IsValid(Unit->UnitData)) {
			const FBattleUnitArtInfo& Art = GetBattleUnitArtInfo(Unit->UnitData.Get());
			if (*Art.Suffix != TEXT('\0'))
				QueuedPortrait = ResolveTexture(nullptr, FString::Printf(TEXT("Character_Portraits/T_Portrait_%s"), Art.Suffix));
		}

		if (IsValid(QueuedPortrait)) {
			UImage* PortraitImage = NewObject<UImage>(this);
			PortraitImage->SetBrushFromTexture(QueuedPortrait, false);
			PortraitImage->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
			PortraitImage->SetRenderScale(FVector2D(1.22f, 1.22f));
			PortraitImage->SetRenderTranslation(FVector2D(0.f, -5.f));
			Background->SetContent(PortraitImage);
		}
		else {
			// 缺少头像时用快捷键编号占位，按 4、2 预约时依次显示 4、2。
			int32 AllyNumber = 0;
			for (int32 Index = 0; Index <= QueuedSlotIndex; ++Index) {
				if (BattleManager->BattleSlots[Index].Team == EBattleTeam::Ally)
					++AllyNumber;
			}
			UTextBlock* Number = NewObject<UTextBlock>(this);
			Number->SetText(FText::AsNumber(AllyNumber));
			FSlateFontInfo Font = Number->GetFont();
			Font.Size = 16;
			Number->SetFont(Font);
			Number->SetColorAndOpacity(FSlateColor(FLinearColor::White));
			Background->SetHorizontalAlignment(HAlign_Center);
			Background->SetVerticalAlignment(VAlign_Center);
			Background->SetContent(Number);
		}
		if (UHorizontalBoxSlot* BadgeSlot = QueueStrip->AddChildToHorizontalBox(BadgeSize))
			BadgeSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
	}

	const auto AddRow = [this, QueueStrip](auto Setup)
	{
		if (TurnOrderListBox->GetChildrenCount() >= MaxTurnPreviewCount)
			return;
		UTurnOrderItemWidget* Item = CreateWidget<UTurnOrderItemWidget>(GetOwningPlayer(), TurnOrderItemClass);
		if (IsValid(Item)) {
			Setup(Item);
			if (!QueueStrip || TurnOrderListBox->GetChildrenCount() != 0) {
				if (UVerticalBoxSlot* RowSlot = TurnOrderListBox->AddChildToVerticalBox(Item))
					RowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
				return;
			}

			// 右侧预约浮在首行外，普通行的布局宽度不随预约人数变化。
			UOverlay* Head = NewObject<UOverlay>(this);
			if (UOverlaySlot* MainLayer = Head->AddChildToOverlay(Item)) {
				MainLayer->SetHorizontalAlignment(HAlign_Fill);
				MainLayer->SetVerticalAlignment(VAlign_Fill);
			}
			UCanvasPanel* Side = NewObject<UCanvasPanel>(this);
			Side->SetVisibility(ESlateVisibility::HitTestInvisible);
			USizeBox* SideBounds = NewObject<USizeBox>(this);
			SideBounds->SetWidthOverride(0.f);
			SideBounds->SetHeightOverride(0.f);
			SideBounds->SetContent(Side);
			if (UOverlaySlot* Layer = Head->AddChildToOverlay(SideBounds)) {
				Layer->SetHorizontalAlignment(HAlign_Fill);
				Layer->SetVerticalAlignment(VAlign_Fill);
			}
			if (UCanvasPanelSlot* StripSlot = Side->AddChildToCanvas(QueueStrip)) {
				StripSlot->SetAnchors(FAnchors(1.f, 0.5f));
				StripSlot->SetAlignment(FVector2D(0.f, 0.5f));
				StripSlot->SetOffsets(FMargin(8.f, 0.f, 0.f, 0.f));
				StripSlot->SetAutoSize(true);
			}
			if (UVerticalBoxSlot* HeadSlot = TurnOrderListBox->AddChildToVerticalBox(Head))
				HeadSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
		}
	};

	const bool bConfirming = BattleManager->IsWaitingUltimateConfirm();
	ABattleUnit* Ultimate = BattleManager->CurrentUltimateUnit;
	const bool bHasUltimate = (bConfirming || BattleManager->bIsExecutingUltimate)
		&& IsValid(Ultimate) && Ultimate->bIsAlive;
	const auto Preview = BattleManager->GetActionOrderPreview(MaxTurnPreviewCount);
	int32 FirstNormal = 0;
	if (bHasUltimate) {
		if (DisplayedUltimate.Get() != Ultimate) {
			UltimateSlideStart = FPlatformTime::Seconds();
			DisplayedUltimate = Ultimate;
		}
		AddRow([&](UTurnOrderItemWidget* Item) {
			Item->SetupUltimateRow(Ultimate, FText::FromString(bConfirming ? TEXT("待确认") : TEXT("终结技")), UltimateSlideStart);
		});
	}
	else if (!Preview.IsEmpty() && Preview[0].bIsCurrent) {
		// 普通动作尚未播完时，预约只能排在当前动作之后。
		AddRow([&](UTurnOrderItemWidget* Item) { Item->SetupFromPreviewEntry(Preview[0]); });
		FirstNormal = 1;
	}

	if (!bHasUltimate)
		DisplayedUltimate.Reset();

	// 确认阶段预览将原回合列为 AV 0，释放阶段则标记为当前行动。
	// 只处理原回合这一行，保留同一角色未来的普通行动。
	bool bFoundSuspended = false;
	for (int32 Index = FirstNormal; Index < Preview.Num(); ++Index) {
		FTurnPreviewEntry Entry = Preview[Index];
		if (bHasUltimate && !bFoundSuspended && Entry.Unit == BattleManager->CurrentActiveUnit) {
			bFoundSuspended = true;
			if (BattleManager->IsSuspendedTurnEnding())
				continue;
			Entry.bIsCurrent = false;
		}
		AddRow([&](UTurnOrderItemWidget* Item) { Item->SetupFromPreviewEntry(Entry); });
	}
}


//刷新右下角战技点（兼容纯文本与星铁 5 颗星星亮灭 + 预瞄增减预览）
void UBattleHUDWidget::RefreshSkillPoints()
{
	if (!IsValid(BattleManager))
		return;

	const int32 CurrentSP = FMath::Clamp(BattleManager->CurrentSkillPoints, 0, BattleManager->MaxSkillPoints);
	const int32 MaxSP = FMath::Max(1, BattleManager->MaxSkillPoints);

	const bool bHasStarBar = (Box_SkillPointStars != nullptr && SPTexture_Full != nullptr && SPTexture_Empty != nullptr);
	if (Text_SkillPoints != nullptr) {
		if (bHasStarBar) {
			Text_SkillPoints->SetText(FText::AsNumber(CurrentSP));
		}
		else {
			Text_SkillPoints->SetText(FText::FromString(FString::Printf(TEXT("战技点 SP: %d / %d"), CurrentSP, MaxSP)));
		}
	}

	if (bHasStarBar) {
		Box_SkillPointStars->ClearChildren();
		const bool bShowPreview = BattleManager->IsPlayerTurn() && !IsUltimateConfirmOpen();
		const EBattleActionSelection Selection = BattleManager->CurrentActionSelection;

		for (int32 Index = 0; Index < MaxSP; ++Index) {
			UTexture2D* StarTex = (Index < CurrentSP) ? SPTexture_Full.Get() : SPTexture_Empty.Get();
			if (bShowPreview) {
				if (Selection == EBattleActionSelection::Normal && CurrentSP < MaxSP && Index == CurrentSP && SPTexture_GainPreview != nullptr)
					StarTex = SPTexture_GainPreview.Get();
				else if (Selection == EBattleActionSelection::CombatSkill && CurrentSP > 0 && Index == CurrentSP - 1 && SPTexture_CostPreview != nullptr)
					StarTex = SPTexture_CostPreview.Get();
			}

			UImage* StarImg = NewObject<UImage>(this);
			StarImg->SetBrushFromTexture(StarTex, false);
			StarImg->SetDesiredSizeOverride(FVector2D(34.0f, 34.0f));
			if (UHorizontalBoxSlot* StarSlot = Box_SkillPointStars->AddChildToHorizontalBox(StarImg))
				StarSlot->SetPadding(FMargin(2.0f, 0.0f));
		}
	}
}

//刷新右上角当前选中目标名与目标血条
void UBattleHUDWidget::RefreshSelectedTarget()
{
	if (!IsValid(BattleManager) || Text_SelectedTargetName == nullptr)
		return;

	ABattleUnit* Target = BattleManager->SelectedTarget;
	if (IsValid(Target) && Target->bIsAlive) {
		Text_SelectedTargetName->SetText(FText::FromString(FString::Printf(
			TEXT("当前目标: %s"), *Target->GetUnitName().ToString())));

		if (Progress_SelectedTargetHP != nullptr) {
			Progress_SelectedTargetHP->SetVisibility(ESlateVisibility::Visible);
			const float HPPercent = (Target->MaxHP > 0.0f) ? FMath::Clamp(Target->CurrentHP / Target->MaxHP, 0.0f, 1.0f) : 0.0f;
			Progress_SelectedTargetHP->SetPercent(HPPercent);
		}
		if (Text_SelectedTargetHP != nullptr) {
			Text_SelectedTargetHP->SetVisibility(ESlateVisibility::Visible);
			Text_SelectedTargetHP->SetText(FText::FromString(FString::Printf(TEXT("HP: %d/%d"), FMath::CeilToInt(Target->CurrentHP),
				FMath::CeilToInt(Target->MaxHP))));
		}
	}
	else {
		Text_SelectedTargetName->SetText(FText::FromString(TEXT("当前目标:无")));
		if (Progress_SelectedTargetHP != nullptr)
			Progress_SelectedTargetHP->SetVisibility(ESlateVisibility::Collapsed);
		if (Text_SelectedTargetHP != nullptr)
			Text_SelectedTargetHP->SetVisibility(ESlateVisibility::Collapsed);
	}

}

// 刷新右下角普攻/战技按钮的可用状态，以及顶部当前回合提示文字与 4 张卡的高亮/排队态
void UBattleHUDWidget::RefreshActionControls()
{
	if (!IsValid(BattleManager))
		return;

	const bool bIsPlayerTurnNow = BattleManager->IsPlayerTurn();
	// 动作播放期间(ExecutingAction)仍保留当前我方角色的技能图标与标签，避免普攻/战技图标凭空消失只剩 Q/E 键标
	ABattleUnit* DisplayUnit = nullptr;
	if (IsValid(BattleManager->CurrentActiveUnit) && BattleManager->CurrentActiveUnit->Team == EBattleTeam::Ally) {
		DisplayUnit = BattleManager->CurrentActiveUnit.Get();
	}
	else if (bIsPlayerTurnNow) {
		DisplayUnit = BattleManager->CurrentActiveUnit.Get();
	}

	const USkillDataAsset* NormalSkill = IsValid(DisplayUnit) ? DisplayUnit->GetNormalAttackSkill() : nullptr;
	const USkillDataAsset* CombatSkill = IsValid(DisplayUnit) ? DisplayUnit->GetCombatSkill() : nullptr;
	const FBattleUnitArtInfo& ArtInfo = GetBattleUnitArtInfo(IsValid(DisplayUnit) ? DisplayUnit->UnitData.Get() : nullptr);

	UTexture2D* ActiveElementIcon = (IsValid(DisplayUnit) && DisplayUnit->UnitData != nullptr) ? DisplayUnit->UnitData->ElementIcon.Get() : nullptr;
	if (ActiveElementIcon == nullptr && *ArtInfo.ElementIconName != TEXT('\0'))
		ActiveElementIcon = ResolveTexture(nullptr, FString::Printf(TEXT("Element_Icons/T_Element_%s"), ArtInfo.ElementIconName));

	UTexture2D* NormalIconTex = NormalSkill != nullptr ? NormalSkill->SkillIcon.Get() : nullptr;
	if (NormalIconTex == nullptr && *ArtInfo.Suffix != TEXT('\0'))
		NormalIconTex = ResolveTexture(nullptr, FString::Printf(TEXT("BattleHUD_Icons/T_Battle_Normal_%s"), ArtInfo.Suffix));

	UTexture2D* CombatIconTex = CombatSkill != nullptr ? CombatSkill->SkillIcon.Get() : nullptr;
	if (CombatIconTex == nullptr && *ArtInfo.Suffix != TEXT('\0'))
		CombatIconTex = ResolveTexture(nullptr, FString::Printf(TEXT("BattleHUD_Icons/T_Battle_Skill_%s"), ArtInfo.Suffix));

	const bool bAutoBattleOn = BattleManager->IsAutoBattleEnabled();
	const bool bManualActionAllowed = bIsPlayerTurnNow && !bAutoBattleOn;

	if (Btn_NormalAttack != nullptr) {
		Btn_NormalAttack->SetIsEnabled(bManualActionAllowed && NormalSkill != nullptr);
		Btn_NormalAttack->SetRenderOpacity((bManualActionAllowed && NormalSkill != nullptr) ? 1.0f : (bAutoBattleOn ? 0.38f : 0.55f));
	}
	if (Btn_CombatSkill != nullptr) {
		const bool bCanUseCombat = bManualActionAllowed && BattleManager->CanAffordSkill(CombatSkill);
		Btn_CombatSkill->SetIsEnabled(bCanUseCombat);
		Btn_CombatSkill->SetRenderOpacity(bCanUseCombat ? 1.0f : (bAutoBattleOn ? 0.38f : 0.55f));
	}

	// 非我方回合（如敌方行动中）时隐藏普通操作区，我方回合及我方动作播放中保持可见（播放中半透明不可点）
	if (Panel_NormalActionButtons != nullptr && !IsUltimateConfirmOpen()) {
		Panel_NormalActionButtons->SetVisibility(IsValid(DisplayUnit) ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	//星铁化圆形技能图标、底部元素/标签胶囊、预瞄选中放大与金环高亮
	const bool bNormalSelected = bIsPlayerTurnNow && !IsUltimateConfirmOpen() && BattleManager->CurrentActionSelection == EBattleActionSelection::Normal;
	const bool bCombatSelected = bIsPlayerTurnNow && !IsUltimateConfirmOpen() && BattleManager->CurrentActionSelection == EBattleActionSelection::CombatSkill;

	if (IsValid(DisplayUnit)) {
		ApplyOptionalImageTexture(Img_NormalAttackIcon, NormalIconTex);
		ApplyOptionalImageTexture(Img_CombatSkillIcon, CombatIconTex);
		ApplyOptionalImageTexture(Img_NormalElement, ActiveElementIcon);
		ApplyOptionalImageTexture(Img_CombatElement, ActiveElementIcon);

		if (Text_NormalTag != nullptr)
			Text_NormalTag->SetText(ResolveSkillShortTag(NormalSkill, ArtInfo.NormalTag));
		if (Text_CombatTag != nullptr)
			Text_CombatTag->SetText(ResolveSkillShortTag(CombatSkill, ArtInfo.CombatTag));
	}

	if (Img_NormalAttackRing != nullptr) {
		if (SelectedSkillFrameTexture != nullptr)
			Img_NormalAttackRing->SetBrushFromTexture(SelectedSkillFrameTexture, false);
		Img_NormalAttackRing->SetVisibility(bNormalSelected ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (Img_CombatSkillRing != nullptr) {
		if (SelectedSkillFrameTexture != nullptr)
			Img_CombatSkillRing->SetBrushFromTexture(SelectedSkillFrameTexture, false);
		Img_CombatSkillRing->SetVisibility(bCombatSelected ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (Btn_NormalAttack != nullptr && Img_NormalAttackIcon != nullptr)
		Btn_NormalAttack->SetRenderScale(bNormalSelected ? FVector2D(1.16f, 1.16f) : FVector2D(1.0f, 1.0f));
	if (Btn_CombatSkill != nullptr && Img_CombatSkillIcon != nullptr)
		Btn_CombatSkill->SetRenderScale(bCombatSelected ? FVector2D(1.16f, 1.16f) : FVector2D(1.0f, 1.0f));

	//刷新可选操作提示文本（自动战斗托管提示 / 战技准备中 / 已缓存确认 / 准备就绪）
	if (Txt_ActionHint != nullptr) {
		if (bAutoBattleOn && !BattleManager->IsBattleEnded()) {
			Txt_ActionHint->SetVisibility(ESlateVisibility::Visible);
			Txt_ActionHint->SetText(FText::FromString(TEXT("自动战斗托管中 · 点击右上角或按 V 随时手动接管")));
		}
		else if (!bIsPlayerTurnNow || IsUltimateConfirmOpen() || BattleManager->CurrentActionSelection != EBattleActionSelection::CombatSkill) {
			Txt_ActionHint->SetVisibility(ESlateVisibility::Collapsed);
		}
		else {
			Txt_ActionHint->SetVisibility(ESlateVisibility::Visible);
			switch (BattleManager->CombatSkillPrepareState)
			{
			case ECombatSkillPrepareState::Preparing:
				Txt_ActionHint->SetText(FText::FromString(TEXT("战技准备中：再按 E 提前确认 / Q 撤销")));
				break;
			case ECombatSkillPrepareState::Buffered:
				Txt_ActionHint->SetText(FText::FromString(TEXT("已确认战技：准备结束自动释放 / Q 撤销")));
				break;
			case ECombatSkillPrepareState::Ready:
				Txt_ActionHint->SetText(FText::FromString(TEXT("战技就绪：再次按 E 释放 / Q 退回普攻")));
				break;
			default:
				Txt_ActionHint->SetVisibility(ESlateVisibility::Collapsed);
				break;
			}
		}
	}

	//刷新顶部回合提示
	if (Text_TurnInfo != nullptr){
		FString ActionText = TEXT("准备中");
		if (BattleManager->IsBattleEnded()){
			ActionText = TEXT("战斗已结束");
		}
		else if (BattleManager->IsWaitingUltimateConfirm() && IsValid(BattleManager->CurrentUltimateUnit)){
			ActionText = FString::Printf(TEXT("终结技确认: %s"), *BattleManager->CurrentUltimateUnit->GetUnitName().ToString());
		}
		else if (BattleManager->bIsExecutingUltimate && IsValid(BattleManager->CurrentUltimateUnit)){
			ActionText = FString::Printf(TEXT("终结技释放: %s"), *BattleManager->CurrentUltimateUnit->GetUnitName().ToString());
		}
		else if (IsValid(BattleManager->CurrentActiveUnit)){
			ActionText = BattleManager->CurrentActiveUnit->GetUnitName().ToString();
		}

		Text_TurnInfo->SetText(FText::FromString(FString::Printf(
			TEXT("第 %d 回合 | 当前行动: %s"),
			BattleManager->TurnCount,
			*ActionText
		)));
	}
	RefreshUltimateConfirmPanel();
	RefreshDetailOverlayButton();

	//同步4张我方状态卡与大招排队
	for (auto& Card : AllyCardWidgets) {
		if (IsValid(Card)) {
			ABattleUnit* CardUnit = Card->GetBoundUnit();
			bool bIsActive = (IsValid(CardUnit) && CardUnit == BattleManager->CurrentActiveUnit && !BattleManager->IsBattleEnded());
			bool bIsQueued = (IsValid(CardUnit) && BattleManager->IsUltimateQueued(CardUnit->SlotIndex));
			Card->SetCardTurnState(bIsActive, bIsQueued,BattleManager->IsBattleEnded());
		}
	}
}

//显示或隐藏屏幕中央战斗结算横幅
void UBattleHUDWidget::RefreshBattleResultBanner()
{
	if (!IsValid(BattleManager))
		return;

	if (Text_BattleResult != nullptr) {
		if (!BattleManager->IsBattleEnded())
			Text_BattleResult->SetVisibility(ESlateVisibility::Collapsed);
		else {
			Text_BattleResult->SetVisibility(ESlateVisibility::Visible);
			if (BattleManager->BattleResult == EBattleResult::Victory)
				Text_BattleResult->SetText(FText::FromString(FString::Printf(TEXT("战斗胜利!"))));
			else if (BattleManager->BattleResult == EBattleResult::Defeat)
				Text_BattleResult->SetText(FText::FromString(FString::Printf(TEXT("战斗失败.."))));
		}
	}

	if (Btn_ReturnToExplore != nullptr) {
		AGameplayPlayerController* PC = Cast<AGameplayPlayerController>(GetOwningPlayer());
		const bool bCanReturnToExplore = BattleManager->IsBattleEnded() && IsValid(PC) && PC->bIsInEncounterBattle;
		Btn_ReturnToExplore->SetVisibility(bCanReturnToExplore ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

//向 BattleManager 提交终结技预约（不再在 HUD 本地缓存确认态）
void UBattleHUDWidget::BeginUltimateConfirm(ABattleUnit* InUnit)
{
	if (IsDetailOverlayOpen())
		return;
	if (!IsValid(BattleManager) || !IsValid(InUnit))
		return;
	BattleManager->RequestUltimate(InUnit);
}

//仅隐藏终结技确认浮条（不修改 BattleManager 状态，供初始化/刷新/解绑安全调用）
void UBattleHUDWidget::HideUltimateConfirmPanel()
{
	if (Panel_UltimateConfirm != nullptr)
		Panel_UltimateConfirm->SetVisibility(ESlateVisibility::Collapsed);
	if (Panel_NormalActionButtons != nullptr)
		Panel_NormalActionButtons->SetVisibility(ESlateVisibility::Visible);
	RefreshDetailOverlayButton();
}

//玩家主动点击取消终结技：转发给 BattleManager 取消当前确认并继续处理后续预约
void UBattleHUDWidget::CancelUltimateConfirm()
{
	if (IsValid(BattleManager))
		BattleManager->CancelCurrentUltimate();
}

//玩家确认释放当前待确认的终结技：转发给 BattleManager 执行
void UBattleHUDWidget::ConfirmPendingUltimate()
{
	if (IsValid(BattleManager))
		BattleManager->ConfirmCurrentUltimate();
}

bool UBattleHUDWidget::IsUltimateConfirmOpen() const
{
	return IsValid(BattleManager) && BattleManager->IsWaitingUltimateConfirm();
}

//刷新终结技二次确认浮条的显隐、技能说明与锁定目标提示
void UBattleHUDWidget::RefreshUltimateConfirmPanel()
{
	if (Panel_UltimateConfirm == nullptr) {
		RefreshDetailOverlayButton();
		return;
	}

	//仅在 BattleManager 处于 WaitUltimateConfirm 且 CurrentUltimateUnit 有效时展示确认浮条
	if (!IsValid(BattleManager) || !BattleManager->IsWaitingUltimateConfirm()
		|| !IsValid(BattleManager->CurrentUltimateUnit))
	{
		HideUltimateConfirmPanel();
		return;
	}

	ABattleUnit* ConfirmUnit = BattleManager->CurrentUltimateUnit;
	const USkillDataAsset* UltSkill = ConfirmUnit->GetUltimateSkill();
	if (UltSkill == nullptr) {
		HideUltimateConfirmPanel();
		return;
	}

	//将普攻和战技按钮隐藏，显示终结技二次确认按钮
	if (Panel_NormalActionButtons != nullptr) {
		Panel_NormalActionButtons->SetVisibility(ESlateVisibility::Collapsed);
	}
	Panel_UltimateConfirm->SetVisibility(ESlateVisibility::Visible);

	if (Btn_ConfirmUltimate != nullptr) {
		Btn_ConfirmUltimate->SetIsEnabled(BattleManager->CanConfirmCurrentUltimate());
	}
	if (Btn_CancelUltimate != nullptr) {
		Btn_CancelUltimate->SetIsEnabled(true);
	}
	RefreshDetailOverlayButton();

	if (Text_UltimateConfirmTitle != nullptr) {
		const FString UnitNameStr = ConfirmUnit->GetUnitName().ToString();
		const FString SkillNameStr = UltSkill->SkillName.ToString().TrimStartAndEnd();
		const FString ConfirmTitle = (SkillNameStr.IsEmpty() || SkillNameStr == TEXT("终结技"))
			? FString::Printf(TEXT("%s · 终结技"), *UnitNameStr)
			: FString::Printf(TEXT("%s · 终结技 %s"), *UnitNameStr, *SkillNameStr);
		Text_UltimateConfirmTitle->SetText(FText::FromString(ConfirmTitle));
	}

	//星铁化极简大圆形终结技确认图标与简短标签
	const FBattleUnitArtInfo& ConfirmArt = GetBattleUnitArtInfo(ConfirmUnit->UnitData.Get());
	UTexture2D* ConfirmUltIcon = UltSkill->SkillIcon.Get();
	if (ConfirmUltIcon == nullptr && ConfirmUnit->UnitData != nullptr)
		ConfirmUltIcon = ConfirmUnit->UnitData->ExploreUltimateIcon.Get();
	if (ConfirmUltIcon == nullptr && *ConfirmArt.Suffix != TEXT('\0'))
		ConfirmUltIcon = ResolveTexture(nullptr, FString::Printf(TEXT("Ultimate_Icons/T_Ultimate_%s"), ConfirmArt.Suffix));
	UTexture2D* ConfirmElemIcon = (ConfirmUnit->UnitData != nullptr) ? ConfirmUnit->UnitData->ElementIcon.Get() : nullptr;
	if (ConfirmElemIcon == nullptr && *ConfirmArt.ElementIconName != TEXT('\0'))
		ConfirmElemIcon = ResolveTexture(nullptr, FString::Printf(TEXT("Element_Icons/T_Element_%s"), ConfirmArt.ElementIconName));

	ApplyOptionalImageTexture(Img_UltimateConfirmIcon, ConfirmUltIcon);
	ApplyOptionalImageTexture(Img_UltimateConfirmElement, ConfirmElemIcon);
	if (Text_UltimateConfirmTag != nullptr)
		Text_UltimateConfirmTag->SetText(ResolveSkillShortTag(UltSkill, ConfirmArt.UltimateTag));
	
	if (Text_UltimateConfirmDesc != nullptr) {
		FString TargetInfo = TEXT("目标: 敌方全体");
		switch (UltSkill->TargetType)
		{
		case ESkillTargetType::SingleEnemy:
			TargetInfo = (IsValid(BattleManager->SelectedTarget) && BattleManager->SelectedTarget->bIsAlive && BattleManager->SelectedTarget->Team == EBattleTeam::Enemy)
				? FString::Printf(TEXT("目标: %s"), *BattleManager->SelectedTarget->GetUnitName().ToString())
				: TEXT("目标: 敌方单体");
			break;
		case ESkillTargetType::SingleAlly:
			TargetInfo = (IsValid(BattleManager->SelectedTarget) && BattleManager->SelectedTarget->bIsAlive && BattleManager->SelectedTarget->Team == EBattleTeam::Ally)
				? FString::Printf(TEXT("目标: %s"), *BattleManager->SelectedTarget->GetUnitName().ToString())
				: TEXT("目标: 我方单体");
			break;
		case ESkillTargetType::AllAllies:
			TargetInfo = TEXT("目标: 我方全体");
			break;
		case ESkillTargetType::Self:
			TargetInfo = TEXT("目标: 自身");
			break;
		default:
			break;
		}
		Text_UltimateConfirmDesc->SetText(FText::FromString(TargetInfo));
	}
}

//判断是否可以打开敌我双方面板详情（自动战斗运行中或战技 Preparing/Buffered 期间禁用，防止后台行动与姿势冲突）
bool UBattleHUDWidget::CanOpenDetailOverlay() const
{
	return IsValid(BattleManager)
	       && !BattleManager->IsBattleEnded()
	       && !BattleManager->IsAutoBattleEnabled()
	       && BattleManager->CombatSkillPrepareState != ECombatSkillPrepareState::Preparing
	       && BattleManager->CombatSkillPrepareState != ECombatSkillPrepareState::Buffered
	       && (BattleManager->IsPlayerTurn() || BattleManager->IsWaitingUltimateConfirm());
}

//根据CanOpenDetailOverlay() 同步刷新左下角“战况详情”按钮的亮起/置灰状态
void UBattleHUDWidget::RefreshDetailOverlayButton()
{
	if (Btn_DetailOverlay != nullptr)
		Btn_DetailOverlay->SetIsEnabled(CanOpenDetailOverlay());
}

//打开敌我双方面板
void UBattleHUDWidget::OpenDetailOverlay()
{
	if (!CanOpenDetailOverlay() || DetailOverlayClass == nullptr)
		return;

	if (!IsValid(DetailOverlayInstance)) {
		DetailOverlayInstance = CreateWidget<UBattleDetailOverlayWidget>(GetOwningPlayer(), DetailOverlayClass);
		if (!IsValid(DetailOverlayInstance))
			return;
		DetailOverlayInstance->OnOverlayClosed.AddUniqueDynamic(this, &UBattleHUDWidget::HandleDetailOverlayClosed);
		DetailOverlayInstance->OnInspectedUnitChanged.AddUniqueDynamic(this, &UBattleHUDWidget::HandleDetailOverlayInspectedUnitChanged);
        DetailOverlayInstance->AddToViewport(10);
	}

	DetailOverlayInstance->OpenOverlay(BattleManager);
	SetVisibility(ESlateVisibility::Hidden);

	AGameplayPlayerController* PC = Cast<AGameplayPlayerController>(GetOwningPlayer());
	if (IsValid(PC))
		PC->SetControlMode(EGameplayControlMode::UIOnly);
}

//关闭敌我双方面板
void UBattleHUDWidget::CloseDetailOverlay()
{
	if (IsValid(DetailOverlayInstance) && DetailOverlayInstance->IsOverlayOpen())
		DetailOverlayInstance->CloseOverlay();
}

//辅助判断详情面板是否打开
bool UBattleHUDWidget::IsDetailOverlayOpen() const
{
	return IsValid(DetailOverlayInstance) && DetailOverlayInstance->IsOverlayOpen();
}

void UBattleHUDWidget::HandleConfirmUltimateClicked()
{
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick);
	ConfirmPendingUltimate();
}

void UBattleHUDWidget::HandleCancelUltimateClicked()
{
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick, 0.85f, 0.88f);
	CancelUltimateConfirm();
}

void UBattleHUDWidget::HandleDetailOverlayButtonClicked()
{
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick);
	OpenDetailOverlay();
}

void UBattleHUDWidget::HandleDetailOverlayClosed()
{
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	AGameplayPlayerController* PC = Cast<AGameplayPlayerController>(GetOwningPlayer());
	if (IsValid(PC) && PC->CurrentControlMode == EGameplayControlMode::UIOnly) {
		PC->SetControlMode(EGameplayControlMode::Battle);
		PC->RestoreBattleCameraAfterDetailInspect();
	}
		
	RefreshUltimateConfirmPanel();
}

void UBattleHUDWidget::HandleBattlePhaseChanged(EBattlePhase NewPhase)
{
	RefreshTurnOrder();
	RefreshActionControls();
	RefreshBattleResultBanner();
}

void UBattleHUDWidget::HandleTurnStarted(ABattleUnit* ActiveUnit)
{
	if (AllyCardWidgets.IsEmpty())
		RebuildAllyStatusCards();
	RefreshTurnOrder();
	RefreshSkillPoints();
	RefreshSelectedTarget();
	RefreshActionControls();
}

void UBattleHUDWidget::HandleActionOrderUpdated()
{
	if (AllyCardWidgets.IsEmpty() && IsValid(BattleManager) && !BattleManager->BattleSlots.IsEmpty())
		RebuildAllyStatusCards();
	RefreshTurnOrder();
	RefreshActionControls();
}

void UBattleHUDWidget::HandleSkillPointsChanged(int32 CurrentSP, int32 MaxSP)
{
	RefreshSkillPoints();
	RefreshActionControls();
}

void UBattleHUDWidget::HandleSelectedTargetChanged(ABattleUnit* NewTarget)
{
	RefreshSelectedTarget();
	RefreshUltimateConfirmPanel();
}

void UBattleHUDWidget::HandleSkillExecuted(ABattleUnit* Caster, USkillDataAsset* Skill, const TArray<ABattleUnit*>& Targets)
{
	RefreshSelectedTarget();
	RefreshActionControls();
}

void UBattleHUDWidget::HandleUltimateQueueChanged()
{
	RefreshTurnOrder();
	RefreshActionControls();
}
void UBattleHUDWidget::HandleBattleEnded(EBattleResult Result)
{
	RefreshBattleResultBanner();
	RefreshActionControls();
	RefreshTurnOrder();
	RefreshSelectedTarget();
	RefreshUltimateConfirmPanel();
}

void UBattleHUDWidget::HandleActionSelectionChanged(EBattleActionSelection NewSelection, ECombatSkillPrepareState NewPrepareState)
{
	RefreshSkillPoints();
	RefreshActionControls();
}

void UBattleHUDWidget::HandleUltimateConfirmStarted(ABattleUnit* Caster, USkillDataAsset* UltimateSkill)
{
	RefreshSkillPoints();
	RefreshActionControls();
	RefreshSelectedTarget();
}

void UBattleHUDWidget::HandleNormalAttackClicked()
{
	if (IsUltimateConfirmOpen())
		return;
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::SkillSelect);
	if (IsValid(BattleManager))
		BattleManager->SubmitPlayerNormalAttack();
}

void UBattleHUDWidget::HandleCombatSkillClicked()
{
	if (IsUltimateConfirmOpen())
		return;
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::SkillSelect, 1.0f, 1.08f);
	if (IsValid(BattleManager))
		BattleManager->SubmitPlayerCombatSkill();
}

void UBattleHUDWidget::HandleAllyUltimateClicked(ABattleUnit* ClickedUnit)
{
	if (IsDetailOverlayOpen())
		return;
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick, 1.0f, 1.12f);
	if (IsValid(BattleManager) && IsValid(ClickedUnit))
		BattleManager->RequestUltimate(ClickedUnit);
}

void UBattleHUDWidget::HandleReturnToExploreClicked()
{
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick);
	AGameplayPlayerController* PC = Cast<AGameplayPlayerController>(GetOwningPlayer());
	if (IsValid(PC))
		PC->ReturnToExploreAfterBattle();  //让镜头平滑退回当前回合特写或全景
}

void UBattleHUDWidget::HandleDetailOverlayInspectedUnitChanged(ABattleUnit* InspectedUnit)
{
	AGameplayPlayerController* PC = Cast<AGameplayPlayerController>(GetOwningPlayer());
	if(IsValid(PC)&&IsValid(InspectedUnit))
		PC->FocusBattleCameraOnUnit(InspectedUnit, EBattleCameraShotType::DetailInspect);
}

void UBattleHUDWidget::RefreshTopRightToolbar()
{
	const bool bDoubleSpeed = IsValid(BattleManager) && BattleManager->IsBattleSpeedDouble();
	const bool bAutoBattle = IsValid(BattleManager) && BattleManager->IsAutoBattleEnabled();

	if (Icon_SpeedToggle != nullptr)
		Icon_SpeedToggle->SetActive(bDoubleSpeed);
	if (Icon_AutoBattleToggle != nullptr)
		Icon_AutoBattleToggle->SetActive(bAutoBattle);
	if (Icon_PauseBattle != nullptr)
		Icon_PauseBattle->SetActive(bPauseOverlayVisible);

	if (Text_PauseStatus != nullptr)
	{
		Text_PauseStatus->SetText(FText::FromString(FString::Printf(
			TEXT("%s  |  %s"),
			bDoubleSpeed ? TEXT("2.0x 加速中") : TEXT("1.0x 原速"),
			bAutoBattle ? TEXT("自动战斗已开启") : TEXT("手动操作模式")
		)));
	}
}

void UBattleHUDWidget::SetPauseOverlayVisible(bool bVisible)
{
	bPauseOverlayVisible = bVisible;
	if (Panel_PauseOverlay != nullptr)
	{
		Panel_PauseOverlay->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	RefreshTopRightToolbar();
}

bool UBattleHUDWidget::IsPauseOverlayOpen() const
{
	return bPauseOverlayVisible;
}

void UBattleHUDWidget::HandleBattleAssistStateChanged(bool bDoubleSpeed, bool bAutoBattle)
{
	RefreshTopRightToolbar();
	RefreshActionControls();
}

void UBattleHUDWidget::HandleSpeedToggleClicked()
{
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick, 1.0f, 1.1f);
	if (IsValid(BattleManager) && !BattleManager->IsBattleEnded())
	{
		BattleManager->ToggleBattleSpeed();
	}
}

void UBattleHUDWidget::HandleAutoBattleToggleClicked()
{
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick, 1.0f, 1.05f);
	if (IsValid(BattleManager) && !BattleManager->IsBattleEnded())
	{
		BattleManager->ToggleAutoBattle();
	}
}

void UBattleHUDWidget::HandlePauseButtonClicked()
{
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick);
	if (AGameplayPlayerController* PC = Cast<AGameplayPlayerController>(GetOwningPlayer()))
	{
		PC->ToggleBattlePause();
	}
}

void UBattleHUDWidget::HandleResumeBattleClicked()
{
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick);
	if (AGameplayPlayerController* PC = Cast<AGameplayPlayerController>(GetOwningPlayer()))
	{
		PC->SetBattlePaused(false);
	}
}

void UBattleHUDWidget::HandleRetreatBattleClicked()
{
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick, 1.0f, 0.85f);
	if (AGameplayPlayerController* PC = Cast<AGameplayPlayerController>(GetOwningPlayer()))
	{
		PC->RetreatFromBattleToExplore();
	}
}

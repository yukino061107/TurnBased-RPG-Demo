#include "UI/BattleDetailOverlayWidget.h"
#include "Battle/BattleManager.h"
#include "Battle/BattleUnit.h"
#include "Data/BattleUnitDataAsset.h"
#include "Data/SkillDataAsset.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/SlateTypes.h"

namespace
{
	struct FDetailUnitArt
	{
		const TCHAR* AssetName;
		const TCHAR* Suffix;
		const TCHAR* ElementName;
	};

	const FDetailUnitArt& GetDetailUnitArt(const UBattleUnitDataAsset* Data)
	{
		static const FDetailUnitArt Table[] = {
			{ TEXT("DA_Unit_Ally_Buffer"),    TEXT("Xing"),    TEXT("Imaginary") },
			{ TEXT("DA_Unit_Ally_SingleDPS"), TEXT("Firefly"), TEXT("Fire") },
			{ TEXT("DA_Unit_Ally_AOEDPS"),    TEXT("Acheron"), TEXT("Lightning") },
			{ TEXT("DA_Unit_Ally_Healer"),    TEXT("Hyacine"), TEXT("Wind") }
		};
		static const FDetailUnitArt Empty = { TEXT(""), TEXT(""), TEXT("") };
		if (IsValid(Data)) {
			for (const auto& Row : Table) {
				if (Data->GetFName() == FName(Row.AssetName))
					return Row;
			}
		}
		return Empty;
	}

	void PlaceDetailChild(UCanvasPanel* Panel, UWidget* Child, FVector2D Pos, FVector2D Size,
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

UTexture2D* UBattleDetailOverlayWidget::ResolveTexture(UTexture2D* Configured, const FString& RelativePath)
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

void UBattleDetailOverlayWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!IsValid(WidgetTree) || IsDesignTime())
		return;
	BuildDetailOverlayLayout();
}

void UBattleDetailOverlayWidget::BuildDetailOverlayLayout()
{
	bUsingStyledDetailLayout = true;
	AvatarButtons.Reset();
	AvatarRingBorders.Reset();
	AvatarImages.Reset();
	AvatarFallbackLabels.Reset();

	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	auto MakeText = [&](const FText& Value, int32 Size, FLinearColor Color = FLinearColor::White, ETextJustify::Type Justify = ETextJustify::Left) {
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Font.OutlineSettings.OutlineSize = Size >= 18 ? 2 : 1;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.88f);
		Text->SetFont(Font);
		Text->SetText(Value);
		Text->SetJustification(Justify);
		Text->SetColorAndOpacity(FSlateColor(Color));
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

	auto MakeIcon = [&](const FString& RelPath, float Size) {
		auto* Img = WidgetTree->ConstructWidget<UImage>();
		Img->SetDesiredSizeOverride(FVector2D(Size, Size));
		if (UTexture2D* Tex = ResolveTexture(nullptr, RelPath))
			Img->SetBrushFromTexture(Tex, false);
		return Img;
	};

	// ==================== 1. 最左侧垂直栏（标题 + 竖排 4 头像 + 底部敌我切换） ====================
	auto* LeftColumn = WidgetTree->ConstructWidget<UCanvasPanel>();
	PlaceDetailChild(Root, LeftColumn, {44.f, 0.f}, {220.f, 1080.f}, {0.f, 0.f}, {0.f, 0.f});
	if (UCanvasPanelSlot* LeftSlot = Cast<UCanvasPanelSlot>(LeftColumn->Slot)) {
		LeftSlot->SetAnchors(FAnchors(0.f, 0.f, 0.f, 1.f));
		LeftSlot->SetOffsets(FMargin(44.f, 0.f, 220.f, 0.f));
	}

	// 1a. 左上方：金色双剑星徽 + “战斗实况 / 我方详情”
	auto* HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto* HeaderIcon = MakeIcon(TEXT("BattleDetail_Icons/T_Detail_HeaderBadge"), 46.f);
	if (UHorizontalBoxSlot* HIconSlot = HeaderRow->AddChildToHorizontalBox(HeaderIcon)) {
		HIconSlot->SetVerticalAlignment(VAlign_Center);
		HIconSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
	}
	auto* HeaderTextCol = WidgetTree->ConstructWidget<UVerticalBox>();
	HeaderTextCol->AddChildToVerticalBox(MakeText(FText::FromString(TEXT("战斗实况")), 13, FLinearColor(0.86f, 0.78f, 0.56f, 0.95f)));
	Text_HeaderSubtitle = MakeText(FText::FromString(TEXT("我方详情")), 22, FLinearColor::White);
	HeaderTextCol->AddChildToVerticalBox(Text_HeaderSubtitle);
	if (UHorizontalBoxSlot* HTextSlot = HeaderRow->AddChildToHorizontalBox(HeaderTextCol))
		HTextSlot->SetVerticalAlignment(VAlign_Center);
	PlaceDetailChild(LeftColumn, HeaderRow, {0.f, 26.f}, {220.f, 54.f}, {0.f, 0.f}, {0.f, 0.f}, true);

	// 1b. 贯穿左侧竖排头像的极细引导线
	auto* GuideLine = WidgetTree->ConstructWidget<UBorder>();
	GuideLine->SetBrushColor(FLinearColor(1.f, 1.f, 1.f, 0.16f));
	GuideLine->SetVisibility(ESlateVisibility::HitTestInvisible);
	PlaceDetailChild(LeftColumn, GuideLine, {38.f, 120.f}, {1.5f, 760.f});

	// 1c. 竖排 4 个圆形角色头像按钮
	auto* AvatarList = WidgetTree->ConstructWidget<UVerticalBox>();
	for (int32 i = 0; i < 4; ++i) {
		auto* AvBtn = MakeTransparentButton();
		AvBtn->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		auto* AvSize = WidgetTree->ConstructWidget<USizeBox>();
		AvSize->SetWidthOverride(74.f);
		AvSize->SetHeightOverride(74.f);

		auto* Ring = WidgetTree->ConstructWidget<UBorder>();
		Ring->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.06f, 0.07f, 0.11f, 0.92f), 37.f, FLinearColor(1.f, 1.f, 1.f, 0.35f), 2.f));
		Ring->SetPadding(FMargin(3.f));
		Ring->SetHorizontalAlignment(HAlign_Fill);
		Ring->SetVerticalAlignment(VAlign_Fill);

		auto* AvOverlay = WidgetTree->ConstructWidget<UOverlay>();
		auto* AvImg = WidgetTree->ConstructWidget<UImage>();
		AvImg->SetDesiredSizeOverride(FVector2D(68.f, 68.f));
		if (UOverlaySlot* ImgSlot = AvOverlay->AddChildToOverlay(AvImg)) {
			ImgSlot->SetHorizontalAlignment(HAlign_Fill);
			ImgSlot->SetVerticalAlignment(VAlign_Fill);
		}
		auto* FallbackTxt = MakeText(FText::AsNumber(i + 1), 20, FLinearColor::White, ETextJustify::Center);
		FallbackTxt->SetVisibility(ESlateVisibility::Collapsed);
		if (UOverlaySlot* TxtSlot = AvOverlay->AddChildToOverlay(FallbackTxt)) {
			TxtSlot->SetHorizontalAlignment(HAlign_Center);
			TxtSlot->SetVerticalAlignment(VAlign_Center);
		}
		Ring->SetContent(AvOverlay);
		AvSize->SetContent(Ring);
		AvBtn->SetContent(AvSize);
		if (UButtonSlot* BtnSlot = Cast<UButtonSlot>(AvBtn->GetContentSlot())) {
			BtnSlot->SetPadding(FMargin(0.f));
			BtnSlot->SetHorizontalAlignment(HAlign_Fill);
			BtnSlot->SetVerticalAlignment(VAlign_Fill);
		}

		AvatarButtons.Add(AvBtn);
		AvatarRingBorders.Add(Ring);
		AvatarImages.Add(AvImg);
		AvatarFallbackLabels.Add(FallbackTxt);

		if (UVerticalBoxSlot* AvSlot = AvatarList->AddChildToVerticalBox(AvBtn)) {
			AvSlot->SetHorizontalAlignment(HAlign_Left);
			AvSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 22.f));
		}
	}
	PlaceDetailChild(LeftColumn, AvatarList, {2.f, 128.f}, {90.f, 420.f}, {0.f, 0.f}, {0.f, 0.f}, true);

	// 1d. 左下方：我方 / 敌方双圆切换胶囊
	auto* SwitchCapsule = WidgetTree->ConstructWidget<UBorder>();
	SwitchCapsule->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.05f, 0.055f, 0.08f, 0.88f), 25.f, FLinearColor(1.f, 1.f, 1.f, 0.25f), 1.4f));
	SwitchCapsule->SetPadding(FMargin(5.f));
	auto* SwitchRow = WidgetTree->ConstructWidget<UHorizontalBox>();

	auto BuildTeamToggle = [&](const FString& IconPath, TObjectPtr<UButton>& OutBtn, TObjectPtr<UBorder>& OutBg, TObjectPtr<UImage>& OutIcon) {
		OutBtn = MakeTransparentButton();
		auto* Sz = WidgetTree->ConstructWidget<USizeBox>();
		Sz->SetWidthOverride(42.f);
		Sz->SetHeightOverride(42.f);
		OutBg = WidgetTree->ConstructWidget<UBorder>();
		OutBg->SetBrush(FSlateRoundedBoxBrush(FLinearColor::White, 21.f));
		OutBg->SetHorizontalAlignment(HAlign_Center);
		OutBg->SetVerticalAlignment(VAlign_Center);
		OutIcon = MakeIcon(IconPath, 24.f);
		OutBg->SetContent(OutIcon);
		Sz->SetContent(OutBg);
		OutBtn->SetContent(Sz);
		if (UButtonSlot* BSlot = Cast<UButtonSlot>(OutBtn->GetContentSlot())) {
			BSlot->SetPadding(FMargin(0.f));
			BSlot->SetHorizontalAlignment(HAlign_Fill);
			BSlot->SetVerticalAlignment(VAlign_Fill);
		}
	};

	BuildTeamToggle(TEXT("BattleDetail_Icons/T_Detail_TeamAlly"), Btn_TabAllies, Border_TabAllyBg, Img_TabAllyIcon);
	BuildTeamToggle(TEXT("BattleDetail_Icons/T_Detail_TeamEnemy"), Btn_TabEnemies, Border_TabEnemyBg, Img_TabEnemyIcon);
	if (UHorizontalBoxSlot* S1 = SwitchRow->AddChildToHorizontalBox(Btn_TabAllies))
		S1->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
	SwitchRow->AddChildToHorizontalBox(Btn_TabEnemies);
	SwitchCapsule->SetContent(SwitchRow);
	PlaceDetailChild(LeftColumn, SwitchCapsule, {0.f, -52.f}, {104.f, 52.f}, {0.f, 1.f}, {0.f, 1.f}, true);

	// ==================== 2. 中间区域完全透明，留给 3D 实时角色正面特写镜头 ====================

	// ==================== 3. 最右侧垂直详情面板 ====================
	// 右上角极简 × 关闭按钮
	Btn_Close = MakeTransparentButton();
	auto* CloseBox = WidgetTree->ConstructWidget<USizeBox>();
	CloseBox->SetWidthOverride(48.f);
	CloseBox->SetHeightOverride(48.f);
	auto* CloseBorder = WidgetTree->ConstructWidget<UBorder>();
	CloseBorder->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.04f, 0.045f, 0.07f, 0.55f), 24.f, FLinearColor(1.f, 1.f, 1.f, 0.28f), 1.2f));
	CloseBorder->SetHorizontalAlignment(HAlign_Center);
	CloseBorder->SetVerticalAlignment(VAlign_Center);
	CloseBorder->SetContent(MakeText(FText::FromString(TEXT("×")), 28, FLinearColor::White, ETextJustify::Center));
	CloseBox->SetContent(CloseBorder);
	Btn_Close->SetContent(CloseBox);
	if (UButtonSlot* CSlot = Cast<UButtonSlot>(Btn_Close->GetContentSlot())) {
		CSlot->SetPadding(FMargin(0.f));
		CSlot->SetHorizontalAlignment(HAlign_Fill);
		CSlot->SetVerticalAlignment(VAlign_Fill);
	}
	PlaceDetailChild(Root, Btn_Close, {-46.f, 26.f}, {48.f, 48.f}, {1.f, 0.f}, {1.f, 0.f});

	// 右侧主面板容器（深色半透明，清晰托起右侧文字与数据）
	auto* RightBg = WidgetTree->ConstructWidget<UBorder>();
	RightBg->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.035f, 0.035f, 0.052f, 0.80f), 12.f, FLinearColor(1.f, 1.f, 1.f, 0.10f), 1.f));
	RightBg->SetPadding(FMargin(28.f, 22.f, 28.f, 20.f));

	auto* RightCol = WidgetTree->ConstructWidget<UVerticalBox>();

	// 3a. 顶部分段胶囊条（高亮「详情」）
	auto* TabBarBg = WidgetTree->ConstructWidget<UBorder>();
	TabBarBg->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.022f, 0.035f, 0.72f), 20.f, FLinearColor(1.f, 1.f, 1.f, 0.14f), 1.f));
	TabBarBg->SetPadding(FMargin(3.f));
	auto* ActiveTabPill = WidgetTree->ConstructWidget<UBorder>();
	ActiveTabPill->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.95f, 0.96f, 0.98f, 0.96f), 17.f));
	ActiveTabPill->SetPadding(FMargin(44.f, 6.f));
	ActiveTabPill->SetHorizontalAlignment(HAlign_Center);
	ActiveTabPill->SetContent(MakeText(FText::FromString(TEXT("详情")), 16, FLinearColor(0.08f, 0.09f, 0.13f, 1.f), ETextJustify::Center));
	auto* TabRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	TabRow->AddChildToHorizontalBox(ActiveTabPill);
	TabBarBg->SetContent(TabRow);
	if (UVerticalBoxSlot* TabSlot = RightCol->AddChildToVerticalBox(TabBarBg)) {
		TabSlot->SetHorizontalAlignment(HAlign_Left);
		TabSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 20.f));
	}

	// 3b. 身份区：左（终结技液面圆盘 + EP）| 右（角色名 + 元素徽记 + 青色血条 + 心形 HP）
	auto* IdentityRow = WidgetTree->ConstructWidget<UHorizontalBox>();

	// 终结技圆盘 + EP 数值
	auto* UltCol = WidgetTree->ConstructWidget<UVerticalBox>();
	auto* UltSize = WidgetTree->ConstructWidget<USizeBox>();
	UltSize->SetWidthOverride(70.f);
	UltSize->SetHeightOverride(70.f);
	auto* UltOverlay = WidgetTree->ConstructWidget<UOverlay>();
	Img_DetailUltDim = WidgetTree->ConstructWidget<UImage>();
	Img_DetailUltDim->SetDesiredSizeOverride(FVector2D(70.f, 70.f));
	if (UOverlaySlot* US1 = UltOverlay->AddChildToOverlay(Img_DetailUltDim)) {
		US1->SetHorizontalAlignment(HAlign_Fill);
		US1->SetVerticalAlignment(VAlign_Fill);
	}
	Progress_DetailEnergy = WidgetTree->ConstructWidget<UProgressBar>();
	Progress_DetailEnergy->SetBarFillType(EProgressBarFillType::BottomToTop);
	if (UOverlaySlot* US2 = UltOverlay->AddChildToOverlay(Progress_DetailEnergy)) {
		US2->SetHorizontalAlignment(HAlign_Fill);
		US2->SetVerticalAlignment(VAlign_Fill);
	}
	UltSize->SetContent(UltOverlay);
	if (UVerticalBoxSlot* UBoxSlot = UltCol->AddChildToVerticalBox(UltSize)) {
		UBoxSlot->SetHorizontalAlignment(HAlign_Center);
		UBoxSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
	}
	Text_EnergyDetail = MakeText(FText::FromString(TEXT("0/100")), 15, FLinearColor(0.92f, 0.93f, 0.96f, 0.95f), ETextJustify::Center);
	if (UVerticalBoxSlot* EPSlot = UltCol->AddChildToVerticalBox(Text_EnergyDetail))
		EPSlot->SetHorizontalAlignment(HAlign_Center);
	if (UHorizontalBoxSlot* LeftIdSlot = IdentityRow->AddChildToHorizontalBox(UltCol)) {
		LeftIdSlot->SetVerticalAlignment(VAlign_Top);
		LeftIdSlot->SetPadding(FMargin(0.f, 0.f, 18.f, 0.f));
	}

	// 右侧：名字 + 元素图 + HP 进度条 + 心形 HP 文本
	auto* NameHPCol = WidgetTree->ConstructWidget<UVerticalBox>();
	auto* NameRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Text_UnitNameAndStatus = MakeText(FText::FromString(TEXT("角色名")), 26, FLinearColor::White);
	if (UHorizontalBoxSlot* NSlot = NameRow->AddChildToHorizontalBox(Text_UnitNameAndStatus)) {
		NSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		NSlot->SetVerticalAlignment(VAlign_Center);
	}
	Img_DetailElement = WidgetTree->ConstructWidget<UImage>();
	Img_DetailElement->SetDesiredSizeOverride(FVector2D(34.f, 34.f));
	if (UHorizontalBoxSlot* ElSlot = NameRow->AddChildToHorizontalBox(Img_DetailElement))
		ElSlot->SetVerticalAlignment(VAlign_Center);
	if (UVerticalBoxSlot* NRSlot = NameHPCol->AddChildToVerticalBox(NameRow))
		NRSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));

	Progress_DetailHP = WidgetTree->ConstructWidget<UProgressBar>();
	{
		FProgressBarStyle HPStyle = Progress_DetailHP->GetWidgetStyle();
		HPStyle.BackgroundImage = FSlateRoundedBoxBrush(FLinearColor(0.04f, 0.06f, 0.09f, 0.85f), 3.f);
		HPStyle.FillImage = FSlateRoundedBoxBrush(FLinearColor(0.28f, 0.95f, 0.88f, 1.f), 3.f);
		Progress_DetailHP->SetWidgetStyle(HPStyle);
		Progress_DetailHP->SetFillColorAndOpacity(FLinearColor::White);
	}
	auto* HPBarSize = WidgetTree->ConstructWidget<USizeBox>();
	HPBarSize->SetHeightOverride(9.f);
	HPBarSize->SetContent(Progress_DetailHP);
	if (UVerticalBoxSlot* HPBarSlot = NameHPCol->AddChildToVerticalBox(HPBarSize))
		HPBarSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));

	auto* HPValRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UHorizontalBoxSlot* SpSlot = HPValRow->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>()))
		SpSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	auto* HeartIcon = MakeIcon(TEXT("BattleDetail_Icons/T_Detail_Stat_HP"), 20.f);
	if (UHorizontalBoxSlot* HrtSlot = HPValRow->AddChildToHorizontalBox(HeartIcon)) {
		HrtSlot->SetVerticalAlignment(VAlign_Center);
		HrtSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
	}
	Text_HPDetail = MakeText(FText::FromString(TEXT("100 / 100")), 18, FLinearColor::White, ETextJustify::Right);
	if (UHorizontalBoxSlot* HPTextSlot = HPValRow->AddChildToHorizontalBox(Text_HPDetail))
		HPTextSlot->SetVerticalAlignment(VAlign_Center);
	NameHPCol->AddChildToVerticalBox(HPValRow);

	if (UHorizontalBoxSlot* RightIdSlot = IdentityRow->AddChildToHorizontalBox(NameHPCol)) {
		RightIdSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		RightIdSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (UVerticalBoxSlot* IdSlot = RightCol->AddChildToVerticalBox(IdentityRow))
		IdSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 22.f));

	// 3c. 属性 2x2 网格（左列：攻击 / 速度；右列：防御 / 行动值 AV；基础值白字 + 增益青蓝字）
	const FLinearColor BonusCyan(0.32f, 0.82f, 0.98f, 1.f);
	auto BuildStatCell = [&](const FString& IconPath, const TCHAR* LabelStr, TObjectPtr<UTextBlock>& OutBase, TObjectPtr<UTextBlock>* OutBonus) {
		auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		auto* Icon = MakeIcon(IconPath, 24.f);
		if (UHorizontalBoxSlot* ISlot = Row->AddChildToHorizontalBox(Icon)) {
			ISlot->SetVerticalAlignment(VAlign_Center);
			ISlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
		}
		auto* Lbl = MakeText(FText::FromString(LabelStr), 15, FLinearColor(0.74f, 0.76f, 0.82f, 0.92f));
		if (UHorizontalBoxSlot* LSlot = Row->AddChildToHorizontalBox(Lbl)) {
			LSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			LSlot->SetVerticalAlignment(VAlign_Center);
		}
		OutBase = MakeText(FText::FromString(TEXT("0")), 19, FLinearColor::White, ETextJustify::Right);
		if (UHorizontalBoxSlot* BSlot = Row->AddChildToHorizontalBox(OutBase))
			BSlot->SetVerticalAlignment(VAlign_Center);
		if (OutBonus != nullptr) {
			*OutBonus = MakeText(FText::GetEmpty(), 18, BonusCyan, ETextJustify::Right);
			if (UHorizontalBoxSlot* BonusSlot = Row->AddChildToHorizontalBox(*OutBonus)) {
				BonusSlot->SetVerticalAlignment(VAlign_Center);
				BonusSlot->SetPadding(FMargin(4.f, 0.f, 0.f, 0.f));
			}
		}
		return Row;
	};

	auto* StatRow1 = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UHorizontalBoxSlot* C1 = StatRow1->AddChildToHorizontalBox(BuildStatCell(TEXT("BattleDetail_Icons/T_Detail_Stat_ATK"), TEXT("攻击力"), Text_AttackDetail, &Text_AttackBonus))) {
		C1->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		C1->SetPadding(FMargin(0.f, 0.f, 28.f, 0.f));
	}
	if (UHorizontalBoxSlot* C2 = StatRow1->AddChildToHorizontalBox(BuildStatCell(TEXT("BattleDetail_Icons/T_Detail_Stat_DEF"), TEXT("防御力"), Text_DefenseDetail, &Text_DefenseBonus))) {
		C2->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	if (UVerticalBoxSlot* SR1 = RightCol->AddChildToVerticalBox(StatRow1))
		SR1->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));

	auto* StatRow2 = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UHorizontalBoxSlot* C3 = StatRow2->AddChildToHorizontalBox(BuildStatCell(TEXT("BattleDetail_Icons/T_Detail_Stat_SPD"), TEXT("速度"), Text_SpeedDetail, &Text_SpeedBonus))) {
		C3->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		C3->SetPadding(FMargin(0.f, 0.f, 28.f, 0.f));
	}
	if (UHorizontalBoxSlot* C4 = StatRow2->AddChildToHorizontalBox(BuildStatCell(TEXT("BattleDetail_Icons/T_Detail_Stat_AV"), TEXT("行动值"), Text_ActionValue, nullptr))) {
		C4->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	if (UVerticalBoxSlot* SR2 = RightCol->AddChildToVerticalBox(StatRow2))
		SR2->SetPadding(FMargin(0.f, 0.f, 0.f, 24.f));

	// 3d. 增益效果分隔标题
	auto* DivRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto* LineL = WidgetTree->ConstructWidget<UBorder>();
	LineL->SetBrushColor(FLinearColor(1.f, 1.f, 1.f, 0.18f));
	auto* LineLSize = WidgetTree->ConstructWidget<USizeBox>();
	LineLSize->SetHeightOverride(1.f);
	LineLSize->SetContent(LineL);
	if (UHorizontalBoxSlot* DL = DivRow->AddChildToHorizontalBox(LineLSize)) {
		DL->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		DL->SetVerticalAlignment(VAlign_Center);
	}
	Text_BuffSectionTitle = MakeText(FText::FromString(TEXT("  ✦  增益效果 0  ✦  ")), 15, FLinearColor(0.75f, 0.78f, 0.86f, 0.92f), ETextJustify::Center);
	if (UHorizontalBoxSlot* DT = DivRow->AddChildToHorizontalBox(Text_BuffSectionTitle))
		DT->SetVerticalAlignment(VAlign_Center);
	auto* LineR = WidgetTree->ConstructWidget<UBorder>();
	LineR->SetBrushColor(FLinearColor(1.f, 1.f, 1.f, 0.18f));
	auto* LineRSize = WidgetTree->ConstructWidget<USizeBox>();
	LineRSize->SetHeightOverride(1.f);
	LineRSize->SetContent(LineR);
	if (UHorizontalBoxSlot* DR = DivRow->AddChildToHorizontalBox(LineRSize)) {
		DR->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		DR->SetVerticalAlignment(VAlign_Center);
	}
	if (UVerticalBoxSlot* DivSlot = RightCol->AddChildToVerticalBox(DivRow))
		DivSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));

	// 3e. Buff 详细条目列表（撑满中间剩余空间）
	Box_DetailBuffs = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UVerticalBoxSlot* BuffBoxSlot = RightCol->AddChildToVerticalBox(Box_DetailBuffs)) {
		BuffBoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		BuffBoxSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));
	}

	// 3f. 底部效果统计深黑条
	auto* FooterBg = WidgetTree->ConstructWidget<UBorder>();
	FooterBg->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.012f, 0.014f, 0.022f, 0.85f), 4.f));
	FooterBg->SetPadding(FMargin(16.f, 10.f));
	auto* FooterRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto* FooterTitle = MakeText(FText::FromString(TEXT("效果统计")), 15, FLinearColor(0.86f, 0.88f, 0.92f, 0.92f));
	if (UHorizontalBoxSlot* FTSlot = FooterRow->AddChildToHorizontalBox(FooterTitle)) {
		FTSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		FTSlot->SetVerticalAlignment(VAlign_Center);
	}
	Text_BuffCountSummary = MakeText(FText::FromString(TEXT("增益 0  |  负面 0")), 15, BonusCyan, ETextJustify::Right);
	if (UHorizontalBoxSlot* FCSlot = FooterRow->AddChildToHorizontalBox(Text_BuffCountSummary))
		FCSlot->SetVerticalAlignment(VAlign_Center);
	FooterBg->SetContent(FooterRow);
	RightCol->AddChildToVerticalBox(FooterBg);

	RightBg->SetContent(RightCol);
	PlaceDetailChild(Root, RightBg, {-54.f, 92.f}, {660.f, 890.f}, {1.f, 0.f}, {1.f, 0.f});
	if (UCanvasPanelSlot* RightSlot = Cast<UCanvasPanelSlot>(RightBg->Slot)) {
		RightSlot->SetAnchors(FAnchors(1.f, 0.f, 1.f, 1.f));
		RightSlot->SetAlignment(FVector2D(1.f, 0.f));
		RightSlot->SetOffsets(FMargin(-54.f, 92.f, 660.f, 68.f));
	}

	// 隐藏但保留旧版兼容控件指针
	Btn_PrevUnit = MakeTransparentButton();
	Btn_PrevUnit->SetVisibility(ESlateVisibility::Collapsed);
	Btn_NextUnit = MakeTransparentButton();
	Btn_NextUnit->SetVisibility(ESlateVisibility::Collapsed);
	Text_BuffList = MakeText(FText::GetEmpty(), 12);
	Text_BuffList->SetVisibility(ESlateVisibility::Collapsed);
	Text_TeamRoster = MakeText(FText::GetEmpty(), 12);
	Text_TeamRoster->SetVisibility(ESlateVisibility::Collapsed);
	Text_UnitIndexInfo = MakeText(FText::GetEmpty(), 12);
	Text_UnitIndexInfo->SetVisibility(ESlateVisibility::Collapsed);
	Img_UnitPortrait = WidgetTree->ConstructWidget<UImage>();
	Img_UnitPortrait->SetVisibility(ESlateVisibility::Collapsed);
}

void UBattleDetailOverlayWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (Btn_TabAllies != nullptr)
		Btn_TabAllies->OnClicked.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleTabAlliesClicked);
	if (Btn_TabEnemies != nullptr)
		Btn_TabEnemies->OnClicked.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleTabEnemiesClicked);
	if (Btn_PrevUnit != nullptr)
		Btn_PrevUnit->OnClicked.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandlePrevUnitClicked);
	if (Btn_NextUnit != nullptr)
		Btn_NextUnit->OnClicked.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleNextUnitClicked);
	if (Btn_Close != nullptr)
		Btn_Close->OnClicked.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleCloseClicked);

	if (AvatarButtons.IsValidIndex(0) && AvatarButtons[0] != nullptr)
		AvatarButtons[0]->OnClicked.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleAvatarClicked0);
	if (AvatarButtons.IsValidIndex(1) && AvatarButtons[1] != nullptr)
		AvatarButtons[1]->OnClicked.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleAvatarClicked1);
	if (AvatarButtons.IsValidIndex(2) && AvatarButtons[2] != nullptr)
		AvatarButtons[2]->OnClicked.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleAvatarClicked2);
	if (AvatarButtons.IsValidIndex(3) && AvatarButtons[3] != nullptr)
		AvatarButtons[3]->OnClicked.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleAvatarClicked3);

	if (!bIsOverlayOpen)
		SetVisibility(ESlateVisibility::Collapsed);
}

void UBattleDetailOverlayWidget::NativeDestruct()
{
	if (Btn_TabAllies != nullptr)
		Btn_TabAllies->OnClicked.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleTabAlliesClicked);
	if (Btn_TabEnemies != nullptr)
		Btn_TabEnemies->OnClicked.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleTabEnemiesClicked);
	if (Btn_PrevUnit != nullptr)
		Btn_PrevUnit->OnClicked.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandlePrevUnitClicked);
	if (Btn_NextUnit != nullptr)
		Btn_NextUnit->OnClicked.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleNextUnitClicked);
	if (Btn_Close != nullptr)
		Btn_Close->OnClicked.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleCloseClicked);

	if (AvatarButtons.IsValidIndex(0) && AvatarButtons[0] != nullptr)
		AvatarButtons[0]->OnClicked.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleAvatarClicked0);
	if (AvatarButtons.IsValidIndex(1) && AvatarButtons[1] != nullptr)
		AvatarButtons[1]->OnClicked.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleAvatarClicked1);
	if (AvatarButtons.IsValidIndex(2) && AvatarButtons[2] != nullptr)
		AvatarButtons[2]->OnClicked.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleAvatarClicked2);
	if (AvatarButtons.IsValidIndex(3) && AvatarButtons[3] != nullptr)
		AvatarButtons[3]->OnClicked.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleAvatarClicked3);

	UnbindInspectedUnit();
	UnbindBattleManager();
	bIsOverlayOpen = false;

	Super::NativeDestruct();
}

//打开详情面板
void UBattleDetailOverlayWidget::OpenOverlay(ABattleManager* InBattleManager)
{
	UnbindInspectedUnit();
	UnbindBattleManager();
	if (!IsValid(InBattleManager))
		return;

	//绑定战况委托
	BattleManager = InBattleManager;
	BattleManager->OnTurnStarted.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleBattleTurnStarted);
	BattleManager->OnActionOrderUpdated.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleBattleActionOrderUpdated);
	BattleManager->OnSkillExecuted.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleBattleSkillExecuted);
	BattleManager->OnBattleEnded.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleBattleEnded);

	CurrentTeamTab = EBattleTeam::Ally;
	SelectedUnitIndex = 0;
	if (IsValid(BattleManager->CurrentActiveUnit)) {   //打开敌我双方面板为当前行动角色，找不到返回第0个
		TArray<ABattleUnit*> AllyUnits = GetUnitsForCurrentTab();
		const int32 FoundIndex = AllyUnits.Find(BattleManager->CurrentActiveUnit);
		if (FoundIndex != INDEX_NONE)
			SelectedUnitIndex = FoundIndex;
	}

	bIsOverlayOpen = true;
	SetVisibility(ESlateVisibility::Visible);
	RefreshDisplay();
}

//关闭详情面板
void UBattleDetailOverlayWidget::CloseOverlay()
{
	const bool bWasOpen = bIsOverlayOpen;  //防止重复广播和递归死循环
	bIsOverlayOpen = false;
	UnbindInspectedUnit();
	UnbindBattleManager();
	SetVisibility(ESlateVisibility::Collapsed);

	if (bWasOpen)
		OnOverlayClosed.Broadcast();
}

//切换阵营标签
void UBattleDetailOverlayWidget::SwitchTeamTab(EBattleTeam NewTeam)
{
	CurrentTeamTab = NewTeam;
	SelectedUnitIndex = 0;
	RefreshDisplay();
}

//在当前阵容中切换查看的单位
void UBattleDetailOverlayWidget::StepSelectedUnit(int32 Step)
{
	TArray<ABattleUnit*> TeamUnits = GetUnitsForCurrentTab();
	if (TeamUnits.IsEmpty())
		return;
	const int32 Count = TeamUnits.Num();
	SelectedUnitIndex = ((SelectedUnitIndex + Step) % Count + Count) % Count;  //循环取模
	RefreshDisplay();
}

void UBattleDetailOverlayWidget::SelectUnitAtIndex(int32 NewIndex)
{
	TArray<ABattleUnit*> TeamUnits = GetUnitsForCurrentTab();
	if (!TeamUnits.IsValidIndex(NewIndex))
		return;
	SelectedUnitIndex = NewIndex;
	RefreshDisplay();
}

//查询面板是否打开
bool UBattleDetailOverlayWidget::IsOverlayOpen() const
{
	return bIsOverlayOpen;
}

//刷新当前阵营列表与选中单位属性
void UBattleDetailOverlayWidget::RefreshDisplay()
{
	const bool bIsAllyTab = (CurrentTeamTab == EBattleTeam::Ally);
	if (Text_HeaderSubtitle != nullptr)
		Text_HeaderSubtitle->SetText(FText::FromString(bIsAllyTab ? TEXT("我方详情") : TEXT("敌方详情")));

	// 刷新左下角敌我切换胶囊视觉状态
	if (bUsingStyledDetailLayout) {
		if (Border_TabAllyBg != nullptr)
			Border_TabAllyBg->SetBrush(FSlateRoundedBoxBrush(bIsAllyTab ? FLinearColor(0.95f, 0.96f, 0.98f, 1.f) : FLinearColor::Transparent, 21.f));
		if (Border_TabEnemyBg != nullptr)
			Border_TabEnemyBg->SetBrush(FSlateRoundedBoxBrush(!bIsAllyTab ? FLinearColor(0.95f, 0.96f, 0.98f, 1.f) : FLinearColor::Transparent, 21.f));
		if (Img_TabAllyIcon != nullptr)
			Img_TabAllyIcon->SetColorAndOpacity(bIsAllyTab ? FLinearColor(0.08f, 0.09f, 0.13f, 1.f) : FLinearColor(0.75f, 0.76f, 0.80f, 0.65f));
		if (Img_TabEnemyIcon != nullptr)
			Img_TabEnemyIcon->SetColorAndOpacity(!bIsAllyTab ? FLinearColor(0.08f, 0.09f, 0.13f, 1.f) : FLinearColor(0.75f, 0.76f, 0.80f, 0.65f));
	}
	else {
		if (Btn_TabAllies != nullptr) {
			Btn_TabAllies->SetBackgroundColor(bIsAllyTab ? FLinearColor(0.95f, 0.78f, 0.18f, 1.0f) : FLinearColor(0.25f, 0.28f, 0.32f, 1.0f));
		}
		if (Btn_TabEnemies != nullptr) {
			Btn_TabEnemies->SetBackgroundColor(!bIsAllyTab ? FLinearColor(0.85f, 0.30f, 0.25f, 1.0f) : FLinearColor(0.25f, 0.28f, 0.32f, 1.0f));
		}
	}

	//拉取当前页签单位列表并钳制选中下标
	if (!IsValid(BattleManager)) {
		UnbindInspectedUnit();
		return;
	}
	TArray<ABattleUnit*> TeamUnits = GetUnitsForCurrentTab();

	if (Btn_PrevUnit != nullptr)
		Btn_PrevUnit->SetIsEnabled(TeamUnits.Num() > 1);
	if (Btn_NextUnit != nullptr)
		Btn_NextUnit->SetIsEnabled(TeamUnits.Num() > 1);

	// 刷新左侧竖排圆形头像按钮
	for (int32 i = 0; i < AvatarButtons.Num(); ++i) {
		if (AvatarButtons[i] == nullptr)
			continue;
		if (!TeamUnits.IsValidIndex(i) || !IsValid(TeamUnits[i])) {
			AvatarButtons[i]->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}
		AvatarButtons[i]->SetVisibility(ESlateVisibility::Visible);
		ABattleUnit* RowUnit = TeamUnits[i];
		const bool bSelected = (i == SelectedUnitIndex);
		AvatarButtons[i]->SetRenderScale(bSelected ? FVector2D(1.12f, 1.12f) : FVector2D(0.96f, 0.96f));
		AvatarButtons[i]->SetRenderOpacity(RowUnit->bIsAlive ? (bSelected ? 1.0f : 0.78f) : 0.4f);

		if (AvatarRingBorders.IsValidIndex(i) && AvatarRingBorders[i] != nullptr) {
			const FLinearColor RingColor = bSelected
				? FLinearColor(1.f, 0.94f, 0.72f, 1.f)
				: (RowUnit->Team == EBattleTeam::Enemy ? FLinearColor(0.82f, 0.32f, 0.35f, 0.75f) : FLinearColor(1.f, 1.f, 1.f, 0.28f));
			const FLinearColor FillColor = (RowUnit->Team == EBattleTeam::Enemy)
				? FLinearColor(0.24f, 0.08f, 0.10f, 0.92f)
				: FLinearColor(0.06f, 0.07f, 0.11f, 0.92f);
			AvatarRingBorders[i]->SetBrush(FSlateRoundedBoxBrush(FillColor, 37.f, RingColor, bSelected ? 3.2f : 1.6f));
		}

		const FDetailUnitArt& RowArt = GetDetailUnitArt(RowUnit->UnitData.Get());
		UTexture2D* AvTex = nullptr;
		if (*RowArt.Suffix != TEXT('\0'))
			AvTex = ResolveTexture(nullptr, FString::Printf(TEXT("BattleDetail_Icons/T_Detail_Avatar_%s"), RowArt.Suffix));
		if (AvTex == nullptr && RowUnit->UnitData != nullptr)
			AvTex = RowUnit->UnitData->Portrait.Get();

		if (AvatarImages.IsValidIndex(i) && AvatarImages[i] != nullptr) {
			if (AvTex != nullptr) {
				AvatarImages[i]->SetBrushFromTexture(AvTex, false);
				AvatarImages[i]->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			}
			else {
				AvatarImages[i]->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		if (AvatarFallbackLabels.IsValidIndex(i) && AvatarFallbackLabels[i] != nullptr) {
			if (AvTex == nullptr) {
				const FString UnitStr = RowUnit->GetUnitName().ToString();
				AvatarFallbackLabels[i]->SetText(FText::FromString(UnitStr.Left(2)));
				AvatarFallbackLabels[i]->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			}
			else {
				AvatarFallbackLabels[i]->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}

	if (TeamUnits.IsEmpty()) {
		UnbindInspectedUnit();
		if (Text_UnitNameAndStatus != nullptr)
			Text_UnitNameAndStatus->SetText(FText::FromString(TEXT("暂无单位")));
		return;
	}

	SelectedUnitIndex = FMath::Clamp(SelectedUnitIndex, 0, TeamUnits.Num() - 1);
	ABattleUnit* TargetUnit = TeamUnits[SelectedUnitIndex];
	if (TargetUnit != InspectedUnit)
		BindInspectedUnit(TargetUnit);

	const UBattleUnitDataAsset* Data = TargetUnit->UnitData;
	const FDetailUnitArt& TargetArt = GetDetailUnitArt(Data);

	// 刷新右侧头部：角色名 + 元素徽记 + 终结技液面圆盘 + HP/EP
	if (Text_UnitNameAndStatus != nullptr) {
		if (bUsingStyledDetailLayout) {
			const FString Suffix = TargetUnit->bIsAlive ? TEXT("") : TEXT(" (已阵亡)");
			Text_UnitNameAndStatus->SetText(FText::FromString(TargetUnit->GetUnitName().ToString() + Suffix));
		}
		else {
			const TCHAR* TeamStr = (TargetUnit->Team == EBattleTeam::Ally) ? TEXT("我方") : TEXT("敌方");
			const TCHAR* AliveStr = TargetUnit->bIsAlive ? TEXT("存活") : TEXT("已阵亡");
			Text_UnitNameAndStatus->SetText(FText::FromString(FString::Printf(TEXT("%s |%s (%s)"), *TargetUnit->GetUnitName().ToString(), TeamStr, AliveStr)));
		}
	}

	if (Img_DetailElement != nullptr) {
		UTexture2D* ElemTex = (Data != nullptr) ? Data->ElementIcon.Get() : nullptr;
		if (ElemTex == nullptr && *TargetArt.ElementName != TEXT('\0'))
			ElemTex = ResolveTexture(nullptr, FString::Printf(TEXT("Element_Icons/T_Element_%s"), TargetArt.ElementName));
		if (ElemTex != nullptr) {
			Img_DetailElement->SetBrushFromTexture(ElemTex, false);
			Img_DetailElement->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else {
			Img_DetailElement->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// 终结技圆盘（我方展示液面充能，敌方隐藏或淡显）
	UTexture2D* UltTex = nullptr;
	if (const USkillDataAsset* UltSkill = TargetUnit->GetUltimateSkill())
		UltTex = UltSkill->SkillIcon.Get();
	if (UltTex == nullptr && Data != nullptr)
		UltTex = Data->ExploreUltimateIcon.Get();
	if (UltTex == nullptr && *TargetArt.Suffix != TEXT('\0'))
		UltTex = ResolveTexture(nullptr, FString::Printf(TEXT("Ultimate_Icons/T_Ultimate_%s"), TargetArt.Suffix));

	const float EPPercent = (TargetUnit->MaxEnergy > 0.f) ? FMath::Clamp(TargetUnit->CurrentEnergy / TargetUnit->MaxEnergy, 0.f, 1.f) : 0.f;
	if (Img_DetailUltDim != nullptr) {
		if (UltTex != nullptr) {
			Img_DetailUltDim->SetBrushFromTexture(UltTex, false);
			Img_DetailUltDim->SetColorAndOpacity(FLinearColor(0.35f, 0.35f, 0.40f, 0.9f));
			Img_DetailUltDim->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else {
			Img_DetailUltDim->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	if (Progress_DetailEnergy != nullptr) {
		if (UltTex != nullptr) {
			FProgressBarStyle EStyle = Progress_DetailEnergy->GetWidgetStyle();
			EStyle.BackgroundImage.DrawAs = ESlateBrushDrawType::NoDrawType;
			EStyle.FillImage.SetResourceObject(UltTex);
			EStyle.FillImage.DrawAs = ESlateBrushDrawType::Image;
			EStyle.FillImage.TintColor = FSlateColor(FLinearColor::White);
			Progress_DetailEnergy->SetWidgetStyle(EStyle);
			Progress_DetailEnergy->SetFillColorAndOpacity(FLinearColor::White);
			Progress_DetailEnergy->SetPercent(EPPercent);
			Progress_DetailEnergy->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else {
			Progress_DetailEnergy->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (Progress_DetailHP != nullptr) {
		const float HPPercent = (TargetUnit->MaxHP > 0.f) ? FMath::Clamp(TargetUnit->CurrentHP / TargetUnit->MaxHP, 0.f, 1.f) : 0.f;
		Progress_DetailHP->SetPercent(HPPercent);
	}
	if (Text_HPDetail != nullptr) {
		Text_HPDetail->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"),
			FMath::CeilToInt(TargetUnit->CurrentHP), FMath::CeilToInt(TargetUnit->MaxHP))));
	}
	if (Text_EnergyDetail != nullptr) {
		const FString EnergyStr = (TargetUnit->MaxEnergy > 0.f)
			? FString::Printf(TEXT("%d/%d"), FMath::FloorToInt(TargetUnit->CurrentEnergy), FMath::FloorToInt(TargetUnit->MaxEnergy))
			: FString(TEXT("--"));
		Text_EnergyDetail->SetText(FText::FromString(EnergyStr));
	}

	// 刷新 2x2 属性（基础值白字 + 加成青蓝字）
	auto SetStatPair = [](UTextBlock* BaseText, UTextBlock* BonusText, float Eff, float Base) {
		const int32 BaseInt = FMath::RoundToInt(Base);
		const int32 DiffInt = FMath::RoundToInt(Eff) - BaseInt;
		if (BaseText != nullptr)
			BaseText->SetText(FText::AsNumber(BaseInt));
		if (BonusText != nullptr) {
			if (DiffInt != 0) {
				BonusText->SetText(FText::FromString(FString::Printf(TEXT("%+d"), DiffInt)));
				BonusText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			}
			else {
				BonusText->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	};

	const float BaseATK = Data ? Data->BaseAttack : 0.f;
	const float BaseDEF = Data ? Data->BaseDefense : 0.f;
	const float BaseSPD = Data ? Data->BaseSpeed : 0.f;
	if (bUsingStyledDetailLayout) {
		SetStatPair(Text_AttackDetail, Text_AttackBonus, TargetUnit->GetEffectiveAttack(), BaseATK);
		SetStatPair(Text_DefenseDetail, Text_DefenseBonus, TargetUnit->GetEffectiveDefense(), BaseDEF);
		SetStatPair(Text_SpeedDetail, Text_SpeedBonus, TargetUnit->GetEffectiveSpeed(), BaseSPD);
	}
	else {
		if (Text_AttackDetail != nullptr)
			Text_AttackDetail->SetText(FText::FromString(FormatStatLine(TEXT("攻击力"), TargetUnit->GetEffectiveAttack(), BaseATK)));
		if (Text_DefenseDetail != nullptr)
			Text_DefenseDetail->SetText(FText::FromString(FormatStatLine(TEXT("防御力"), TargetUnit->GetEffectiveDefense(), BaseDEF)));
		if (Text_SpeedDetail != nullptr)
			Text_SpeedDetail->SetText(FText::FromString(FormatStatLine(TEXT("速度"), TargetUnit->GetEffectiveSpeed(), BaseSPD)));
	}

	if (Text_ActionValue != nullptr) {
		if (!TargetUnit->bIsAlive) {
			Text_ActionValue->SetText(FText::FromString(TEXT("已阵亡")));
		}
		else {
			for (const FBattleSlot& BattleSlot : BattleManager->BattleSlots) {
				if (BattleSlot.Unit == TargetUnit) {
					Text_ActionValue->SetText(FText::AsNumber(FMath::CeilToInt(FMath::Max(0.f, BattleSlot.ActionValue))));
					break;
				}
			}
		}
	}

	// 刷新右侧 Buff 详细条目与底部效果统计
	const int32 BuffCount = TargetUnit->ActiveBuffs.Num();
	if (Text_BuffSectionTitle != nullptr)
		Text_BuffSectionTitle->SetText(FText::FromString(FString::Printf(TEXT("  ✦  增益效果 %d  ✦  "), BuffCount)));
	if (Text_BuffCountSummary != nullptr)
		Text_BuffCountSummary->SetText(FText::FromString(FString::Printf(TEXT("增益 %d  |  负面 0"), BuffCount)));

	if (Box_DetailBuffs != nullptr) {
		Box_DetailBuffs->ClearChildren();
		if (TargetUnit->ActiveBuffs.IsEmpty()) {
			auto* EmptyTxt = NewObject<UTextBlock>(this);
			FSlateFontInfo Font = EmptyTxt->GetFont();
			Font.Size = 15;
			EmptyTxt->SetFont(Font);
			EmptyTxt->SetText(FText::FromString(TEXT("当前无生效增益 / 减益效果")));
			EmptyTxt->SetColorAndOpacity(FSlateColor(FLinearColor(0.62f, 0.65f, 0.72f, 0.85f)));
			EmptyTxt->SetJustification(ETextJustify::Center);
			if (UVerticalBoxSlot* ESlot = Box_DetailBuffs->AddChildToVerticalBox(EmptyTxt))
				ESlot->SetPadding(FMargin(0.f, 24.f, 0.f, 0.f));
		}
		else {
			for (const FBuffInstance& Buff : TargetUnit->ActiveBuffs) {
				auto* ItemCol = NewObject<UVerticalBox>(this);
				auto* TopRow = NewObject<UHorizontalBox>(this);

				FString BuffIconRel = TEXT("BattleHUD_Icons/T_Buff_AttackUp");
				FString DescText;
				switch (Buff.StatType)
				{
				case EBuffStatType::AttackPercent:
					BuffIconRel = TEXT("BattleHUD_Icons/T_Buff_AttackUp");
					DescText = FString::Printf(TEXT("• 攻击力提高 %d%%。"), FMath::RoundToInt(Buff.Value * 100.f));
					break;
				case EBuffStatType::DefensePercent:
					BuffIconRel = TEXT("BattleHUD_Icons/T_Buff_DefenseUp");
					DescText = FString::Printf(TEXT("• 防御力提高 %d%%。"), FMath::RoundToInt(Buff.Value * 100.f));
					break;
				case EBuffStatType::SpeedFlat:
					BuffIconRel = TEXT("BattleHUD_Icons/T_Buff_SpeedUp");
					DescText = FString::Printf(TEXT("• 速度提高 %d 点。"), FMath::RoundToInt(Buff.Value));
					break;
				}

				if (UTexture2D* BTex = ResolveTexture(nullptr, BuffIconRel)) {
					auto* BImg = NewObject<UImage>(this);
					BImg->SetBrushFromTexture(BTex, false);
					BImg->SetDesiredSizeOverride(FVector2D(26.f, 26.f));
					if (UHorizontalBoxSlot* BSlot = TopRow->AddChildToHorizontalBox(BImg)) {
						BSlot->SetVerticalAlignment(VAlign_Center);
						BSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
					}
				}

				auto* NameTxt = NewObject<UTextBlock>(this);
				{
					FSlateFontInfo Font = NameTxt->GetFont();
					Font.Size = 16;
					NameTxt->SetFont(Font);
					NameTxt->SetText(Buff.BuffName.IsEmpty() ? FText::FromString(TEXT("增益效果")) : Buff.BuffName);
					NameTxt->SetColorAndOpacity(FSlateColor(FLinearColor::White));
				}
				if (UHorizontalBoxSlot* NSlot = TopRow->AddChildToHorizontalBox(NameTxt)) {
					NSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
					NSlot->SetVerticalAlignment(VAlign_Center);
				}

				if (UTexture2D* HourglassTex = ResolveTexture(nullptr, TEXT("BattleDetail_Icons/T_Detail_Stat_AV"))) {
					auto* HImg = NewObject<UImage>(this);
					HImg->SetBrushFromTexture(HourglassTex, false);
					HImg->SetDesiredSizeOverride(FVector2D(16.f, 16.f));
					if (UHorizontalBoxSlot* HSlot = TopRow->AddChildToHorizontalBox(HImg)) {
						HSlot->SetVerticalAlignment(VAlign_Center);
						HSlot->SetPadding(FMargin(0.f, 0.f, 5.f, 0.f));
					}
				}

				auto* TurnTxt = NewObject<UTextBlock>(this);
				{
					FSlateFontInfo Font = TurnTxt->GetFont();
					Font.Size = 14;
					TurnTxt->SetFont(Font);
					TurnTxt->SetText(FText::FromString(FString::Printf(TEXT("剩余%d回合"), Buff.RemainingTurns)));
					TurnTxt->SetColorAndOpacity(FSlateColor(FLinearColor(0.82f, 0.84f, 0.88f, 0.9f)));
				}
				if (UHorizontalBoxSlot* TSlot = TopRow->AddChildToHorizontalBox(TurnTxt))
					TSlot->SetVerticalAlignment(VAlign_Center);

				ItemCol->AddChildToVerticalBox(TopRow);

				auto* DescTxt = NewObject<UTextBlock>(this);
				{
					FSlateFontInfo Font = DescTxt->GetFont();
					Font.Size = 14;
					DescTxt->SetFont(Font);
					DescTxt->SetText(FText::FromString(DescText));
					DescTxt->SetColorAndOpacity(FSlateColor(FLinearColor(0.76f, 0.78f, 0.84f, 0.92f)));
				}
				if (UVerticalBoxSlot* DSlot = ItemCol->AddChildToVerticalBox(DescTxt))
					DSlot->SetPadding(FMargin(36.f, 4.f, 0.f, 0.f));

				if (UVerticalBoxSlot* ItemSlot = Box_DetailBuffs->AddChildToVerticalBox(ItemCol))
					ItemSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 14.f));
			}
		}
	}
}

//解绑战斗管理器
void UBattleDetailOverlayWidget::UnbindBattleManager()
{
	if (IsValid(BattleManager)) {
		BattleManager->OnTurnStarted.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleBattleTurnStarted);
		BattleManager->OnActionOrderUpdated.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleBattleActionOrderUpdated);
		BattleManager->OnSkillExecuted.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleBattleSkillExecuted);
		BattleManager->OnBattleEnded.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleBattleEnded);

		BattleManager = nullptr;
	}
}

//切换当前监听详情的单位
void UBattleDetailOverlayWidget::BindInspectedUnit(ABattleUnit* NewUnit)
{
	UnbindInspectedUnit();
	InspectedUnit = NewUnit;
	if (IsValid(InspectedUnit)) {
		InspectedUnit->OnStatsChanged.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleInspectedUnitStatsChanged);
		InspectedUnit->OnUnitDied.AddUniqueDynamic(this, &UBattleDetailOverlayWidget::HandleInspectedUnitDied);

		if (bIsOverlayOpen)
			OnInspectedUnitChanged.Broadcast(InspectedUnit);
	}
}

//解绑当前查看的单位
void UBattleDetailOverlayWidget::UnbindInspectedUnit()
{
	if (IsValid(InspectedUnit)) {
		InspectedUnit->OnStatsChanged.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleInspectedUnitStatsChanged);
		InspectedUnit->OnUnitDied.RemoveDynamic(this, &UBattleDetailOverlayWidget::HandleInspectedUnitDied);
		InspectedUnit = nullptr;
	}
}

//收集当前页签(我方/敌方)全部参战单位
TArray<ABattleUnit*> UBattleDetailOverlayWidget::GetUnitsForCurrentTab() const
{
	TArray<ABattleUnit*> Result;
	if (IsValid(BattleManager)) {
		for (const auto& BattleSlot : BattleManager->BattleSlots)
			if (BattleSlot.Team == CurrentTeamTab && IsValid(BattleSlot.Unit))
				Result.Add(BattleSlot.Unit);
	}
	return Result;
}

//格式化单项属性(eg: "攻击力: 39(+9)")
FString UBattleDetailOverlayWidget::FormatStatLine(const TCHAR* StatLabel, float EffectiveValue, float BaseValue)
{
	const int32 EffInt = FMath::RoundToInt(EffectiveValue);
	const int32 BaseInt = FMath::RoundToInt(BaseValue);
	const int32 DiffInt = EffInt - BaseInt;

	if (DiffInt != 0)
		return FString::Printf(TEXT("%s: %d(%+d)"),StatLabel,EffInt,DiffInt);
	return FString::Printf(TEXT("%s: %d"), StatLabel, EffInt);
}

//格式化单条 Buff 的文本(eg: "攻击力提升 30% | 剩余2回合")
FString UBattleDetailOverlayWidget::FormatSingleBuffLine(const FBuffInstance& Buff)
{
	// TODO 1: 名称兜底：FString NameStr = Buff.BuffName.IsEmpty() ? TEXT("增益效果") : Buff.BuffName.ToString();
	// TODO 2: 按 Buff.StatType 分支格式化效果说明：
	//         AttackPercent  -> FString::Printf(TEXT("攻击 %+d%%"), FMath::RoundToInt(Buff.Value * 100.0f))
	//         DefensePercent -> FString::Printf(TEXT("防御 %+d%%"), FMath::RoundToInt(Buff.Value * 100.0f))
	//         SpeedFlat      -> FString::Printf(TEXT("速度 %+d"),   FMath::RoundToInt(Buff.Value))
	// TODO 3: 返回 FString::Printf(TEXT("• %s | %s | 剩余 %d 回合"), *NameStr, *EffectStr, Buff.RemainingTurns);

	FString NameStr = Buff.BuffName.IsEmpty() ? TEXT("增益效果") : Buff.BuffName.ToString();
	FString EffectStr;
	switch (Buff.StatType)
	{
	case EBuffStatType::AttackPercent:
	case EBuffStatType::DefensePercent:
		EffectStr = FString::Printf(TEXT("%+d%%"), FMath::RoundToInt(Buff.Value * 100.0f));
		break;
	case EBuffStatType::SpeedFlat:
		EffectStr = FString::Printf(TEXT("%+d"), FMath::RoundToInt(Buff.Value));
		break;
	}
	return FString::Printf(TEXT("%s %s | 剩余%d回合"), *NameStr, *EffectStr, Buff.RemainingTurns);
}

void UBattleDetailOverlayWidget::HandleTabAlliesClicked()
{
	SwitchTeamTab(EBattleTeam::Ally);
}

void UBattleDetailOverlayWidget::HandleTabEnemiesClicked()
{
	SwitchTeamTab(EBattleTeam::Enemy);
}

void UBattleDetailOverlayWidget::HandlePrevUnitClicked()
{
	StepSelectedUnit(-1);
}

void UBattleDetailOverlayWidget::HandleNextUnitClicked()
{
	StepSelectedUnit(1);
}

void UBattleDetailOverlayWidget::HandleCloseClicked()
{
	CloseOverlay();
}

void UBattleDetailOverlayWidget::HandleAvatarClicked0() { SelectUnitAtIndex(0); }
void UBattleDetailOverlayWidget::HandleAvatarClicked1() { SelectUnitAtIndex(1); }
void UBattleDetailOverlayWidget::HandleAvatarClicked2() { SelectUnitAtIndex(2); }
void UBattleDetailOverlayWidget::HandleAvatarClicked3() { SelectUnitAtIndex(3); }

void UBattleDetailOverlayWidget::HandleInspectedUnitStatsChanged(ABattleUnit* Unit)
{
	if (bIsOverlayOpen)
		RefreshDisplay();
}

void UBattleDetailOverlayWidget::HandleInspectedUnitDied(ABattleUnit* Unit)
{
	if (bIsOverlayOpen)
		RefreshDisplay();
}

void UBattleDetailOverlayWidget::HandleBattleTurnStarted(ABattleUnit* ActiveUnit)
{
	if (bIsOverlayOpen)
		RefreshDisplay();
}

void UBattleDetailOverlayWidget::HandleBattleActionOrderUpdated()
{
	if (bIsOverlayOpen)
		RefreshDisplay();
}

void UBattleDetailOverlayWidget::HandleBattleSkillExecuted(ABattleUnit* Caster, USkillDataAsset* Skill, const TArray<ABattleUnit*>& Targets)
{
	if (bIsOverlayOpen)
		RefreshDisplay();
}

void UBattleDetailOverlayWidget::HandleBattleEnded(EBattleResult Result)
{
	if (bIsOverlayOpen)
		RefreshDisplay();
}
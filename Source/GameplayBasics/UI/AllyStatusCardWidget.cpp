#include "UI/AllyStatusCardWidget.h"
#include "Battle/BattleUnit.h"
#include "Data/BattleUnitDataAsset.h"
#include "Data/SkillDataAsset.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Components/Border.h"
#include "Components/SizeBox.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/SlateTypes.h"

namespace
{
	FString ResolveAllyCardSuffix(const UBattleUnitDataAsset* Data)
	{
		if (!IsValid(Data))
			return FString();
		const FName Name = Data->GetFName();
		if (Name == FName(TEXT("DA_Unit_Ally_Buffer")))    return TEXT("Xing");
		if (Name == FName(TEXT("DA_Unit_Ally_SingleDPS"))) return TEXT("Firefly");
		if (Name == FName(TEXT("DA_Unit_Ally_AOEDPS")))    return TEXT("Acheron");
		if (Name == FName(TEXT("DA_Unit_Ally_Healer")))    return TEXT("Hyacine");
		return FString();
	}
}

UTexture2D* UAllyStatusCardWidget::ResolveTexture(UTexture2D* Configured, const FString& RelativePath)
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

void UAllyStatusCardWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!IsValid(WidgetTree) || IsDesignTime())
		return;
	if (Img_UltimateDim == nullptr)
		BuildAllyCardLayout();
	BuffIcon_Attack = ResolveTexture(BuffIcon_Attack, TEXT("BattleHUD_Icons/T_Buff_AttackUp"));
	BuffIcon_Defense = ResolveTexture(BuffIcon_Defense, TEXT("BattleHUD_Icons/T_Buff_DefenseUp"));
	BuffIcon_Speed = ResolveTexture(BuffIcon_Speed, TEXT("BattleHUD_Icons/T_Buff_SpeedUp"));
}

void UAllyStatusCardWidget::BuildAllyCardLayout()
{
	auto* RootSize = WidgetTree->ConstructWidget<USizeBox>();
	RootSize->SetWidthOverride(286.f);
	RootSize->SetHeightOverride(226.f);
	WidgetTree->RootWidget = RootSize;

	auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	RootSize->SetContent(Canvas);

	auto Place = [&](UWidget* Child, FVector2D Pos, FVector2D Size) {
		if (UCanvasPanelSlot* CanvasSlot = Canvas->AddChildToCanvas(Child)) {
			CanvasSlot->SetPosition(Pos);
			CanvasSlot->SetSize(Size);
		}
	};

	auto MakeText = [&](int32 FontSize, ETextJustify::Type Justify = ETextJustify::Left) {
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = FontSize;
		Font.OutlineSettings.OutlineSize = FontSize >= 18 ? 2 : 1;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.92f);
		Text->SetFont(Font);
		Text->SetJustification(Justify);
		Text->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		return Text;
	};

	// 底部透明高亮底条（当前行动微光）
	Border_TurnHighlight = WidgetTree->ConstructWidget<UBorder>();
	Border_TurnHighlight->SetBrushColor(FLinearColor::Transparent);
	Place(Border_TurnHighlight, {8.f, 188.f}, {268.f, 4.f});

	// 第 1 层：右侧大圆形终结技按钮（放在立绘后方，让角色发梢自然压住圆盘左缘，还原星铁层次感）
	Btn_Ultimate = WidgetTree->ConstructWidget<UButton>();
	{
		FButtonStyle BtnStyle = Btn_Ultimate->GetStyle();
		FSlateBrush EmptyBrush;
		EmptyBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
		BtnStyle.Normal = EmptyBrush;
		BtnStyle.Hovered = EmptyBrush;
		BtnStyle.Pressed = EmptyBrush;
		BtnStyle.Disabled = EmptyBrush;
		BtnStyle.NormalPadding = FMargin(0.f);
		BtnStyle.PressedPadding = FMargin(0.f);
		Btn_Ultimate->SetStyle(BtnStyle);
	}
	const float UltDiameter = 122.f;
	auto* UltBox = WidgetTree->ConstructWidget<USizeBox>();
	UltBox->SetWidthOverride(UltDiameter);
	UltBox->SetHeightOverride(UltDiameter);

	auto* UltOverlay = WidgetTree->ConstructWidget<UOverlay>();
	Img_UltimateDim = WidgetTree->ConstructWidget<UImage>();
	Img_UltimateDim->SetDesiredSizeOverride(FVector2D(UltDiameter, UltDiameter));
	if (UOverlaySlot* DimSlot = UltOverlay->AddChildToOverlay(Img_UltimateDim)) {
		DimSlot->SetHorizontalAlignment(HAlign_Fill);
		DimSlot->SetVerticalAlignment(VAlign_Fill);
	}
	Progress_Energy = WidgetTree->ConstructWidget<UProgressBar>();
	Progress_Energy->SetBarFillType(EProgressBarFillType::BottomToTop);
	if (UOverlaySlot* FillSlot = UltOverlay->AddChildToOverlay(Progress_Energy)) {
		FillSlot->SetHorizontalAlignment(HAlign_Fill);
		FillSlot->SetVerticalAlignment(VAlign_Fill);
	}
	Img_UltimateReadyGlow = WidgetTree->ConstructWidget<UImage>();
	Img_UltimateReadyGlow->SetDesiredSizeOverride(FVector2D(UltDiameter + 12.f, UltDiameter + 12.f));
	if (UTexture2D* RingTex = ResolveTexture(nullptr, TEXT("BattleHUD_Icons/T_Battle_SkillFrame_Selected")))
		Img_UltimateReadyGlow->SetBrushFromTexture(RingTex, false);
	if (UOverlaySlot* GlowSlot = UltOverlay->AddChildToOverlay(Img_UltimateReadyGlow)) {
		GlowSlot->SetHorizontalAlignment(HAlign_Fill);
		GlowSlot->SetVerticalAlignment(VAlign_Fill);
		GlowSlot->SetPadding(FMargin(-6.f));
	}
	UltBox->SetContent(UltOverlay);
	Btn_Ultimate->SetContent(UltBox);
	if (UButtonSlot* BtnSlot = Cast<UButtonSlot>(Btn_Ultimate->GetContentSlot())) {
		BtnSlot->SetPadding(FMargin(0.f));
		BtnSlot->SetHorizontalAlignment(HAlign_Fill);
		BtnSlot->SetVerticalAlignment(VAlign_Fill);
	}
	Place(Btn_Ultimate, {150.f, 26.f}, {UltDiameter, UltDiameter});

	// 第 2 层：左侧纯透明底半身立绘（底边紧贴血条，HitTestInvisible 绝不遮挡大招按钮点击）
	Img_Portrait = WidgetTree->ConstructWidget<UImage>();
	Img_Portrait->SetDesiredSizeOverride(FVector2D(196.f, 196.f));
	Img_Portrait->SetVisibility(ESlateVisibility::HitTestInvisible);
	Place(Img_Portrait, {0.f, -14.f}, {196.f, 196.f});

	// 第 3 层：右上黑底金边 1~4 快捷键标
	auto* KeyBadge = WidgetTree->ConstructWidget<UBorder>();
	KeyBadge->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.01f, 0.012f, 0.02f, 0.96f), 16.f, FLinearColor(0.95f, 0.78f, 0.35f, 1.f), 1.6f));
	KeyBadge->SetHorizontalAlignment(HAlign_Center);
	KeyBadge->SetVerticalAlignment(VAlign_Center);
	KeyBadge->SetPadding(FMargin(0.f));
	KeyBadge->SetVisibility(ESlateVisibility::HitTestInvisible);
	Text_ShortcutKey = MakeText(16, ETextJustify::Center);
	Text_ShortcutKey->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.88f, 0.56f, 1.f)));
	KeyBadge->SetContent(Text_ShortcutKey);
	Place(KeyBadge, {244.f, 22.f}, {32.f, 32.f});

	// 角色名 + 右对齐 HP 纯数字（紧贴血条上方）
	Text_UnitName = MakeText(16, ETextJustify::Left);
	Place(Text_UnitName, {10.f, 152.f}, {130.f, 24.f});

	Text_HPValue = MakeText(24, ETextJustify::Right);
	Place(Text_HPValue, {154.f, 144.f}, {122.f, 32.f});

	// 青色梯度 HP 血条
	Progress_HP = WidgetTree->ConstructWidget<UProgressBar>();
	{
		FProgressBarStyle HPStyle = Progress_HP->GetWidgetStyle();
		HPStyle.BackgroundImage = FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.03f, 0.06f, 0.88f), 2.f, FLinearColor(0.f, 0.f, 0.f, 0.95f), 1.2f);
		HPStyle.FillImage = FSlateRoundedBoxBrush(FLinearColor(0.26f, 0.96f, 0.90f, 1.f), 1.5f);
		Progress_HP->SetWidgetStyle(HPStyle);
		Progress_HP->SetFillColorAndOpacity(FLinearColor::White);
	}
	Place(Progress_HP, {8.f, 178.f}, {268.f, 12.f});

	// 血条下方 Buff 图标栏
	Box_BuffIcons = WidgetTree->ConstructWidget<UHorizontalBox>();
	Place(Box_BuffIcons, {8.f, 194.f}, {268.f, 30.f});

	// 保留但隐藏旧文本控件满足兼容
	Text_EnergyValue = MakeText(12);
	Text_EnergyValue->SetVisibility(ESlateVisibility::Collapsed);
	Text_UltimateLabel = MakeText(12);
	Text_UltimateLabel->SetVisibility(ESlateVisibility::Collapsed);
	Text_BuffSummary = MakeText(12);
	Text_BuffSummary->SetVisibility(ESlateVisibility::Collapsed);
}

void UAllyStatusCardWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (Btn_Ultimate != nullptr) {
		Btn_Ultimate->OnClicked.AddUniqueDynamic(this, &UAllyStatusCardWidget::HandleUltimateButtonClicked);
	}
	RefreshDisplay();
}

void UAllyStatusCardWidget::NativeDestruct()
{
	if (Btn_Ultimate != nullptr) {
		Btn_Ultimate->OnClicked.RemoveDynamic(this, &UAllyStatusCardWidget::HandleUltimateButtonClicked);
	}
	UnbindCurrentUnit();

	Super::NativeDestruct();
}

//绑定本卡片对应的角色
void UAllyStatusCardWidget::BindUnit(ABattleUnit* InUnit)
{
	UnbindCurrentUnit();
	BoundUnit = InUnit;
	if (IsValid(BoundUnit)) {
		BoundUnit->OnStatsChanged.AddUniqueDynamic(this, &UAllyStatusCardWidget::HandleUnitStatsChanged);
		BoundUnit->OnUnitDied.AddUniqueDynamic(this, &UAllyStatusCardWidget::HandleUnitDied);
	}
	RefreshDisplay();
}

//解绑旧单位的委托
void UAllyStatusCardWidget::UnbindCurrentUnit()
{
	if (IsValid(BoundUnit)) {
		BoundUnit->OnStatsChanged.RemoveDynamic(this, &UAllyStatusCardWidget::HandleUnitStatsChanged);
		BoundUnit->OnUnitDied.RemoveDynamic(this, &UAllyStatusCardWidget::HandleUnitDied);
	}
	BoundUnit = nullptr;
}

//本角色当前状态视觉标记
void UAllyStatusCardWidget::SetCardTurnState(bool bInIsActiveTurn, bool bInIsUltimateQueued,bool bInIsBattleEnded)
{
	bIsActiveTurn = bInIsActiveTurn;
	bIsUltimateQueued = bInIsUltimateQueued;
	bIsBattleEnded = bInIsBattleEnded;
	RefreshDisplay();
}

//设置快捷键编号（1~4）
void UAllyStatusCardWidget::SetShortcutNumber(int32 InNumber)
{
	ShortcutNumber = InNumber;
	if (Text_ShortcutKey != nullptr && ShortcutNumber > 0)
		Text_ShortcutKey->SetText(FText::AsNumber(ShortcutNumber));
}

//获取本卡片绑定的单位指针
ABattleUnit* UAllyStatusCardWidget::GetBoundUnit() const
{
	return BoundUnit.Get();
}


//刷新卡片上的数值显示
void UAllyStatusCardWidget::RefreshDisplay()
{
	if (!IsValid(BoundUnit))
		return;

	if (Text_ShortcutKey != nullptr && ShortcutNumber > 0)
		Text_ShortcutKey->SetText(FText::AsNumber(ShortcutNumber));

	const FString Suffix = ResolveAllyCardSuffix(BoundUnit->UnitData);

	//角色名与头像
	if (Text_UnitName != nullptr)
		Text_UnitName->SetText(BoundUnit->GetUnitName());
	if (Img_Portrait != nullptr) {
		UTexture2D* PortraitTex = (BoundUnit->UnitData != nullptr) ? BoundUnit->UnitData->Portrait.Get() : nullptr;
		if (PortraitTex == nullptr && !Suffix.IsEmpty())
			PortraitTex = ResolveTexture(nullptr, FString::Printf(TEXT("Character_Portraits/T_BattleCard_%s"), *Suffix));
		if (PortraitTex == nullptr && !Suffix.IsEmpty())
			PortraitTex = ResolveTexture(nullptr, FString::Printf(TEXT("Character_Portraits/T_Portrait_%s"), *Suffix));
		if (PortraitTex != nullptr) {
			Img_Portrait->SetBrushFromTexture(PortraitTex, false);
			Img_Portrait->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else {
			Img_Portrait->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// 终结技图标（用于星铁式圆形液面充能）
	UTexture2D* UltIcon = nullptr;
	if (const USkillDataAsset* UltSkill = BoundUnit->GetUltimateSkill())
		UltIcon = UltSkill->SkillIcon.Get();
	if (UltIcon == nullptr && BoundUnit->UnitData != nullptr)
		UltIcon = BoundUnit->UnitData->ExploreUltimateIcon.Get();
	if (UltIcon == nullptr && !Suffix.IsEmpty())
		UltIcon = ResolveTexture(nullptr, FString::Printf(TEXT("Ultimate_Icons/T_Ultimate_%s"), *Suffix));

	const bool bUseStyledCard = (Img_UltimateDim != nullptr);
	if (Img_UltimateDim != nullptr) {
		if (UltIcon != nullptr) {
			Img_UltimateDim->SetBrushFromTexture(UltIcon, false);
			Img_UltimateDim->SetColorAndOpacity(FLinearColor(0.38f, 0.38f, 0.42f, 0.92f));
			Img_UltimateDim->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else {
			Img_UltimateDim->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// 血量条与血量文本
	const float HPPercent = (BoundUnit->MaxHP > 0.0f) ? FMath::Clamp(BoundUnit->CurrentHP / BoundUnit->MaxHP, 0.0f, 1.0f) : 0.0f;
	if (Progress_HP != nullptr)
		Progress_HP->SetPercent(HPPercent);
	if (Text_HPValue != nullptr) {
		if (bUseStyledCard)
			Text_HPValue->SetText(FText::AsNumber(FMath::CeilToInt(BoundUnit->CurrentHP)));
		else
			Text_HPValue->SetText(FText::FromString(FString::Printf(TEXT("HP: %d / %d"), FMath::CeilToInt(BoundUnit->CurrentHP), FMath::CeilToInt(BoundUnit->MaxHP))));
	}

	// 能量条与能量文本（新版卡片直接用大招贴图作为 Bottom-to-Top 填充画刷）
	const float EnergyPercent = (BoundUnit->MaxEnergy > 0.0f) ? FMath::Clamp(BoundUnit->CurrentEnergy / BoundUnit->MaxEnergy, 0.0f, 1.0f) : 0.0f;
	if (Progress_Energy != nullptr) {
		if (bUseStyledCard && UltIcon != nullptr) {
			FProgressBarStyle Style = Progress_Energy->GetWidgetStyle();
			Style.BackgroundImage.DrawAs = ESlateBrushDrawType::NoDrawType;
			Style.FillImage.SetResourceObject(UltIcon);
			Style.FillImage.DrawAs = ESlateBrushDrawType::Image;
			Style.FillImage.TintColor = FSlateColor(FLinearColor::White);
			Progress_Energy->SetWidgetStyle(Style);
			Progress_Energy->SetBarFillType(EProgressBarFillType::BottomToTop);
			Progress_Energy->SetFillColorAndOpacity(FLinearColor::White);
		}
		Progress_Energy->SetPercent(EnergyPercent);
	}
	if (Text_EnergyValue != nullptr)
		Text_EnergyValue->SetText(FText::FromString(FString::Printf(TEXT("EP: %d / %d"), FMath::FloorToInt(BoundUnit->CurrentEnergy), FMath::FloorToInt(BoundUnit->MaxEnergy))));

	//大招按钮状态与文字
	const bool bCanClickUlt = !bIsBattleEnded && BoundUnit->bIsAlive && BoundUnit->CanCastUltimate() && !bIsUltimateQueued;
	if (Btn_Ultimate != nullptr)
		Btn_Ultimate->SetIsEnabled(bCanClickUlt);

	if (Img_UltimateReadyGlow != nullptr)
		Img_UltimateReadyGlow->SetVisibility(bCanClickUlt ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);

	if (Text_UltimateLabel != nullptr) {
		if (!BoundUnit->bIsAlive)
			Text_UltimateLabel->SetText(FText::FromString(TEXT("已阵亡")));
		else if(bIsUltimateQueued)
			Text_UltimateLabel->SetText(FText::FromString(TEXT("排队中")));
		else if(bCanClickUlt)
			Text_UltimateLabel->SetText(FText::FromString(TEXT("大招就绪!")));
		else
			Text_UltimateLabel->SetText(FText::FromString(TEXT("能量不足")));
	}

	//Buff 图标栏（新版）+ 文本回退（旧版）
	if (Box_BuffIcons != nullptr) {
		Box_BuffIcons->ClearChildren();
		for (const FBuffInstance& Buff : BoundUnit->ActiveBuffs) {
			UTexture2D* BuffTex = nullptr;
			switch (Buff.StatType)
			{
			case EBuffStatType::AttackPercent:
				BuffTex = BuffIcon_Attack.Get();
				break;
			case EBuffStatType::DefensePercent:
				BuffTex = BuffIcon_Defense.Get();
				break;
			case EBuffStatType::SpeedFlat:
				BuffTex = BuffIcon_Speed.Get();
				break;
			default:
				break;
			}
			if (BuffTex != nullptr) {
				UImage* IconImg = NewObject<UImage>(this);
				IconImg->SetBrushFromTexture(BuffTex, false);
				IconImg->SetDesiredSizeOverride(FVector2D(30.0f, 30.0f));
				if (UHorizontalBoxSlot* IconSlot = Box_BuffIcons->AddChildToHorizontalBox(IconImg))
					IconSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
			}
		}
	}

	if (Text_BuffSummary != nullptr) {
		if (BoundUnit->ActiveBuffs.IsEmpty())
			Text_BuffSummary->SetText(FText::FromString(TEXT("Buff: 无")));
		else {
			FString BuffText;
			for (const FBuffInstance& Buff : BoundUnit->ActiveBuffs)
				BuffText += FString::Printf(TEXT("%s(%d)"), *Buff.BuffName.ToString(), Buff.RemainingTurns);
			Text_BuffSummary->SetText(FText::FromString(BuffText));
		}
	}

	//边框高亮与当前回合微抬效果
	SetRenderTranslation(FVector2D(0.0f, (bIsActiveTurn && BoundUnit->bIsAlive) ? -10.0f : 0.0f));

	if (Border_TurnHighlight != nullptr) {
		FLinearColor Color;
		if (!BoundUnit->bIsAlive)
			Color = FLinearColor(0.35f, 0.1f, 0.1f, 0.7f); //深红灰
		else if (bUseStyledCard)
			Color = bIsActiveTurn ? FLinearColor(0.95f, 0.78f, 0.18f, 0.35f) : FLinearColor::Transparent;
		else if (bIsActiveTurn)
			Color = FLinearColor(0.95f, 0.78f, 0.18f, 1.0f); //金黄色
		else
			Color = FLinearColor(0.15f, 0.18f, 0.22f, 0.85f); //深灰底色

		Border_TurnHighlight->SetBrushColor(Color);
	}
}


//监听绑定单位属性变化
void UAllyStatusCardWidget::HandleUnitStatsChanged(ABattleUnit* Unit)
{
	RefreshDisplay();
}

//监听绑定单位阵亡
void UAllyStatusCardWidget::HandleUnitDied(ABattleUnit* Unit)
{
	RefreshDisplay();
}

//监听 UMG 大招按钮
void UAllyStatusCardWidget::HandleUltimateButtonClicked()
{
	if (IsValid(BoundUnit) && BoundUnit->bIsAlive)
		OnAllyCardUltimateClicked.Broadcast(BoundUnit);
}
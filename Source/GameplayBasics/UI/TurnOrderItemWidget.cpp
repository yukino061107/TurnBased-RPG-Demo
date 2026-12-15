#include "UI/TurnOrderItemWidget.h"
#include "Battle/BattleUnit.h"
#include "Data/BattleUnitDataAsset.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/Border.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"

namespace
{
	FString ResolveTurnOrderPortraitPath(const UBattleUnitDataAsset* Data)
	{
		if (!IsValid(Data))
			return FString();
		const FName Name = Data->GetFName();
		if (Name == FName(TEXT("DA_Unit_Ally_Buffer")))    return TEXT("Character_Portraits/T_Portrait_Xing");
		if (Name == FName(TEXT("DA_Unit_Ally_SingleDPS"))) return TEXT("Character_Portraits/T_Portrait_Firefly");
		if (Name == FName(TEXT("DA_Unit_Ally_AOEDPS")))    return TEXT("Character_Portraits/T_Portrait_Acheron");
		if (Name == FName(TEXT("DA_Unit_Ally_Healer")))    return TEXT("Character_Portraits/T_Portrait_Hyacine");
		return FString();
	}
}

UTexture2D* UTurnOrderItemWidget::ResolveTexture(UTexture2D* Configured, const FString& RelativePath)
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

void UTurnOrderItemWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!IsValid(WidgetTree) || IsDesignTime())
		return;
	if (Img_FrameBackground == nullptr)
		BuildTurnOrderLayout();
	AllyFrameTexture = ResolveTexture(AllyFrameTexture, TEXT("BattleHUD_Icons/T_TurnOrder_Frame_Ally"));
	EnemyFrameTexture = ResolveTexture(EnemyFrameTexture, TEXT("BattleHUD_Icons/T_TurnOrder_Frame_Enemy"));
}

void UTurnOrderItemWidget::BuildTurnOrderLayout()
{
	auto* RootSize = WidgetTree->ConstructWidget<USizeBox>();
	RootSize->SetWidthOverride(196.f);
	RootSize->SetHeightOverride(86.f);
	WidgetTree->RootWidget = RootSize;

	auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	Canvas->SetClipping(EWidgetClipping::Inherit);
	RootSize->SetContent(Canvas);

	auto Place = [&](UWidget* Child, FVector2D Pos, FVector2D Size) {
		if (UCanvasPanelSlot* CanvasSlot = Canvas->AddChildToCanvas(Child)) {
			CanvasSlot->SetPosition(Pos);
			CanvasSlot->SetSize(Size);
		}
	};

	Img_FrameBackground = WidgetTree->ConstructWidget<UImage>();
	Place(Img_FrameBackground, {0.f, 0.f}, {196.f, 86.f});

	Border_Highlight = WidgetTree->ConstructWidget<UBorder>();
	Border_Highlight->SetBrushColor(FLinearColor::Transparent);
	Place(Border_Highlight, {0.f, 0.f}, {196.f, 86.f});

	// 角色头像底部贴齐底框下沿(y≈81)，因原图顶部有 ~22% 透明留白，放大至 122x122 并上移至 y=-38，使头顶自然破出上边框
	Img_Portrait = WidgetTree->ConstructWidget<UImage>();
	Place(Img_Portrait, {28.f, -38.f}, {122.f, 122.f});

	Text_UnitName = WidgetTree->ConstructWidget<UTextBlock>();
	{
		FSlateFontInfo Font = Text_UnitName->GetFont();
		Font.Size = 13;
		Font.OutlineSettings.OutlineSize = 1;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.9f);
		Text_UnitName->SetFont(Font);
		Text_UnitName->SetJustification(ETextJustify::Right);
		Text_UnitName->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.95f, 0.98f, 0.95f)));
	}
	Place(Text_UnitName, {104.f, 10.f}, {78.f, 22.f});

	Text_ActionValue = WidgetTree->ConstructWidget<UTextBlock>();
	{
		FSlateFontInfo Font = Text_ActionValue->GetFont();
		Font.Size = 18;
		Font.OutlineSettings.OutlineSize = 2;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.92f);
		Text_ActionValue->SetFont(Font);
		Text_ActionValue->SetJustification(ETextJustify::Right);
		Text_ActionValue->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	}
	Place(Text_ActionValue, {106.f, 52.f}, {76.f, 28.f});
}

void UTurnOrderItemWidget::SetupUltimateRow(ABattleUnit* Unit, const FText& Status, double SlideStart)
{
	if (!IsValid(Unit))
		return;

	FTurnPreviewEntry Entry;
	Entry.Unit = Unit;
	Entry.UnitName = Unit->GetUnitName();
	Entry.Team = Unit->Team;
	Entry.bIsCurrent = true;
	SetupFromPreviewEntry(Entry);
	if (Text_ActionValue != nullptr) {
		FSlateFontInfo Font = Text_ActionValue->GetFont();
		Font.Size = 13;
		Text_ActionValue->SetFont(Font);
		Text_ActionValue->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.88f, 0.52f, 1.f)));
		Text_ActionValue->SetText(Status);
	}
	SlideStartTime = SlideStart;
}

void UTurnOrderItemWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (SlideStartTime < 0.0)
		return;
	const double Remaining = FMath::Clamp(1.0 - (FPlatformTime::Seconds() - SlideStartTime) / 0.18, 0.0, 1.0);
	// 让剩余预约与主条一起左移，避免滑入时互相遮挡。
	UWidget* MovingRow = Cast<UOverlay>(GetParent());
	if (!MovingRow)
		MovingRow = this;
	MovingRow->SetRenderTranslation(FVector2D(MyGeometry.GetLocalSize().X * Remaining * Remaining, 0.0));
	if (Remaining <= 0.0)
		SlideStartTime = -1.0;
}

void UTurnOrderItemWidget::SetupFromPreviewEntry(const FTurnPreviewEntry& Entry)
{
	if (Text_UnitName != nullptr)
		Text_UnitName->SetText(Entry.UnitName);

	UTexture2D* FrameTex = (Entry.Team == EBattleTeam::Ally) ? AllyFrameTexture.Get() : EnemyFrameTexture.Get();
	const bool bUseStyledFrame = (Img_FrameBackground != nullptr && FrameTex != nullptr);
	if (bUseStyledFrame) {
		Img_FrameBackground->SetBrushFromTexture(FrameTex, false);
		Img_FrameBackground->SetColorAndOpacity(Entry.bIsCurrent
			? FLinearColor(1.22f, 1.16f, 1.0f, 1.0f)
			: FLinearColor::White);
		Img_FrameBackground->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	if (Text_ActionValue != nullptr) {
		FSlateFontInfo Font = Text_ActionValue->GetFont();
		Font.Size = 18;
		Text_ActionValue->SetFont(Font);
		Text_ActionValue->SetColorAndOpacity(FSlateColor(FLinearColor::White));

		const int32 RoundAV = FMath::RoundToInt(Entry.ActionValue);
		if (bUseStyledFrame) {
			Text_ActionValue->SetText(FText::AsNumber(Entry.bIsCurrent ? 0 : RoundAV));
		}
		else {
			const FString AVText = Entry.bIsCurrent ? TEXT("行动中(0)") : FString::Printf(TEXT("AV: %d"), RoundAV);
			Text_ActionValue->SetText(FText::FromString(AVText));
		}
	}

	if (Img_Portrait != nullptr) {
		UTexture2D* PortraitTex = nullptr;
		if (IsValid(Entry.Unit) && Entry.Unit->UnitData != nullptr) {
			PortraitTex = Entry.Unit->UnitData->TurnOrderPortrait != nullptr
				? Entry.Unit->UnitData->TurnOrderPortrait.Get()
				: Entry.Unit->UnitData->Portrait.Get();
			if (PortraitTex == nullptr)
				PortraitTex = ResolveTexture(nullptr, ResolveTurnOrderPortraitPath(Entry.Unit->UnitData));
		}
		if (PortraitTex != nullptr) {
			Img_Portrait->SetBrushFromTexture(PortraitTex, false);
			Img_Portrait->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else {
			Img_Portrait->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (Text_UnitName != nullptr && bUseStyledFrame) {
		// 有头像的我方条目隐藏名字避免重叠，无头像的敌方条目保留名称方便识别
		const bool bHasPortrait = (Img_Portrait != nullptr && Img_Portrait->GetVisibility() != ESlateVisibility::Collapsed);
		Text_UnitName->SetVisibility(bHasPortrait ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}

	if (Border_Highlight != nullptr) {
		if (bUseStyledFrame) {
			// 异形底框模式下绝不绘制矩形色块，避免遮挡圆角与左侧凹槽
			Border_Highlight->SetBrushColor(FLinearColor::Transparent);
		}
		else if (Entry.bIsCurrent) {
			Border_Highlight->SetBrushColor(FLinearColor(0.95f, 0.78f, 0.2f, 0.9f));
		}
		else {
			FLinearColor TeamColor = (Entry.Team == EBattleTeam::Ally)
				? FLinearColor(0.15f, 0.45f, 0.85f, 0.85f)
				: FLinearColor(0.75f, 0.2f, 0.2f, 0.85f);
			Border_Highlight->SetBrushColor(TeamColor);
		}
	}

	SetRenderScale(Entry.bIsCurrent ? FVector2D(1.06f, 1.06f) : FVector2D(1.0f, 1.0f));
	SetRenderTranslation(Entry.bIsCurrent ? FVector2D(8.0f, 0.0f) : FVector2D::ZeroVector);
}

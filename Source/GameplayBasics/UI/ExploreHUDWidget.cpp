#include "UI/ExploreHUDWidget.h"
#include "Explore/GameplayGameInstance.h"
#include "Data/BattleUnitDataAsset.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Engine/Texture2D.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"

namespace
{
	struct FExploreArt
	{
		const TCHAR* Asset;
		const TCHAR* Suffix;
		const TCHAR* Element;
		const TCHAR* Tag;
		const TCHAR* NormalElementIcon;     //普攻下方属性图标名（对应 Assets_Export/Element_Icons/T_Element_*.png）
		const TCHAR* TechniqueElementIcon;  //秘技下方属性图标名（为空时显示文字 Tag，如“辅助”、“回复”）
	};

	const FExploreArt& GetExploreArt(const UBattleUnitDataAsset* Data)
	{
		static const FExploreArt Art[] = {
			{ TEXT("DA_Unit_Ally_Buffer"),    TEXT("Xing"),    TEXT("虚数"), TEXT("辅助"), TEXT("Imaginary"), TEXT("") },
			{ TEXT("DA_Unit_Ally_SingleDPS"), TEXT("Firefly"), TEXT("火"),   TEXT("火"),   TEXT("Fire"),      TEXT("Fire") },
			{ TEXT("DA_Unit_Ally_AOEDPS"),    TEXT("Acheron"), TEXT("雷"),   TEXT("雷"),   TEXT("Lightning"), TEXT("Lightning") },
			{ TEXT("DA_Unit_Ally_Healer"),    TEXT("Hyacine"), TEXT("风"),   TEXT("回复"), TEXT("Wind"),      TEXT("") }
		};
		static const FExploreArt Empty = { TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT("") };
		if (IsValid(Data)) {
			for (const auto& Row : Art)
				if (Data->GetFName() == FName(Row.Asset))
					return Row;
		}
		return Empty;
	}

	void PlaceExploreWidget(UCanvasPanel* Panel, UWidget* Child, FVector2D Position, FVector2D Size,
		FVector2D Anchor = FVector2D::ZeroVector, FVector2D Pivot = FVector2D::ZeroVector)
	{
		if (!IsValid(Panel) || !IsValid(Child))
			return;
		if (UCanvasPanelSlot* Layout = Panel->AddChildToCanvas(Child)) {
			Layout->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
			Layout->SetAlignment(Pivot);
			Layout->SetPosition(Position);
			Layout->SetSize(Size);
		}
	}

	void SetExploreIcon(UImage* Image, UTexture2D* Texture, UTextBlock* Fallback = nullptr)
	{
		const bool bShow = IsValid(Image) && IsValid(Texture);
		if (IsValid(Image)) {
			Image->SetBrushFromTexture(bShow ? Texture : nullptr, false);
			Image->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		}
		if (IsValid(Fallback))
			Fallback->SetVisibility(bShow ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	void SetExploreLabel(UTextBlock* Label, const FText& Value)
	{
		if (!IsValid(Label))
			return;
		Label->SetText(Value);
		Label->SetVisibility(Value.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		if (UBorder* Caption = Cast<UBorder>(Label->GetParent()); IsValid(Caption) && Caption->GetFName().ToString().StartsWith(TEXT("ExploreTag_")))
			Caption->SetVisibility(Label->GetVisibility());
	}

	void SetExploreBadge(UImage* BadgeIcon, UTexture2D* IconTexture, UTextBlock* BadgeLabel, const FText& LabelValue)
	{
		const bool bHasIcon = IsValid(BadgeIcon) && IsValid(IconTexture);
		const bool bHasText = !bHasIcon && !LabelValue.IsEmpty();

		if (IsValid(BadgeIcon)) {
			BadgeIcon->SetBrushFromTexture(bHasIcon ? IconTexture : nullptr, false);
			BadgeIcon->SetVisibility(bHasIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
		if (IsValid(BadgeLabel)) {
			BadgeLabel->SetText(LabelValue);
			BadgeLabel->SetVisibility(bHasText ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}

		//向上查找 ExploreTag_* 胶囊容器控制整体显隐
		UWidget* Anchor = IsValid(BadgeLabel) ? static_cast<UWidget*>(BadgeLabel) : static_cast<UWidget*>(BadgeIcon);
		for (UWidget* Parent = IsValid(Anchor) ? Anchor->GetParent() : nullptr; IsValid(Parent); Parent = Parent->GetParent()) {
			if (UBorder* Caption = Cast<UBorder>(Parent); IsValid(Caption) && Caption->GetFName().ToString().StartsWith(TEXT("ExploreTag_"))) {
				Caption->SetVisibility((bHasIcon || bHasText) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
				break;
			}
		}
	}
}

UTexture2D* UExploreHUDWidget::ResolveExploreTexture(UTexture2D* Configured, const FString& RelativePath)
{
	if (IsValid(Configured))
		return Configured;
	if (RelativePath.IsEmpty())
		return nullptr;
	if (const auto* Cached = ExploreTextures.Find(RelativePath))
		return Cached->Get();
	const FString File = FPaths::Combine(FPaths::ProjectDir(), TEXT("Assets_Export"), RelativePath + TEXT(".png"));
	UTexture2D* Texture = FImageUtils::ImportFileAsTexture2D(File);
	if (!IsValid(Texture))
		UE_LOG(LogTemp, Warning, TEXT("[ExploreHUD] 缺少贴图 %s"), *File);
	ExploreTextures.Add(RelativePath, Texture);
	return Texture;
}

void UExploreHUDWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!IsValid(WidgetTree) || IsDesignTime())
		return;
	// 完整的设计器布局优先。旧版蓝图只在本次运行实例中补齐排版。
	if (!Img_ExploreNormal || !Img_ExploreTechnique || !Img_MemberUltimate1)
		BuildExploreLayout();
	ExploreSprintIcon = ResolveExploreTexture(ExploreSprintIcon, TEXT("ExploreHUD_Icons/T_Explore_Sprint"));
	TechniquePointEmpty = ResolveExploreTexture(TechniquePointEmpty, TEXT("TechniquePoints/T_TechniquePoint_Empty"));
	TechniquePointFull = ResolveExploreTexture(TechniquePointFull, TEXT("TechniquePoints/T_TechniquePoint_Full"));
	TechniquePointActive = ResolveExploreTexture(TechniquePointActive, TEXT("TechniquePoints/T_TechniquePoint_Active"));
}

void UExploreHUDWidget::BuildExploreLayout()
{
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	Root->SetVisibility(ESlateVisibility::HitTestInvisible);
	const FVector2D Center(0.5, 0.5);
	const FLinearColor Gold(1.f, 0.78f, 0.35f);
	auto MakeText = [this](const FText& Value, int32 Size) {
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Font.OutlineSettings.OutlineSize = Size >= 18 ? 2 : 1;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.85f);
		Text->SetFont(Font);
		Text->SetText(Value);
		Text->SetJustification(ETextJustify::Center);
		Text->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		return Text;
	};
	auto Key = [&](UCanvasPanel* Panel, FVector2D Position, FString Value, float Width) {
		auto* Frame = WidgetTree->ConstructWidget<UBorder>();
		Frame->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.008f, 0.009f, 0.014f, 0.96f), 16.f, Gold, 1.25f));
		Frame->SetPadding(FMargin(0.f));
		Frame->SetVerticalAlignment(VAlign_Center);
		auto* Label = MakeText(FText::FromString(Value), Value.Len() > 1 ? 12 : 16);
		Label->SetColorAndOpacity(FSlateColor(Gold));
		Frame->SetContent(Label);
		PlaceExploreWidget(Panel, Frame, Position, {Width, 32}, {}, Center);
	};
	auto* Party = WidgetTree->ConstructWidget<UVerticalBox>();
	PlaceExploreWidget(Root, Party, {-48, 72}, {376, 468}, {1, 0}, {1, 0});
	TObjectPtr<UBorder>* Rows[] = { &Border_Member1, &Border_Member2, &Border_Member3, &Border_Member4 };
	TObjectPtr<UTextBlock>* Names[] = { &Text_MemberName1, &Text_MemberName2, &Text_MemberName3, &Text_MemberName4 };
	TObjectPtr<UImage>* Faces[] = { &Img_MemberPortrait1, &Img_MemberPortrait2, &Img_MemberPortrait3, &Img_MemberPortrait4 };
	TObjectPtr<UImage>* Ults[] = { &Img_MemberUltimate1, &Img_MemberUltimate2, &Img_MemberUltimate3, &Img_MemberUltimate4 };
	TObjectPtr<UProgressBar>* Bars[] = { &Progress_MemberHP1, &Progress_MemberHP2, &Progress_MemberHP3, &Progress_MemberHP4 };
	TObjectPtr<UImage>* TechBuffs[] = { &Img_MemberTechBuff1, &Img_MemberTechBuff2, &Img_MemberTechBuff3, &Img_MemberTechBuff4 };
	for (int32 I = 0; I < 4; ++I) {
		auto* Row = WidgetTree->ConstructWidget<UBorder>();
		*Rows[I] = Row;
		Row->SetPadding(FMargin(0.f));
		if (auto* PartySlot = Party->AddChildToVerticalBox(Row))
			PartySlot->SetPadding(FMargin(0, 0, 0, I < 3 ? 12 : 0));
		auto* Bounds = WidgetTree->ConstructWidget<USizeBox>();
		Bounds->SetHeightOverride(108);
		Row->SetContent(Bounds);
		auto* Panel = WidgetTree->ConstructWidget<UCanvasPanel>();
		Bounds->SetContent(Panel);
		auto* TechBuffImg = WidgetTree->ConstructWidget<UImage>();
		TechBuffImg->SetVisibility(ESlateVisibility::Collapsed);
		*TechBuffs[I] = TechBuffImg;
		PlaceExploreWidget(Panel, TechBuffImg, {4, 34}, {48, 48});
		auto* Face = WidgetTree->ConstructWidget<UImage>();
		*Faces[I] = Face;
		PlaceExploreWidget(Panel, Face, {200, 0}, {108, 108});
		auto* NameText = MakeText(FText::GetEmpty(), 22);
		*Names[I] = NameText;
		NameText->SetJustification(ETextJustify::Right);
		PlaceExploreWidget(Panel, NameText, {60, 39}, {146, 38});
		auto* Bar = WidgetTree->ConstructWidget<UProgressBar>();
		*Bars[I] = Bar;
		//配置带 1px 深黑描边的深色底槽 + 亮青色血条填充，贴近原版崩铁右侧小队血条质感
		FProgressBarStyle BarStyle = Bar->GetWidgetStyle();
		BarStyle.BackgroundImage = FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.03f, 0.05f, 0.78f), 2.5f, FLinearColor(0.0f, 0.0f, 0.0f, 0.9f), 1.0f);
		BarStyle.FillImage = FSlateRoundedBoxBrush(FLinearColor(0.20f, 0.95f, 0.88f, 1.0f), 2.0f);
		Bar->SetWidgetStyle(BarStyle);
		Bar->SetFillColorAndOpacity(FLinearColor::White);
		Bar->SetPercent(1.0f);
		PlaceExploreWidget(Panel, Bar, {60, 84}, {146, 7});
		auto* Ult = WidgetTree->ConstructWidget<UImage>();
		*Ults[I] = Ult;
		PlaceExploreWidget(Panel, Ult, {278, 22}, {76, 76});
		Key(Panel, {352, 80}, FString::FromInt(I + 1), 32);
	}

	Panel_ExploreActions = WidgetTree->ConstructWidget<UCanvasPanel>();
	UCanvasPanel* Actions = Panel_ExploreActions;
	PlaceExploreWidget(Root, Actions, {-56, -42}, {360, 360}, {1, 1}, {1, 1});
	auto MouseKey = [&](UCanvasPanel* Panel, FVector2D Position, const TCHAR* IconRelPath, const TCHAR* FallbackText) {
		if (UTexture2D* MouseTex = ResolveExploreTexture(nullptr, IconRelPath)) {
			auto* MouseImg = WidgetTree->ConstructWidget<UImage>();
			MouseImg->SetBrushFromTexture(MouseTex, false);
			PlaceExploreWidget(Panel, MouseImg, Position, {34, 34}, {}, Center);
		}
		else {
			Key(Panel, Position, FallbackText, 48);
		}
	};
	auto Skill = [&](FVector2D Pos, TObjectPtr<UBorder>& IndicatorBorder, TObjectPtr<UImage>& Icon, TObjectPtr<UTextBlock>& Fallback,
		TObjectPtr<UImage>& ElementIcon, TObjectPtr<UTextBlock>& Tag, const TCHAR* Name, const TCHAR* Hotkey, const TCHAR* MouseIconPath = nullptr) {
		IndicatorBorder = WidgetTree->ConstructWidget<UBorder>();
		IndicatorBorder->SetPadding(FMargin(3.f));
		IndicatorBorder->SetBrush(FSlateRoundedBoxBrush(FLinearColor::Transparent, 76.f, FLinearColor::Transparent, 0.f));
		Icon = WidgetTree->ConstructWidget<UImage>();
		IndicatorBorder->SetContent(Icon);
		PlaceExploreWidget(Actions, IndicatorBorder, Pos, {152, 152}, {}, Center);
		Fallback = MakeText(FText::FromString(Name), 18);
		PlaceExploreWidget(Actions, Fallback, Pos, {96, 34}, {}, Center);

		//底部胶囊内用 Overlay 叠放属性图标与文字标签（有属性图标时显示图标，功能标签如“辅助/回复”显示文字）
		auto* BadgeOverlay = WidgetTree->ConstructWidget<UOverlay>();
		ElementIcon = WidgetTree->ConstructWidget<UImage>();
		auto* IconBox = WidgetTree->ConstructWidget<USizeBox>();
		IconBox->SetWidthOverride(24.f);
		IconBox->SetHeightOverride(24.f);
		IconBox->SetContent(ElementIcon);
		if (UOverlaySlot* IconSlot = BadgeOverlay->AddChildToOverlay(IconBox)) {
			IconSlot->SetHorizontalAlignment(HAlign_Center);
			IconSlot->SetVerticalAlignment(VAlign_Center);
		}
		Tag = MakeText(FText::GetEmpty(), 15);
		if (UOverlaySlot* TextSlot = BadgeOverlay->AddChildToOverlay(Tag)) {
			TextSlot->SetHorizontalAlignment(HAlign_Center);
			TextSlot->SetVerticalAlignment(VAlign_Center);
		}

		auto* Caption = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(*FString::Printf(TEXT("ExploreTag_%s"), Hotkey)));
		Caption->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.008f, 0.009f, 0.018f, 0.88f), 13.f));
		Caption->SetPadding(FMargin(8.f, 2.f));
		Caption->SetHorizontalAlignment(HAlign_Center);
		Caption->SetVerticalAlignment(VAlign_Center);
		Caption->SetContent(BadgeOverlay);
		PlaceExploreWidget(Actions, Caption, Pos + FVector2D(0, 64), {58, 30}, {}, Center);
		if (MouseIconPath != nullptr && *MouseIconPath)
			MouseKey(Actions, Pos + FVector2D(54, -52), MouseIconPath, Hotkey);
		else
			Key(Actions, Pos + FVector2D(56, -54), Hotkey, FCString::Strlen(Hotkey) > 1 ? 48 : 32);
	};
	Skill({94, 230}, Border_NormalIndicator, Img_ExploreNormal, Text_NormalFallback, Img_NormalElement, Text_NormalElement, TEXT("普攻"), TEXT("左键"), TEXT("ExploreHUD_Icons/T_Key_MouseLeft"));
	Skill({240, 108}, Border_TechniqueIndicator, Img_ExploreTechnique, Text_TechniqueFallback, Img_TechniqueElement, Text_TechniqueTag, TEXT("秘技"), TEXT("E"));
	Border_SprintIndicator = WidgetTree->ConstructWidget<UBorder>();
	Border_SprintIndicator->SetPadding(FMargin(3.f));
	Img_ExploreSprint = WidgetTree->ConstructWidget<UImage>();
	Border_SprintIndicator->SetContent(Img_ExploreSprint);
	PlaceExploreWidget(Actions, Border_SprintIndicator, {248, 278}, {114, 114}, {}, Center);
	Text_SprintFallback = MakeText(FText::FromString(TEXT("冲刺")), 17);
	PlaceExploreWidget(Actions, Text_SprintFallback, {248, 278}, {88, 32}, {}, Center);
	MouseKey(Actions, {294, 232}, TEXT("ExploreHUD_Icons/T_Key_MouseRight"), TEXT("右键"));
	Text_TechniqueCount = MakeText(FText::GetEmpty(), 24);
	PlaceExploreWidget(Actions, Text_TechniqueCount, {133, 88}, {60, 42}, {}, Center);
	TObjectPtr<UImage>* Points[] = { &Img_TechniquePoint1, &Img_TechniquePoint2, &Img_TechniquePoint3, &Img_TechniquePoint4, &Img_TechniquePoint5 };
	for (int32 I = 0; I < 5; ++I) {
		const double Angle = FMath::DegreesToRadians(195.0 + 18.75 * I);
		auto* Point = WidgetTree->ConstructWidget<UImage>();
		*Points[I] = Point;
		PlaceExploreWidget(Actions, Point, FVector2D(240, 108) + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * 66.0, {38, 38}, {}, Center);
	}
	Text_WalkRunToast = MakeText(FText::GetEmpty(), 18);
	PlaceExploreWidget(Root, Text_WalkRunToast, {0, 0}, {460, 44}, {0.5, 0.32}, Center);

	// 流萤滞空秘技专属右下角“下落”按钮容器（进入滞空态时替换常规 3 按钮显示）
	Panel_FireflyDiveAction = WidgetTree->ConstructWidget<UCanvasPanel>();
	Panel_FireflyDiveAction->SetVisibility(ESlateVisibility::Collapsed);
	PlaceExploreWidget(Root, Panel_FireflyDiveAction, {-116, -62}, {220, 220}, {1, 1}, {1, 1});

	Img_FireflyDiveBtn = WidgetTree->ConstructWidget<UImage>();
	if (UTexture2D* DiveBtnTex = ResolveExploreTexture(nullptr, TEXT("ExploreHUD_Icons/T_Explore_FireflyDiveBtn"))) {
		Img_FireflyDiveBtn->SetBrushFromTexture(DiveBtnTex, false);
	}
	PlaceExploreWidget(Panel_FireflyDiveAction, Img_FireflyDiveBtn, {110, 96}, {168, 168}, {}, Center);

	auto* DiveLabel = MakeText(FText::FromString(TEXT("下落")), 22);
	DiveLabel->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.96f, 0.90f, 1.0f)));
	PlaceExploreWidget(Panel_FireflyDiveAction, DiveLabel, {110, 186}, {120, 34}, {}, Center);
	MouseKey(Panel_FireflyDiveAction, {172, 34}, TEXT("ExploreHUD_Icons/T_Key_MouseLeft"), TEXT("左键"));

	// 流萤滞空秘技顶部中央提示条：“Δ指令 - 焦土陨击”
	Border_AerialTitle = WidgetTree->ConstructWidget<UBorder>();
	Border_AerialTitle->SetBrush(FSlateRoundedBoxBrush(
		FLinearColor(0.03f, 0.06f, 0.14f, 0.72f),
		18.f,
		FLinearColor(0.35f, 0.65f, 1.0f, 0.55f),
		1.5f
	));
	Border_AerialTitle->SetPadding(FMargin(28.f, 6.f));
	Border_AerialTitle->SetHorizontalAlignment(HAlign_Center);
	Border_AerialTitle->SetVerticalAlignment(VAlign_Center);
	auto* AerialTitleText = MakeText(FText::FromString(TEXT("Δ指令 - 焦土陨击")), 22);
	AerialTitleText->SetColorAndOpacity(FSlateColor(FLinearColor(0.96f, 0.98f, 1.0f, 1.0f)));
	Border_AerialTitle->SetContent(AerialTitleText);
	Border_AerialTitle->SetVisibility(ESlateVisibility::Collapsed);
	PlaceExploreWidget(Root, Border_AerialTitle, {0, 56}, {320, 46}, {0.5, 0.0}, {0.5, 0.0});
}

void UExploreHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();

	SetVisibility(ESlateVisibility::HitTestInvisible);
	UBorder* Members[] = { Border_Member1, Border_Member2, Border_Member3, Border_Member4 };
	for (int32 Index = 0; Index < 4; ++Index) {
		if (IsValid(Members[Index]))
			MemberOffsets[Index] = Members[Index]->GetRenderTransform().Translation;
	}
	HighlightedMember = INDEX_NONE;
	bRosterMoving = false;
	if (Text_WalkRunToast != nullptr)
		Text_WalkRunToast->SetVisibility(ESlateVisibility::Collapsed);
	if (!IsValid(BoundExploreCharacter)) {
		if(APlayerController* PC = GetOwningPlayer())
			if (AExploreCharacter* ExploreChar = Cast<AExploreCharacter>(PC->GetPawn())) {
				InitializeWithExploreCharacter(ExploreChar);
				return;
			}
	}
	RefreshAllUI();
}

void UExploreHUDWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(WalkRunToastTimerHandle);

	UnbindExploreCharacter();
	UBorder* Members[] = { Border_Member1, Border_Member2, Border_Member3, Border_Member4 };
	for (int32 Index = 0; Index < 4; ++Index) {
		if (IsValid(Members[Index]))
			Members[Index]->SetRenderTranslation(MemberOffsets[Index]);
	}
	Super::NativeDestruct();
}

void UExploreHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (bRosterMoving) {
		bRosterMoving = false;
		UBorder* Members[] = { Border_Member1, Border_Member2, Border_Member3, Border_Member4 };
		for (int32 Index = 0; Index < 4; ++Index) {
			UBorder* Member = Members[Index];
			if (!IsValid(Member))
				continue;
			const FVector2D Goal = MemberOffsets[Index] - FVector2D(Index == HighlightedMember ? LeaderOffset : 0.f, 0.f);
			const FVector2D Current = Member->GetRenderTransform().Translation;
			const FVector2D Next = FMath::Lerp(Current, Goal, 1.f - FMath::Exp(-24.f * InDeltaTime));
			const bool bSettled = Next.Equals(Goal, 0.15);
			Member->SetRenderTranslation(bSettled ? Goal : Next);
			bRosterMoving |= !bSettled;
		}
	}

	if (IsValid(Text_WalkRunToast) && Text_WalkRunToast->IsVisible() && GetWorld()) {
		const float Left = GetWorld()->GetTimerManager().GetTimerRemaining(WalkRunToastTimerHandle);
		Text_WalkRunToast->SetRenderOpacity(FMath::Clamp(Left / 0.25f, 0.f, 1.f));
	}

	if (NormalPressFlashRemaining > 0.0f || TechniquePressFlashRemaining > 0.0f) {
		NormalPressFlashRemaining = FMath::Max(0.0f, NormalPressFlashRemaining - InDeltaTime);
		TechniquePressFlashRemaining = FMath::Max(0.0f, TechniquePressFlashRemaining - InDeltaTime);
		RefreshActionPressFeedback();
	}
}

void UExploreHUDWidget::InitializeWithExploreCharacter(AExploreCharacter* InExploreCharacter)
{
	UnbindExploreCharacter();
	BoundExploreCharacter = InExploreCharacter;
	if (IsValid(BoundExploreCharacter)) {
		LastObservedMoveState = BoundExploreCharacter->MoveState;
		BoundExploreCharacter->OnExploreMemberChanged.AddUniqueDynamic(this, &UExploreHUDWidget::HandleExploreMemberChanged);
		BoundExploreCharacter->OnMoveStateChanged.AddUniqueDynamic(this, &UExploreHUDWidget::HandleMoveStateChanged);
		BoundExploreCharacter->OnAerialTechniqueStateChanged.AddUniqueDynamic(this, &UExploreHUDWidget::HandleAerialTechniqueStateChanged);
		BoundExploreCharacter->OnExploreActionFeedback.AddUniqueDynamic(this, &UExploreHUDWidget::HandleExploreActionFeedback);
	}
	if (UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance())) {
		GI->OnTechniquePointsChanged.AddUniqueDynamic(this, &UExploreHUDWidget::HandleTechniquePointsChanged);
		GI->OnPendingTechniqueBuffsChanged.AddUniqueDynamic(this, &UExploreHUDWidget::HandlePendingTechniqueBuffsChanged);
	}
	RefreshAllUI();
}

void UExploreHUDWidget::UnbindExploreCharacter()
{
	if (UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance())) {
		GI->OnTechniquePointsChanged.RemoveDynamic(this, &UExploreHUDWidget::HandleTechniquePointsChanged);
		GI->OnPendingTechniqueBuffsChanged.RemoveDynamic(this, &UExploreHUDWidget::HandlePendingTechniqueBuffsChanged);
	}
	if (IsValid(BoundExploreCharacter)) {
		BoundExploreCharacter->OnExploreMemberChanged.RemoveDynamic(this, &UExploreHUDWidget::HandleExploreMemberChanged);
		BoundExploreCharacter->OnMoveStateChanged.RemoveDynamic(this, &UExploreHUDWidget::HandleMoveStateChanged);
		BoundExploreCharacter->OnAerialTechniqueStateChanged.RemoveDynamic(this, &UExploreHUDWidget::HandleAerialTechniqueStateChanged);
		BoundExploreCharacter->OnExploreActionFeedback.RemoveDynamic(this, &UExploreHUDWidget::HandleExploreActionFeedback);
		BoundExploreCharacter = nullptr;
	}
}

void UExploreHUDWidget::HandleTechniquePointsChanged(int32 CurrentPoints, int32 MaxPoints)
{
	RefreshTechniquePoints(CurrentPoints);
}

void UExploreHUDWidget::HandlePendingTechniqueBuffsChanged()
{
	RefreshPartyRoster();
}

void UExploreHUDWidget::HandleAerialTechniqueStateChanged(bool bIsActive, float Radius, float CountdownProgress)
{
	ApplyAerialTechniqueUI(bIsActive);
}

void UExploreHUDWidget::HandleExploreActionFeedback(FName FeedbackTag)
{
	if (FeedbackTag == TEXT("NormalAttack")) {
		NormalPressFlashRemaining = 0.24f;
		RefreshActionPressFeedback();
	}
	else if (FeedbackTag == TEXT("Technique")) {
		TechniquePressFlashRemaining = 0.24f;
		RefreshActionPressFeedback();
	}
	else if (FeedbackTag == TEXT("TechniqueNoPoints")) {
		ShowCenterToast(FText::FromString(TEXT("秘技点不足")));
	}
}

void UExploreHUDWidget::RefreshActionPressFeedback()
{
	auto ApplyButtonState = [](UBorder* Border, UImage* Icon, bool bPressed) {
		if (IsValid(Border)) {
			Border->SetBrushColor(FLinearColor::White);
			Border->SetBrush(FSlateRoundedBoxBrush(
				FLinearColor::Transparent,
				76.f,
				bPressed ? FLinearColor(1.f, 0.78f, 0.35f, 1.f) : FLinearColor::Transparent,
				bPressed ? 2.5f : 0.f
			));
			Border->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
			Border->SetRenderScale(bPressed ? FVector2D(0.95f, 0.95f) : FVector2D(1.0f, 1.0f));
		}
		if (IsValid(Icon)) {
			// 按下时图标颜色稍微压深，呈现实体按压质感
			Icon->SetColorAndOpacity(bPressed ? FLinearColor(0.70f, 0.70f, 0.70f, 1.0f) : FLinearColor::White);
		}
	};

	ApplyButtonState(Border_NormalIndicator, Img_ExploreNormal, NormalPressFlashRemaining > 0.0f);
	ApplyButtonState(Border_TechniqueIndicator, Img_ExploreTechnique, TechniquePressFlashRemaining > 0.0f);
}

void UExploreHUDWidget::ApplyAerialTechniqueUI(bool bIsActive)
{
	if (IsValid(Panel_ExploreActions))
		Panel_ExploreActions->SetVisibility(bIsActive ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	if (IsValid(Panel_FireflyDiveAction))
		Panel_FireflyDiveAction->SetVisibility(bIsActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (IsValid(Border_AerialTitle))
		Border_AerialTitle->SetVisibility(bIsActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UExploreHUDWidget::RefreshAllUI()
{
	RefreshPartyRoster();
	SetExploreIcon(Img_ExploreSprint, ExploreSprintIcon, Text_SprintFallback);
	RefreshSprintIndicator();
	UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance());
	int32 Points = IsValid(GI) ? GI->GetTechniquePoints() : 5;
#if WITH_EDITORONLY_DATA
	if (IsResourcePreviewEnabled())
		Points = FMath::Clamp(PreviewTechniquePoints, 0, 5);
#endif
	RefreshTechniquePoints(Points);
	ApplyAerialTechniqueUI(IsValid(BoundExploreCharacter) && BoundExploreCharacter->IsInAerialTechnique());
}

bool UExploreHUDWidget::IsResourcePreviewEnabled() const
{
#if WITH_EDITOR && WITH_EDITORONLY_DATA
	return GetWorld() && ((bPreviewExploreResources && GetWorld()->WorldType == EWorldType::PIE)
		|| FParse::Param(FCommandLine::Get(), TEXT("ExploreHUDPreview")));
#else
	return false;
#endif
}

void UExploreHUDWidget::RefreshLeaderIcons(const UBattleUnitDataAsset* Leader)
{
	const bool bValid = IsValid(Leader);
	const auto& Art = GetExploreArt(Leader);
	const FString Suffix = Art.Suffix;
	SetExploreIcon(Img_ExploreNormal, ResolveExploreTexture(bValid ? Leader->ExploreNormalIcon.Get() : nullptr,
		Suffix.IsEmpty() ? FString() : TEXT("ExploreHUD_Icons/T_Explore_Normal_") + Suffix), Text_NormalFallback);
	SetExploreIcon(Img_ExploreTechnique, ResolveExploreTexture(bValid ? Leader->ExploreTechniqueIcon.Get() : nullptr,
		Suffix.IsEmpty() ? FString() : TEXT("ExploreHUD_Icons/T_Explore_Technique_") + Suffix), Text_TechniqueFallback);
	const FString NormalElemPath = (Art.NormalElementIcon && *Art.NormalElementIcon)
		? FString(TEXT("Element_Icons/T_Element_")) + Art.NormalElementIcon
		: FString();
	const FString TechElemPath = (Art.TechniqueElementIcon && *Art.TechniqueElementIcon)
		? FString(TEXT("Element_Icons/T_Element_")) + Art.TechniqueElementIcon
		: FString();

	SetExploreBadge(Img_NormalElement, ResolveExploreTexture(nullptr, NormalElemPath),
		Text_NormalElement, bValid && !Leader->ExploreNormalElement.IsEmpty() ? Leader->ExploreNormalElement : FText::FromString(Art.Element));
	SetExploreBadge(Img_TechniqueElement, ResolveExploreTexture(nullptr, TechElemPath),
		Text_TechniqueTag, bValid && !Leader->ExploreTechniqueTag.IsEmpty() ? Leader->ExploreTechniqueTag : FText::FromString(Art.Tag));
}

void UExploreHUDWidget::RefreshTechniquePoints(int32 Count)
{
	// 未接入真实资源时隐藏整组。0 点仍应显示五个空菱形。
	UImage* Points[] = { Img_TechniquePoint1, Img_TechniquePoint2, Img_TechniquePoint3, Img_TechniquePoint4, Img_TechniquePoint5 };
	const bool bKnown = Count != INDEX_NONE;
	Count = FMath::Clamp(Count, 0, 5);
	SetExploreLabel(Text_TechniqueCount, bKnown
		? FText::Format(NSLOCTEXT("ExploreHUD", "PointCount", "{0} /"), FText::AsNumber(Count))
		: FText::GetEmpty());
	for (int32 Index = 0; Index < 5; ++Index) {
		UTexture2D* Texture = TechniquePointEmpty;
		if (Index < Count)
			Texture = (Index == Count - 1 && IsValid(TechniquePointActive)) ? TechniquePointActive.Get() : TechniquePointFull.Get();
		SetExploreIcon(Points[Index], bKnown ? Texture : nullptr);
	}
}

void UExploreHUDWidget::RefreshPartyRoster()
{
	//用局部指针数组把4个槽位统一起来循环
	UBorder* MemberBorders[4] = { Border_Member1, Border_Member2, Border_Member3, Border_Member4 };
	UTextBlock* MemberNames[4] = { Text_MemberName1, Text_MemberName2, Text_MemberName3, Text_MemberName4 };
	UImage* MemberPortraits[4] = { Img_MemberPortrait1, Img_MemberPortrait2, Img_MemberPortrait3, Img_MemberPortrait4 };
	UImage* Ultimates[] = { Img_MemberUltimate1, Img_MemberUltimate2, Img_MemberUltimate3, Img_MemberUltimate4 };
	UProgressBar* HealthBars[] = { Progress_MemberHP1, Progress_MemberHP2, Progress_MemberHP3, Progress_MemberHP4 };
	UImage* TechBuffIcons[] = { Img_MemberTechBuff1, Img_MemberTechBuff2, Img_MemberTechBuff3, Img_MemberTechBuff4 };

	//读取我方固定小队，并确定当前领队下标
	UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance());
	TArray<UBattleUnitDataAsset*> AllyParty = IsValid(GI)?GI->GetAllyParty(): TArray<UBattleUnitDataAsset*>();
	const int32 ActiveIndex = IsValid(BoundExploreCharacter)
		? BoundExploreCharacter->CurrentMemberIndex
		: (IsValid(GI) ? GI->ActiveExploreMemberIndex : 0);

	const bool bFirstRefresh = HighlightedMember == INDEX_NONE;
	bRosterMoving |= !bFirstRefresh && HighlightedMember != ActiveIndex;
	HighlightedMember = ActiveIndex;
	RefreshLeaderIcons(AllyParty.IsValidIndex(ActiveIndex) ? AllyParty[ActiveIndex] : nullptr);
	const FLinearColor Gold(1.f, 0.78f, 0.35f);
	for (int32 i = 0;i < 4;++i) {
		const bool bPresent = AllyParty.IsValidIndex(i) && IsValid(AllyParty[i]);
		const FString Suffix = GetExploreArt(bPresent ? AllyParty[i] : nullptr).Suffix;
		SetExploreIcon(MemberPortraits[i], ResolveExploreTexture(bPresent ? AllyParty[i]->Portrait.Get() : nullptr,
			Suffix.IsEmpty() ? FString() : TEXT("Character_Portraits/T_Portrait_") + Suffix));
		SetExploreIcon(Ultimates[i], ResolveExploreTexture(bPresent ? AllyParty[i]->ExploreUltimateIcon.Get() : nullptr,
			Suffix.IsEmpty() ? FString() : TEXT("Ultimate_Icons/T_Ultimate_") + Suffix));
		if (IsValid(TechBuffIcons[i])) {
			const bool bShowTechBuff = bPresent && IsValid(GI) && GI->HasPendingTechniqueBuffFor(AllyParty[i]);
			UTexture2D* BuffTex = (bShowTechBuff && !Suffix.IsEmpty())
				? ResolveExploreTexture(nullptr, TEXT("ExploreHUD_Icons/T_Explore_TechBuff_") + Suffix)
				: nullptr;
			if (IsValid(BuffTex)) {
				TechBuffIcons[i]->SetBrushFromTexture(BuffTex, false);
				TechBuffIcons[i]->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			else {
				TechBuffIcons[i]->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		if (IsValid(HealthBars[i])) {
			HealthBars[i]->SetVisibility(bPresent ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
			if (bPresent) {
				float HealthPercent = IsValid(GI) ? GI->GetPartyMemberHealthRatio(AllyParty[i]) : 1.0f;
#if WITH_EDITORONLY_DATA
				if (IsResourcePreviewEnabled())
					HealthPercent = FMath::Clamp(PreviewHealthFraction, 0.f, 1.f);
#endif
				HealthBars[i]->SetPercent(HealthPercent);
			}
		}
		if (!bPresent) {
			if (IsValid(MemberBorders[i]))
				MemberBorders[i]->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}

		const bool bIsActive = (i == ActiveIndex);
		if (IsValid(MemberBorders[i])) {
			MemberBorders[i]->SetVisibility(ESlateVisibility::HitTestInvisible);
			MemberBorders[i]->SetBrushColor(FLinearColor::Transparent);
			if (bFirstRefresh)
				MemberBorders[i]->SetRenderTranslation(MemberOffsets[i] - FVector2D(bIsActive ? LeaderOffset : 0.f, 0.f));
		}
		if (IsValid(MemberNames[i])) {
			MemberNames[i]->SetText(AllyParty[i]->UnitName);
			MemberNames[i]->SetColorAndOpacity(FSlateColor(bIsActive ? Gold : FLinearColor(0.85f, 0.9f, 1.f)));
			MemberNames[i]->SetShadowOffset(FVector2D(0.f, 1.f));
			MemberNames[i]->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.7f));
		}
	}
}

void UExploreHUDWidget::RefreshSprintIndicator()
{
	if (!IsValid(Border_SprintIndicator))
		return;
	const EExploreMoveState State = IsValid(BoundExploreCharacter) ? BoundExploreCharacter->MoveState : EExploreMoveState::Run;
	const bool bSprint = State == EExploreMoveState::Sprint;
	Border_SprintIndicator->SetBrushColor(FLinearColor::White);
	Border_SprintIndicator->SetBrush(FSlateRoundedBoxBrush(
		IsValid(Img_ExploreSprint) && IsValid(ExploreSprintIcon) ? FLinearColor::Transparent : FLinearColor(0.012f, 0.021f, 0.044f, 0.78f),
		57.f, bSprint ? FLinearColor(1.f, 0.78f, 0.35f) : FLinearColor::Transparent, bSprint ? 2.f : 0.f));
	Border_SprintIndicator->SetRenderOpacity(State == EExploreMoveState::Walk ? 0.68f : 1.f);
}

void UExploreHUDWidget::ShowCenterToast(const FText& Message)
{
	if (Text_WalkRunToast == nullptr || Message.IsEmpty())
		return;

	Text_WalkRunToast->SetText(Message);
	Text_WalkRunToast->SetRenderOpacity(1.f);
	Text_WalkRunToast->SetShadowOffset(FVector2D(1.f, 1.f));
	Text_WalkRunToast->SetShadowColorAndOpacity(FLinearColor::Black);
	Text_WalkRunToast->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(WalkRunToastTimerHandle);
		World->GetTimerManager().SetTimer(
			WalkRunToastTimerHandle,
			this,
			&UExploreHUDWidget::HideWalkRunToast,
			WalkRunToastDuration,
			false
		);
	}
}

void UExploreHUDWidget::ShowWalkRunToast(EExploreMoveState NewMoveState)
{
	if (NewMoveState == EExploreMoveState::Walk)
		ShowCenterToast(FText::FromString(TEXT("已切换至行走状态")));
	else if (NewMoveState == EExploreMoveState::Run)
		ShowCenterToast(FText::FromString(TEXT("已切换至奔跑状态")));
}

void UExploreHUDWidget::HideWalkRunToast()
{
	if(Text_WalkRunToast != nullptr)
		Text_WalkRunToast->SetVisibility(ESlateVisibility::Collapsed);
}

void UExploreHUDWidget::HandleExploreMemberChanged(int32 NewMemberIndex, UBattleUnitDataAsset* NewUnitData)
{
	RefreshPartyRoster();
}

void UExploreHUDWidget::HandleMoveStateChanged(EExploreMoveState NewMoveState)
{
	RefreshSprintIndicator();

	const bool bToggledWalkRun = (NewMoveState == EExploreMoveState::Walk && LastObservedMoveState != EExploreMoveState::Walk
		|| (NewMoveState == EExploreMoveState::Run && LastObservedMoveState == EExploreMoveState::Walk));
	LastObservedMoveState = NewMoveState;
	if (bToggledWalkRun)
		ShowWalkRunToast(NewMoveState);
}

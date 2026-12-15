#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Engine/TimerHandle.h"
#include "Explore/ExploreCharacter.h"
#include "ExploreHUDWidget.generated.h"

class UBattleUnitDataAsset;
class UBorder;
class UCanvasPanel;
class UTextBlock;
class UImage;
class UProgressBar;
class UTexture2D;

UCLASS(BlueprintType,Blueprintable)
class GAMEPLAYBASICS_API UExploreHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
    
	//绑定当前箱庭探索主角并订阅其切人与移动档位委托
	UFUNCTION(BlueprintCallable, Category = "Explore|UI")
	void InitializeWithExploreCharacter(AExploreCharacter* InExploreCharacter);

	//解绑当前探索主角的全部委托
	UFUNCTION(BlueprintCallable, Category = "Explore|UI")
	void UnbindExploreCharacter();

	//一次性刷新箱庭HUD全部区域
	UFUNCTION(BlueprintCallable, Category = "Explore|UI")
	void RefreshAllUI();

protected:
	virtual void NativeOnInitialized() override;
	void BuildExploreLayout();
	UTexture2D* ResolveExploreTexture(UTexture2D* Configured, const FString& RelativePath);

	// 仅缓存当前 HUD 使用的外部 PNG，切人时不重复解码。
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTexture2D>> ExploreTextures;


	//控件构建时自动兜底查找所属玩家的 AExploreCharacter 并完成首次刷新
	virtual void NativeConstruct() override;

	//控件卸载或销毁时成对解绑全部委托，防止切入战斗后留下悬空回调
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// 切换领队时，选中卡片向屏幕内侧滑出，上一张退回原位。
	UPROPERTY(EditDefaultsOnly, Category = "Explore|UI|Config", meta = (ClampMin = "0", ClampMax = "40"))
	float LeaderOffset = 14.f;

	int32 HighlightedMember = INDEX_NONE;
	bool bRosterMoving = false;
	FVector2D MemberOffsets[4] = {};

	//刷新右侧1-4号小队成员名、头像、显隐与当前领队高亮状态
	void RefreshPartyRoster();

	void RefreshLeaderIcons(const UBattleUnitDataAsset* Leader);
	void RefreshTechniquePoints(int32 Count);
	bool IsResourcePreviewEnabled() const;

	UFUNCTION()
	void HandleTechniquePointsChanged(int32 CurrentPoints, int32 MaxPoints);

	UFUNCTION()
	void HandlePendingTechniqueBuffsChanged();

	// 监听流萤滞空秘技开关，切换右下角 3 个常规按钮与专属“下落”按钮
	UFUNCTION()
	void HandleAerialTechniqueStateChanged(bool bIsActive, float Radius, float CountdownProgress);

	// 监听箱庭普攻/秘技按下与“秘技点不足”提示反馈
	UFUNCTION()
	void HandleExploreActionFeedback(FName FeedbackTag);

	void ApplyAerialTechniqueUI(bool bIsActive);
	void RefreshActionPressFeedback();
	void ShowCenterToast(const FText& Message);

	// 预览值只供编辑器内检查布局，默认隐藏，切人不会改变点数。
#if WITH_EDITORONLY_DATA
	UPROPERTY(EditDefaultsOnly, Category = "Explore|Preview")
	bool bPreviewExploreResources = false;

	UPROPERTY(EditDefaultsOnly, Category = "Explore|Preview", meta = (EditCondition = "bPreviewExploreResources", ClampMin = "0", ClampMax = "5"))
	int32 PreviewTechniquePoints = 5;

	UPROPERTY(EditDefaultsOnly, Category = "Explore|Preview", meta = (EditCondition = "bPreviewExploreResources", ClampMin = "0", ClampMax = "1"))
	float PreviewHealthFraction = 0.75f;
#endif

	UPROPERTY(EditDefaultsOnly, Category = "Explore|Icons")
	TObjectPtr<UTexture2D> ExploreSprintIcon = nullptr;
	UPROPERTY(EditDefaultsOnly, Category = "Explore|Icons")
	TObjectPtr<UTexture2D> TechniquePointEmpty = nullptr;
	UPROPERTY(EditDefaultsOnly, Category = "Explore|Icons")
	TObjectPtr<UTexture2D> TechniquePointFull = nullptr;
	UPROPERTY(EditDefaultsOnly, Category = "Explore|Icons")
	TObjectPtr<UTexture2D> TechniquePointActive = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_MemberUltimate1 = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_MemberUltimate2 = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_MemberUltimate3 = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_MemberUltimate4 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> Progress_MemberHP1 = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> Progress_MemberHP2 = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> Progress_MemberHP3 = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> Progress_MemberHP4 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_ExploreNormal = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_ExploreTechnique = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_ExploreSprint = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_TechniquePoint1 = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_TechniquePoint2 = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_TechniquePoint3 = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_TechniquePoint4 = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_TechniquePoint5 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_NormalElement = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_TechniqueTag = nullptr;
	//普攻/秘技底部胶囊内的属性图标（有属性图标如虚数/火/雷/风时优先显示图标，功能类如“辅助/回复”则回退显示文字）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_NormalElement = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_TechniqueElement = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_TechniqueCount = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_NormalFallback = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_TechniqueFallback = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_SprintFallback = nullptr;

	//刷新右下角冲刺按钮高亮态
	void RefreshSprintIndicator();

	// 弹出屏幕中央走/跑切换提示
	void ShowWalkRunToast(EExploreMoveState NewMoveState);

	// 定时器到期隐藏屏幕中央走/跑切换提示
	void HideWalkRunToast();
	
	// 监听 AExploreCharacter::OnExploreMemberChanged 的动态委托回调
	UFUNCTION()
	void HandleExploreMemberChanged(int32 NewMemberIndex, UBattleUnitDataAsset* NewUnitData);

	// 监听 AExploreCharacter::OnMoveStateChanged 的动态委托回调
	UFUNCTION()
	void HandleMoveStateChanged(EExploreMoveState NewMoveState);

protected:

	//中央“已切换至行走/奔跑状态”提示条停留秒数
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|UI|Config", meta = (ClampMin = "0.2"))
	float WalkRunToastDuration = 1.5f;

	//当前正在监听的箱庭主角指针
	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category = "Explore|UI|Runtime")
	TObjectPtr<AExploreCharacter> BoundExploreCharacter;

	//记录上一次的移动挡位
	UPROPERTY(Transient)
	EExploreMoveState LastObservedMoveState = EExploreMoveState::Run;

	//控制中央 走/跑 提示自动隐藏的定时器
	FTimerHandle WalkRunToastTimerHandle;

	// 透明外框负责整行显隐和位移，领队用金色名字标识。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> Border_Member1 = nullptr;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> Border_Member2 = nullptr;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> Border_Member3 = nullptr;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> Border_Member4 = nullptr;

	// 右侧 1-4 号位角色名称文本（例：“Ally_Buffer”）
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_MemberName1 = nullptr;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_MemberName2 = nullptr;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_MemberName3 = nullptr;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_MemberName4 = nullptr;

	// 右下角冲刺提示框（只有按 Shift/右键进入 Sprint 冲刺状态时亮金高亮，Walk/Run 保持常态暗色）
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> Border_SprintIndicator = nullptr;


	// 右侧 1-4 号位角色头像（若 DataAsset 已配 Portrait 贴图则自动显示）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_MemberPortrait1 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_MemberPortrait2 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_MemberPortrait3 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_MemberPortrait4 = nullptr;

	// 右侧 1-4 号位角色秘技 Buff 生效发光图标（星/风堇释放秘技后亮起，进战消费后自动消失）
	UPROPERTY(Transient)
	TObjectPtr<UImage> Img_MemberTechBuff1 = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UImage> Img_MemberTechBuff2 = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UImage> Img_MemberTechBuff3 = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UImage> Img_MemberTechBuff4 = nullptr;

	// 屏幕中央走/跑切换提示文字（按 Ctrl 时短暂显示“已切换至行走状态 / 已切换至奔跑状态”，平时 Collapsed）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_WalkRunToast = nullptr;

	// 右下角常规 3 按钮与秘技点总容器（流萤升空期间自动隐藏）
	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> Panel_ExploreActions = nullptr;

	// 流萤升空期间专属右下角“下落”按钮容器（平时隐藏）
	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> Panel_FireflyDiveAction = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UImage> Img_FireflyDiveBtn = nullptr;

	// 流萤升空期间顶部中央“Δ指令 - 焦土陨击”标题栏（平时隐藏）
	UPROPERTY(Transient)
	TObjectPtr<UBorder> Border_AerialTitle = nullptr;

	// 普攻与秘技按钮外圈金色高亮反馈框（按下时外圈亮金环 + 图标略变深，0.24s 后自动复原）
	UPROPERTY(Transient)
	TObjectPtr<UBorder> Border_NormalIndicator = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Border_TechniqueIndicator = nullptr;

	float NormalPressFlashRemaining = 0.0f;
	float TechniquePressFlashRemaining = 0.0f;
};

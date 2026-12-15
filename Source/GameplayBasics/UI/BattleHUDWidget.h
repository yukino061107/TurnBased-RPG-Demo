#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Data/BattleTypes.h"
#include "BattleHUDWidget.generated.h"

class ABattleManager;
class ABattleUnit;
class USkillDataAsset;
class UTurnOrderItemWidget;
class UAllyStatusCardWidget;
class UVerticalBox;
class UHorizontalBox;
class UTextBlock;
class UProgressBar;
class UButton;
class UImage;
class UTexture2D;
class UBattleDetailOverlayWidget;
class UWidget;

/**
 * 右上角三联胶囊工具栏的矢量图标类型（复刻崩铁原版加速 / 自动战斗 / 暂停图标）
 */
UENUM()
enum class EBattleToolbarIconKind : uint8
{
	Speed,
	AutoBattle,
	Pause
};

/**
 * 使用 Slate NativePaint 矢量绘制的星铁风格工具栏图标控件：
 * - 未激活时呈柔和银灰色；
 * - 激活时亮白并绘制细线外框 + 底部居中金色四角星（完全抗锯齿、自适应任意分辨率）。
 */
UCLASS()
class GAMEPLAYBASICS_API UBattleToolbarIconWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetupIcon(EBattleToolbarIconKind InKind, bool bInActive);
	void SetActive(bool bInActive);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual int32 NativePaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;

	EBattleToolbarIconKind IconKind = EBattleToolbarIconKind::Speed;
	bool bIsActive = false;
};

/**
 * 战斗主界面总控 HUD
 * 布局分区：左上角行动条 | 底部 4 张我方状态卡 | 右上角选中目标名与血条 | 右下角战技点与普攻/战技按钮 | 中央结算横幅。
 * 只向 BattleManager 发指令 + 监听多播委托刷界面
 */

UCLASS(BlueprintType,Blueprintable)
class GAMEPLAYBASICS_API UBattleHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	//绑定战斗管理器
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void InitializeWithBattleManager(ABattleManager* InBattleManager);

	//刷新整个战斗界面
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void RefreshAllUI();

	//向 BattleManager 提交终结技预约（M09.2 后确认态由 BattleManager 统一管理，保留此接口兼容既有蓝图调用）
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void BeginUltimateConfirm(ABattleUnit* InUnit);

	//玩家点击取消按钮：通知 BattleManager 取消当前待确认的终结技并继续处理后续队列
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void CancelUltimateConfirm();

	//玩家点击确认按钮或按 Space：通知 BattleManager 正式释放当前待确认的终结技
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void ConfirmPendingUltimate();

	//查询当前是否处于 BattleManager 的终结技确认阶段（WaitUltimateConfirm）
	UFUNCTION(BlueprintPure, Category = "Battle|UI")
	bool IsUltimateConfirmOpen() const;

	//打开敌我双方面板
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void OpenDetailOverlay();

	//关闭敌我双方面板
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void CloseDetailOverlay();

	//显示或隐藏战斗暂停遮罩面板（由控制器 ToggleBattlePause 统一调用，确保与 SetGamePaused 同步）
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void SetPauseOverlayVisible(bool bVisible);

	//查询暂停遮罩当前是否打开
	UFUNCTION(BlueprintPure, Category = "Battle|UI")
	bool IsPauseOverlayOpen() const;
	

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	void BuildBattleHUDLayout();
	UTexture2D* ResolveTexture(UTexture2D* Configured, const FString& RelativePath);

	//解绑所有的 BattleManager 委托与按钮委托
	void UnbindBattleManager();

	//重建底部4张我方状态卡
	void RebuildAllyStatusCards();

	//刷新左上角行动条
	void RefreshTurnOrder();

	// 多个委托可能在同帧重建首行，保留同一次入场的起点。
	TWeakObjectPtr<ABattleUnit> DisplayedUltimate;
	double UltimateSlideStart = -1.0;

	//刷新右下角共享战技点
	void RefreshSkillPoints();

	//刷新右上角当前选中目标名与目标血条
	void RefreshSelectedTarget();

	// 刷新右下角普攻/战技按钮的可用状态，以及顶部当前回合提示文字与 4 张卡的高亮/排队态
	void RefreshActionControls();

	//显示或隐藏屏幕中央战斗结算横幅
	void RefreshBattleResultBanner();

	//刷新终结技二次确认浮条的显隐、技能说明与锁定目标提示（严格读取 BattleManager 状态，不改战斗数据）
	void RefreshUltimateConfirmPanel();

	//仅隐藏确认浮条并恢复普通按钮区显隐（用于初始化、刷新或解绑，严禁触发 BattleManager->CancelCurrentUltimate）
	void HideUltimateConfirmPanel();

	//判断当前时机是否允许打开战况详情
	bool CanOpenDetailOverlay() const;

	//根据CanOpenDetailOverlay() 同步刷新左下角“战况详情”按钮的亮起/置灰状态
	void RefreshDetailOverlayButton();

	//辅助判断战况详情面板是否已打开
	bool IsDetailOverlayOpen() const;

	//刷新右上角三联胶囊工具栏（二倍速 / 自动战斗 / 暂停）高亮状态
	void RefreshTopRightToolbar();



	//委托回调

	UFUNCTION()
	void HandleBattlePhaseChanged(EBattlePhase NewPhase);

	UFUNCTION()
	void HandleTurnStarted(ABattleUnit* ActiveUnit);

	UFUNCTION()
	void HandleActionOrderUpdated();

	UFUNCTION()
	void HandleSkillPointsChanged(int32 CurrentSP, int32 MaxSP);

	UFUNCTION()
	void HandleSelectedTargetChanged(ABattleUnit* NewTarget);

	UFUNCTION()
	void HandleSkillExecuted(ABattleUnit* Caster, USkillDataAsset* Skill, const TArray<ABattleUnit*>& Targets);

	UFUNCTION()
	void HandleUltimateQueueChanged();

	//监听 BattleManager 通知某角色进入终结技特写确认阶段
	UFUNCTION()
	void HandleUltimateConfirmStarted(ABattleUnit* Caster, USkillDataAsset* UltimateSkill);

	UFUNCTION()
	void HandleBattleEnded(EBattleResult Result);

	//监听玩家选技类型与战技准备状态变化（刷新提示文字与按钮状态）
	UFUNCTION()
	void HandleActionSelectionChanged(EBattleActionSelection NewSelection, ECombatSkillPrepareState NewPrepareState);

	UFUNCTION()
	void HandleNormalAttackClicked();

	UFUNCTION()
	void HandleCombatSkillClicked();

	UFUNCTION()
	void HandleAllyUltimateClicked(ABattleUnit* ClickedUnit);

	UFUNCTION()
	void HandleConfirmUltimateClicked();

	UFUNCTION()
	void HandleCancelUltimateClicked();

	UFUNCTION()
	void HandleDetailOverlayButtonClicked();

	UFUNCTION()
	void HandleDetailOverlayClosed();

	//结算横幅下方"返回箱庭"按钮点击回调
	UFUNCTION()
	void HandleReturnToExploreClicked();

	//监听战况详情面版切换查看目标，转发给控制器切至正面3D特写镜头
	UFUNCTION()
	void HandleDetailOverlayInspectedUnitChanged(ABattleUnit* InspectedUnit);

	//监听 BattleManager 的二倍速 / 自动战斗开关变化
	UFUNCTION()
	void HandleBattleAssistStateChanged(bool bDoubleSpeed, bool bAutoBattle);

	//右上角三联按钮回调：二倍速 / 自动战斗 / 暂停
	UFUNCTION()
	void HandleSpeedToggleClicked();

	UFUNCTION()
	void HandleAutoBattleToggleClicked();

	UFUNCTION()
	void HandlePauseButtonClicked();

	//暂停遮罩内按钮回调：继续战斗 / 撤退返回箱庭
	UFUNCTION()
	void HandleResumeBattleClicked();

	UFUNCTION()
	void HandleRetreatBattleClicked();

protected:

	//左上角行动条单项控件蓝图类
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Config")
	TSubclassOf<UTurnOrderItemWidget> TurnOrderItemClass;

	//底部我方状态卡控件蓝图类
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Config")
	TSubclassOf<UAllyStatusCardWidget> AllyStatusCardClass;

	//敌我战况详情弹窗蓝图类
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Config")
	TSubclassOf<UBattleDetailOverlayWidget> DetailOverlayClass;

	//左上角行动条最多显示未来几步预告
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Config", meta = (ClampMin = "1", ClampMax = "12"))
	int32 MaxTurnPreviewCount = 6;

	//星铁化战技点 4 态纹理（亮星 / 暗星 / 普攻恢复预览 / 战技消耗预览，在 WBP_BattleHUD 类默认值配置）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Style")
	TObjectPtr<UTexture2D> SPTexture_Full = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Style")
	TObjectPtr<UTexture2D> SPTexture_Empty = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Style")
	TObjectPtr<UTexture2D> SPTexture_GainPreview = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Style")
	TObjectPtr<UTexture2D> SPTexture_CostPreview = nullptr;

	//当前预瞄技能的外圈金色光环纹理（可选，未配置时仍会保留按钮选中放大）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Style")
	TObjectPtr<UTexture2D> SelectedSkillFrameTexture = nullptr;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTexture2D>> RuntimeTextures;


	//当前绑定的战斗管理器
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|UI|Runtime")
	TObjectPtr<ABattleManager> BattleManager = nullptr;

	//敌我双方战况详情弹窗实例
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|UI|Runtime")
	TObjectPtr<UBattleDetailOverlayWidget> DetailOverlayInstance = nullptr;

	//底部已生成的我方状态卡实例列表
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|UI|Runtime")
	TArray<TObjectPtr<UAllyStatusCardWidget>> AllyCardWidgets;

	//左上角行动条纵向列表容器
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> TurnOrderListBox = nullptr;

	//敌方我方4张状态卡横向列表容器
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UHorizontalBox> AllyCardsBox = nullptr;

	//右下角共享战技点文本
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_SkillPoints = nullptr;

	//右上角当前选中目标文字
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_SelectedTargetName = nullptr;

	//右下角普攻按钮
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_NormalAttack = nullptr;

	//右下角战技按钮
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_CombatSkill = nullptr;

	//左下角 战况详情 按钮
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_DetailOverlay = nullptr;

	//右下角常规普攻/战技按钮容器(平时显示，进入终结技二次确认态隐藏)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Panel_NormalActionButtons = nullptr;

	//右下角终结技二次确认容器
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Panel_UltimateConfirm = nullptr;

	//确认浮条标题
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_UltimateConfirmTitle = nullptr;

	//确认浮条详情
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_UltimateConfirmDesc = nullptr;

	//确认浮条按钮 确认释放
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_ConfirmUltimate = nullptr;

	//确认浮条按钮 取消释放
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_CancelUltimate = nullptr;

	//右上角当前选中目标的血条
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> Progress_SelectedTargetHP = nullptr;

	//右上角选中目标的血量数值
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_SelectedTargetHP = nullptr;

	//顶部当前回合与行动者提示
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_TurnInfo = nullptr;

	//屏幕中央胜负横幅
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_BattleResult = nullptr;

	//战斗结算后显示的 "返回" 按钮
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> Btn_ReturnToExplore = nullptr;

	//可选操作提示文本（显示“准备中，再按 E 确认”、“已确认，Q 撤销”、“再次按 E 释放”等，未在蓝图摆放时自动忽略）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_ActionHint = nullptr;

	//星铁化可选控件：右下角 5 颗战技点星星横向容器
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> Box_SkillPointStars = nullptr;

	//星铁化可选控件：右下角普攻圆形图标、选中金环、元素图标与底部简短标签
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_NormalAttackIcon = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_NormalAttackRing = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_NormalElement = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_NormalTag = nullptr;

	//星铁化可选控件：右下角战技圆形图标、选中金环、元素图标与底部简短标签
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_CombatSkillIcon = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_CombatSkillRing = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_CombatElement = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_CombatTag = nullptr;

	//星铁化可选控件：右下角极简大圆形终结技确认图标、元素图标与底部简短标签
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_UltimateConfirmIcon = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_UltimateConfirmElement = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_UltimateConfirmTag = nullptr;

	//右上角三联胶囊工具栏控件（程序化构建，零手动蓝图连线）
	UPROPERTY(Transient)
	TObjectPtr<UButton> Btn_SpeedToggle = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UButton> Btn_AutoBattleToggle = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UButton> Btn_PauseBattle = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UBattleToolbarIconWidget> Icon_SpeedToggle = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UBattleToolbarIconWidget> Icon_AutoBattleToggle = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UBattleToolbarIconWidget> Icon_PauseBattle = nullptr;

	//全屏战斗暂停遮罩面板与内部按钮
	UPROPERTY(Transient)
	TObjectPtr<UWidget> Panel_PauseOverlay = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Text_PauseStatus = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UButton> Btn_ResumeBattle = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UButton> Btn_RetreatBattle = nullptr;

	bool bPauseOverlayVisible = false;

};

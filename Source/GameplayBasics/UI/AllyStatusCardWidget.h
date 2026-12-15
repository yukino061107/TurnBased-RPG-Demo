#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AllyStatusCardWidget.generated.h"

class ABattleUnit;
class UTextBlock;
class UProgressBar;
class UButton;
class UImage;
class UBorder;
class UHorizontalBox;
class UTexture2D;


/**
 * 底部我方单个角色状态卡
 * 绑定 1 名我方 ABattleUnit，实时监听其血量、能量、Buff 与阵亡变化并刷新卡片；点击大招按钮仅冒泡事件不直接改数值。
 */

 //玩家点击角色终结技图标时通知主 HUD
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnAllyCardUltimateClicked, ABattleUnit*, Unit);

UCLASS(BlueprintType, Blueprintable)
class GAMEPLAYBASICS_API UAllyStatusCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
    
	//绑定本卡片要跟踪的角色
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void BindUnit(ABattleUnit* InUnit);

	//刷新卡片上的数值显示(血条、能量条、Buff、大招按钮高亮和阵亡灰显)
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void RefreshDisplay();

	//设置本角色当前状态视觉标记(行动时亮金框，大招排队时在按钮上提示"排队中"并禁止点击)
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void SetCardTurnState(bool bInIsActiveTurn, bool bInIsUltimateQueued, bool bInIsBattleEnded = false);

	//设置本卡片对应的键盘快捷键序号（1~4，用于终结技右上角小圆标）
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void SetShortcutNumber(int32 InNumber);

	//获取本卡片绑定的我方单位指针
	UFUNCTION(BlueprintPure, Category = "Battle|UI")
	ABattleUnit* GetBoundUnit()const;

	//大招按钮点击事件委托
	UPROPERTY(BlueprintAssignable, Category = "Battle|UI")
	FOnAllyCardUltimateClicked OnAllyCardUltimateClicked;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	void BuildAllyCardLayout();
	UTexture2D* ResolveTexture(UTexture2D* Configured, const FString& RelativePath);

	//解绑旧单位的委托 (切换绑定或界面销毁时调用，防止野回调)
	void UnbindCurrentUnit();

	// 监听绑定单位属性变化(掉血、回血、回能、加减 Buff 时触发局部刷新)
	UFUNCTION()
	void HandleUnitStatsChanged(ABattleUnit* Unit);

	// 监听绑定单位阵亡 (刷新为阵亡态并禁用大招按钮)
	UFUNCTION()
	void HandleUnitDied(ABattleUnit* Unit);

	// 监听 UMG 大招按钮 OnClicked
	UFUNCTION()
	void HandleUltimateButtonClicked();

protected:

	//当前卡片对应的我方角色实例
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|UI")
	TObjectPtr<ABattleUnit> BoundUnit = nullptr;

	bool bIsActiveTurn = false;

	bool bIsUltimateQueued = false;

	bool bIsBattleEnded = false;

	int32 ShortcutNumber = 0;

	//Buff 图标默认贴图映射（在 WBP_AllyStatusCard 类默认值中配置）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Style")
	TObjectPtr<UTexture2D> BuffIcon_Attack = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Style")
	TObjectPtr<UTexture2D> BuffIcon_Defense = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Style")
	TObjectPtr<UTexture2D> BuffIcon_Speed = nullptr;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTexture2D>> RuntimeTextures;

    //控件 角色名
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_UnitName = nullptr;

	//控件 血条
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> Progress_HP = nullptr;

	//控件 血量具体文本
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_HPValue = nullptr;

	//控件 终结技进度条
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> Progress_Energy = nullptr;

	//控件 终结技能量文本
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_EnergyValue = nullptr;

	//控件 终结技大招按钮
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Ultimate = nullptr;

	//美化控件 终结技文本
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_UltimateLabel = nullptr;

	//美化控件 Buff 文本
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_BuffSummary = nullptr;

	//美化控件 角色头像
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Portrait = nullptr;

	//美化控件 卡片外框高亮
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Border_TurnHighlight = nullptr;

	//星铁化可选控件：终结技底层暗色圆盘（配合上方 BottomToTop 的 Progress_Energy 实现液面灌满）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_UltimateDim = nullptr;

	//星铁化可选控件：终结技满能就绪时的外圈金光提示
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_UltimateReadyGlow = nullptr;

	//星铁化可选控件：终结技右上角 1~4 快捷键编号文本
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_ShortcutKey = nullptr;

	//星铁化可选控件：血条下方 Buff 图标横向容器
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> Box_BuffIcons = nullptr;
};
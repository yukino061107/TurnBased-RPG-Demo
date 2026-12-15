#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Data/BattleTypes.h"
#include "BattleDetailOverlayWidget.generated.h"

class ABattleManager;
class ABattleUnit;
class USkillDataAsset;
class UButton;
class UTextBlock;
class UImage;
class UProgressBar;
class UBorder;
class UVerticalBox;
class UTexture2D;

//详情面板关闭时通知主 HUD ,将玩家控制器从 UIOnly 切回 Battle
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnBattleDetailOverlayClosed);
// 战况详情面板当前正在查看的单位发生变化时广播（供战斗运镜系统把 3D 特写镜头平滑对准该角色）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDetailInspectedUnitChanged, ABattleUnit*, InspectedUnit);


UCLASS(BlueprintType,Blueprintable)
class GAMEPLAYBASICS_API UBattleDetailOverlayWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	//打开详情面板并绑定战斗管理器
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void OpenOverlay(ABattleManager* InBattleManager);

	//关闭详情面板并解绑对应的委托广播
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void CloseOverlay();

	//切换阵营标签
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void SwitchTeamTab(EBattleTeam Team);

	//在当前阵营中切换查看的单位
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void StepSelectedUnit(int32 Step);

	//直接切换到当前阵营中指定下标的单位（供左侧竖排头像点击）
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void SelectUnitAtIndex(int32 NewIndex);

	//刷新当前阵营列表与选中单位的属性
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void RefreshDisplay();

	//查询面板是否打开
	UFUNCTION(BlueprintPure, Category = "Battle|UI")
	bool IsOverlayOpen()const;

	//面板关闭事件委托
	UPROPERTY(BlueprintAssignable, Category = "Battle|UI")
	FOnBattleDetailOverlayClosed OnOverlayClosed;

	//查看对象切换委托
	UPROPERTY(BlueprintAssignable, Category = "Battle|UI")
	FOnDetailInspectedUnitChanged OnInspectedUnitChanged;

protected:

	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	void BuildDetailOverlayLayout();
	UTexture2D* ResolveTexture(UTexture2D* Configured, const FString& RelativePath);

	//解绑战斗管理器
	void UnbindBattleManager();

	//切换当前监听详情的单位
	void BindInspectedUnit(ABattleUnit* NewUnit);

	//解绑当前查看的单位
	void UnbindInspectedUnit();

	//收集当前页签(我方或敌方)全部参战单位
	TArray<ABattleUnit*> GetUnitsForCurrentTab()const;

	//显示单项属性(eg: "攻击力: 39(+9)")
	static FString FormatStatLine(const TCHAR* StatLabel, float EffectiveValue, float BaseValue);

	//格式化单条 Buff 的文本(eg: "全体攻击力提升 30% | 剩余2回合")
	static FString FormatSingleBuffLine(const FBuffInstance& Buff);



	//点顶部 我方阵容 按钮时,调 SwitchTeamTab(EBattleTeam::Ally)切到我方名单
	UFUNCTION()
	void HandleTabAlliesClicked();

	//点顶部 敌方阵容 按钮时，调SwitchTeamTab(EBattleTeam::Enemy)切到敌方名单
	UFUNCTION()
	void HandleTabEnemiesClicked();

	//点 上一位 ，调StepSelectedUnit(-1)
	UFUNCTION()
	void HandlePrevUnitClicked();

	//点 下一位 , 调StepSelectedUnit(1)
	UFUNCTION()
	void HandleNextUnitClicked();

	//点 关闭(X)，调CloseOverlay() 关闭面板
	UFUNCTION()
	void HandleCloseClicked();

	UFUNCTION()
	void HandleAvatarClicked0();
	UFUNCTION()
	void HandleAvatarClicked1();
	UFUNCTION()
	void HandleAvatarClicked2();
	UFUNCTION()
	void HandleAvatarClicked3();

	UFUNCTION()
	void HandleInspectedUnitStatsChanged(ABattleUnit* Unit);

	UFUNCTION()
	void HandleInspectedUnitDied(ABattleUnit* Unit);

	UFUNCTION()
	void HandleBattleTurnStarted(ABattleUnit* ActiveUnit);

	UFUNCTION()
	void HandleBattleActionOrderUpdated();

	UFUNCTION()
	void HandleBattleSkillExecuted(ABattleUnit* Caster, USkillDataAsset* Skill, const TArray<ABattleUnit*>& Targets);

	UFUNCTION()
	void HandleBattleEnded(EBattleResult Result);
	

protected:

	//当前绑定的战斗管理器
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|UI|Runtime")
	TObjectPtr<ABattleManager> BattleManager = nullptr;

	//当前正在查看详情的单位
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|UI|Runtime")
	TObjectPtr<ABattleUnit> InspectedUnit = nullptr;

	//当前顶部选中的阵营标签
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|UI|Runtime")
	EBattleTeam CurrentTeamTab = EBattleTeam::Ally;

	//当前正在查看的阵营列表单位槽位
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|UI|Runtime")
	int32 SelectedUnitIndex = 0;

	//面板是否打开
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|UI|Runtime")
	bool bIsOverlayOpen = false;


	//顶部标签:切换我方阵营
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_TabAllies = nullptr;

	//顶部标签:切换敌方阵营
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_TabEnemies = nullptr;

	//右上角关闭面板按钮
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_Close = nullptr;

	//切换上一位角色
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_PrevUnit = nullptr;

	//切换下一位角色
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Btn_NextUnit = nullptr;

	//角色名称、阵营、状态
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_UnitNameAndStatus = nullptr;

	//生命值详情
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_HPDetail = nullptr;

	//能量值详情
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_EnergyDetail = nullptr;

	//攻击力详情
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_AttackDetail = nullptr;

	//防御力详情
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_DefenseDetail = nullptr;

	//速度详情
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_SpeedDetail = nullptr;

	//Buff详情
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_BuffList = nullptr;


	//左侧本阵营全员名单摘要
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_TeamRoster = nullptr;

	//左侧切换按钮中间的序号提示(eg: 1/4)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_UnitIndexInfo = nullptr;

	//右侧当前行动值提示
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_ActionValue = nullptr;

	//右侧角色头像
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_UnitPortrait = nullptr;

	//星铁化三栏战况详情运行时控件
	UPROPERTY(Transient)
	bool bUsingStyledDetailLayout = false;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTexture2D>> RuntimeTextures;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Text_HeaderSubtitle = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Border_TabAllyBg = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Border_TabEnemyBg = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UImage> Img_TabAllyIcon = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UImage> Img_TabEnemyIcon = nullptr;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UButton>> AvatarButtons;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> AvatarRingBorders;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UImage>> AvatarImages;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> AvatarFallbackLabels;

	UPROPERTY(Transient)
	TObjectPtr<UImage> Img_DetailUltDim = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> Progress_DetailEnergy = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UImage> Img_DetailElement = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> Progress_DetailHP = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Text_AttackBonus = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Text_DefenseBonus = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Text_SpeedBonus = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Text_BuffSectionTitle = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> Box_DetailBuffs = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Text_BuffCountSummary = nullptr;
};
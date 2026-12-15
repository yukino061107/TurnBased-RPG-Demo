// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Data/BattleTypes.h"
#include "Engine/TimerHandle.h"
#include "Containers/Queue.h"
#include "BattleManager.generated.h"

class USceneComponent;
class ABattleUnit;
class USkillDataAsset;
class UBattleUnitDataAsset;

//战斗状态机阶段切换时广播,供UI切换操作面板显隐、控制器切换输入模式
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBattlePhaseChanged, EBattlePhase, NewPhase); 
//某单位回合开始时广播，供UI高亮当前角色，切换镜头
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTurnStarted, ABattleUnit*, ActiveUnit); 
//某单位回合结束时广播，供清理选中态或日志记录
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTurnEnded, ABattleUnit*, EndedUnit); 
//行动条顺序或AV发生变化时广播，供UI重新拉取 GetActionOrderPreview 刷新列表
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnActionOrderUpdated); 
//战斗决出胜负进入BattleEnd时广播，供结算界面和箱庭切回逻辑监听
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBattleEnded, EBattleResult, Result); 

//战技点变化时广播
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSkillPointsChanged, int32, CurrentSP, int32, MaxSP);
//当前选中的操作目标变化时广播
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSelectedTargetChanged, ABattleUnit*, NewTarget);
//技能正式结算完成时广播
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnSkillExecuted, ABattleUnit*, Caster, USkillDataAsset*, Skill, const TArray<ABattleUnit*>&, Targets);

//终结技插队时候，多个终结技排队列表变动播报
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnUltimateQueueChanged);
//终结技正式释放的时候广播(接特写镜头、角色大招语音和动画)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnUltimateStarted, ABattleUnit*, Caster, USkillDataAsset*, UltimateSkill);
//当前终结技释放完后广播(单个角色释放收尾)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnUltimateFinished, ABattleUnit*, Caster);
//终结技出队并进入正面特写等待确认时广播（例如流萤切入特写、HUD 显示确认浮条）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnUltimateConfirmStarted, ABattleUnit*, Caster, USkillDataAsset*, UltimateSkill);
//整轮终结技预约队列全部处理完毕并恢复原回合后广播（通知镜头切回普通回合，避免多人连大之间闪回）
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnUltimateSequenceFinished);
//玩家回合选技类型（普攻/战技）或战技准备状态变化时广播，供 HUD 刷新按钮高亮与操作提示
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnActionSelectionChanged, EBattleActionSelection, NewSelection, ECombatSkillPrepareState, NewPrepareState);
//战斗辅助开关（二倍速 / 自动战斗）变化时广播，供右上角三联胶囊工具栏刷新高亮状态
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBattleAssistStateChanged, bool, bIsDoubleSpeed, bool, bIsAutoBattle);

UCLASS(BlueprintType)
class GAMEPLAYBASICS_API ABattleManager : public AActor
{
	GENERATED_BODY()

public:
	ABattleManager();

	//恢复终结技插队前处于的阶段
	enum class ESuspendedTurnResumeMode : uint8
	{
		None,
		ResumeWaitPlayerInput,
		ResumeEnemyTurn,
		ResumeTurnEnd
	};

protected:
	virtual void BeginPlay() override;

	//关卡退出或销毁时清理未触发的定时器，防止野回调崩溃
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	//敌方自动攻击延迟定时器
	FTimerHandle EnemyTurnTimerHandle;

	//终结技动画的假定时器(先用 0.6 秒模拟演出，避免多人连大刷屏；M12 接入真动画后再改成播完回调)
	FTimerHandle UltimateActionTimerHandle;

	//普攻/战技 动作蒙太奇的兜底定时器
	FTimerHandle ActionAnimationTimerHandle;

	//战技准备蒙太奇播完到位定时器（与正式动作 ActionAnimationTimerHandle 完全隔离）
	FTimerHandle PrepareAnimationTimerHandle;

	//自动战斗：我方回合 AI 思考延迟定时器（预留短暂过渡方便玩家看清当前行动角色）
	FTimerHandle AutoBattleActionTimerHandle;

	//自动战斗：终结技全屏立绘闪现后的自动确认释放定时器
	FTimerHandle AutoUltimateConfirmTimerHandle;

	//记录由自动战斗 AI 排入 UltimateQueue 的槽位号（手动关闭自动战斗时仅撤回未执行的 AI 预约，保留手动预约）
	TSet<int32> AutoQueuedUltimateSlots;

	//准备动画递增序号与当前活跃序号（防止取消/插队后旧定时器回调串台）
	uint64 NextPrepareAnimSeq = 0;
	uint64 ActivePrepareAnimSeq = 0;

	//在 Preparing 期间玩家提前按第二次 E 时锁定的目标（避免播完前目标失效后静默换人）
	TWeakObjectPtr<ABattleUnit> BufferedCombatTarget;

	//当前正处于战技准备姿势的单位（用于取消或插队时精准停掉准备蒙太奇）
	UPROPERTY(Transient)
	TObjectPtr<ABattleUnit> PreparingCaster = nullptr;

	//记录终极技插队时所处的阶段，方便终结技释放完后接回原阶段
	ESuspendedTurnResumeMode SuspendedResumeMode = ESuspendedTurnResumeMode::None;

	//场景根组件
	UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot = nullptr;

public:

	//Battle|Config 类，配置属性
	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category = "Battle|Config")  //行动条总长度
	float ActionGaugeLength = 10000.0f; 

	UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category = "Battle|Config")   //关卡场景中预设的参战单位数组
	TArray<TObjectPtr<ABattleUnit>> InitialUnits;

	UPROPERTY(EditAnywhere,BlueprintReadWrite,Category = "Battle|Config")    //默认 BeginPlay 时 不自动开启战斗
	bool bAutoStartOnBeginPlay = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|Config", meta = (ClampMin = "1"))  //战技点上限
	int32 MaxSkillPoints = 5;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|Config", meta = (ClampMin = "0"))  //初始战技点数
	int32 InitialSkillPoints = 3;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|Config", meta = (ClampMin = "0.0")) //受击回能点数
	float HitEnergyGain = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Battle|Config")  //是否延迟敌方自动出招
	bool bAutoExecuteEnemyTurn = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|Config", meta = (ClampMin = "0.05")) //延迟敌方自动出招秒数
	float EnemyActionDelay = 0.6f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|Config", meta = (ClampMin = "0.05"))  //终结技动画耗时(暂定0.6f)
	float UltimateActionDelay = 0.6f;


	//动态生成战斗单位所使用的蓝图类(在 BP_BattleManager中选为 BP_BattleUnit,未配时自动回退 C++ 基类 ABattleUnit)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|Arena")
	TSubclassOf<ABattleUnit> BattleUnitClass;

	//战斗区我方 4 个站位点
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Battle|Arena")
	TArray<TObjectPtr<AActor>> AllySpawnPoints;

	//战斗区敌方站位点
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Battle|Arena")
	TArray<TObjectPtr<AActor>> EnemySpwanPoints;

	//我方箱庭先手攻击进入战斗，开局额外获得的能量
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Battle|Arena", meta = (ClampMin = "0.0"))
	float AmbushBonusEnergy = 20.0f;

	//当单位未配置 技能动画时 展示耗时
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|Animation", meta = (ClampMin = "0.05"))
	float DefaultActionDuration = 0.40f;

	//当单位配置技能动画时,在蒙太奇长度基础上额外追加的兜底宽限秒数
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|Animation", meta = (ClampMin = "0.05"))
	float ActionAnimationFallbackBuffer = 0.15f;

	//单次动作/终结技动画等待的最长安全超时上限
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|Animation", meta = (ClampMin = "0.5"))
	float MaxActionAnimationTimeout = 6.0f;



    //Battle|Runtime 类，运行时状态
	UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Battle|Runtime")  //当前战斗状态所处阶段
	EBattlePhase CurrentPhase = EBattlePhase::NotStarted;

	UPROPERTY(VisibleAnywhere,BlueprintReadOnly, Category = "Battle|Runtime") //当前战斗胜负
	EBattleResult BattleResult = EBattleResult::None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime") //本场战斗累计回合总数
	int32 TurnCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")  //全场参战槽位表
	TArray<FBattleSlot> BattleSlots;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime") //当前正在行动单位的槽位下标
	int32 CurrentTurnSlotIndex = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")  //当前正在行动的单位
	TObjectPtr<ABattleUnit> CurrentActiveUnit = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")  //当前剩余战技点数
	int32 CurrentSkillPoints = 3;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")  //当前选中目标单位
	TObjectPtr<ABattleUnit> SelectedTarget = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")  //终结技排队列表
	TArray<int32> UltimateQueue;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")  //被终结技打断的原行动者槽位号
	int32 SuspendedTurnSlotIndex = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")  //如果正在释放插队终结技，锁住其他按钮
	bool bIsExecutingUltimate = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")  //正在释放终结技的角色槽位号
	int32 CurrentUltimateSlotIndex = INDEX_NONE; 

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")  //正在释放终结技的角色指针
	TObjectPtr<ABattleUnit> CurrentUltimateUnit = nullptr;


	//本场战斗由 StartBattleFromPartyData 动态生成的单位列表
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	TArray<TObjectPtr<ABattleUnit>> SpawnedBattleUnits;

	//当前是否处于 等待施法者动作蒙太奇播完 的非阻塞演出状态
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	bool bIsWaitingForActionAnimation = false;

	//当前正在等待的动作蒙太奇是否为终结技
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	bool bActiveActionAnimIsUltimate = false;

	//当前正在播放动作的单位
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	TObjectPtr<ABattleUnit> ActiveActionAnimCaster = nullptr;

	//玩家回合当前选中的行动类型（默认 Normal；首次按 E 进入 CombatSkill 准备态，按 Q 退回 Normal）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	EBattleActionSelection CurrentActionSelection = EBattleActionSelection::Normal;

	//战技准备动画与二次确认缓存状态（Normal 态恒为 None；CombatSkill 态为 Preparing / Ready / Buffered）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	ECombatSkillPrepareState CombatSkillPrepareState = ECombatSkillPrepareState::None;

	//当前是否开启战斗二倍速（1.0x / 2.0x 全局时间膨胀，仅战斗期间生效，退回箱庭时强制复位为 1.0x）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	bool bIsDoubleSpeed = false;

	//当前是否开启崩铁风格自动战斗（自动托管我方普攻/战技/战技点预留/Buff 续杯/终结技插队）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	bool bIsAutoBattleEnabled = false;



	//Battle|Events 类 , 事件委托
	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnBattlePhaseChanged OnBattlePhaseChanged;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnTurnStarted OnTurnStarted;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnTurnEnded OnTurnEnded;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnActionOrderUpdated OnActionOrderUpdated;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnBattleEnded OnBattleEnded;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnSkillPointsChanged OnSkillPointsChanged;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnSelectedTargetChanged OnSelectedTargetChanged;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnSkillExecuted OnSkillExecuted;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnUltimateQueueChanged OnUltimateQueueChanged;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnUltimateStarted OnUltimateStarted;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnUltimateFinished OnUltimateFinished;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnUltimateConfirmStarted OnUltimateConfirmStarted;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnUltimateSequenceFinished OnUltimateSequenceFinished;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnActionSelectionChanged OnActionSelectionChanged;

	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnBattleAssistStateChanged OnBattleAssistStateChanged;


public:

	//Battle|Flow 类，战斗流程控制

	//按当前阶段、技能类型与选中目标统一刷新场上所有单位的胸口锁定准星（敌方红橙、友方青蓝，非输入态全隐藏）
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void UpdateBattleTargetReticles();

	UFUNCTION(BlueprintCallable, Category = "Battle|Flow")  //通用开战
	void StartBattle(const TArray<ABattleUnit*>& InUnits);

	UFUNCTION(BlueprintCallable, Category = "Battle|Flow")  //关卡快捷开战
	void StartBattleFromInitialUnits();

	UFUNCTION(BlueprintCallable, Category = "Battle|Flow")  //结束当前单位回合
	void EndCurrentTurn();

	UFUNCTION(BlueprintCallable, Category = "Battle|Flow")  //刷新行动条
	void RefreshActionOrder();


	//根据敌我阵容表在战斗区动态生成单位并立即开战
	UFUNCTION(BlueprintCallable, Category = "Battle|Flow")
	bool StartBattleFromPartyData(const TArray<UBattleUnitDataAsset*>& AllyParty,
		const TArray<UBattleUnitDataAsset*>& EnemyParty, bool bIsPlayerAmbush = true);

	//清理当前战斗场状态与动态生成的战斗单位
	UFUNCTION(BlueprintCallable, Category = "Battle|Flow")
	void CleanupBattleArena();


	
	//Battle|Query 类 ，行动条预告与只读查询

	UFUNCTION(BlueprintPure, Category = "Battle|Query")  //获取行动条预告
	TArray<FTurnPreviewEntry> GetActionOrderPreview(int32 PreviewCount = 6)const;

	UFUNCTION(BlueprintPure, Category = "Battle|Query")  //计算基础行动值
	float CalculateBaseActionValue(const ABattleUnit* Unit)const;

	UFUNCTION(BlueprintPure, Category = "Battle|Query")  //获取指定阵营存活单位列表
	TArray<ABattleUnit*> GetAliveUnitsByTeam(EBattleTeam Team)const;
	
	UFUNCTION(BlueprintPure, Category = "Battle|Query")  //判断战斗是否已结束
	bool IsBattleEnded()const;

	UFUNCTION(BlueprintPure, Category = "Battle|Query")  //判断当前是否正处于等待玩家输入指令的回合
	bool IsPlayerTurn()const;

	UFUNCTION(BlueprintPure, Category = "Battle|Query")  //检查指定技能当前是否满足战技点消耗
	bool CanAffordSkill(const USkillDataAsset* Skill) const;


	//Battle|Action 类，技能指令与目标选择

	//玩家普攻入口（Q 或普攻按钮）：若当前处于战技选中态则仅撤销并退回普攻；若已是普攻态则立即释放普攻。返回值 true 表示输入已被接纳
	UFUNCTION(BlueprintCallable, Category = "Battle|Action")
	bool SubmitPlayerNormalAttack();

	//玩家战技入口（E 或战技按钮）：首次按下进入战技准备姿势；准备期间再按缓存一次确认；准备到位后再按立即释放。返回值 true 表示输入已被接纳
	UFUNCTION(BlueprintCallable, Category = "Battle|Action")
	bool SubmitPlayerCombatSkill();

	//取消当前战技选中与输入缓存，退回默认普攻态（供 Q 撤销、打开大招确认浮条、大招插队、回合切换或死亡时统一调用）
	UFUNCTION(BlueprintCallable, Category = "Battle|Action")
	void CancelCombatSkillSelection(bool bStopPrepareMontage = true);

	//当前是否已缓存战技确认（Buffered 期间冻结普通目标切换，等待准备动画播完自动释放）
	UFUNCTION(BlueprintPure, Category = "Battle|Query")
	bool IsCombatSkillBuffered() const { return CombatSkillPrepareState == ECombatSkillPrepareState::Buffered; }

	UFUNCTION(BlueprintCallable, Category = "Battle|Action") //当前选中目标
	void SelectTarget(ABattleUnit* NewTarget);

	UFUNCTION(BlueprintCallable, Category = "Battle|Action")  //按阵营切换到下一个存活目标
	ABattleUnit* CycleSelectedTargetByTeam(EBattleTeam TargetTeam);

	UFUNCTION(BlueprintCallable, Category = "Battle|Action")  //执行当前敌方单位自动回合
	void ExecuteCurrentEnemyTurn();

	
	//Battle|Ultimate 类，终结技插队接口

	UFUNCTION(BlueprintCallable, Category = "Battle|Ultimate")  //玩家点击角色终结技图标释放
	bool RequestUltimate(ABattleUnit* Unit);

	UFUNCTION(BlueprintCallable, Category = "Battle|Ultimate")  //玩家点击数字键 1/2/3/4 快捷键释放终结技
	bool RequestUltimateBySlot(int32 SlotIndex);

	UFUNCTION(BlueprintCallable, Category = "Battle|Ultimate")  //终结技释放完后的承接：排队的继续释放/全部放完恢复原回合
	void FinishCurrentUltimate();

	UFUNCTION(BlueprintPure, Category = "Battle|Ultimate")  //角色终结技图标是否亮起(代表可释放)
	bool CanRequestUltimate(const ABattleUnit* Unit)const;

	UFUNCTION(BlueprintPure, Category = "Battle|Ultimate")  //角色终结技是否在排队
	bool IsUltimateQueued(int32 SlotIndex)const;

	UFUNCTION(BlueprintPure, Category = "Battle|Ultimate")  //获取正在排队的槽位表，用于 UI 按顺序放终结技排队小头像
	TArray<int32> GetQueuedUltimateSlots()const;

	// 普攻收招后才插队时，该普通行动已完成，行动条不再显示它。
	bool IsSuspendedTurnEnding() const { return SuspendedResumeMode == ESuspendedTurnResumeMode::ResumeTurnEnd; }

	//当前是否正处于终结技特写等待玩家确认阶段（WaitUltimateConfirm）
	UFUNCTION(BlueprintPure, Category = "Battle|Ultimate")
	bool IsWaitingUltimateConfirm() const;

	//检查当前已出队的终结技是否仍满足正式释放资格（独立于 CanRequestUltimate，不排除 CurrentUltimateSlotIndex）
	UFUNCTION(BlueprintPure, Category = "Battle|Ultimate")
	bool CanConfirmCurrentUltimate() const;

	//玩家按 Space 或点确认按钮：消耗能量、激活变身并正式释放当前待确认的终结技
	UFUNCTION(BlueprintCallable, Category = "Battle|Ultimate")
	bool ConfirmCurrentUltimate();

	//玩家点击取消按钮：不扣能量，跳过当前终结技并继续处理后续预约队列（队列空则恢复原回合）
	UFUNCTION(BlueprintCallable, Category = "Battle|Ultimate")
	void CancelCurrentUltimate();

     
	//动作演出完毕统一收口接口
	UFUNCTION(BlueprintCallable, Category = "Battle|Animation")
	void NotifyActionAnimationFinished(ABattleUnit* InCaster = nullptr);

	// -------------------- 战斗辅助控制（二倍速 / 自动战斗） --------------------

	//设置战斗二倍速开关（并同步持久化到 GameInstance，跨场记忆）
	UFUNCTION(BlueprintCallable, Category = "Battle|Assist")
	void SetBattleSpeedDouble(bool bEnable);

	//切换战斗二倍速（1x <-> 2x）
	UFUNCTION(BlueprintCallable, Category = "Battle|Assist")
	void ToggleBattleSpeed();

	//查询当前是否处于二倍速
	UFUNCTION(BlueprintPure, Category = "Battle|Assist")
	bool IsBattleSpeedDouble() const { return bIsDoubleSpeed; }

	//设置自动战斗开关（开启后立即托管我方回合与满能终结技，关闭后立刻无损归还手动操作）
	UFUNCTION(BlueprintCallable, Category = "Battle|Assist")
	void SetAutoBattleEnabled(bool bEnable);

	//切换自动战斗状态
	UFUNCTION(BlueprintCallable, Category = "Battle|Assist")
	void ToggleAutoBattle();

	//查询当前是否处于自动战斗模式
	UFUNCTION(BlueprintPure, Category = "Battle|Assist")
	bool IsAutoBattleEnabled() const { return bIsAutoBattleEnabled; }

	//根据当前 bIsDoubleSpeed 刷新全局时间膨胀（战斗中 2x/1x，非战斗状态强制 1x）
	void ApplyBattleTimeDilation();

	//强制将全局时间膨胀复位为 1.0x（退出战斗、结算或销毁时调用）
	void ResetBattleTimeDilation();


protected:

	//切换战斗阶段
	void SetBattlePhase(EBattlePhase NewPhase);

	//推进回合
	void AdvanceToNextTurn();

	//判定战斗胜负
	bool CheckBattleOutcome();

	//处理单位阵亡回调
	UFUNCTION()
	void HandleUnitDied(ABattleUnit* DeadUnit);

	//判断槽位的行动优先级
	static bool IsSlotPriorityHigher(const FBattleSlot& A, const FBattleSlot& B);

	//调整我方共享战技点使其在正常范围内
	void ModifySkillPoints(int32 Delta);

	//统一目标容器，收集本次技能生效的全部存活目标
	TArray<ABattleUnit*> CollectSkillTargets(ABattleUnit* Caster, const USkillDataAsset* Skill, ABattleUnit* PrimaryTarget)const;

	//统一技能执行
	bool ExecuteSkill(ABattleUnit* Caster, USkillDataAsset* Skill, ABattleUnit* PrimaryTarget, bool bConsumeActionTurn = true);

	//单位有效速度变化时(Buff 生效或过期),调整AV
	void AdjustSlotActionValueOnSpeedChange(ABattleUnit* Unit, float OldSpeed, float NewSpeed);

	//确保 SelectedTarget 指向一个合理的默认存活目标(根据即将释放的技能目标阵营或默认敌方)
	void EnsureValidSelectedTargetForTeam(EBattleTeam PreferredTeam);

	// 检查队列是否有角色要插队释放终结技,有就从队列拽出来开大并返回 true，没人排队就返回 false
	bool CheckInterruptAndContinue();

	// 把原本 EndCurrentTurn() 里的收尾动作拆出来（扣 Buff 倒计时 + 重置跑道 AV + 切下一人），方便插队完接着执行
	void CompleteCurrentTurnEnd();

	//记下终结技打断的回合，释放完后恢复
	void SuspendCurrentTurn(ESuspendedTurnResumeMode ResumeMode);

	//恢复被终结技大段的回合后清除原纪录
	void ClearSuspendedTurnState();

	//所有终结技放完后，按照记录将回合归还(如果原本轮到的 Boss 被大招秒了，就跳过它直接切下一人)
	void ResumeSuspendedTurn();

	//一键清空大招排队列表（开新局或战斗直接胜利结束时调用，防止赢了之后后面排队的大招还继续放）
	void ClearUltimateQueue();

	//让通过校验的队首角色进入终结技特写确认阶段（不扣能量、不覆盖 CurrentActiveUnit）
	void BeginUltimateConfirmation(ABattleUnit* Caster, USkillDataAsset* UltimateSkill);

	//当前终结技释放完、被取消或失效后的统一出口：继续下一位预约确认，或队列耗尽时恢复原回合
	void ContinueUltimateQueueOrResumeTurn();

	//统一清理 CurrentUltimateUnit / CurrentUltimateSlotIndex / bIsExecutingUltimate
	void ClearCurrentUltimateState();


	//根据阵营与序号计算战斗单位生成位置与朝向
	FTransform GetBattleSpawnTransform(EBattleTeam Team,int32 IndexTeam)const;

	//启动一次动作演出等待(播放 Caster 的 SkillMontage、订阅其 OnActionMontageEnded、并启动带上限钳制的兜底定时器)
	void BeginActionAnimationWait(ABattleUnit* Caster, USkillDataAsset* Skill, bool bIsUltimate);

	//清理当前动作等待状态(停掉两个动作兜底定时器、解绑施法者的 OnActionMontageEnded、归零等待标记)
	void ClearActionAnimationWaitState();

	//绑定给 OnActionMontageEnded 的回调，转交给 NotifyActionAnimationFinished(Unit)
	UFUNCTION()
	void HandleUnitActionMontageEnded(ABattleUnit* Unit);

	//动作等待递增序号与当前活跃序号（防止同角色连动时同步重入或旧定时器串台）
	uint64 NextActionAnimSeq = 0;
	uint64 ActiveActionAnimSeq = 0;

	//兜底安全定时器超时回调
	void HandleActionAnimationFallbackTimeout(uint64 ExpectedSeq);

	// -------------------- 技能命中帧延迟结算（攻击接触到怪物再触发受击与扣血） --------------------

	//待结算的技能命中上下文（ExecuteSkill 播蒙太奇时先暂存，等到 AnimNotify_BattleSkillHit 或定时兜底再真正结算）
	TWeakObjectPtr<ABattleUnit> PendingImpactCaster;
	UPROPERTY(Transient)
	TObjectPtr<USkillDataAsset> PendingImpactSkill = nullptr;
	TArray<TWeakObjectPtr<ABattleUnit>> PendingImpactTargets;
	uint64 NextSkillImpactSeq = 0;
	uint64 ActiveSkillImpactSeq = 0;
	bool bHasPendingSkillImpact = false;
	FTimerHandle SkillImpactTimerHandle;

	//登记一次待结算的技能命中（订阅施法者 OnSkillHitImpact，并按 HitImpactDelay / FallbackImpactRatio 启动兜底定时）
	void SchedulePendingSkillImpact(ABattleUnit* Caster, USkillDataAsset* Skill, const TArray<ABattleUnit*>& Targets, float PlayedMontageDuration);

	//真正执行伤害/治疗/Buff 与受击动画结算（带 bHasPendingSkillImpact 防重入锁，保证每次出手只结算一次）
	void CommitPendingSkillImpact();

	//清理待结算状态、停定时器并解绑 OnSkillHitImpact
	void ClearPendingSkillImpact();

	//收到蒙太奇 AnimNotify_BattleSkillHit 通知时的回调
	UFUNCTION()
	void HandleUnitSkillHitImpact(ABattleUnit* Unit);

	//延迟命中兜底定时器回调（未配置 AnimNotify 或配置了固定 HitImpactDelay 时触发）
	void HandleSkillImpactTimerExpired(uint64 ExpectedSeq);

	//战技准备蒙太奇定时到位回调（Preparing -> Ready；Buffered -> 复核目标后自动提交一次战技）
	void HandlePrepareAnimationCompleted(uint64 ExpectedSeq);

	//真正执行已选中的战技（先封闭重入并清理准备态，不显式 Stop 准备蒙太奇以免闪回 Idle，再进入 ExecuteSkill）
	bool CommitSelectedCombatSkill(ABattleUnit* PrimaryTarget);

	//内部清理战技选中与准备态（统一停定时器、失效序号、可选停蒙太奇或播复位过渡并按需广播 OnActionSelectionChanged）
	void ResetActionSelectionState(bool bStopPrepareMontage, bool bRestoreEnemyTarget, bool bBroadcastChange, bool bPlayCancelTransition = false);

	//校验单体目标是否对指定施法者与技能依然有效（防止 Buffered 目标失效时被 CollectSkillTargets 静默换人）
	bool IsSingleTargetStillValidForSkill(const ABattleUnit* Caster, const USkillDataAsset* Skill, const ABattleUnit* Target) const;

	// -------------------- 自动战斗 AI 内部调度（崩铁战技点经济 + Buff 续杯 + 满能开大） --------------------

	//检查是否需要启动自动战斗决策（尝试满能自动插队开大，或在 WaitPlayerInput 下排程我方自动行动）
	void TryScheduleAutoBattleAction();

	//扫描全部存活我方角色，将满足 CanRequestUltimate 的角色依次自动入队释放终结技
	bool TryAutoQueueReadyUltimates();

	//执行当前我方行动角色的自动战斗回合（含奶妈救人、辅助续 Buff、输出预留战技点决策）
	void ExecuteAutoBattleAllyTurn();

	//自动战斗模式下，在终结技全屏立绘短暂展示后自动确认释放当前终结技
	void ExecuteAutoUltimateConfirm();

	//清理自动战斗相关的延迟定时器
	void ClearAutoBattleTimers();

	//评估指定我方角色当前是否应释放战技（true=放战技，false=打普攻产点）
	bool DecideAutoBattleUseCombatSkill(ABattleUnit* Caster, FString& OutReason) const;

	//判断某个团队/单体 Buff 技能当前是否处于“缺失或即将到期（剩余 <= 1 回合）”状态
	bool DoesBuffSkillNeedRefresh(ABattleUnit* Caster, const USkillDataAsset* BuffSkill, ABattleUnit* ExplicitTarget = nullptr) const;

	//自动战斗单体攻击优选敌方目标（优先斩杀残血 <= 25% 敌人，否则锁定当前血量最高的精英/高威胁目标）
	ABattleUnit* SelectAutoBattleEnemyTarget() const;

	//自动战斗单体治疗/辅助优选我方目标（优先血量百分比最低的存活队友）
	ABattleUnit* SelectAutoBattleLowestHPAlly() const;
};

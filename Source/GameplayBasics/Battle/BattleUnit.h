#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Data/BattleTypes.h"
#include "BattleUnit.generated.h"

class USceneComponent;
class USkeletalMeshComponent;
class UWidgetComponent;
class UMaterialInterface;
class UBattleUnitDataAsset;
class USkillDataAsset;
class UAnimMontage;
class UAnimInstance;


//定义委托类型
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnUnitStatsChanged, ABattleUnit*, Unit);  //血量、能量或状态变化时通知 UI 刷新
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnUnitDied, ABattleUnit*, Unit);  //单位首次阵亡时通知 ABattleManager 处理胜负与移除调度
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnUnitActionMontageEnded, ABattleUnit*, Unit);//单位主动释放技能的动作蒙太奇结束(或被打断)时通知 ABattleManager 推进状态机
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnUnitSkillHitImpact, ABattleUnit*, Unit); //技能蒙太奇播到 AnimNotify_BattleSkillHit 命中帧时通知 ABattleManager 结算伤害与受击动画


UCLASS(BlueprintType)
class GAMEPLAYBASICS_API ABattleUnit : public AActor
{
	GENERATED_BODY()

public:

	ABattleUnit();

	//Config分类，角色配置
	UPROPERTY(EditAnywhere, BlueprintReadOnly,Category = "Battle|Config")
	TObjectPtr<UBattleUnitDataAsset> UnitData = nullptr;

	//Runtime分类，战斗中实时的状态面板
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	int32 SlotIndex = INDEX_NONE;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	EBattleTeam Team = EBattleTeam::Ally;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	float MaxHP = 100.0f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	float CurrentHP = 100.0f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	float MaxEnergy = 100.0f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	float CurrentEnergy = 0.0f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	bool bIsAlive = true;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	TArray<FBuffInstance> ActiveBuffs;

	//当前是否已切换为终结技变身二阶段形态
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Battle|Runtime")
	bool bIsInUltimateForm = false;


	//Events分类，事件播报
	UPROPERTY(BlueprintAssignable,Category = "Battle|Events")
	FOnUnitStatsChanged OnStatsChanged;
	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnUnitDied OnUnitDied;

	//主动技能动作蒙太奇结束播报
	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnUnitActionMontageEnded OnActionMontageEnded;

	//主动技能命中帧播报（由蒙太奇轨道上的 AnimNotify_BattleSkillHit 触发）
	UPROPERTY(BlueprintAssignable, Category = "Battle|Events")
	FOnUnitSkillHitImpact OnSkillHitImpact;

protected:

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	//根组件，提供基础空间变换锚点
	UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot = nullptr;

	//骨骼网格体组件，显示模型与播放动画
	UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category = "Components")
	TObjectPtr<USkeletalMeshComponent> CharacterMesh = nullptr;

	//敌方头顶悬浮血条组件（Screen 空间，自动按模型身高定位到头顶正上方，带扣血残影条）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UWidgetComponent> OverheadHPWidgetComp = nullptr;

	//目标锁定准星组件（Screen 空间，自动按模型高度定位到胸口位置，选中/群攻时亮起红橙准星）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UWidgetComponent> TargetReticleWidgetComp = nullptr;

	//被选中时叠加在骨骼网格体上的边缘发光描边材质（友方冰蓝 / 敌方炽红，自动从 /Game/Materials/ 加载）
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> CachedAllyOutlineMaterial = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> CachedEnemyOutlineMaterial = nullptr;

	//当前正在等待结束回调的技能蒙太奇（用于过滤切新动作时旧蒙太奇被打断产生的过期回调）
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveActionMontage = nullptr;

	//当前正在循环播放的战技待机动态蒙太奇（由 StartCombatSkillIdleLoop 创建，切回普攻或释放技能时自动停止）
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveCombatSkillIdleMontage = nullptr;

	//战况详情面板专用正面展示动态蒙太奇（完全独立于战斗内的普攻与战技姿势）
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveDetailInspectMontage = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> TeamIdleMontage = nullptr;

	bool bShowTeamIdle = false;
	void RefreshTeamIdle();

	UFUNCTION()
	void HandleTeamIdleMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	//进入战况详情特写前的战斗朝向与战技准备态快照，关闭详情面板时无损还原
	bool bInDetailInspectShowcase = false;
	bool bWasInCombatSkillBeforeDetail = false;
	FRotator SavedBattleRotationBeforeDetail = FRotator::ZeroRotator;

	//蒙太奇播放序号（即使同一角色连续复用同一个 SkillMontage 资产，也能精确隔离旧回调）
	uint64 NextActionMontageSeq = 0;
	uint64 ActiveActionMontageSeq = 0;

	//记录开战初始站位坐标与朝向（近战怪物瞬移至我方身前攻击、或角色转向目标后，动作结束时用于精准归位）
	FVector DefaultBattleLocation = FVector::ZeroVector;
	FRotator DefaultBattleRotation = FRotator::ZeroRotator;
	bool bIsAtMeleeAttackPosition = false;

	//记录蓝图原始骨骼相对缩放（防止精英怪倍率覆盖其他单位蓝图缩放或在重复初始化时叠乘，P2-01）
	FVector BaseMeshRelativeScale = FVector::OneVector;
	bool bCachedBaseMeshScale = false;

	//攻击/技能结束后延迟回正默认朝向的定时器（避免动作刚播完立刻僵硬转回去）
	FTimerHandle FacingRestoreTimerHandle;

	//阵亡倒地定格与灵光消散定时器（防止 DeathMontage 播完自动混出回 Idle 重新站起来）
	FTimerHandle DeathFreezeTimerHandle;
	FTimerHandle DeathDissolveTimerHandle;
	float DeathDissolveElapsed = 0.0f;
	FVector PreDeathMeshRelativeLocation = FVector::ZeroVector;
	FVector PreDeathMeshRelativeScale = FVector::OneVector;

	//倒地末端定格并触发灵光粒子消散
	void BeginDeathDissolve();
	//逐帧推进倒地消散动画，结束后彻底隐藏尸体
	void TickDeathDissolve();

public:
	//数据初始化
	UFUNCTION(BlueprintCallable, Category = "Battle|Unit")
	void InitializeFromData(UBattleUnitDataAsset* InUnitData, int32 InSlotIndex);

	//受击扣血
	UFUNCTION(BlueprintCallable,Category = "Battle|Combat")
	float ApplyDamage(float DamageAmount);

	//治疗回血
	UFUNCTION(BlueprintCallable, Category = "Battle|Combat")
	float ApplyHeal(float HealAmount);

	//回能
	UFUNCTION(BlueprintCallable, Category = "Battle|Combat")
	void AddEnergy(float Amount);

	//能否释放终结技
	UFUNCTION(BlueprintPure, Category = "Battle|Stats")
	bool CanCastUltimate()const;

	//释放终结技
	UFUNCTION(BlueprintCallable, Category = "Battle|Combat")
	void ConsumeUltimateEnergy();

	//获取单位当前实际攻击力(基础攻击力+buff)
	UFUNCTION(BlueprintPure, Category = "Battle|Stats")
	float GetEffectiveAttack()const;

	//获取单位当前实际防御力
	UFUNCTION(BlueprintPure, Category = "Battle|Stats")
	float GetEffectiveDefense()const;

	//获取当前单位实际速度
	UFUNCTION(BlueprintPure, Category = "Battle|Stats")
	float GetEffectiveSpeed()const;

	//获取单位名称
	UFUNCTION(BlueprintPure, Category = "Battle|Stats")
	FText GetUnitName()const;

	//普攻获取接口
	UFUNCTION(BlueprintPure,Category = "Battle|Skills")
	USkillDataAsset* GetNormalAttackSkill()const;

	//战技获取接口
	UFUNCTION(BlueprintPure, Category = "Battle|Skills")
	USkillDataAsset* GetCombatSkill()const;

	//终结技获取接口
	UFUNCTION(BlueprintPure, Category = "Battle|Skills")
	USkillDataAsset* GetUltimateSkill()const;

	//施加或刷新Buff
	UFUNCTION(BlueprintCallable,Category="Battle|Buff")
	void AddOrRefreshBuff(const FBuffInstance& NewBuff);

	//回合结束时，结算 Buff
	UFUNCTION(BlueprintCallable,Category="Battle|Buff")
	bool TickBuffsOnTurnEnd();

	//获取单位的骨骼网格体组件
	UFUNCTION(BlueprintPure, Category = "Battle|Visual")
	USkeletalMeshComponent* GetCharacterMesh()const;

	//播放指定技能的动作蒙太奇并触发蓝图视觉钩子，返回蒙太奇实际播放时长
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	float PlaySkillMontage(USkillDataAsset* Skill);

	//播放战技准备姿势蒙太奇（不绑定 OnActionMontageEnded，避免与正式出手回调串台）
	//返回实际播放时长（秒）；若未配置准备蒙太奇或骨架不兼容则返回 0.0f，由 BattleManager 直接进入 Ready 态
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	float PlayCombatSkillPrepareMontage();

	//准备过渡播完进入 Ready 态后，无缝循环播放战技待机呼吸动画（配置了 CombatSkillIdleAnim 时生效，如星垂持礼帽呼吸）
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void StartCombatSkillIdleLoop();

	//平滑停止战技准备姿势蒙太奇并混出回待机；bPlayCancelTransition=true 且配置了 CombatSkillCancelMontage 时改播复位动画（如星重新戴帽）
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void StopCombatSkillPrepareMontage(float BlendOutTime = 0.15f, bool bPlayCancelTransition = false);

	//查询战技准备姿势蒙太奇当前是否仍处于活跃状态（含播完后关闭 AutoBlendOut 定格在最后一帧的状态）
	UFUNCTION(BlueprintPure, Category = "Battle|Visual")
	bool IsCombatSkillPrepareMontageActive() const;

	//切换“战况详情面板正面特写”独立展示态：进入时屏蔽战斗普攻/战技姿势并播放 DetailInspectIdleAnim，退出时无损恢复战斗姿势与朝向
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void SetDetailInspectShowcaseActive(bool bEnable);

	// 只监听回合通知切换表现，例如队友群疗时黄泉回到队列待机。
	UFUNCTION()
	void UpdateTeamIdleForTurn(ABattleUnit* ActingUnit);

	UFUNCTION()
	void EndTurnPresentation(ABattleUnit* EndedUnit);

	//播放受击反应蒙太奇并触发蓝图受击表现
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void PlayHitReaction();

	//播放阵亡时倒地蒙太奇并触发蓝图阵亡表现
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void PlayDeathAnimation();

	//切换终结技变身二阶段形态
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void SetUltimateFormActive(bool bEnable);

	//水平旋转自身朝向，正对指定目标 Actor（仅调整 Yaw，不改变 Pitch/Roll；例如按 Tab 切目标或出手攻击时对准所选怪物）
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void FaceTargetUnit(const AActor* TargetActor);

	//瞬移至目标身前指定距离处并面向目标（用于敌方近战攻击：先瞬移到我方角色身前再挥击，不改变 Z 轴防穿地）
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void TeleportInFrontOfTarget(const FVector& TargetLocation, float StandDistance);

	//立刻归位到开战初始站位坐标与朝向（近战攻击动画结束后调用，确保敌方瞬间回到原位）
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void RestoreDefaultBattleTransform();

	//查询当前是否正处于“瞬移到目标身前”的近战攻击位
	UFUNCTION(BlueprintPure, Category = "Battle|Visual")
	bool IsAtMeleeAttackPosition() const { return bIsAtMeleeAttackPosition; }

	//恢复开战时的默认站位朝向（回合结束或释放完动作后调用）
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void RestoreDefaultFacing();

	//延迟指定秒数后再恢复默认站位朝向（例如技能结束后延迟 0.5 秒再回正，动作衔接更自然）
	void ScheduleRestoreDefaultFacing(float DelaySeconds = 0.5f);

	//由 AnimNotify_BattleSkillHit 在攻击接触帧调用，校验来源动画匹配当前活跃技能蒙太奇后广播 OnSkillHitImpact
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void NotifySkillHitImpact(const UAnimSequenceBase* SourceAnimation = nullptr);

	//查询当前正在播放的主动技能蒙太奇（用于 BattleManager 校验命中通知来源）
	UFUNCTION(BlueprintPure, Category = "Battle|Visual")
	UAnimMontage* GetActiveActionMontage() const { return ActiveActionMontage.Get(); }

	//设置胸口锁定准星状态（0=隐藏, 1=群攻波及副目标, 2=主锁定目标；bIsAllyTarget=true 为青蓝色友方准星）
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void SetTargetReticleMode(int32 Mode, bool bIsAllyTarget = false);

	//刷新头顶悬浮血条显示与锚点高度（敌方存活时可见，死亡自动隐藏）
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void RefreshOverheadHealthWidget();

	//在单位胸口上方弹出 3D 弹跳伤害/暴击/治疗飘字（0.95 秒后自动回收）
	UFUNCTION(BlueprintCallable, Category = "Battle|Visual")
	void SpawnFloatingCombatNumber(float Amount, bool bIsHeal);

	//蓝图表现钩子 单位释放技能时触发(播粒子特效、武器发光、冲刺位移或大招语音)
	UFUNCTION(BlueprintImplementableEvent, Category = "Battle|Visual")
	void BP_OnSkillActionStarted(USkillDataAsset* Skill);

	//蓝图表现钩子 单位受击且存活触发(受击闪白、火花粒子)
	UFUNCTION(BlueprintImplementableEvent, Category = "Battle|Visual")
	void BP_OnHitReact();

	//蓝图表现钩子 单位血量归零阵亡时触发(消散特效、隐藏武器或延迟隐身)
	UFUNCTION(BlueprintImplementableEvent, Category = "Battle|Visual")
	void BP_OnUnitDied();

	//蓝图表现钩子 单位在常态一阶段与大招二阶段之间切换模型后触发(流萤变身瞬间的火焰爆气特效)
	UFUNCTION(BlueprintImplementableEvent, Category = "Battle|Visual")
	void BP_OnUltimateFormChanged(bool bInUltimateForm);


protected:
	void HandleActionMontageEnded(UAnimMontage* Montage, bool bInterrupted, uint64 ExpectedSeq);
};

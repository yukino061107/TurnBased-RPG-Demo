#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/TimerHandle.h"
#include "ExploreEnemy.generated.h"

class UCapsuleComponent;
class USphereComponent;
class USkeletalMeshComponent;
class UWidgetComponent;
class UPrimitiveComponent;
class UBattleUnitDataAsset;
class UExploreEnemyAlertWidget;
class AExploreCharacter;
class UAnimSequence;
class UAnimMontage;
struct FHitResult;


UENUM(BlueprintType)
enum class EExploreEnemyAlertState : uint8
{
	Idle UMETA(DisplayName = "Idle(待机)"),
	Alerting UMETA(DisplayName = "Altering(警戒中)"),
	Chasing UMETA(DisplayName = "Chasing(追击)")
};

//箱庭敌人被玩家攻击成功广播
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnExploreEnemyTriggeredEncounter, AExploreEnemy*, Enemy, AExploreCharacter*, PlayerCharacter,
	bool,bIsPlayerAmbush);

UCLASS(BlueprintType,Blueprintable)
class GAMEPLAYBASICS_API AExploreEnemy : public AActor
{
	GENERATED_BODY()

protected:

	//构造函数，关闭每帧Tick，创建根碰撞胶囊体与模型组件，并配好防遮挡镜头、可被普攻扫到的碰撞通道
	AExploreEnemy();
protected:

	//开局初始化:记录出生位置、补齐默认模型、绑定警戒球体进出重叠事件
	virtual void BeginPlay() override;

	// 退出或销毁收尾：解绑警戒球体事件并清理冷却定时器，防止关卡切换或销毁后触发野回调
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	//仅在 Altering / Chasing 激活每帧Tick ，累计警戒时长、转向、追击和主动攻击
	virtual void Tick(float DeltaTime) override;

public:

	//----------------------实体组件---------------------------

	//根碰撞胶囊体
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCapsuleComponent> CollisionCapsule = nullptr;

	//敌人外观骨骼网格体
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> EnemyMesh = nullptr;

	//敌人警戒球体
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> AlertSphere = nullptr;

	//头顶警戒状态 3D 挂点组件（Screen 空间始终朝向镜头，用于显示圆形警戒进度条与满格红色感叹号）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UWidgetComponent> AlertWidgetComp = nullptr;

	//-----------------遇敌配置---------------------

	//怪物展示名
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Config")
	FText EnemyDisplayName;

	//命中地图怪后，进战生成的完整敌方阵容表
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Config")
	TArray<TObjectPtr<UBattleUnitDataAsset>> EncounterEnemyParty;

	//是否为精英怪（黄泉秘技斩击命中普通小兵直接箱庭秒杀不进战，命中精英怪则拉入战斗并附加开场全体微量伤害）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Explore|Config")
	bool bIsElite = false;

	//受击时是否允许触发遇敌
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Config")
	bool bTriggerEncounterOnHit = true;

	//触发遇敌后是否等待冷却自动解锁重打
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Config")
	bool bAutoResetTriggerAfterCooldown = true;

	//遇敌状态锁自动重置冷却时间
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Config", meta = (ClampMin = "0.1"))
	float EncounterCooldown = 1.5f;

	//----------------------警戒与主动追击配置--------------------

	//是否启用 靠近警戒读条 -> 主动追击攻击 行为
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Explore|Alert")
	bool bEnableAlertAndChase = true;

	//警戒触发球体半径
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Alert", meta = (ClampMin = "100.0"))
	float AlertRadius = 450.0f;

	//警戒值蓄满所需时间
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Alert", meta = (ClampMin = "0.2"))
	float AlertDuration = 3.0f;

	//警戒值消退速率
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Alert", meta = (ClampMin = "0.1"))
	float AlertDecayRate = 1.5f;

	//怪物追击移动速度
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Alert", meta = (ClampMin = "50.0"))
	float ChaseSpeed = 320.0f;

	//怪物转身面向玩家的速度
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Alert", meta = (ClampMin = "1.0"))
	float AlertRotationSpeed = 6.0f;

	//怪物主动攻击的判定距离
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Alert", meta = (ClampMin = "50.0"))
	float AttackTriggerRange = 110.f;

	//最大追击脱离距离(玩家甩开怪物超过 10 米或怪物离出生点超过 10 米均放弃追击)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Alert", meta = (ClampMin = "200.0"))
	float MaxChaseDistance = 1000.0f;

	//头顶警戒 UI 蓝图类（需继承 UExploreEnemyAlertWidget，如 WBP_ExploreEnemyAlert）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|AlertUI")
	TSubclassOf<UExploreEnemyAlertWidget> AlertWidgetClass;

	//头顶警戒 UI 相对怪物根节点的偏移高度（大体型精英如 Prime_Helix 可在实例上适当调高 Z）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|AlertUI")
	FVector AlertWidgetOffset = FVector(0.0f, 0.0f, 155.0f);

	//头顶警戒 UI 的屏幕绘制尺寸（像素）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|AlertUI")
	FVector2D AlertWidgetDrawSize = FVector2D(84.0f, 84.0f);

	//追击玩家时循环播放的奔跑动画序列（留空时 BeginPlay 自动按 Paragon 骨架匹配 Combat_Jog_*）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Animation")
	TObjectPtr<UAnimSequence> ChaseMoveAnim = nullptr;

	//脱战返回出生点时循环播放的行走/慢跑动画序列（留空时自动匹配 NonCombat_Jog_*）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Animation")
	TObjectPtr<UAnimSequence> ReturnMoveAnim = nullptr;

	//箱庭被玩家普攻接触命中瞬间播放的受击动画（留空时自动匹配 Hit_React_*）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Explore|Animation")
	TObjectPtr<UAnimSequence> ExploreHitAnim = nullptr;

	//--------------------运行时状态-------------------

	//当前是否已触发遇敌并处于锁定/冷却中
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	bool bEncounterTriggered = false;

	//该怪物是否已在回合战斗中被击败
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	bool bIsDefeated = false;

	//玩家普攻已命中、正处于 0.24s 受击停顿待进战窗口（期间暂停追击并禁止怪物反抢先手，P1-01）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	bool bPendingPlayerAmbush = false;

	//怪物当前所处的状态(待机、警戒、追击)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	EExploreEnemyAlertState AlertState = EExploreEnemyAlertState::Idle;

	//当前已在警戒圈累计的秒数
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	float CurrentAlertTime = 0.0f;

	//当前正在警戒或追击的玩家角色
	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	TObjectPtr<AExploreCharacter> AlertTarget = nullptr;

	//开局记录的初始站位与朝向（脱战后平滑归位）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	FVector InitialLocation = FVector::ZeroVector;

	FRotator InitialRotation = FRotator::ZeroRotator;
	bool bReturningHome = false;

	//-----------事件委托-----------
	
	//成功受击或主动追击命中触发遇敌时广播
	UPROPERTY(BlueprintAssignable, Category = "Explore|Events")
	FOnExploreEnemyTriggeredEncounter OnEncounterTriggered;

protected:
	// 控制受击/遇敌后自动重置 bEncounterTriggered 的定时器句柄
	FTimerHandle EncounterCooldownTimerHandle;

	// 当前正在 DefaultSlot 上循环播放的动态移动蒙太奇（追击/返航）
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveLocomotionMontage = nullptr;

	// 当前正在播放的移动动画序列缓存（避免每帧重复重启蒙太奇）
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> ActiveLocomotionAnim = nullptr;

	// 按当前模型骨架自动兜底加载 Paragon 对应的追击奔跑/返航行走/受击动画
	void AutoResolveExploreMoveAnimations();

	// 根据当前是否处于追击/返航状态，在 DefaultSlot 平滑播放或停止移动循环动画
	void UpdateLocomotionAnimation();

public:

	//----------遇敌交互与生命周期接口---------

	//判断当前是否满足触发遇敌条件
	UFUNCTION(BlueprintPure, Category = "Explore|Enemy")
	bool CanTriggerEncounter() const;

	//接受角色箱庭普攻命中
	UFUNCTION(BlueprintCallable, Category = "Explore|Enemy")
	bool ReceiveExploreHit(AExploreCharacter* Attacker);

	//在箱庭被玩家普攻接触帧击中时播放受击反应动画（进战停顿前呈现受击反馈）
	UFUNCTION(BlueprintCallable, Category = "Explore|Animation")
	void PlayExploreHitReaction();

	//获取当前警戒进度百分比
	UFUNCTION(BlueprintPure, Category = "Explore|Alert")
	float GetAlertProgress() const;

	//获取合法的敌人阵容数组
	UFUNCTION(BlueprintPure, Category = "Explore|Enemy")
	TArray<UBattleUnitDataAsset*> GetEncounterEnemyParty() const;

	//获取敌人展示名称
	UFUNCTION(BlueprintPure, Category = "Explore|Enemy")
	FText GetEnemyDisplayName()const;

	//判断是否为精英怪（优先读取 bIsElite；未勾选时若阵容里包含 Elite 资产名也自动识别为精英）
	UFUNCTION(BlueprintPure, Category = "Explore|Enemy")
	bool IsEliteEnemy() const;

	//被黄泉秘技直接在箱庭斩杀（仅用于普通小兵：标记击败并触发消散特效，不进战）
	UFUNCTION(BlueprintCallable, Category = "Explore|Enemy")
	bool ExecuteByTechnique(AExploreCharacter* Executor);

	//标记为已被击败
	UFUNCTION(BlueprintCallable, Category = "Explore|Enemy")
	void MarkDefeated();

	//重置遇敌触发锁
	UFUNCTION(BlueprintCallable, Category = "Explore|Enemy")
	void ResetEncounterTrigger();

	//主动检查警戒球内当前是否已有非隐身玩家（用于流萤解除隐身或战后切回 Explore 模式时立刻恢复警戒）
	UFUNCTION(BlueprintCallable, Category = "Explore|Alert")
	void RefreshAlertFromOverlaps();

	//设置/解除“已被玩家普攻命中、等待短暂受击硬直后进战”锁（期间冻结追击与敌方先手，P1-01）
	UFUNCTION(BlueprintCallable, Category = "Explore|Enemy")
	void SetPendingPlayerAmbush(bool bPending);

	//蓝图受击表现钩子(仅做表现,如闪红光、播受击抖动或受击音效)
	UFUNCTION(BlueprintImplementableEvent, Category = "Explore|Visual")
	void BP_OnExploreHit(AExploreCharacter* Attacker);

	//蓝图警戒状态切换钩子(仅做表现,如 Idle->Alerting 显示黄色问号、Alerting->Chasing 显示红色感叹号与提示音)
	UFUNCTION(BlueprintImplementableEvent, Category = "Explore|Visual")
	void BP_OnAlertStateChanged(EExploreEnemyAlertState OldState, EExploreEnemyAlertState NewState);

	//怪物追击靠近玩家并主动攻击进战触发(在 BP_ExploreEnemy 蓝图中直接播放怪物自带的挥击/扑咬蒙太奇)
	UFUNCTION(BlueprintImplementableEvent, Category = "Explore|Visual")
	void BP_OnEnemyExploreAttack();

	//普通小兵被黄泉秘技直接在箱庭斩杀时的蓝图表现钩子（可播紫色斩击消散特效或音效）
	UFUNCTION(BlueprintImplementableEvent, Category = "Explore|Visual")
	void BP_OnExecutedInExplore(AExploreCharacter* Executor);

protected:

	// 统一遇敌触发内核(同时服务于 我方砍中先手和怪物追上主动攻击)
	bool TriggerEncounterInternal(AExploreCharacter* PlayerCharacter, bool bIsPlayerAmbush);

	// 切换警戒追击状态并按需开关 Tick (Idle 关闭 Tick，Alerting / Chasing 开启 Tick)
	void SetAlertState(EExploreEnemyAlertState NewState);

	// 刷新头顶圆形警戒进度条与感叹号表现（在 BeginPlay / Tick / SetAlertState 中调用）
	void RefreshAlertWidget();

	//平滑旋转怪物水平朝向 面向指定目标位置
	void FaceTargetHorizontally(const FVector& TargetLocation, float DeltaTime);

	//玩家进入警戒球范围回调
	UFUNCTION()
	void HandleAlertSphereBeginOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, 
		bool bFromSweep, const FHitResult& SweepResult);
	
	//玩家离开境界球范围回调
	UFUNCTION()
	void HandleAlertSphereEndOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);
};
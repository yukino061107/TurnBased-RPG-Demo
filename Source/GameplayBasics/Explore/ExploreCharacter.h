#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
#include "Engine/TimerHandle.h"
#include "Explore/GameplayPlayerController.h"
#include "ExploreCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UWidgetComponent;
class UStaticMeshComponent;
class UInputMappingContext;
class UInputAction;
class UBattleUnitDataAsset;
class AExploreEnemy;

//箱庭普攻碰撞检测形状
UENUM(BlueprintType)
enum class EExploreAttackShape : uint8
{
	Sphere UMETA(DisplayName = "Sphere (球形检测)"),
	Box UMETA(DisplayName = "Box (盒体检测)")
};

//箱庭角色三档移动状态
UENUM(BlueprintType)
enum class EExploreMoveState : uint8
{
	Walk UMETA(DisplayName = "Walk (行走)"),
	Run UMETA(DisplayName = "Run (奔跑)"),
	Sprint UMETA(DisplayName = "Sprint (冲刺)")
};

//箱庭(按1、2、3、4)切换角色完成时广播
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnExploreMemberChanged, int32, NewMemberIndex, UBattleUnitDataAsset*, NewUnitData);

//移动状态切换时广播
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnExploreMoveStateChanged, EExploreMoveState, NewMoveState);

//箱庭普攻成功命中并触发敌人时广播
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnExploreEnemyHit, AExploreEnemy*, HitEnemy);

//流萤滞空秘技（Δ指令 - 焦土陨击）开关或倒计时变化时广播，供 ExploreHUD 切换右下角“下落”按钮
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnExploreAerialTechniqueStateChanged, bool, bIsActive, float, Radius, float, CountdownProgress);

//箱庭动作 UI 反馈通知（NormalAttack / Technique / TechniqueNoPoints），供 ExploreHUD 驱动按键金环与中央“秘技点不足”提示
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnExploreActionFeedback, FName, FeedbackTag);

UCLASS(BlueprintType,Blueprintable)
class GAMEPLAYBASICS_API AExploreCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	//构造函数，配置第三人称移动朝向规则，创建摄像机弹簧臂与跟随镜头、初始化默认行走速度
	AExploreCharacter();

protected:

	//开局初始化，同步当前移动速度，绑定玩家控制器模式事件，并从 GameInstance 读取初始领队角色
	virtual void BeginPlay()override;

	// 退出或销毁收尾,清理攻击冷却定时器、卸载箱庭模式输入映射并解绑控制器委托
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason)override;

	//角色被玩家控制器接管时触发(开局附身或战后恢复操控时，及时绑定控制模式监听并同步 IMC_Explore)
	virtual void PossessedBy(AController* NewController) override;

	//角色失去玩家控制器时触发(在 Super::UnPossessed() 之前卸载输入映射与解绑委托)
	virtual void UnPossessed()override;

	//绑定 EnhancedInput的 9 个输入动作(移动、视角、走跑、冲刺、普攻、1-4切人)
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)override;
	virtual void AddMovementInput(FVector WorldDirection, float ScaleValue, bool bForce = false) override;

public:

	//-------------摄像机组件--------------

	//第三人称弹簧臂(把镜头架在角色右后上方，随鼠标控制旋转并自动做防穿墙防遮挡)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USpringArmComponent> CameraBoom = nullptr;

	//玩家主视角摄像机(挂在弹簧臂末端，呈现越肩探索画面)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> FollowCamera = nullptr;

	//流萤滞空秘技地面法阵贴图组件（World 空间贴地渲染，随倒计时进度从暗红平滑增亮至炽烈金橙）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UWidgetComponent> AerialDiveZoneWidgetComp = nullptr;

	//流萤下落砸地瞬间天降金焰光柱组件（World 空间竖直面向相机）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UWidgetComponent> AerialDiveBeamWidgetComp = nullptr;

	//星发动秘技期间临时佩戴在头顶的同谐礼帽组件（平时隐藏，1.55 秒后自动收起）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> StelleTechniqueHatComp = nullptr;

	//------------- EnhancedInput 资产配置------------

	//箱庭探索专用按键映射表
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Input")
	TObjectPtr<UInputMappingContext> ExploreMappingContext = nullptr;

	//探索按键映射表优先级
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Input")
	int32 ExploreMappingPriority = 0;

	//移动输入动作
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Input")
	TObjectPtr<UInputAction> MoveAction = nullptr;

	//视角转动输入动作
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Input")
	TObjectPtr<UInputAction> LookAction = nullptr;

	//走/跑切换输入动作
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Input")
	TObjectPtr<UInputAction> ToggleWalkRunAction = nullptr;

	//冲刺输入动作
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Input")
	TObjectPtr<UInputAction> SprintAction = nullptr;

	//箱庭普攻输入动作
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Input")
	TObjectPtr<UInputAction> AttackAction = nullptr;

	//箱庭秘技输入动作（建议在 IMC_Explore 绑定 E 键；即使暂未绑定资产，控制器也会在 Explore 模式下兜底响应 E 键）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Input")
	TObjectPtr<UInputAction> TechniqueAction = nullptr;

	//切换角色1
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Input")
	TObjectPtr<UInputAction> SwitchMember1Action = nullptr;

	//切换角色2
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Input")
	TObjectPtr<UInputAction> SwitchMember2Action = nullptr;

	//切换角色3
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Input")
	TObjectPtr<UInputAction> SwitchMember3Action = nullptr;

	//切换角色4
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Input")
	TObjectPtr<UInputAction> SwitchMember4Action = nullptr;

	//------------移动与视角参数-------------

	//行走速度
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Movement", meta = (ClampMin = "50.0"))
	float WalkSpeed = 150.0f;

	//奔跑速度
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Movement", meta = (ClampMin = "100.0"))
	float RunSpeed = 500.0f;

	//冲刺速度
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Movement", meta = (ClampMin = "150.0"))
	float SprintSpeed = 750.0f;

	//鼠标事件灵敏度系数
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Movement", meta = (ClampMin = "0.1"))
	float LookSensitivity = 1.0f;

	//是否反转鼠标上下视角(默认 false 为上推抬头、下拉低头)
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Explore|Movement")
	bool bInvertLookY = false;

	//鼠标滚轮缩放镜头最小/最大臂长、单次步长与平滑插值速度
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Camera", meta = (ClampMin = "80.0"))
	float MinCameraArmLength = 180.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Camera", meta = (ClampMin = "200.0"))
	float MaxCameraArmLength = 650.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Camera", meta = (ClampMin = "5.0"))
	float CameraZoomStep = 45.0f;

	//镜头推拉平滑插值速度（越大跟手越快，越小越柔和；例如 10~15）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Camera", meta = (ClampMin = "1.0"))
	float CameraZoomInterpSpeed = 12.0f;

	//---------------箱庭普攻碰撞参数----------------

	//普攻范围检测形状
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Attack")
	EExploreAttackShape AttackShape = EExploreAttackShape::Sphere;

	//攻击检测中心点相对角色正前方的偏移距离
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Attack", meta = (ClampMin = "0.0"))
	float AttackForwardOffset = 120.0f;

	//球形检测半径
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Attack", meta = (ClampMin = "10.0"))
	float AttackSphereRadius = 110.0f;

	//盒体检测半尺寸
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Attack")
	FVector AttackBoxHalfExtent = FVector(90.0f, 75.0f, 80.0f);

	//普攻冷却时间
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Attack", meta = (ClampMin = "0.05"))
	float AttackCooldown = 1.0f;

	//箱庭普攻从出手到招式接触怪物的命中帧延迟（秒，避免刚抬手就瞬切进战）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Attack", meta = (ClampMin = "0.05", ClampMax = "1.2"))
	float ExploreAttackHitDelay = 0.24f;

	//击中怪物爆出打击特效并播放受击动画后，延迟切入战斗的停顿时间（秒）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Attack", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float ExploreHitToBattleDelay = 0.24f;

	//是否在场景中绘制普攻调试线框（默认关闭，调试时可手动开启）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Explore|Attack")
	bool bDrawDebugAttackShape = false;

	//调试线框在屏幕上停留的秒数
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Attack", meta = (ClampMin = "0.05"))
	float DebugDrawDuration = 1.0f;


	//--------------运行时状态--------------

	//当前移动状态
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	EExploreMoveState MoveState = EExploreMoveState::Run;

	//当前角色在队伍中的下标
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	int32 CurrentMemberIndex = 0;

	//当前角色对应的数据配置
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	TObjectPtr<UBattleUnitDataAsset> CurrentMemberData = nullptr;

	//普攻是否处于冷却
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	bool bIsAttackOnCooldown = false;

	//当前是否处于秘技冷却
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	bool bIsTechniqueOnCooldown = false;

	//当前是否处于流萤/萨姆升空隐身瞄准态（期间角色隐藏、怪物无法发现、脚下显示大圆形落点范围）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	bool bIsInAerialTechnique = false;

	//当前是否正在播放黄泉秘技突进斩击
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	bool bIsDashingTechnique = false;

	//当前是否正在播放萨姆从天而降下踢砸地
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Runtime")
	bool bIsDivingDown = false;

	//------------事件委托---------

	//切换角色
	UPROPERTY(BlueprintAssignable, Category = "Explore|Events")
	FOnExploreMemberChanged OnExploreMemberChanged;

	//切换移动状态
	UPROPERTY(BlueprintAssignable, Category = "Explore|Events")
	FOnExploreMoveStateChanged OnMoveStateChanged;

	//普攻命中有效敌人
	UPROPERTY(BlueprintAssignable, Category = "Explore|Events")
	FOnExploreEnemyHit OnExploreEnemyHit;

	//流萤滞空秘技开关通知（HUD 据此切换右下角按钮为专属“下落”按钮）
	UPROPERTY(BlueprintAssignable, Category = "Explore|Events")
	FOnExploreAerialTechniqueStateChanged OnAerialTechniqueStateChanged;

	//箱庭动作按下与提示反馈（供 HUD 点亮普攻/秘技金环与弹出“秘技点不足”）
	UPROPERTY(BlueprintAssignable, Category = "Explore|Events")
	FOnExploreActionFeedback OnExploreActionFeedback;

protected:

	//已绑定的强类型游戏控制器缓存(用于监听 OnControlModeChanged 与安全解绑)
	UPROPERTY(Transient)
	TObjectPtr<AGameplayPlayerController> BoundController = nullptr;

	//控制普攻冷却自动回复的定时器
	FTimerHandle AttackCooldownTimerHandle;

	//箱庭普攻命中帧判定定时器（出手后延迟到招式接触怪物时触发范围扫描）
	FTimerHandle AttackHitFrameTimerHandle;

	//箱庭普攻击中特效展示后延迟切入战斗的定时器
	FTimerHandle AttackEnterBattleTimerHandle;

	//当前是否等待本次普攻的命中帧判定（防重入）
	bool bPendingExploreAttackHit = false;

	//等待爆完击中特效后拉入战斗的命中敌人缓存
	TWeakObjectPtr<AExploreEnemy> PendingEncounterEnemy;

	//秘技冷却定时器
	FTimerHandle TechniqueCooldownTimerHandle;

	//流萤升空隐身最大持续时长兜底定时器
	FTimerHandle AerialTechniqueTimeoutHandle;

	//星秘技礼帽自动收起与落星彩带特效触发定时器
	FTimerHandle StelleHatHideTimerHandle;
	FTimerHandle StellePartyVFXTimerHandle;

	//星/风堇释放增益秘技播动作期间锁定 WSAD 移动的定时器、蒙太奇结束序列号与状态标记
	FTimerHandle BuffTechniqueMoveLockTimerHandle;
	bool bIsPlayingBuffTechnique = false;
	uint64 NextBuffTechniqueSeq = 0;
	uint64 ActiveBuffTechniqueSeq = 0;
	void UnlockBuffTechniqueMovement();
	void HandleBuffTechniqueMontageEnded(UAnimMontage* Montage, bool bInterrupted, uint64 ExpectedSeq);

	//秘技运行时插值状态
	float DashElapsed = 0.0f;
	float DashDuration = 0.24f;
	FVector DashVelocity = FVector::ZeroVector;
	float ActiveDashRadius = 115.0f;
	float ActiveOpeningDamageRatio = 0.12f;
	bool bDashConsumedTechniquePoint = false;

	// Keep at most three extra E presses, and clear them when the technique is interrupted.
	static constexpr int32 MaxQueuedAcheronSlashes = 3;
	int32 QueuedAcheronSlashes = 0;

	float DiveElapsed = 0.0f;
	float DiveDuration = 0.22f;
	float DiveStartMeshZ = 620.0f;
	float DefaultMeshZ = -88.0f;
	float ActiveDiveRadius = 420.0f;
	//流萤起砸瞬间锁定的落点世界坐标（保证地面爆裂特效与最终范围碰撞判定 100% 一致）
	FVector PendingDiveImpactCenter = FVector::ZeroVector;
	//流萤滞空倒计时累计时长与最大时长（用于驱动地面法阵由暗红渐亮至金橙）
	float AerialElapsed = 0.0f;
	float AerialMaxDuration = 5.0f;
	float SavedCameraArmLength = 380.0f;
	//鼠标滚轮期望臂长（Tick 中平滑插值逼近，替代瞬间跳变）
	float TargetCameraArmLength = 380.0f;
	FVector SavedCameraSocketOffset = FVector(0.0f, 35.0f, 55.0f);

	//防止同一次突进对同一只敌人重复结算
	TSet<TWeakObjectPtr<AExploreEnemy>> DashVisitedEnemies;

public:

	//-------------探索动作与对外查询接口-------------

	// 移动状态: 行走/奔跑 切换
	UFUNCTION(BlueprintCallable, Category = "Explore|Movement")
	void ToggleWalkRun();

	//开启或关闭冲刺(仅奔跑状态可进入冲刺)
	UFUNCTION(BlueprintCallable, Category = "Explore|Movement")
	void SetSprinting(bool bEnable);

	//设置当前的移动状态
	UFUNCTION(BlueprintCallable, Category = "Explore|Movement")
	void SetMoveState(EExploreMoveState NewMoveState);

	//切换到小队指定下标的领队角色
	UFUNCTION(BlueprintCallable, Category = "Explore|Party")
	bool SwitchExploreMember(int32 MemberIndex, bool bForceRefresh = false);

	//执行普攻
	UFUNCTION(BlueprintCallable, Category = "Explore|Attack")
	bool PerformExploreAttack();

	//箱庭普攻接触命中帧入口（可由动画蓝图/Notify 提前触发，未配置时由 ExploreAttackHitDelay 定时触发）
	UFUNCTION(BlueprintCallable, Category = "Explore|Attack")
	void NotifyExploreAttackHit();

	//主动通知当前已重叠警戒球的箱庭敌人立刻刷新警戒（用于流萤解除隐身或战后切回 Explore 模式时恢复警戒）
	UFUNCTION(BlueprintCallable, Category = "Explore|Alert")
	void RefreshNearbyEnemiesAlert();

	//短时预热全队 4 位探索角色的高精贴图（去重且仅查当前画质档，在开局与离开开场视频进入实机时调用）
	UFUNCTION(BlueprintCallable, Category = "Explore|Visual")
	void PrestreamExplorePartyTextures(float ResidentSeconds = 25.0f);

	//执行当前领队角色的箱庭秘技（按 E 触发：星/风堇挂开场 Buff，黄泉二形态突进斩杀小兵/精英进战，流萤升空隐身+二次确认砸地拉怪）
	UFUNCTION(BlueprintCallable, Category = "Explore|Technique")
	bool PerformExploreTechnique();

	//查询当前是否处于怪物无法识别的隐身态（流萤升空秘技期间为 true）
	UFUNCTION(BlueprintPure, Category = "Explore|Technique")
	bool IsStealthedFromEnemies() const { return bIsInAerialTechnique || bIsDivingDown; }

	//查询当前是否正处于流萤滞空瞄准态（未开始下踢）
	UFUNCTION(BlueprintPure, Category = "Explore|Technique")
	bool IsInAerialTechnique() const { return bIsInAerialTechnique && !bIsDivingDown; }

	//鼠标滚轮拉近/拉远当前探索角色镜头（WheelDelta > 0 拉近，< 0 拉远）
	UFUNCTION(BlueprintCallable, Category = "Explore|Camera")
	void ZoomCamera(float WheelDelta);

	//在 Tick 中平滑插值 CameraBoom->TargetArmLength 到 TargetCameraArmLength
	void UpdateCameraZoom(float DeltaTime);

	//判断当前是否允 箱庭模式输入 
	UFUNCTION(BlueprintPure, Category = "Explore|Input")
	bool IsExploreInputAllowed() const;

	//-------------蓝图表现回调钩子------------
	
	// 切人成功后的蓝图视觉钩子（播放切人闪光特效，或未配全模型时给占位外观换色以便肉眼区分 1~4 号角色)
	UFUNCTION(BlueprintImplementableEvent, Category = "Explore|Visual")
	void BP_OnExploreMemberSwitched(int32 NewMemberIndex, UBattleUnitDataAsset* NewUnitData);

	// 移动档位切换后的蓝图视觉钩子(进入 Sprint 时开启疾跑拖尾或微调镜头 FOV)
	UFUNCTION(BlueprintImplementableEvent, Category = "Explore|Visual")
	void BP_OnMoveStateChanged(EExploreMoveState NewMoveState);

	// 箱庭普攻时的蓝图表现钩子(播放挥剑蒙太奇、挥砍刀光或挥空音效)
	UFUNCTION(BlueprintImplementableEvent, Category = "Explore|Visual")
	void BP_OnExploreAttack();

	// 箱庭普攻在接触帧真正击中怪物时的蓝图表现钩子（可叠加额外击中粒子或打击音效）
	UFUNCTION(BlueprintImplementableEvent, Category = "Explore|Visual")
	void BP_OnExploreAttackHitImpact(AExploreEnemy* HitEnemy, FVector ImpactLocation);

	// 发动箱庭秘技时的蓝图表现钩子（可叠加粒子特效、音效或屏幕光晕）
	UFUNCTION(BlueprintImplementableEvent, Category = "Explore|Visual")
	void BP_OnExploreTechnique(UBattleUnitDataAsset* CasterData, EExploreTechniqueType TechniqueType);

	// 流萤升空隐身态开关蓝图钩子（可在蓝图挂自定义地面 Decal 特效）
	UFUNCTION(BlueprintImplementableEvent, Category = "Explore|Visual")
	void BP_OnAerialTechniqueStateChanged(bool bIsActive, float Radius);

	// 萨姆从天而降砸地瞬间的蓝图表现钩子（可播放火焰冲击波与震屏）
	UFUNCTION(BlueprintImplementableEvent, Category = "Explore|Visual")
	void BP_OnAerialDiveImpact(FVector ImpactLocation, float Radius);

protected:

	//------------内部生命周期与输入回调辅助-------------

	//绑定玩家控制器
	void BindPlayerController(AController* NewController);

	//卸载当前控制器的 IMC_Explore 并解绑 OnControlModeChanged
	void UnbindPlayerController();

	//按指定模式同步增强输入映射表
	void SyncExploreInputMapping(EGameplayControlMode Mode);

	//开局初始化角色(从UGameplayGameInstance 读取队伍档案和领队下标)
	void InitializeExploreMemberFromGameInstance();

	//更新移动速度(根据不同的移动状态)
	void UpdateMovementSpeed();

	//普攻冷却后回调(bIsAttackOnCooldown 重置为 false 允许再次攻击)
	void ResetAttackCooldown();

	//箱庭普攻命中帧范围扫描与击中特效生成
	void ResolveExploreAttackHitFrame();

	//击中特效播完后正式拉入战斗
	void CommitPendingExploreEncounter();

	//在怪物受击胸口位置生成短暂爆发星芒击中特效
	void SpawnExploreHitImpactVFX(AExploreEnemy* HitEnemy, const FVector& ImpactLocation);

	//在星头顶与身体周围生成落星彩带舞台派对特效（含“击破特攻提高”提示）
	void SpawnStelleTechniquePartyVFX();

	//星秘技播完后自动隐藏头顶同谐礼帽
	void HideStelleTechniqueHat();

	//每帧驱动突进斩击、流萤升空地面圆圈与萨姆下踢落地插值（平时关闭 Tick，仅秘技激活期间开启）
	virtual void Tick(float DeltaTime) override;

	void ResetTechniqueCooldown();
	EExploreTechniqueType ResolveTechniqueType(const UBattleUnitDataAsset* UnitData) const;
	FBuffInstance ResolveTechniqueStartBuff(const UBattleUnitDataAsset* UnitData) const;
	void ExecuteBuffTechnique(UGameplayGameInstance* GI, UBattleUnitDataAsset* UnitData);
	bool TryContinueAcheronTechnique();
	void BeginDashSlashTechnique(UBattleUnitDataAsset* UnitData, bool bIsFollowUp = false);
	void FinishDashSlashTechnique();
	void BeginAerialTechnique(UBattleUnitDataAsset* UnitData);
	void TriggerAerialDiveImpact();
	void FinishAerialDiveAndResolveEnemies();
	void RestoreCurrentExploreAppearance();
	void CancelActiveTechniqueState();

	//EnhancedInput 回调(按下 E 转发给 PerformExploreTechnique())
	void HandleTechnique();


	//接收控制器控制模式切换的动态委托回调
	UFUNCTION()
	void HandleControlModeChanged(EGameplayControlMode NewMode);

	//EnhancedInput回调(处理 WASD 二维移动输入)
	void HandleMove(const FInputActionValue& Value);

	//EnhancedInput回调(松开全部 WASD 停止移动时自动退出冲刺回到奔跑)
	void HandleMoveCompleted();

	//EnhancedInput回调(处理鼠标二维视角输入,结合 LookSensitivity 与 bInvertLookY 转动镜头)
	void HandleLook(const FInputActionValue& Value);

	//EnhancedInput回调(按下 左CTRL 转发给 ToggleWalkRun())
	void HandleToggleWalkRun();

	//EnhancedInput回调(按下 Left Shift / 鼠标右键开启冲刺，松开结束冲刺)
	void HandleSprintStarted();
	void HandleSprintCompleted();

	//EnhancedInput 回调(按下鼠标左键转发给 PerformExploreAttack())
	void HandleAttack();

	//EnhancedInput回调(按下数字键 1-4 分别转发给 SwitchExploreMember(0 / 1 / 2 / 3)
	void HandleSwitchMember1();
	void HandleSwitchMember2();
	void HandleSwitchMember3();
	void HandleSwitchMember4();
};
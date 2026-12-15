#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Data/BattleTypes.h"
#include "Engine/TimerHandle.h"
#include "GameplayPlayerController.generated.h"

class ABattleManager;
class ABattleUnit;
class UUserWidget;
class UUltimateSplashWidget;
class UGameplayGameInstance;
class AExploreCharacter;
class AExploreEnemy;
class ACameraActor;
class APointLight;
class USkillDataAsset;

UENUM(BlueprintType)
enum class EBattleCameraShotType : uint8
{
	Panoramic UMETA(DisplayName = "Panoramic(全景)"),
	TurnFocus UMETA(DisplayName = "Turn Focu(行动者特写)"),
	UltimateCutIn UMETA(DisplayName = "Ultimate Cut-In(大招特写)"),
	DetailInspect UMETA(DisplayName = "Detail Inspect(战况特写)"),
	AllyTeamFront UMETA(DisplayName = "Ally Team Front(我方全员正面)")
};



UENUM(BlueprintType)
enum class EGameplayControlMode : uint8
{
	Explore UMETA(DisplayName = "Explore(GameOnly)"),  //箱庭探索
	Battle UMETA(DisplayName = "Battle(GameAndUI)"),   //回合战斗
	UIOnly UMETA(DisplayName = "UI Only")              //纯界面弹窗
};

//控制器输入模式切换时广播
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnControlModeChanged, EGameplayControlMode, NewMode);
//控制器转发战斗结束通知
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnControllerBattleEnded, EBattleResult, Result);


UCLASS(BlueprintType,Blueprintable)
class GAMEPLAYBASICS_API AGameplayPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGameplayPlayerController();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void SetupInputComponent() override;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;


public:

	//配置属性

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|UI")  //战斗主 HUD 的 UMG 蓝图类
	TSubclassOf<UUserWidget> BattleHUDClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|UI")  //箱庭探索 HUD 的 UMG 蓝图类
	TSubclassOf<UUserWidget> ExploreHUDClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gameplay|Flow")  //进入关卡时若发现场景里有 BattleManager，是否自动接管并开战
	bool bAutoStartBattleOnBeginPlay = true;

	//关卡中战斗全景相机的 Actor 标签
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|Transition")
	FName BattleCameraTag = TEXT("BattleCamera");

	//箱庭镜头与战斗全景镜头切换时的平滑混合耗时
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|Transition", meta = (ClampMin = "0.0"))
	float CameraBlendTime = 0.35f;

	//战斗胜利回到箱庭，是否销毁已被击败的地图怪
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|Transition")
	bool bDestroyDefeatedEnemy = false;

	//战斗决出胜负后，是否自动倒计时返回箱庭
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|Transition")
	bool bAutoReturnToExploreOnBattleEnd = true;

	//战斗结束后自动返回箱庭前等待的时间
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|Transition", meta = (ClampMin = "0.2"))
	float ReturnToExploreDelay = 2.0f;

	//是否启用动态战斗运镜(勾选=自动切回合特写/大招推镜/详情特写；取消勾选=全战斗锁定全景机位)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera")
	bool bEnableDynamicBattleCamera = true;

	//敌方行动回合是否也动态特写(默认false)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera")
	bool bFocusCameraOnEnemyTurn = false;

	//回合切换运镜耗时
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera", meta = (ClampMin = "0.0"))
	float TurnCameraBlendTime = 0.35f;

	//终结技推镜特写耗时
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera", meta = (ClampMin = "0.0"))
	float UltimateCameraBlendTime = 0.20f;

	//战况详情切换查看目标的正面特写耗时
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera", meta = (ClampMin = "0.0"))
	float DetailCameraBlendTime = 0.25f;

	//我方行动回合，动态相机相对“行动者->敌方中心”基准坐标系的偏移（X=后退距离, Y=右偏距离, Z=机位高度）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera")
	FVector AllyTurnCameraOffset = FVector(-320.0f, 205.0f, 148.0f);

	//我方行动回合，注视点相对敌方中心的横向与高度偏移（Y<0 使敌方稳落画面中右侧、行动者稳居画面左侧 1/4）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera")
	FVector AllyTurnLookAtOffset = FVector(0.0f, -195.0f, 118.0f);

	//动态战斗相机视场角 FOV（60° 兼顾电影中焦感与上下全身完整构图，不切头不切脚）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera", meta = (ClampMin = "35.0", ClampMax = "90.0"))
	float BattleCameraFOV = 60.0f;

	//我方过肩行动镜头期间，是否自动隐藏非行动队友（确保画面中我方仅保留当前行动者，不遮挡右侧怪物）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera")
	bool bSoloActiveAllyInTurnFocus = true;

	//终结技特写,相机相对施法者的本地偏移(角色正面偏右、低角度仰拍)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera")
	FVector UltimateCameraOffset = FVector(210.0f, 45.0f, 105.0f);

	//终结技特写,相机注视点相对施法者的本地偏移(对准角色胸口/面部)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera")
	FVector UltimateLookAtOffset = FVector(0.0f, 0.0f, 110.0f);

	//战况详情正面特写,相机相对被查看单位的本地偏移
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera")
	FVector DetailCameraOffset = FVector(230.0f, 20.0f, 115.0f);

	//战况详情正面特写,注视点相对被查看单位的本地偏移
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gameplay|BattleCamera")
	FVector DetailLookOffset = FVector(0.0f, -55.0f, 105.0f);





	//运行时状态

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gameplay|Runtime") //当前所处的控制与输入模式
	EGameplayControlMode CurrentControlMode = EGameplayControlMode::Explore;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gameplay|Runtime")  //当前关卡战斗管理器指针
	TObjectPtr<ABattleManager> BattleManager = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gameplay|UI")       //当前挂载在屏幕上的主 HUD 控件
	TObjectPtr<UUserWidget> CurrentHUDWidget = nullptr;

	//战斗区全景相机
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gameplay|Transition")
	TObjectPtr<AActor> BattleCameraActor = nullptr;

	//正在进行同关遇敌战斗所对应的那只箱庭怪物
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gameplay|Transition")
	TObjectPtr<AExploreEnemy> ActiveEncounterEnemy = nullptr;

	//流萤砸地秘技拉入同一场战斗的多只箱庭怪物（含主遇敌怪物，战后胜利统一清理）
	UPROPERTY(Transient)
	TArray<TObjectPtr<AExploreEnemy>> ActiveEncounterEnemies;

	//本关卡中已自动订阅 OnEncounterTriggered 的全部箱庭怪物列表
	UPROPERTY(Transient)
	TArray<TObjectPtr<AExploreEnemy>> BoundExploreEnemies;

	//开局时记录的箱庭主角初始安全坐标与朝向
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gameplay|Transition")
	FTransform ExploreSafeReturnTransform;

	//当前是否正处于"同关箱庭遇敌->回合战斗"闭环中
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gameplay|Transition")
	bool bIsInEncounterBattle = false;

	//当前是否处于战斗暂停状态（控制 SetGamePaused 与暂停遮罩显隐）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gameplay|Runtime")
	bool bIsBattlePaused = false;

	//暂存本场战斗最终胜负结果
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gameplay|Transition")
	EBattleResult PendingBattleReturnResult = EBattleResult::None;

	//动态战斗运镜相机A
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> BattleDynamicCameraA = nullptr;

	//动态战斗运行相机B
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> BattleDynamicCameraB = nullptr;

	//战斗角色特写专用柔和补光灯（由控制器直接持有，随相机切换更新并随 EndPlay 安全销毁，P2-03）
	UPROPERTY(Transient)
	TObjectPtr<APointLight> BattleCharacterKeyLight = nullptr;

	//按需创建并更新/关闭战斗角色柔和补光灯
	void SetBattleCharacterKeyLightEnabled(bool bEnable, const FVector& WorldLoc = FVector::ZeroVector,
		float IntensityLumens = 420.0f, float AttenuationRadius = 560.0f);

	//当前正处于“战况详情面板独立正面特写”的单位（切人或关闭详情面板时自动无损恢复其战斗姿势与朝向）
	TWeakObjectPtr<ABattleUnit> CurrentDetailInspectUnit;

	//当前正在播放的终结技首次触发全屏立绘插画控件（0.85 秒后自动淡出，提前确认或取消时立即移除）
	UPROPERTY(Transient)
	TObjectPtr<UUltimateSplashWidget> ActiveUltimateSplashWidget = nullptr;

	//首次进入终结技确认时弹出全屏立绘演出（持续约 0.85 秒后自动露出身后 3D 二次确认画面）
	void ShowUltimateSplashOverlay(ABattleUnit* Caster, USkillDataAsset* UltimateSkill);

	//立即清理仍在播放中的终结技全屏立绘控件
	void HideUltimateSplashOverlay();

	//退出当前单位的战况详情独立展示态并恢复其原战斗姿势
	void ClearDetailInspectShowcaseUnit();





	//事务委托

	UPROPERTY(BlueprintAssignable, Category = "Gameplay|Events")
	FOnControlModeChanged OnControlModeChanged;

	UPROPERTY(BlueprintAssignable, Category = "Gameplay|Events")
	FOnControllerBattleEnded OnControllerBattleEnded;


public:

	//模式切换与 HUD 生命周期管理

	UFUNCTION(BlueprintCallable, Category = "Gameplay|Flow")  //切换控制模式与鼠标显隐(回合战斗中显示鼠标，回到箱庭隐藏)
	void SetControlMode(EGameplayControlMode NewMode);

	UFUNCTION(BlueprintCallable, Category = "Gameplay|Flow")  //接管并进入战斗流程
	void EnterBattleFlow();

	UFUNCTION(BlueprintCallable, Category = "Gameplay|Flow")  //退出战斗流程回到探索状态
	void ExitBattleFlow();

	UFUNCTION(BlueprintCallable, Category = "Gameplay|UI")    //创建并显示主战斗 HUD
	void ShowBattleHUD();

	UFUNCTION(BlueprintCallable, Category = "Gameplay|UI")    //创建并显示箱庭 HUD
	void ShowExploreHUD();

	UFUNCTION(BlueprintCallable, Category = "Gameplay|UI")     //卸载并清空当前屏幕上的主 HUD 控件
	void ClearCurrentHUD();

	UFUNCTION(BlueprintPure, Category = "Gameplay|Query")     //便捷获取强类型的全局 GameInstance
	UGameplayGameInstance* GetGameplayGameInstance()const;

	UFUNCTION(BlueprintPure, Category = "Gameplay|Query")     //获取当前绑定的 BattleManager
	ABattleManager* GetBattleManager() const;


	//正式接管一次箱庭遇敌并切入同关战斗区(隐藏箱庭主角 -> 切战斗相机 -> 切 Battle 模式与 HUD -> 按敌我阵容动态开战)
	UFUNCTION(BlueprintCallable, Category = "Gameplay|Transition")
	bool StartEncounterBattle(AExploreEnemy* EncounterEnemy, bool bIsPlayerAmbush = true);

	//流萤/萨姆大范围砸地秘技专用：将范围内多只箱庭怪物合并阵容拉入同一场战斗
	UFUNCTION(BlueprintCallable, Category = "Gameplay|Transition")
	bool StartMultiEnemyEncounterBattle(const TArray<AExploreEnemy*>& EncounterEnemies, bool bIsPlayerAmbush = true);

	//结束当前同关遇敌战斗并切回箱庭探索
	UFUNCTION(BlueprintCallable, Category = "Gameplay|Transition")
	void ReturnToExploreAfterBattle();


	//战斗指令转发

	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCommand")  //指令转发:当前角色释放普攻(Q)
	void RequestNormalAttack();

	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCommand")  //指令转发:当前角色释放战技(E)
	void RequestCombatSkill();

	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCommand")  //指令转发:循环切换下一个存活我方目标(R)
	void RequestCycleAllyTarget();

	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCommand")  //指令转发:循环切换下一个存活敌方目标(TAB)
	void RequestCycleEnemyTarget();

	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCommand")  //指令转发:按我方小队序号触发终结技插队
	void RequestUltimateForAllyIndex(int32 AllyIndex);

	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCommand")  //指令转发: 按空格键确认释放当前待确认的终结技
	void RequestConfirmPendingUltimate();

	//指令转发：切换战斗二倍速（1x <-> 2x，快捷键 B）
	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCommand")
	void RequestToggleBattleSpeed();

	//指令转发：切换崩铁风格自动战斗（快捷键 V）
	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCommand")
	void RequestToggleAutoBattle();

	//设置战斗暂停状态（同步冻结 SetGamePaused、弹窗遮罩与 BGM 音量压低）
	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCommand")
	void SetBattlePaused(bool bPause);

	//切换战斗暂停/恢复（快捷键 Esc 或右上角暂停按钮）
	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCommand")
	void ToggleBattlePause();

	//从暂停菜单撤退并返回箱庭安全点（强制解除暂停与二倍速，重置本场遇敌怪物）
	UFUNCTION(BlueprintCallable, Category = "Gameplay|Transition")
	void RetreatFromBattleToExplore();

	UFUNCTION(BlueprintCallable, Category = "Gameplay|Debug")  //调试指令：按F1 在探索和战斗之间切换
	void DebugToggleExploreBattleMode();

	UFUNCTION(BlueprintCallable, Category = "Gameplay|Debug")  //调试指令:按 P 给当前场上我方全体存活角色充满能量
	void DebugFillAllAlliesEnergy();

	UFUNCTION(BlueprintCallable, Category = "Gameplay|Debug")  //调试指令:按 O 一键回满箱庭秘技点
	void DebugRefillTechniquePoints();


	//运镜控制接口

	//将动态运镜相机平滑聚焦到指定战斗单位
	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCamera")
	void FocusBattleCameraOnUnit(ABattleUnit* TargetUnit, EBattleCameraShotType ShotType);

	//将镜头平滑退回关卡内的战斗全景
	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCamera")
	void SwitchToBattlePanoramicCamera(float BlendTime = -1.0f);
	
	//关闭战况详情后，按当前战斗实况平滑恢复至相应的特写或全景
	UFUNCTION(BlueprintCallable, Category = "Gameplay|BattleCamera")
	void RestoreBattleCameraAfterDetailInspect();

protected:

	//查找并绑定关卡内的 ABattleManager 并监听其OnBattleEnded
	void BindBattleManagerInLevel();

	//内部统一切换 HUD 控件的复用方法
	void SwitchHUDWidget(TSubclassOf<UUserWidget> NewWidgetClass);

	//按 BattleCameraTag 查找当前关卡里的战斗全景相机
	void FindBattleCameraInLevel();

	//自动扫描并订阅当前关卡里全部 AExploreEnemy 的 OnEncounterTriggered 遇敌事件
	void BindExploreEnemiesInLevel();

	//退出关卡时成对解绑全部箱庭怪物的遇敌委托并清空缓存
	void UnbindExploreEnemiesInLevel();

	//统一控制箱庭主角的显示与碰撞状态
	void SetExploreCharacterActiveForBattle(bool bShowForExplore);

	//乒乓机位切换标记(true 代表下一次切镜启用A)
	bool bUseBattleCameraANext = true;  

	//按需生成并确保 BattleDynamicCameraA / B 均有效
	void EnsureDynamicBattleCameras();

	//退出关卡时销毁动态生成的战斗运镜相机并置空指针
	void DestroyDynamicBattleCameras();

	//控制战斗单位显隐（SoloAlly != nullptr 时仅显示该我方行动者；bHideEnemies = true 时在全员正面图期间临时隐藏敌方防止挡镜头）
	void UpdateAllyBattleVisibility(ABattleUnit* SoloAlly, bool bHideEnemies = false);

	//监听ABattleManager::OnTurnStarted：轮到我方时切肩后特写，轮到敌方按开关切全景或特写
	UFUNCTION()
	void HandleBattleTurnStarted(ABattleUnit* ActiveUnit);

	//监听 ABattleManager::OnActionSelectionChanged：切换友方增益/治疗战技时切至我方全员正面图，切回攻击技时恢复过肩视角
	UFUNCTION()
	void HandleBattleActionSelectionChanged(EBattleActionSelection NewSelection, ECombatSkillPrepareState NewPrepareState);

	//在战斗模式下通过鼠标左键点击屏幕上的 3D 敌方/我方单位模型直接切换选中目标
	bool TrySelectBattleTargetUnderCursor();
	
	//监听 ABattleManager::OnUltimateConfirmStarted：进入终结技确认阶段时切至施法者正面特写
	UFUNCTION()
	void HandleBattleUltimateConfirmStarted(ABattleUnit* Caster, USkillDataAsset* UltimateSkill);

	//监听 ABattleManager::OnUltimateStarted：正式释放时保持当前特写镜头（预留后续正式演出运镜）
	UFUNCTION()
	void HandleBattleUltimateStarted(ABattleUnit* Caster, USkillDataAsset* UltimateSkill);

	//监听 ABattleManager::OnUltimateFinished：单个终结技结束暂不切回普通镜头，避免多人连大闪回
	UFUNCTION()
	void HandleBattleUltimateFinished(ABattleUnit* Caster);

	//监听 ABattleManager::OnUltimateSequenceFinished：整轮终结技预约队列全部处理完毕后平滑恢复原回合机位
	UFUNCTION()
	void HandleBattleUltimateSequenceFinished();



	//接受任意箱庭明雷怪广播的遇敌回调
	UFUNCTION()
	void HandleExploreEnemyTriggeredEncounter(AExploreEnemy* Enemy, AExploreCharacter* PlayerCharacter, bool bIsPlayerAmbush);

	//战后延迟自动切回箱庭的定时器
	FTimerHandle ReturnToExploreTimerHandle;

	//监听 ABattleManager::OnBattleEnded 的回调，记录战绩到 GameInstance 并对外转发
	UFUNCTION()
	void HandleBattleEnded(EBattleResult Result);

	//给 SetupInputComponent::BindKey 用的 4 个无参薄包装回调（分别转发给 RequestUltimateForAllyIndex(0/1/2/3)）
	void HandleUltimateKey1();
	void HandleUltimateKey2();
	void HandleUltimateKey3();
	void HandleUltimateKey4();

	//箱庭鼠标滚轮拉近/拉远镜头（离散按键版，后续可替换为 MouseWheelAxis 连续轴版本）
	void HandleExploreZoomIn();
	void HandleExploreZoomOut();

	//箱庭鼠标滚轮轴回调（绑定 EKeys::MouseWheelAxis，比 MouseScrollUp/Down 按键更稳定，不易被输入模式吞掉）
	void HandleExploreMouseWheelAxis(float AxisValue);

};
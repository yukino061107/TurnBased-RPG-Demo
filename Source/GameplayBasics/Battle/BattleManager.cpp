#include "Battle/BattleManager.h"
#include "Battle/BattleUnit.h"
#include "Data/SkillDataAsset.h"
#include "TimerManager.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/BattleUnitDataAsset.h"
#include "Explore/GameplayGameInstance.h"
#include "Audio/GameplayAudioSubsystem.h"
#include "Battle/AnimNotify_BattleSkillHit.h"
#include "Animation/AnimMontage.h"
#include "Kismet/GameplayStatics.h"


ABattleManager::ABattleManager()
{
	// 回合制调度器纯事件驱动，关闭每帧 Tick 节省开销
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;
}

void ABattleManager::BeginPlay()
{
	Super::BeginPlay();

	if (bAutoStartOnBeginPlay == true && !InitialUnits.IsEmpty())
		StartBattleFromInitialUnits();
}


//关卡快捷开战
void ABattleManager::StartBattleFromInitialUnits()
{
	TArray<ABattleUnit*> UnitsToStart;
	UnitsToStart.Reserve(InitialUnits.Num());

	for (const TObjectPtr<ABattleUnit>& Unit : InitialUnits) {
		UnitsToStart.Add(Unit.Get());
	}

	StartBattle(UnitsToStart);
}

//默认开战
void ABattleManager::StartBattle(const TArray<ABattleUnit*>& InUnits)
{   
	//清理旧局
	for (const FBattleSlot &Slot : BattleSlots) {
		if (IsValid(Slot.Unit)) {
			Slot.Unit->OnUnitDied.RemoveDynamic(this, &ABattleManager::HandleUnitDied);
			OnTurnStarted.RemoveDynamic(Slot.Unit, &ABattleUnit::UpdateTeamIdleForTurn);
			OnTurnEnded.RemoveDynamic(Slot.Unit, &ABattleUnit::EndTurnPresentation);
		}
	}
	BattleSlots.Reset();
	TurnCount = 0;
	CurrentActiveUnit = nullptr;
	SelectedTarget = nullptr;
	CurrentTurnSlotIndex = INDEX_NONE;
	BattleResult = EBattleResult::None;
	CurrentPhase = EBattlePhase::NotStarted;
	GetWorldTimerManager().ClearTimer(EnemyTurnTimerHandle);
	GetWorldTimerManager().ClearTimer(UltimateActionTimerHandle);
	ClearActionAnimationWaitState();
	ClearPendingSkillImpact();
	ClearAutoBattleTimers();
	ResetActionSelectionState(true, false, false);
	ClearUltimateQueue();
	ClearSuspendedTurnState();
	bIsExecutingUltimate = false;
	CurrentUltimateSlotIndex = INDEX_NONE;
	CurrentUltimateUnit = nullptr;


	//注册参战单位
	for (ABattleUnit* Unit : InUnits) {
		if (Unit == nullptr || Unit->UnitData == nullptr) {
			UE_LOG(LogTemp, Warning, TEXT("[BattleManager] 空单位: %s"), *GetNameSafe(Unit));
			continue;
		}

		bool bAlreadyRegistered = false;
		for (const FBattleSlot& Slot : BattleSlots) {
			if (Slot.Unit == Unit) {
				bAlreadyRegistered = true;
				break;
			}
		}
		if (bAlreadyRegistered) {
			UE_LOG(LogTemp, Warning, TEXT("[BattleManager] 单位已存在: %s"), *GetNameSafe(Unit));
			continue;
		}
		
		const int32 AssignedSlot = BattleSlots.Num(); //分配下标

		Unit->InitializeFromData(Unit->UnitData, AssignedSlot); //单位数据初始化

		// 我方单位继承 GameInstance 中记录的探索/战后血量比例，确保探索 HUD 与进战血条 100% 一致（P2-02）
		if (Unit->Team == EBattleTeam::Ally && Unit->bIsAlive) {
			if (const UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance())) {
				const float SavedRatio = GI->GetPartyMemberHealthRatio(Unit->UnitData);
				if (SavedRatio < 1.0f - KINDA_SMALL_NUMBER) {
					Unit->CurrentHP = FMath::Clamp(Unit->MaxHP * SavedRatio, 1.0f, Unit->MaxHP);
				}
			}
		}

		if (Unit->bIsAlive) {
			Unit->OnUnitDied.AddUniqueDynamic(this, &ABattleManager::HandleUnitDied);
			if (IsValid(Unit->UnitData) && Unit->UnitData->GetFName() == TEXT("DA_Unit_Ally_AOEDPS"))
			{
				OnTurnStarted.AddUniqueDynamic(Unit, &ABattleUnit::UpdateTeamIdleForTurn);
				OnTurnEnded.AddUniqueDynamic(Unit, &ABattleUnit::EndTurnPresentation);
				Unit->UpdateTeamIdleForTurn(nullptr);
			}
		}

		FBattleSlot NewSlot{ AssignedSlot,Unit->Team,Unit, CalculateBaseActionValue(Unit) };
		BattleSlots.Add(NewSlot);
	}

	//初始化战技点
	CurrentSkillPoints = FMath::Clamp(InitialSkillPoints, 0, MaxSkillPoints);
	OnSkillPointsChanged.Broadcast(CurrentSkillPoints, MaxSkillPoints);

	// 结算箱庭秘技带入的开场 Buff（星/风堇）与开场敌方全体微量伤害（黄泉精英进战 / 流萤砸地进战）
	if (UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance())) {
		TArray<FBuffInstance> StartBuffs;
		float OpeningEnemyDamageRatio = 0.0f;
		GI->ConsumePendingTechniqueBattleEffects(StartBuffs, OpeningEnemyDamageRatio);

		if (!StartBuffs.IsEmpty()) {
			for (const FBattleSlot& Slot : BattleSlots) {
				if (Slot.Team == EBattleTeam::Ally && IsValid(Slot.Unit) && Slot.Unit->bIsAlive) {
					for (const FBuffInstance& Buff : StartBuffs)
						Slot.Unit->AddOrRefreshBuff(Buff);
				}
			}
			UE_LOG(LogTemp, Display, TEXT("[BattleManager] 已为我方全体施加 %d 层箱庭秘技开场 Buff！"), StartBuffs.Num());
		}

		if (OpeningEnemyDamageRatio > 0.0f) {
			for (const FBattleSlot& Slot : BattleSlots) {
				if (Slot.Team == EBattleTeam::Enemy && IsValid(Slot.Unit) && Slot.Unit->bIsAlive) {
					const float OpeningDmg = FMath::Max(1.0f, Slot.Unit->MaxHP * OpeningEnemyDamageRatio);
					Slot.Unit->ApplyDamage(OpeningDmg);
				}
			}
			UE_LOG(LogTemp, Display, TEXT("[BattleManager] 秘技进战开场效果：对敌方全体造成 %.0f%% 最大生命值微量伤害！"), OpeningEnemyDamageRatio * 100.0f);
		}
	}


	//开局校验与首轮推进
	if (BattleSlots.IsEmpty()) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : 参战槽位为空"));
		return;
	}
	if (CheckBattleOutcome())
		return;

	// 读取跨场记忆的二倍速 / 自动战斗偏好，开局先广播 HUD 状态；实际时间膨胀在 AdvanceToNextTurn 进入有效阶段后生效（修复跨场二倍速丢失）
	if (UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance())) {
		bIsDoubleSpeed = GI->bPreferredDoubleSpeed;
		bIsAutoBattleEnabled = GI->bPreferredAutoBattle;
	}
	OnBattleAssistStateChanged.Broadcast(bIsDoubleSpeed, bIsAutoBattleEnabled);

	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this)) {
		Audio->PlaySFX(EGameplaySFX::BattleStart);
	}

	EnsureValidSelectedTargetForTeam(EBattleTeam::Enemy);
	AdvanceToNextTurn();
	ApplyBattleTimeDilation();
}

//推进回合
void ABattleManager::AdvanceToNextTurn()
{
	//安全清理定时器
	GetWorldTimerManager().ClearTimer(EnemyTurnTimerHandle);

	if (IsBattleEnded() || CheckBattleOutcome())
		return;

    //切入算回合阶段
	SetBattlePhase(EBattlePhase::TurnCalculate);

	//选出最高优先级存活槽位
	int32 BestSlotIndex = INDEX_NONE;
	for (int32 i = 0;i < BattleSlots.Num();++i) {
		if (BattleSlots[i].Unit == nullptr || !BattleSlots[i].Unit->bIsAlive)
			continue;
		if(BestSlotIndex==INDEX_NONE || IsSlotPriorityHigher(BattleSlots[i], BattleSlots[BestSlotIndex]))
			BestSlotIndex = i;
	}
	if (BestSlotIndex == INDEX_NONE) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : BestSlotIndex为空"));
		return;
	}
    
	//全局扣减最小行动值，最高优先级单位行动值为0
	const float DeltaAV = FMath::Max(0.0f, BattleSlots[BestSlotIndex].ActionValue);
	for (FBattleSlot& Slot : BattleSlots) {

		if (Slot.Unit != nullptr && Slot.Unit->bIsAlive) {

				Slot.ActionValue = FMath::Max(0.0f, Slot.ActionValue - DeltaAV);
				if (FMath::IsNearlyZero(Slot.ActionValue, UE_KINDA_SMALL_NUMBER))
					Slot.ActionValue = 0.0f;
		}
	}

	//更新状态
	CurrentTurnSlotIndex = BestSlotIndex;
	CurrentActiveUnit = BattleSlots[BestSlotIndex].Unit;
	TurnCount++;

	//切换阶段(速度最快为我方则等待玩家操作，速度最快为敌方，则敌方自动攻击播放动画)
	const EBattlePhase NextPhase = (CurrentActiveUnit->Team == EBattleTeam::Ally) ? EBattlePhase::WaitPlayerInput : EBattlePhase::ExecutingAction;
	ResetActionSelectionState(true, false, true);
	SetBattlePhase(NextPhase);
	ApplyBattleTimeDilation();

	//广播事件
	OnActionOrderUpdated.Broadcast();
	OnTurnStarted.Broadcast(CurrentActiveUnit);


	if (CurrentPhase == EBattlePhase::WaitPlayerInput) {
		//新玩家回合默认处于普攻态，确保 SelectedTarget 指向合法敌方单位（避免上一轮辅助终结技残留友方目标）
		EnsureValidSelectedTargetForTeam(EBattleTeam::Enemy);
		if (bIsAutoBattleEnabled) {
			TryScheduleAutoBattleAction();
		}
	}
	else if (CurrentPhase == EBattlePhase::ExecutingAction && bAutoExecuteEnemyTurn && !IsBattleEnded()) {
		GetWorldTimerManager().SetTimer(
			EnemyTurnTimerHandle,
			this,
			&ABattleManager::ExecuteCurrentEnemyTurn,
			FMath::Max(0.05f, EnemyActionDelay),
			false
		);  //EnemyActionDelay 后调用 this->ExecuteCurrentEnemyTurn(),并把闹钟编号记在 EnemyTurnTimerHandle 里,不循环
		// 自动战斗开启时，若敌方出手前我方已有角色能量满，立即触发终结技插队抢先手
		if (bIsAutoBattleEnabled) {
			TryAutoQueueReadyUltimates();
		}
	}

}


//结束当前单位回合
void ABattleManager::EndCurrentTurn()
{
	//入口检查与防重入（WaitUltimateConfirm 期间 bIsExecutingUltimate 为 false，需显式拦截）
	if (IsBattleEnded() || CurrentPhase == EBattlePhase::NotStarted || CurrentPhase == EBattlePhase::TurnEnd
		|| bIsExecutingUltimate || IsWaitingUltimateConfirm())
		return;
	if (!BattleSlots.IsValidIndex(CurrentTurnSlotIndex) || CurrentActiveUnit == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : Slot or unit 不合法 "));
		return;
	}
	if (CurrentPhase == EBattlePhase::WaitPlayerInput) {
		ResetActionSelectionState(true, false, true);
		SetBattlePhase(EBattlePhase::ExecutingAction);
	}
	

	if (!UltimateQueue.IsEmpty()) {
		SuspendCurrentTurn(ESuspendedTurnResumeMode::ResumeTurnEnd);
		if (CheckInterruptAndContinue())
			return;
		ClearSuspendedTurnState();
	}
	CompleteCurrentTurnEnd();
}




//刷新行动条
void ABattleManager::RefreshActionOrder()
{
	if (CurrentPhase != EBattlePhase::NotStarted && !IsBattleEnded())
		OnActionOrderUpdated.Broadcast();
}


//获取行动条预告
TArray<FTurnPreviewEntry> ABattleManager::GetActionOrderPreview(int32 PreviewCount) const
{
	TArray<FTurnPreviewEntry> Result;

	//前置校验,拷贝存活槽位
	if (PreviewCount <= 0 || IsBattleEnded())
		return Result;
	TArray<FBattleSlot> SimulatedSlots;
	for (int32 i = 0;i<BattleSlots.Num();++i) {
		if (BattleSlots[i].Unit != nullptr && BattleSlots[i].Unit->bIsAlive)
			SimulatedSlots.Add(BattleSlots[i]);
	}
	if (SimulatedSlots.IsEmpty())
		return Result;

	//处理当前正在行动的单位
	float AccumulatedAV = 0.0f;
	if (CurrentActiveUnit != nullptr && CurrentActiveUnit->bIsAlive && (CurrentPhase == EBattlePhase::WaitPlayerInput || CurrentPhase == EBattlePhase::ExecutingAction)) {

		for (FBattleSlot &Slot : SimulatedSlots) {
			if (Slot.SlotIndex == CurrentTurnSlotIndex) {
				//构造首条预览条目
				FTurnPreviewEntry CurrentEntry{Slot.SlotIndex,CurrentActiveUnit->GetUnitName(),CurrentActiveUnit->Team,0.0f,true,CurrentActiveUnit};
				Result.Add(CurrentEntry);
				
				//模拟其行动结束后的状态
				Slot.ActionValue = CalculateBaseActionValue(CurrentActiveUnit);
				break;
			}
		}
	}

	//循环推演
	while (Result.Num() < PreviewCount) {
		SimulatedSlots.Sort(&ABattleManager::IsSlotPriorityHigher);

		const float DeltaAV = FMath::Max(0.0f, SimulatedSlots[0].ActionValue);

		AccumulatedAV += DeltaAV;

		for (FBattleSlot &Slot : SimulatedSlots) {
			Slot.ActionValue = FMath::Max(0.0f, Slot.ActionValue - DeltaAV);
			if (FMath::IsNearlyZero(Slot.ActionValue, UE_KINDA_SMALL_NUMBER))
				Slot.ActionValue = 0.0f;
		}

		FBattleSlot& ActingSlot = SimulatedSlots[0];
		FTurnPreviewEntry Entry{ActingSlot.SlotIndex,ActingSlot.Unit->GetUnitName(),ActingSlot.Unit->Team,AccumulatedAV,false,ActingSlot.Unit};
		Result.Add(Entry);

		ActingSlot.ActionValue = CalculateBaseActionValue(ActingSlot.Unit);
	}
	

	return Result;
}

//计算基础行动值
float ABattleManager::CalculateBaseActionValue(const ABattleUnit* Unit) const
{
	if (Unit == nullptr)
		return ActionGaugeLength;
	else
		return ActionGaugeLength / FMath::Max(1.0f, Unit->GetEffectiveSpeed());
}

//获取指定阵营存活单位列表
TArray<ABattleUnit*> ABattleManager::GetAliveUnitsByTeam(EBattleTeam Team) const
{
	TArray<ABattleUnit*> AliveUnits;

	for (const FBattleSlot &Slot : BattleSlots) {
		if (Slot.Unit != nullptr && Slot.Unit->bIsAlive && Slot.Team == Team)
			AliveUnits.Add(Slot.Unit);
	}
	return AliveUnits;
}

//判断战斗是否结束
bool ABattleManager::IsBattleEnded() const
{
	if (CurrentPhase == EBattlePhase::BattleEnd)
		return true;

	return false;
}


//判断当前是否正处于等待玩家输入指令的回合
bool ABattleManager::IsPlayerTurn() const
{
	if (CurrentPhase == EBattlePhase::WaitPlayerInput && CurrentActiveUnit != nullptr
		&& !bIsExecutingUltimate)
		return true;

	return false;
}

//切换战斗阶段
void ABattleManager::SetBattlePhase(EBattlePhase NewPhase)
{
	if (CurrentPhase != NewPhase) {
		CurrentPhase = NewPhase;
		OnBattlePhaseChanged.Broadcast(CurrentPhase);
		UpdateBattleTargetReticles();
	}
}

//判定战斗胜负
bool ABattleManager::CheckBattleOutcome()
{
	if (CurrentPhase == EBattlePhase::BattleEnd)
		return true;

	//统计双方存活数
	int32 AliveAllies = GetAliveUnitsByTeam(EBattleTeam::Ally).Num();
	int32 AliveEnemies = GetAliveUnitsByTeam(EBattleTeam::Enemy).Num();

	if (AliveAllies == 0)
		BattleResult = EBattleResult::Defeat;
	else if (AliveEnemies == 0)
		BattleResult = EBattleResult::Victory;
	else
		return false;

	//分出胜负后清空配置
	CurrentTurnSlotIndex = INDEX_NONE; 
	CurrentActiveUnit = nullptr;
	GetWorldTimerManager().ClearTimer(EnemyTurnTimerHandle);
	SelectTarget(nullptr);
	
	GetWorldTimerManager().ClearTimer(UltimateActionTimerHandle);
	ClearAutoBattleTimers();
	ClearActionAnimationWaitState();
	ClearUltimateQueue();
	ClearSuspendedTurnState();
	ResetBattleTimeDilation();
	bIsExecutingUltimate = false;
	CurrentUltimateSlotIndex = INDEX_NONE;
	CurrentUltimateUnit = nullptr;
	SetBattlePhase(EBattlePhase::BattleEnd);
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this)) {
		Audio->PlaySFX(BattleResult == EBattleResult::Victory ? EGameplaySFX::Victory : EGameplaySFX::Defeat);
	}
	OnBattleEnded.Broadcast(BattleResult);
	return true;
}

//处理单位阵亡回调
void ABattleManager::HandleUnitDied(ABattleUnit* DeadUnit)
{
	if (DeadUnit == nullptr || IsBattleEnded())
		return;
	bool bFound = false;
	for (FBattleSlot &Slot : BattleSlots) {
		if (Slot.Unit == DeadUnit) {
			Slot.ActionValue = 0.0f;
			bFound = true;
			break;
		}	
	}
	if (!bFound) return;

	if (CheckBattleOutcome()) return;

	//先解除 Buffered 态再重新选目标，避免被 SelectTarget 的 Buffered 冻结保护拦截
	bool bClearedBufferedTarget = false;
	if (CombatSkillPrepareState == ECombatSkillPrepareState::Buffered
		&& (BufferedCombatTarget.Get() == DeadUnit || DeadUnit == SelectedTarget))
	{
		BufferedCombatTarget.Reset();
		//若准备动画定时器仍在跑，退回 Preparing 避免提前释放；否则退回 Ready 等待重选
		CombatSkillPrepareState = (ActivePrepareAnimSeq != 0)
			? ECombatSkillPrepareState::Preparing
			: ECombatSkillPrepareState::Ready;
		bClearedBufferedTarget = true;
	}

	if (DeadUnit == SelectedTarget)
		EnsureValidSelectedTargetForTeam(DeadUnit->Team);

	if (bClearedBufferedTarget)
		OnActionSelectionChanged.Broadcast(CurrentActionSelection, CombatSkillPrepareState);

	//若当前正在等待终结技确认的角色意外阵亡，清理当前预约并顺延处理下一位，防止卡死在 WaitUltimateConfirm
	if (DeadUnit == CurrentUltimateUnit && IsWaitingUltimateConfirm()) {
		SetBattlePhase(EBattlePhase::CheckInterrupt);
		ClearCurrentUltimateState();
		OnUltimateQueueChanged.Broadcast();
		ContinueUltimateQueueOrResumeTurn();
		return;
	}

	if (DeadUnit == CurrentActiveUnit && CurrentPhase == EBattlePhase::WaitPlayerInput) {
		ResetActionSelectionState(true, false, true);
		EndCurrentTurn();
	}
	else
		RefreshActionOrder();
}

//判断槽位行动优先级
bool ABattleManager::IsSlotPriorityHigher(const FBattleSlot& A, const FBattleSlot& B)
{   
	//A和B存活和有效性检查
	const bool bAValid = (A.Unit != nullptr && A.Unit->bIsAlive);
	const bool bBValid = (B.Unit != nullptr && B.Unit->bIsAlive);
	if (bAValid != bBValid)
		return bAValid;    //存活者排前面
	if (!bAValid)
		return false;

	//AV越小越靠前
	int64 KeyA = FMath::RoundToInt64(A.ActionValue * 1000.0f);
	int64 KeyB = FMath::RoundToInt64(B.ActionValue * 1000.0f);
	if (KeyA != KeyB)
		return KeyA < KeyB;
	
	//相同AV,我方优先
	if (A.Team != B.Team)
		return A.Team == EBattleTeam::Ally;
	
	//相同AV且阵营相同,按槽位优先
	return A.SlotIndex < B.SlotIndex;
}


//关卡退出或销毁时清理未触发的定时器，防止野回调崩溃
void ABattleManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (const FBattleSlot& Slot : BattleSlots) {
		if (IsValid(Slot.Unit)) {
			Slot.Unit->OnUnitDied.RemoveDynamic(this, &ABattleManager::HandleUnitDied);
			OnTurnStarted.RemoveDynamic(Slot.Unit, &ABattleUnit::UpdateTeamIdleForTurn);
			OnTurnEnded.RemoveDynamic(Slot.Unit, &ABattleUnit::EndTurnPresentation);
		}
	}
	UltimateQueue.Reset();
	AutoQueuedUltimateSlots.Reset();
	ClearSuspendedTurnState();
	bIsExecutingUltimate = false;
	CurrentUltimateSlotIndex = INDEX_NONE;
	CurrentUltimateUnit = nullptr;
	GetWorldTimerManager().ClearTimer(EnemyTurnTimerHandle);
	GetWorldTimerManager().ClearTimer(UltimateActionTimerHandle);
	ClearAutoBattleTimers();
	ClearActionAnimationWaitState();
	ClearPendingSkillImpact();
	ResetActionSelectionState(false, false, false);
	ResetBattleTimeDilation();
	for (auto& Unit : SpawnedBattleUnits) {
		if (IsValid(Unit)) {
			Unit->Destroy();
		}
	}
	SpawnedBattleUnits.Reset();
	BattleSlots.Reset();
	Super::EndPlay(EndPlayReason);
}

//判断Unit所用技能是否满足战技点消耗
bool ABattleManager::CanAffordSkill(const USkillDataAsset* Skill) const
{
	if (Skill == nullptr)
		return false;
	if (Skill->SkillPointDelta >= 0) //如果是终结技/不消耗战技点技能->放行
		return true;
	else
		return CurrentSkillPoints + Skill->SkillPointDelta >= 0;
}

//修改我方战技点
void ABattleManager::ModifySkillPoints(int32 Delta)
{
	if (Delta == 0)
		return;
	int32 OldSP = CurrentSkillPoints;
	CurrentSkillPoints = FMath::Clamp(CurrentSkillPoints + Delta, 0, MaxSkillPoints);
	
	if (CurrentSkillPoints != OldSP)
		OnSkillPointsChanged.Broadcast(CurrentSkillPoints, MaxSkillPoints);
}

//选中目标
void ABattleManager::SelectTarget(ABattleUnit* NewTarget)
{
	//已缓存战技确认（Buffered）期间冻结普通目标切换，避免锁定目标与 UI 指示脱节
	if (CurrentPhase == EBattlePhase::WaitPlayerInput && CombatSkillPrepareState == ECombatSkillPrepareState::Buffered) {
		return;
	}

	if (NewTarget != nullptr) {
		if (!IsValid(NewTarget) || !NewTarget->bIsAlive) {
			UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : NewTarget为 is not valid or is not Alive"));
			return;
		}
		const bool bInBattleSlots = BattleSlots.IsValidIndex(NewTarget->SlotIndex) && BattleSlots[NewTarget->SlotIndex].Unit == NewTarget;
		if (!bInBattleSlots) {
			UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : NewTarget 不在 BattleSlots 中"));
			return;
		}
	}

	if (SelectedTarget != NewTarget) {
		SelectedTarget = NewTarget;
		OnSelectedTargetChanged.Broadcast(SelectedTarget);

		// 玩家回合切换敌方目标时，让当前行动角色实时转向选中的怪物模型
		if (CurrentPhase == EBattlePhase::WaitPlayerInput
			&& IsValid(CurrentActiveUnit) && CurrentActiveUnit->bIsAlive
			&& IsValid(NewTarget) && NewTarget->Team != CurrentActiveUnit->Team)
		{
			CurrentActiveUnit->FaceTargetUnit(NewTarget);
		}
	}
	UpdateBattleTargetReticles();
}

//按阵营切换到下一个存活目标
ABattleUnit* ABattleManager::CycleSelectedTargetByTeam(EBattleTeam TargetTeam)
{
	//已缓存战技确认（Buffered）期间冻结切目标
	if (CurrentPhase == EBattlePhase::WaitPlayerInput && CombatSkillPrepareState == ECombatSkillPrepareState::Buffered) {
		return SelectedTarget.Get();
	}

	TArray<ABattleUnit*> AliveList = GetAliveUnitsByTeam(TargetTeam);
	if (AliveList.IsEmpty()) {
		SelectTarget(nullptr);
		return nullptr;
	}
	int32 Index = INDEX_NONE;
	for (int32 i = 0;i < AliveList.Num();++i) {
		if (SelectedTarget == AliveList[i])
			Index = i;
	}

	int32 NextIndex = (Index == INDEX_NONE) ? 0 : (Index + 1) % AliveList.Num();
	SelectTarget(AliveList[NextIndex]);
	return AliveList[NextIndex];
}

//确保 SelectedTarget 指向一个合理的默认存活目标(根据即将释放的技能目标阵营或默认敌方)
void ABattleManager::EnsureValidSelectedTargetForTeam(EBattleTeam PreferredTeam)
{
	if (!IsValid(SelectedTarget) || !SelectedTarget->bIsAlive || SelectedTarget->Team != PreferredTeam) {
		TArray<ABattleUnit*> AliveList = GetAliveUnitsByTeam(PreferredTeam);
		if (!AliveList.IsEmpty())
			SelectTarget(AliveList[0]);
		else
			SelectTarget(nullptr);
	}
}

//玩家普攻入口（Q 或普攻按钮）：战技选中态下首次按 Q 仅撤销并退回普攻；普攻态下按 Q 立即释放普攻
bool ABattleManager::SubmitPlayerNormalAttack()
{
	if (!IsPlayerTurn()) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : 当前不是玩家操作回合"));
		return false;
	}

	//当前已选中战技（Preparing / Ready / Buffered 任意一种）时，按 Q 只撤销准备并退回默认普攻
	if (CurrentActionSelection == EBattleActionSelection::CombatSkill) {
		CancelCombatSkillSelection(true);
		return true;
	}

	USkillDataAsset* NormalSkill = CurrentActiveUnit->GetNormalAttackSkill();
	if (NormalSkill == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : 当前 Unit 配置的 normalAttackSkill为空"));
		return false;
	}
	return ExecuteSkill(CurrentActiveUnit, NormalSkill, SelectedTarget, true);
}


//玩家战技入口（E 或战技按钮）：首次进入准备姿势；准备期间再按缓存一次确认；准备到位后再按立即释放
bool ABattleManager::SubmitPlayerCombatSkill()
{
	if (!IsPlayerTurn()) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : 当前不是玩家操作回合"));
		return false;
	}

	USkillDataAsset* CombatSkill = CurrentActiveUnit->GetCombatSkill();
	if (CombatSkill == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : 当前 Unit 配置的 combatSkill为空"));
		return false;
	}
	if (!CanAffordSkill(CombatSkill)) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : 战技点不足，无法释放战技"));
		return false;
	}

	//分支 1：当前在默认普攻态 -> 首次按 E，切入战技准备姿势（不扣 SP、不推进回合）
	if (CurrentActionSelection == EBattleActionSelection::Normal) {
		//根据战技目标类型自动切到对应的合法阵营（例如单体辅助/治疗切友方，单体攻击切敌方）
		switch (CombatSkill->TargetType)
		{
		case ESkillTargetType::SingleEnemy:
			EnsureValidSelectedTargetForTeam(EBattleTeam::Enemy);
			break;
		case ESkillTargetType::SingleAlly:
			EnsureValidSelectedTargetForTeam(EBattleTeam::Ally);
			break;
		case ESkillTargetType::Self:
			SelectTarget(CurrentActiveUnit);
			break;
		default:
			break;
		}

		CurrentActionSelection = EBattleActionSelection::CombatSkill;
		BufferedCombatTarget.Reset();
		PreparingCaster = CurrentActiveUnit;

		const float PrepareDuration = CurrentActiveUnit->PlayCombatSkillPrepareMontage();
		if (PrepareDuration > 0.0f) {
			CombatSkillPrepareState = ECombatSkillPrepareState::Preparing;
			const uint64 PrepareSeq = ++NextPrepareAnimSeq;
			ActivePrepareAnimSeq = PrepareSeq;

			if (UWorld* World = GetWorld()) {
				World->GetTimerManager().SetTimer(
					PrepareAnimationTimerHandle,
					FTimerDelegate::CreateUObject(this, &ABattleManager::HandlePrepareAnimationCompleted, PrepareSeq),
					PrepareDuration,
					false
				);
			}
			else {
				ActivePrepareAnimSeq = 0;
				CombatSkillPrepareState = ECombatSkillPrepareState::Ready;
			}
		}
		else {
			//未配置准备蒙太奇或当前形态骨架不匹配时，直接进入 Ready 态，仍需第二次按 E 确认
			ActivePrepareAnimSeq = 0;
			CombatSkillPrepareState = ECombatSkillPrepareState::Ready;
		}

		OnActionSelectionChanged.Broadcast(CurrentActionSelection, CombatSkillPrepareState);
		UpdateBattleTargetReticles();
		return true;
	}

	//分支 2：正在播准备动画 -> 记录一次确认缓存并锁定当前目标，等准备播完自动出手
	if (CombatSkillPrepareState == ECombatSkillPrepareState::Preparing) {
		BufferedCombatTarget = SelectedTarget.Get();
		CombatSkillPrepareState = ECombatSkillPrepareState::Buffered;
		OnActionSelectionChanged.Broadcast(CurrentActionSelection, CombatSkillPrepareState);
		UpdateBattleTargetReticles();
		return true;
	}

	//分支 3：已缓存确认 -> 忽略重复连按，防止重复结算
	if (CombatSkillPrepareState == ECombatSkillPrepareState::Buffered) {
		return true;
	}

	//分支 4：准备已到位（Ready） -> 复核后立即正式释放战技
	return CommitSelectedCombatSkill(SelectedTarget);
}

void ABattleManager::CancelCombatSkillSelection(bool bStopPrepareMontage)
{
	ResetActionSelectionState(bStopPrepareMontage, true, true, bStopPrepareMontage);
}

void ABattleManager::HandlePrepareAnimationCompleted(uint64 ExpectedSeq)
{
	//序号不匹配、已离开玩家输入态或已取消战技选择时，直接忽略过期回调
	if (ExpectedSeq == 0 || ExpectedSeq != ActivePrepareAnimSeq)
		return;
	if (!IsPlayerTurn() || CurrentActionSelection != EBattleActionSelection::CombatSkill) {
		ResetActionSelectionState(true, false, true);
		return;
	}

	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(PrepareAnimationTimerHandle);
	}
	ActivePrepareAnimSeq = 0;

	//复核准备蒙太奇是否仍处于活跃状态：若期间被其他动画意外打断，禁止自动释放，清缓存退回可操作态
	if (IsValid(PreparingCaster) && !PreparingCaster->IsCombatSkillPrepareMontageActive()) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] 战技准备蒙太奇被意外打断，取消自动释放并退回普攻态"));
		CancelCombatSkillSelection(false);
		return;
	}

	//普通等待到位：切到 Ready，无缝启动战技待机呼吸循环（若未配置 CombatSkillIdleAnim 则保持准备末端定格）等待二次确认
	if (CombatSkillPrepareState == ECombatSkillPrepareState::Preparing) {
		if (IsValid(PreparingCaster)) {
			PreparingCaster->StartCombatSkillIdleLoop();
		}
		CombatSkillPrepareState = ECombatSkillPrepareState::Ready;
		OnActionSelectionChanged.Broadcast(CurrentActionSelection, CombatSkillPrepareState);
		return;
	}

	//已缓存一次确认：取出锁定目标，交由 CommitSelectedCombatSkill 统一做 SP 与单体目标最终复核
	if (CombatSkillPrepareState == ECombatSkillPrepareState::Buffered) {
		ABattleUnit* LockedTarget = BufferedCombatTarget.Get();
		BufferedCombatTarget.Reset();
		CommitSelectedCombatSkill(LockedTarget);
	}
}

bool ABattleManager::CommitSelectedCombatSkill(ABattleUnit* PrimaryTarget)
{
	if (!IsPlayerTurn()) {
		ResetActionSelectionState(true, false, true);
		return false;
	}

	USkillDataAsset* CombatSkill = CurrentActiveUnit->GetCombatSkill();
	if (CombatSkill == nullptr || !CanAffordSkill(CombatSkill)) {
		CancelCombatSkillSelection(true);
		return false;
	}

	//统一单体目标最终校验（手动 Ready 确认与 Buffered 自动确认共用）：
	//若目标已失效或阵营不匹配（例如单体攻击战技却选中了我方单位），不扣费、不静默换人，退回 Ready 态提示重选
	if ((CombatSkill->TargetType == ESkillTargetType::SingleEnemy || CombatSkill->TargetType == ESkillTargetType::SingleAlly)
		&& !IsSingleTargetStillValidForSkill(CurrentActiveUnit, CombatSkill, PrimaryTarget))
	{
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] 战技单体目标无效或阵营不匹配，取消本次释放并自动切换合法目标，请重新确认"));
		BufferedCombatTarget.Reset();
		CombatSkillPrepareState = ECombatSkillPrepareState::Ready;
		EnsureValidSelectedTargetForTeam(CombatSkill->TargetType == ESkillTargetType::SingleAlly ? EBattleTeam::Ally : EBattleTeam::Enemy);
		OnActionSelectionChanged.Broadcast(CurrentActionSelection, CombatSkillPrepareState);
		return false;
	}

	//先封闭重入入口并清理准备态；注意传入 bStopPrepareMontage = false、bBroadcastChange = false：
	//1. 让后续 ExecuteSkill -> PlaySkillMontage 直接在同 Slot 衔接释放动画，避免先 Stop 导致的 Idle 闪回
	//2. 避免在正式释放战技前误广播“切回普攻”，防止友方全员正面镜头回弹闪切卡顿一下再切下一位角色
	ResetActionSelectionState(false, false, false);

	return ExecuteSkill(CurrentActiveUnit, CombatSkill, PrimaryTarget, true);
}

void ABattleManager::ResetActionSelectionState(bool bStopPrepareMontage, bool bRestoreEnemyTarget, bool bBroadcastChange, bool bPlayCancelTransition)
{
	const bool bStateChanged = (CurrentActionSelection != EBattleActionSelection::Normal
		|| CombatSkillPrepareState != ECombatSkillPrepareState::None);

	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(PrepareAnimationTimerHandle);
	}

	//先失效序号再停动画，防止同步回调重入
	ActivePrepareAnimSeq = 0;
	BufferedCombatTarget.Reset();

	ABattleUnit* CasterToStop = PreparingCaster.Get();
	PreparingCaster = nullptr;
	if (bStopPrepareMontage && IsValid(CasterToStop)) {
		CasterToStop->StopCombatSkillPrepareMontage(0.15f, bPlayCancelTransition);
	}

	CurrentActionSelection = EBattleActionSelection::Normal;
	CombatSkillPrepareState = ECombatSkillPrepareState::None;

	//从单体辅助战技退回普攻时，将默认选中目标恢复到敌方存活单位
	if (bRestoreEnemyTarget && CurrentPhase == EBattlePhase::WaitPlayerInput) {
		EnsureValidSelectedTargetForTeam(EBattleTeam::Enemy);
	}

	if (bBroadcastChange && bStateChanged) {
		OnActionSelectionChanged.Broadcast(CurrentActionSelection, CombatSkillPrepareState);
	}
	UpdateBattleTargetReticles();
}

bool ABattleManager::IsSingleTargetStillValidForSkill(const ABattleUnit* Caster, const USkillDataAsset* Skill, const ABattleUnit* Target) const
{
	if (!IsValid(Caster) || Skill == nullptr || !IsValid(Target) || !Target->bIsAlive)
		return false;

	if (!BattleSlots.IsValidIndex(Target->SlotIndex) || BattleSlots[Target->SlotIndex].Unit != Target)
		return false;

	if (Skill->TargetType == ESkillTargetType::SingleEnemy) {
		return Target->Team != Caster->Team;
	}
	if (Skill->TargetType == ESkillTargetType::SingleAlly) {
		return Target->Team == Caster->Team;
	}
	return true;
}

namespace
{
	/**
	 * 计算单个我方存活角色的“基础受击嘲讽权重”（参考《崩坏：星穹铁道》命途受击概率机制）。
	 *
	 * 【通俗定位】
	 * - 决定怪物单攻时“有多想打这个人”。权重越高，被怪物挑中的概率越大。
	 * - 后续如果扩展“嘲讽 Buff（如存护战技 +500% 嘲讽）”或“隐身减仇恨”，
	 *   只需要在这里把基础权重乘以 Buff 修正倍率即可，上层抽签算法无需改动。
	 *
	 * 【当前 4 人满编概率举例（总权重 = 125 + 100 + 100 + 75 = 400）】
	 * - 流萤/萨姆（SingleDPS，毁灭前排）：125 -> 125/400 = 31.25%（更容易帮队友扛伤）
	 * - 星      （Buffer，同谐中排）   ：100 -> 100/400 = 25.00%
	 * - 黄泉    （AOEDPS，虚无输出）   ：100 -> 100/400 = 25.00%
	 * - 风堇    （Healer，治疗后排）   ： 75 ->  75/400 = 18.75%（保护奶妈，减少开局暴毙）
	 */
	float ResolveAllyTauntWeight(const ABattleUnit* CandidateUnit)
	{
		constexpr float DefaultTauntWeight = 100.0f;

		if (!IsValid(CandidateUnit) || !IsValid(CandidateUnit->UnitData))
		{
			return DefaultTauntWeight;
		}

		// 通过 DataAsset 资产名区分角色定位（零头文件改动，兼容 UE Live Coding 热编）
		// 若项目后续扩展到数十名角色，可直接将 BaseTauntWeight 作为可配字段放进 UBattleUnitDataAsset。
		const FString AssetName = CandidateUnit->UnitData->GetName();
		if (AssetName.Contains(TEXT("SingleDPS")))
		{
			return 125.0f; // 毁灭/前排近战输出：略高嘲讽
		}
		if (AssetName.Contains(TEXT("Healer")))
		{
			return 75.0f;  // 治疗/后排辅助：略低嘲讽
		}
		if (AssetName.Contains(TEXT("Buffer")) || AssetName.Contains(TEXT("AOEDPS")))
		{
			return 100.0f; // 同谐/虚无：标准嘲讽
		}

		return DefaultTauntWeight;
	}

	/**
	 * 轮盘赌加权随机目标选择（Roulette Wheel Selection）。
	 *
	 * 【算法原理】
	 * - 将每名存活队友的嘲讽权重首尾相连，映射为 [0, TotalWeight] 区间上的连续线段：
	 *     [0, 125) 萨姆 | [125, 225) 星 | [225, 325) 黄泉 | [325, 400] 风堇
	 * - 生成一个 [0, TotalWeight] 范围内的均匀随机数 RandomRoll，遍历累加权重，
	 *   第一个满足 RandomRoll <= AccumulatedWeight 的角色即为本次受击目标。
	 *
	 * 【动态重算场景举例】
	 * - 若萨姆中途阵亡，AliveAllies 中自动剔除萨姆，总权重动态变为 100 + 100 + 75 = 275，
	 *   星/黄泉/风堇的受击概率自动重新归一化为 36.4% / 36.4% / 27.3%，无需任何硬编码分支。
	 *
	 * 【性能与工程细节】
	 * - 时间复杂度 O(N)（N 为存活人数，通常 <= 4）。
	 * - 使用 TInlineAllocator<8> 在栈上缓存权重，避免每次怪物出招产生堆内存分配（Zero Heap Alloc）。
	 * - 循环末尾增加兜底返回，防止浮点数累加舍入误差导致极小概率未命中任何区间。
	 */
	ABattleUnit* SelectEnemyTargetByTauntWeight(
		const TArray<ABattleUnit*>& AliveAllies,
		float& OutChosenWeight,
		float& OutTotalWeight)
	{
		OutChosenWeight = 0.0f;
		OutTotalWeight = 0.0f;

		TArray<ABattleUnit*, TInlineAllocator<8>> ValidAllies;
		TArray<float, TInlineAllocator<8>> Weights;

		for (ABattleUnit* Candidate : AliveAllies)
		{
			if (!IsValid(Candidate) || !Candidate->bIsAlive)
			{
				continue;
			}

			// 保证单个权重至少为正数，避免非法配置导致总权重为 0
			const float Weight = FMath::Max(1.0f, ResolveAllyTauntWeight(Candidate));
			ValidAllies.Add(Candidate);
			Weights.Add(Weight);
			OutTotalWeight += Weight;
		}

		if (ValidAllies.IsEmpty())
		{
			return nullptr;
		}

		// 兜底保护：如果总权重异常偏小，退化为等概率随机抽选
		if (OutTotalWeight <= KINDA_SMALL_NUMBER)
		{
			const int32 RandomIndex = FMath::RandRange(0, ValidAllies.Num() - 1);
			OutChosenWeight = Weights[RandomIndex];
			return ValidAllies[RandomIndex];
		}

		const float RandomRoll = FMath::FRandRange(0.0f, OutTotalWeight);
		float AccumulatedWeight = 0.0f;

		for (int32 Index = 0; Index < ValidAllies.Num(); ++Index)
		{
			AccumulatedWeight += Weights[Index];
			if (RandomRoll <= AccumulatedWeight)
			{
				OutChosenWeight = Weights[Index];
				return ValidAllies[Index];
			}
		}

		// 浮点精度兜底：若 RandomRoll 因舍入略高于累加终值，稳定返回最后一名存活目标
		const int32 LastIndex = ValidAllies.Num() - 1;
		OutChosenWeight = Weights[LastIndex];
		return ValidAllies[LastIndex];
	}
}

/**
 * 执行当前敌方单位的自动回合决策。
 *
 * 【为什么回合制敌方 AI 写在 ABattleManager C++ 中，而不是 UE Behavior Tree？】
 * - 行为树（Behavior Tree）+ AIController 擅长处理“持续每帧感知、巡逻寻路、实时追击”的即时制 AI（如箱庭大世界追击）；
 * - 回合制战斗中的敌方 AI 是纯粹的“离散事件驱动”：只有当行动值（AV）归零轮到该怪物出手时，才需要做一次
 *   “选技能 -> 按嘲讽权重选目标 -> 执行结算”的瞬时决策。
 * - 将决策收拢在已关闭 Tick（bCanEverTick = false）的 ABattleManager 中，既避免了每个战斗怪物常驻 AIController
 *   的额外开销，又能直接访问完整的战场上下文（存活队列、回合计数、Buff/嘲讽状态），后续也易于扩展为策略模式。
 */
void ABattleManager::ExecuteCurrentEnemyTurn()
{
	if (IsBattleEnded() || bIsExecutingUltimate || CurrentPhase != EBattlePhase::ExecutingAction || !IsValid(CurrentActiveUnit) ||
		CurrentActiveUnit->Team != EBattleTeam::Enemy)
		return;

	if (!CurrentActiveUnit->bIsAlive)// 如果等待出招期间该敌人已被击杀，自动跳过其回合防止卡死
	{
		EndCurrentTurn();
		return;
	}

	// 1. 技能决策：默认普攻；偶数回合优先释放战技（若该怪物配置了战技），形成“普攻-战技”交替节奏
	USkillDataAsset* ChosenSkill = CurrentActiveUnit->GetNormalAttackSkill();
	if (TurnCount % 2 == 0 && CurrentActiveUnit->GetCombatSkill() != nullptr) {
		ChosenSkill = CurrentActiveUnit->GetCombatSkill();
	}
	if (ChosenSkill == nullptr){
		UE_LOG(LogTemp, Warning, TEXT("ExecuteCurrentEnemyTurn: [%s] 没有可用技能，跳过回合防卡死"), *CurrentActiveUnit->GetName());
		EndCurrentTurn();
		return;
	}

	// 2. 收集存活的我方目标池（若我方全灭则直接走胜负结算）
	TArray<ABattleUnit*> AliveList = GetAliveUnitsByTeam(EBattleTeam::Ally);
	if (AliveList.Num() == 0) {
		CheckBattleOutcome();
		return;
	}

	// 3. 目标决策：按角色定位嘲讽权重做轮盘赌加权随机，替代原先写死的 AliveList[0]
	float ChosenWeight = 0.0f;
	float TotalWeight = 0.0f;
	ABattleUnit* ChosenTarget = SelectEnemyTargetByTauntWeight(AliveList, ChosenWeight, TotalWeight);
	if (!IsValid(ChosenTarget))
	{
		CheckBattleOutcome();
		return;
	}

	const FString CasterName = (CurrentActiveUnit->UnitData != nullptr && !CurrentActiveUnit->UnitData->UnitName.IsEmpty())
		? CurrentActiveUnit->UnitData->UnitName.ToString()
		: CurrentActiveUnit->GetName();
	const FString TargetName = (ChosenTarget->UnitData != nullptr && !ChosenTarget->UnitData->UnitName.IsEmpty())
		? ChosenTarget->UnitData->UnitName.ToString()
		: ChosenTarget->GetName();
	const float HitChancePercent = (TotalWeight > KINDA_SMALL_NUMBER) ? (ChosenWeight / TotalWeight * 100.0f) : 100.0f;

	UE_LOG(LogTemp, Log,
		TEXT("ExecuteCurrentEnemyTurn: [%s] 释放 [%s] -> 嘲讽权重抽中 [%s]（权重 %.0f / 总权重 %.0f，理论受击率 %.1f%%）"),
		*CasterName, *ChosenSkill->GetName(), *TargetName, ChosenWeight, TotalWeight, HitChancePercent);

	ExecuteSkill(CurrentActiveUnit, ChosenSkill, ChosenTarget, true);
}

//统一目标容器，收集本次技能生效的全部存活目标
TArray<ABattleUnit*> ABattleManager::CollectSkillTargets(ABattleUnit* Caster, const USkillDataAsset* Skill, ABattleUnit* PrimaryTarget) const
{
	TArray<ABattleUnit*> Targets;
	if (!IsValid(Caster) || Skill == nullptr)
		return Targets;

	EBattleTeam OppositeTeam = (Caster->Team == EBattleTeam::Ally) ? EBattleTeam::Enemy : EBattleTeam::Ally;
	switch (Skill->TargetType)
	{
	    case ESkillTargetType::SingleEnemy:
			if (IsValid(PrimaryTarget) && PrimaryTarget->bIsAlive && PrimaryTarget->Team == OppositeTeam)
				Targets.Add(PrimaryTarget);
			else {
				TArray<ABattleUnit*> Candidates = GetAliveUnitsByTeam(OppositeTeam);
				if (!Candidates.IsEmpty())
					Targets.Add(Candidates[0]);
			}
			break;

		case ESkillTargetType::AllEnemies:
			Targets = GetAliveUnitsByTeam(OppositeTeam);
			break;

		case ESkillTargetType::SingleAlly:
			if(IsValid(PrimaryTarget) && PrimaryTarget->bIsAlive && PrimaryTarget->Team == Caster->Team)
				Targets.Add(PrimaryTarget);
			else {
				TArray<ABattleUnit*> Candidates = GetAliveUnitsByTeam(Caster->Team);
				if (!Candidates.IsEmpty())
					Targets.Add(Candidates[0]);
			}
			break;

		case ESkillTargetType::AllAllies:
			Targets = GetAliveUnitsByTeam(Caster->Team);
			break;

		case ESkillTargetType::Self:
			if (Caster->bIsAlive)
				Targets.Add(Caster);
			break;
	}
	return Targets;
}


//统一技能执行/
bool ABattleManager::ExecuteSkill(ABattleUnit* Caster, USkillDataAsset* Skill, ABattleUnit* PrimaryTarget, bool bConsumeActionTurn)
{
	if (IsBattleEnded() || !IsValid(Caster) || !Caster->bIsAlive || Skill == nullptr)
		return false;
	if (Caster->Team == EBattleTeam::Ally && !CanAffordSkill(Skill)) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : 战技点不足，无法释放"));
		return false;
	}

	TArray<ABattleUnit*> Targets = CollectSkillTargets(Caster, Skill, PrimaryTarget);
	if (Targets.IsEmpty())
		return false;

	if (bConsumeActionTurn)
		SetBattlePhase(EBattlePhase::ExecutingAction);

	if (Caster->Team == EBattleTeam::Ally && Skill->SkillPointDelta != 0)
		ModifySkillPoints(Skill->SkillPointDelta);

	UE_LOG(LogTemp, Display, TEXT("[BattleManager] : %s 使用了 %s ,命中 %d 个目标, 当前SP: %d"),
		*Caster->GetUnitName().ToString(), *Skill->SkillName.ToString(), Targets.Num(), CurrentSkillPoints);

	// 出手瞬间朝向目标；若是敌方攻击我方角色，先瞬移到目标我方角色身前再挥击（攻击结束立刻瞬回原位）
	ABattleUnit* FaceTarget = (IsValid(PrimaryTarget) && PrimaryTarget != Caster) ? PrimaryTarget : nullptr;
	if (FaceTarget == nullptr) {
		for (ABattleUnit* T : Targets) {
			if (IsValid(T) && T != Caster) {
				FaceTarget = T;
				break;
			}
		}
	}

	if (Caster->Team == EBattleTeam::Enemy && Skill->EffectType == ESkillEffectType::Damage && !Targets.IsEmpty()) {
		// 按施法怪物与受击角色的实际水平包围盒自适应近战站距，兼容小兵与巨型精英怪均不穿模
		float CasterRadius = 75.0f;
		if (USkeletalMeshComponent* CasterMesh = Caster->GetCharacterMesh()) {
			const FVector Ext = CasterMesh->Bounds.BoxExtent;
			CasterRadius = FMath::Clamp(FMath::Max(Ext.X, Ext.Y) * 0.72f, 55.0f, 155.0f);
		}

		if (Skill->TargetType == ESkillTargetType::AllEnemies && Targets.Num() > 1) {
			FVector AvgLoc = FVector::ZeroVector;
			int32 ValidCount = 0;
			for (ABattleUnit* T : Targets) {
				if (IsValid(T)) {
					AvgLoc += T->GetActorLocation();
					++ValidCount;
				}
			}
			if (ValidCount > 0) {
				Caster->TeleportInFrontOfTarget(AvgLoc / static_cast<float>(ValidCount), CasterRadius + 135.0f);
			}
		}
		else if (IsValid(FaceTarget)) {
			float TargetRadius = 48.0f;
			if (USkeletalMeshComponent* TargetMesh = FaceTarget->GetCharacterMesh()) {
				const FVector Ext = TargetMesh->Bounds.BoxExtent;
				TargetRadius = FMath::Clamp(FMath::Max(Ext.X, Ext.Y) * 0.72f, 38.0f, 80.0f);
			}
			Caster->TeleportInFrontOfTarget(FaceTarget->GetActorLocation(), CasterRadius + TargetRadius + 42.0f);
		}
	}
	else if (FaceTarget != nullptr) {
		Caster->FaceTargetUnit(FaceTarget);
	}

	// 登记本次技能结算上下文：伤害类且配置了蒙太奇的技能，延后到命中帧（AnimNotify_BattleSkillHit 或定时兜底）再扣血并触发受击动画
	const bool bDeferImpactToHitFrame = (Skill->EffectType == ESkillEffectType::Damage && Skill->SkillMontage != nullptr);
	SchedulePendingSkillImpact(Caster, Skill, Targets, 0.0f);

	if (!bDeferImpactToHitFrame) {
		CommitPendingSkillImpact();
	}

	if (bConsumeActionTurn && !IsBattleEnded()) {
		BeginActionAnimationWait(Caster, Skill, false);
	}
	return true;
}


//单位有效速度变化时(Buff 生效或过期),调整AV
void ABattleManager::AdjustSlotActionValueOnSpeedChange(ABattleUnit* Unit, float OldSpeed, float NewSpeed)
{
	if (!IsValid(Unit) || OldSpeed <= 0.0f || NewSpeed <= 0.0f)
		return;
	for (auto& Slot : BattleSlots) {
		if (Slot.Unit == Unit && Slot.ActionValue > 0.0f && Slot.SlotIndex != CurrentTurnSlotIndex) {
			Slot.ActionValue = FMath::Max(0.0f, Slot.ActionValue * (OldSpeed / NewSpeed));
		}
	}
	RefreshActionOrder();
}


//角色终结技图标是否亮起(代表可释放)
bool ABattleManager::CanRequestUltimate(const ABattleUnit* Unit) const
{
	if (IsBattleEnded() || CurrentPhase == EBattlePhase::NotStarted)
		return false;
	if (!IsValid(Unit) || !Unit->bIsAlive || Unit->Team != EBattleTeam::Ally)
		return false;
	if (!BattleSlots.IsValidIndex(Unit->SlotIndex) || BattleSlots[Unit->SlotIndex].Unit != Unit)
		return false;
	if (!Unit->CanCastUltimate())
		return false;
	// 与 CanConfirmCurrentUltimate 对齐资源校验，防止负 SP 配置终结技被自动 AI 反复预约失败
	USkillDataAsset* UltSkill = Unit->GetUltimateSkill();
	if (UltSkill == nullptr || !CanAffordSkill(UltSkill))
		return false;
	if (IsUltimateQueued(Unit->SlotIndex))
		return false;
	return true;
}

//角色终结技是否在排队中
bool ABattleManager::IsUltimateQueued(int32 SlotIndex) const
{
	return (SlotIndex != INDEX_NONE) && (CurrentUltimateSlotIndex == SlotIndex || UltimateQueue.Contains(SlotIndex));
}

//获取正在排队的槽位表，用于 UI 按顺序放终结技排队小头像
TArray<int32> ABattleManager::GetQueuedUltimateSlots() const
{
	return UltimateQueue;
}

//通过快捷键1/2/3/4释放终结技
bool ABattleManager::RequestUltimateBySlot(int32 SlotIndex)
{
	if (BattleSlots.IsValidIndex(SlotIndex))
		return RequestUltimate(BattleSlots[SlotIndex].Unit);
	return false;
}

//玩家点击角色终结技图标释放
bool ABattleManager::RequestUltimate(ABattleUnit* Unit)
{
	if (!CanRequestUltimate(Unit)) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : 角色终结技图标未亮，无法释放"));
		return false;
	}

	const int32 UltSlot = Unit->SlotIndex;
	UltimateQueue.Add(UltSlot);
	OnUltimateQueueChanged.Broadcast();
	UE_LOG(LogTemp, Display, TEXT("[BattleManager] : 终结技入队: %s (Slot=%d)"), *Unit->GetUnitName().ToString(), UltSlot);

	//当前若已在等待终结技确认或正在释放终结技，本次只入队，不打断当前角色、不覆盖原回合挂起记录
	if (bIsExecutingUltimate || IsWaitingUltimateConfirm())
		return true;

	if (CurrentPhase == EBattlePhase::WaitPlayerInput && BattleSlots.IsValidIndex(CurrentTurnSlotIndex)) {  //我方回合等待输入中
		SuspendCurrentTurn(ESuspendedTurnResumeMode::ResumeWaitPlayerInput);
		if (!CheckInterruptAndContinue())
			ResumeSuspendedTurn();
	}
	else if (CurrentPhase == EBattlePhase::ExecutingAction                                                   //敌方行动前延迟窗口中
		&& GetWorldTimerManager().IsTimerActive(EnemyTurnTimerHandle)
		&& BattleSlots.IsValidIndex(CurrentTurnSlotIndex)) {

		GetWorldTimerManager().ClearTimer(EnemyTurnTimerHandle); // 暂停即将出手的敌方
		SuspendCurrentTurn(ESuspendedTurnResumeMode::ResumeEnemyTurn);
		if (!CheckInterruptAndContinue())
			ResumeSuspendedTurn();
	}
	
	return true;
}

//检查队列是否有角色要插队释放终结技：出队校验后进入 WaitUltimateConfirm 特写确认阶段（不立即扣能量释放）
bool ABattleManager::CheckInterruptAndContinue()
{
	if (IsBattleEnded() || bIsExecutingUltimate || IsWaitingUltimateConfirm())
		return false;

	while (!UltimateQueue.IsEmpty())
	{
		const int32 NextUltSlot = UltimateQueue[0];
		UltimateQueue.RemoveAt(0);
		AutoQueuedUltimateSlots.Remove(NextUltSlot);

		if (!BattleSlots.IsValidIndex(NextUltSlot)) {
			OnUltimateQueueChanged.Broadcast();
			continue;
		}
		ABattleUnit* UltCaster = BattleSlots[NextUltSlot].Unit;
		if (!IsValid(UltCaster) || !UltCaster->bIsAlive || !UltCaster->CanCastUltimate()) {
			OnUltimateQueueChanged.Broadcast();
			continue;
		}
		USkillDataAsset* UltSkill = UltCaster->GetUltimateSkill();
		if (UltSkill == nullptr || !CanAffordSkill(UltSkill) || CollectSkillTargets(UltCaster, UltSkill, SelectedTarget).IsEmpty()) {
			UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : 终结技资源不足或目标范围无效，跳过预约：%s"), *UltCaster->GetUnitName().ToString());
			OnUltimateQueueChanged.Broadcast();
			continue;
		}

		//进入独立特写确认阶段（内部先登记 CurrentUltimateSlotIndex 再广播队列变动，防止同槽重复入队）
		BeginUltimateConfirmation(UltCaster, UltSkill);
		return true;
	}
	return false;
}

bool ABattleManager::IsWaitingUltimateConfirm() const
{
	return CurrentPhase == EBattlePhase::WaitUltimateConfirm;
}

bool ABattleManager::CanConfirmCurrentUltimate() const
{
	if (!IsWaitingUltimateConfirm() || IsBattleEnded() || bIsExecutingUltimate)
		return false;

	if (!IsValid(CurrentUltimateUnit) || !CurrentUltimateUnit->bIsAlive || CurrentUltimateUnit->Team != EBattleTeam::Ally)
		return false;

	if (!BattleSlots.IsValidIndex(CurrentUltimateSlotIndex) || BattleSlots[CurrentUltimateSlotIndex].Unit != CurrentUltimateUnit)
		return false;

	if (!CurrentUltimateUnit->CanCastUltimate())
		return false;

	USkillDataAsset* UltSkill = CurrentUltimateUnit->GetUltimateSkill();
	if (UltSkill == nullptr || !CanAffordSkill(UltSkill))
		return false;

	return !CollectSkillTargets(CurrentUltimateUnit, UltSkill, SelectedTarget).IsEmpty();
}

void ABattleManager::BeginUltimateConfirmation(ABattleUnit* Caster, USkillDataAsset* UltimateSkill)
{
	if (!IsValid(Caster) || UltimateSkill == nullptr)
		return;

	//登记当前待确认角色（不修改 CurrentActiveUnit / CurrentTurnSlotIndex，保留原普通回合归属）
	CurrentUltimateUnit = Caster;
	CurrentUltimateSlotIndex = Caster->SlotIndex;
	bIsExecutingUltimate = false;

	//按终结技目标类型自动选定合法默认目标
	switch (UltimateSkill->TargetType)
	{
	case ESkillTargetType::SingleEnemy:
		EnsureValidSelectedTargetForTeam(EBattleTeam::Enemy);
		break;
	case ESkillTargetType::SingleAlly:
		EnsureValidSelectedTargetForTeam(EBattleTeam::Ally);
		break;
	case ESkillTargetType::Self:
		SelectTarget(Caster);
		break;
	default:
		break;
	}

	SetBattlePhase(EBattlePhase::WaitUltimateConfirm);
	OnUltimateQueueChanged.Broadcast();
	OnUltimateConfirmStarted.Broadcast(Caster, UltimateSkill);

	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this)) {
		Audio->PlaySFX(EGameplaySFX::UltimateTrigger);
	}

	// 自动战斗开启时：保留短暂全屏立绘闪现（实际体感约 0.45~0.55 秒），随后自动确认释放终结技
	if (bIsAutoBattleEnabled) {
		if (UWorld* World = GetWorld()) {
			const float SplashDelay = bIsDoubleSpeed ? 0.90f : 0.55f;
			World->GetTimerManager().SetTimer(
				AutoUltimateConfirmTimerHandle,
				this,
				&ABattleManager::ExecuteAutoUltimateConfirm,
				SplashDelay,
				false
			);
		}
	}

	UE_LOG(LogTemp, Display, TEXT("[BattleManager] : 进入终结技特写确认: %s (Slot=%d)"),
		*Caster->GetUnitName().ToString(), CurrentUltimateSlotIndex);
}

bool ABattleManager::ConfirmCurrentUltimate()
{
	if (!IsWaitingUltimateConfirm() || bIsExecutingUltimate)
		return false;

	GetWorldTimerManager().ClearTimer(AutoUltimateConfirmTimerHandle);

	//施法者、能量或技能已失效时，跳过当前预约防止卡死
	if (!CanConfirmCurrentUltimate()) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : 当前待确认终结技已失效，跳过并继续处理队列"));
		SetBattlePhase(EBattlePhase::CheckInterrupt);
		ClearCurrentUltimateState();
		OnUltimateQueueChanged.Broadcast();
		ContinueUltimateQueueOrResumeTurn();
		return false;
	}

	ABattleUnit* UltCaster = CurrentUltimateUnit;
	USkillDataAsset* UltSkill = UltCaster->GetUltimateSkill();

	//单体终结技校验当前选中目标是否仍合法：若失效则尝试自动切新目标并保持 WaitUltimateConfirm 等玩家重新确认，不静默改打别人
	if ((UltSkill->TargetType == ESkillTargetType::SingleEnemy || UltSkill->TargetType == ESkillTargetType::SingleAlly)
		&& !IsSingleTargetStillValidForSkill(UltCaster, UltSkill, SelectedTarget))
	{
		EnsureValidSelectedTargetForTeam(UltSkill->TargetType == ESkillTargetType::SingleAlly ? EBattleTeam::Ally : EBattleTeam::Enemy);
		if (!IsSingleTargetStillValidForSkill(UltCaster, UltSkill, SelectedTarget)) {
			SetBattlePhase(EBattlePhase::CheckInterrupt);
			ClearCurrentUltimateState();
			OnUltimateQueueChanged.Broadcast();
			ContinueUltimateQueueOrResumeTurn();
			return false;
		}
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] : 单体终结技原目标已失效，已自动切换至新合法目标，请再次确认释放"));
		return false;
	}

	//先封闭重复确认入口，再执行扣能量、变身、广播与技能结算（防止连续按 Space 重入）
	bIsExecutingUltimate = true;
	SetBattlePhase(EBattlePhase::ExecutingAction);

	const float SavedEnergy = UltCaster->CurrentEnergy;
	const bool bWasInUltimateForm = UltCaster->bIsInUltimateForm;
	UltCaster->ConsumeUltimateEnergy();
	UltCaster->SetUltimateFormActive(true);
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this)) {
		Audio->PlaySFX(EGameplaySFX::UltimateCast);
	}
	OnUltimateStarted.Broadcast(UltCaster, UltSkill);

	const bool bExecuted = ExecuteSkill(UltCaster, UltSkill, SelectedTarget, false);

	if (IsBattleEnded())
		return true;

	if (!bExecuted) {
		//执行失败时回滚能量与变身状态，避免角色丢失能量
		if (IsValid(UltCaster) && SavedEnergy > 0.0f)
			UltCaster->AddEnergy(SavedEnergy);
		if (IsValid(UltCaster) && !bWasInUltimateForm && UltCaster->bIsInUltimateForm)
			UltCaster->SetUltimateFormActive(false);

		ClearCurrentUltimateState();
		OnUltimateFinished.Broadcast(UltCaster);
		ContinueUltimateQueueOrResumeTurn();
		return false;
	}

	BeginActionAnimationWait(UltCaster, UltSkill, true);
	return true;
}

void ABattleManager::CancelCurrentUltimate()
{
	//仅允许在等待确认阶段取消，已正式释放的终结技不可取消
	if (!IsWaitingUltimateConfirm() || bIsExecutingUltimate)
		return;

	GetWorldTimerManager().ClearTimer(AutoUltimateConfirmTimerHandle);

	UE_LOG(LogTemp, Display, TEXT("[BattleManager] : 取消终结技确认: %s（保留能量，继续后续队列）"),
		IsValid(CurrentUltimateUnit) ? *CurrentUltimateUnit->GetUnitName().ToString() : TEXT("None"));

	SetBattlePhase(EBattlePhase::CheckInterrupt);
	ClearCurrentUltimateState();
	OnUltimateQueueChanged.Broadcast();
	ContinueUltimateQueueOrResumeTurn();
}

//终结技释放完后的承接：清理当前角色并统一转交 ContinueUltimateQueueOrResumeTurn
void ABattleManager::FinishCurrentUltimate()
{
	GetWorldTimerManager().ClearTimer(UltimateActionTimerHandle);
	if (!bIsExecutingUltimate)
		return;

	ABattleUnit* FinishedCaster = CurrentUltimateUnit;
	ClearCurrentUltimateState();

	if (IsValid(FinishedCaster) && FinishedCaster->UnitData != nullptr  //非持续变身角色大招播完自动恢复一阶段常态
		&& !FinishedCaster->UnitData->bPersistUltimateFormInBattle)
		FinishedCaster->SetUltimateFormActive(false);

	OnUltimateFinished.Broadcast(FinishedCaster);
	ContinueUltimateQueueOrResumeTurn();
}

void ABattleManager::ContinueUltimateQueueOrResumeTurn()
{
	if (IsBattleEnded() || CheckBattleOutcome())
		return;

	//队列里还有预约：直接切入下一位角色的特写确认，不闪回原回合镜头
	if (!UltimateQueue.IsEmpty() && CheckInterruptAndContinue())
		return;

	//所有预约处理完毕：恢复挂起的原回合；若恢复过程推进到了新回合（TurnCount 变化），镜头已由 OnTurnStarted 接管，避免重复切镜
	const int32 TurnCountBeforeResume = TurnCount;
	ResumeSuspendedTurn();

	if (TurnCount == TurnCountBeforeResume && !IsBattleEnded() && !IsWaitingUltimateConfirm() && !bIsExecutingUltimate) {
		OnUltimateSequenceFinished.Broadcast();
	}
}

void ABattleManager::ClearCurrentUltimateState()
{
	bIsExecutingUltimate = false;
	CurrentUltimateUnit = nullptr;
	CurrentUltimateSlotIndex = INDEX_NONE;
}

void ABattleManager::CompleteCurrentTurnEnd()
{
	//TurnEnd 收尾
	ABattleUnit* EndedUnit = CurrentActiveUnit;
	const int32 EndedSlot = CurrentTurnSlotIndex;

	if (!BattleSlots.IsValidIndex(EndedSlot) || EndedUnit == nullptr) {
		CurrentActiveUnit = nullptr;
		CurrentTurnSlotIndex = INDEX_NONE;
		if (!CheckBattleOutcome())
			AdvanceToNextTurn();
		return;
	}

	//结算Buff
	if (IsValid(EndedUnit) && EndedUnit->bIsAlive)
		EndedUnit->TickBuffsOnTurnEnd();

	if (EndedUnit->bIsAlive) {
		BattleSlots[EndedSlot].ActionValue = CalculateBaseActionValue(EndedUnit);
	}
	else {
		BattleSlots[EndedSlot].ActionValue = 0.0f;
	}

	//重置AV
	CurrentTurnSlotIndex = INDEX_NONE;
	CurrentActiveUnit = nullptr;
	SetBattlePhase(EBattlePhase::TurnEnd);

	//广播
	OnTurnEnded.Broadcast(EndedUnit);

	//衔接下一回合
	if (!CheckBattleOutcome())
		AdvanceToNextTurn();
}

//记下终结技打断的回合，释放完后恢复
void ABattleManager::SuspendCurrentTurn(ESuspendedTurnResumeMode ResumeMode)
{
	//终结技插队挂起原回合时，清空普通选技与输入缓存并收回准备姿势，避免跨镜头自动出手
	ResetActionSelectionState(true, false, true);
	SuspendedTurnSlotIndex = CurrentTurnSlotIndex;
	SuspendedResumeMode = ResumeMode;
}

//恢复被终结技大段的回合后清除原纪录
void ABattleManager::ClearSuspendedTurnState()
{
	SuspendedTurnSlotIndex = INDEX_NONE;
	SuspendedResumeMode = ESuspendedTurnResumeMode::None;
}

//所有终结技放完后，按照记录将回合归还(如果原本轮到的 Boss 被大招秒了，就跳过它直接切下一人)
void ABattleManager::ResumeSuspendedTurn()
{
	if (IsBattleEnded() || CheckBattleOutcome()) {
		ClearSuspendedTurnState();
		return;
	}

	int32 ResumeSlot = SuspendedTurnSlotIndex;
	ESuspendedTurnResumeMode ResumeMode = SuspendedResumeMode;
	ClearSuspendedTurnState();

	if (ResumeMode == ESuspendedTurnResumeMode::None) {
		if (CurrentActiveUnit == nullptr) {
			AdvanceToNextTurn();
		}
		return;
	}

	ABattleUnit* SuspendedUnit = BattleSlots.IsValidIndex(ResumeSlot) ? BattleSlots[ResumeSlot].Unit.Get() : nullptr;

	
	if (ResumeMode == ESuspendedTurnResumeMode::ResumeTurnEnd) {
		CurrentTurnSlotIndex = ResumeSlot;
		CurrentActiveUnit = SuspendedUnit;
		CompleteCurrentTurnEnd();
		return;
	}
	else if (ResumeMode == ESuspendedTurnResumeMode::ResumeWaitPlayerInput || ResumeMode == ESuspendedTurnResumeMode::ResumeEnemyTurn) {
		if (!IsValid(SuspendedUnit) || !SuspendedUnit->bIsAlive) {
			if (BattleSlots.IsValidIndex(ResumeSlot))
				BattleSlots[ResumeSlot].ActionValue = 0.0f;
			CurrentTurnSlotIndex = INDEX_NONE;
			CurrentActiveUnit = nullptr;
			SetBattlePhase(EBattlePhase::TurnEnd);

			if(IsValid(SuspendedUnit))              //如果SuspendedUnit被打死了
				OnTurnEnded.Broadcast(SuspendedUnit);

			if (!CheckBattleOutcome())
				AdvanceToNextTurn();

			return;
		}

		CurrentTurnSlotIndex = ResumeSlot;  //SuspendedUnit还存活
		CurrentActiveUnit = SuspendedUnit;
		if (ResumeMode == ESuspendedTurnResumeMode::ResumeWaitPlayerInput) {
			ResetActionSelectionState(false, false, true);
			SetBattlePhase(EBattlePhase::WaitPlayerInput);
			//恢复玩家回合后默认回到普攻态，确保 SelectedTarget 指向合法敌方单位
			EnsureValidSelectedTargetForTeam(EBattleTeam::Enemy);

			OnActionOrderUpdated.Broadcast();
			if (bIsAutoBattleEnabled) {
				TryScheduleAutoBattleAction();
			}
		}
		else if (ResumeMode == ESuspendedTurnResumeMode::ResumeEnemyTurn) {
			SetBattlePhase(EBattlePhase::ExecutingAction);
            OnActionOrderUpdated.Broadcast();
			if (bAutoExecuteEnemyTurn && !IsBattleEnded()) {
				GetWorldTimerManager().SetTimer(
					EnemyTurnTimerHandle,
					this,
					&ABattleManager::ExecuteCurrentEnemyTurn,
					FMath::Max(0.05f, EnemyActionDelay),
					false
				);  //EnemyActionDelay 后调用 this->ExecuteCurrentEnemyTurn(),并把闹钟编号记在 EnemyTurnTimerHandle 里,不循环
				if (bIsAutoBattleEnabled) {
					TryAutoQueueReadyUltimates();
				}
			}
		}
	}
	
}

//一键清空大招排队列表（开新局或战斗直接胜利结束时调用，防止赢了之后后面排队的大招还继续放）
void ABattleManager::ClearUltimateQueue()
{
	const bool bHadItems = !UltimateQueue.IsEmpty();
	UltimateQueue.Reset();
	AutoQueuedUltimateSlots.Reset();
	if(bHadItems)
		OnUltimateQueueChanged.Broadcast();
}



bool ABattleManager::StartBattleFromPartyData(const TArray<UBattleUnitDataAsset*>& AllyParty, const TArray<UBattleUnitDataAsset*>& EnemyParty, bool bIsPlayerAmbush)
{
	//入口校验
	UWorld* World = GetWorld();
	if (!IsValid(World))
		return false;
	TArray<UBattleUnitDataAsset*> ValidAllies;
	for (auto& Data : AllyParty) {
		if (IsValid(Data))
			ValidAllies.Add(Data);
	}
	TArray<UBattleUnitDataAsset*> ValidEnemies;
	for (auto& Data : EnemyParty) {
		if (IsValid(Data))
			ValidEnemies.Add(Data);
	}
	if (ValidAllies.IsEmpty() || ValidEnemies.IsEmpty()) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] StartBattleFromPartyData 失败：敌我有效阵容为空 (Allies=%d, Enemies=%d)"),
			ValidAllies.Num(), ValidEnemies.Num());
		return false;
	}
	
	//清理上一场残留
	CleanupBattleArena();
	
	//确定生成蓝图类并依次生成我方与敌方单位
	UClass* SpawnClass = BattleUnitClass ? BattleUnitClass.Get() : ABattleUnit::StaticClass();
	TArray<ABattleUnit*> UnitsToStart;
	auto SpawnTeam = [&](const TArray<UBattleUnitDataAsset*>& TeamData, EBattleTeam Team) -> int32
		{
			int32 SpawnedCount = 0;
			for (int32 i = 0; i < TeamData.Num(); ++i) {
				const FTransform SpawnTransform = GetBattleSpawnTransform(Team, i);
				ABattleUnit* NewUnit = World->SpawnActorDeferred<ABattleUnit>(
					SpawnClass, SpawnTransform, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
				if (IsValid(NewUnit)) {
					NewUnit->UnitData = TeamData[i];
					NewUnit->FinishSpawning(SpawnTransform);
					SpawnedBattleUnits.Add(NewUnit);
					UnitsToStart.Add(NewUnit);
					++SpawnedCount;
				}
			}
			return SpawnedCount;
		};
	const int32 AllySpawnedCount = SpawnTeam(ValidAllies, EBattleTeam::Ally);
	const int32 EnemySpawnedCount = SpawnTeam(ValidEnemies, EBattleTeam::Enemy);
	if (AllySpawnedCount != ValidAllies.Num() || EnemySpawnedCount != ValidEnemies.Num()) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleManager] 动态生成战斗单位不完整，取消开战 (Allies=%d/%d, Enemies=%d/%d)"),
			AllySpawnedCount, ValidAllies.Num(), EnemySpawnedCount, ValidEnemies.Num());
		CleanupBattleArena();
		return false;
	}
	
	//正式开战
	StartBattle(UnitsToStart);
	if (BattleSlots.IsEmpty()) {
		CleanupBattleArena();
		return false;
	}
	
	//我方先手偷袭开局充能加成
	if (bIsPlayerAmbush && AmbushBonusEnergy > 0.0f && !IsBattleEnded()) {
		TArray<ABattleUnit*> Allies = GetAliveUnitsByTeam(EBattleTeam::Ally);
		for (auto& AllyUnit : Allies) {
			if (!IsValid(AllyUnit) || !AllyUnit->bIsAlive)
				continue;
			AllyUnit->AddEnergy(AmbushBonusEnergy);
		}
		UE_LOG(LogTemp, Display, TEXT("[BattleManager] 我方先手偷袭生效！全队开局额外获得 %.0f 点能量"), AmbushBonusEnergy);
	}
	return true;
}

void ABattleManager::CleanupBattleArena()
{
	//先解绑所有槽位的阵亡与回合表现委托，防止 Destroy 触发野回调
	for (const auto& Slot : BattleSlots) {
		if (IsValid(Slot.Unit)) {
			Slot.Unit->OnUnitDied.RemoveDynamic(this, &ABattleManager::HandleUnitDied);
			OnTurnStarted.RemoveDynamic(Slot.Unit, &ABattleUnit::UpdateTeamIdleForTurn);
			OnTurnEnded.RemoveDynamic(Slot.Unit, &ABattleUnit::EndTurnPresentation);
		}
	}
	
	//清理定时器和队列。归零所有运行状态
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(EnemyTurnTimerHandle);
		World->GetTimerManager().ClearTimer(UltimateActionTimerHandle);
	}
	ClearActionAnimationWaitState();
	ClearPendingSkillImpact();
	ClearAutoBattleTimers();
	ResetActionSelectionState(true, false, false);
	ClearUltimateQueue();
	ClearSuspendedTurnState();
	ResetBattleTimeDilation();
	BattleSlots.Reset();
	TurnCount = 0;
	CurrentTurnSlotIndex = INDEX_NONE;
	CurrentActiveUnit = nullptr;
	SelectedTarget = nullptr;
	bIsExecutingUltimate = false;
	CurrentUltimateSlotIndex = INDEX_NONE;
	CurrentUltimateUnit = nullptr;
	BattleResult = EBattleResult::None;
	CurrentPhase = EBattlePhase::NotStarted;
	
	//销毁本场动态生成的单位
	for (auto& Unit : SpawnedBattleUnits) {
		if (IsValid(Unit))
			Unit->Destroy();
	}
	SpawnedBattleUnits.Reset();
}

FTransform ABattleManager::GetBattleSpawnTransform(EBattleTeam Team, int32 IndexInTeam) const
{
	//优先使用场景中摆好的站位点 TargetPoint
	const TArray<TObjectPtr<AActor>>& Points = (Team == EBattleTeam::Ally) ? AllySpawnPoints : EnemySpwanPoints;
	if (Points.IsValidIndex(IndexInTeam) && IsValid(Points[IndexInTeam]))
		return Points[IndexInTeam]->GetActorTransform();
	
	//站位点没摆满，以 BattleManager 为中心按偏移自动排开兜底
	const FVector BaseLoc = GetActorLocation();
	if (Team == EBattleTeam::Ally)
		return FTransform(FRotator(0.0f, 0.0f, 0.0f), BaseLoc + FVector(-250.0f, (IndexInTeam - 1.5f) * 180.0f, 0.0f));
	else
		return FTransform(FRotator(0.0f, 180.0f, 0.0f), BaseLoc + FVector(250.0f, (IndexInTeam - 0.5f) * 200.0f, 0.0f));
}

void ABattleManager::BeginActionAnimationWait(ABattleUnit* Caster, USkillDataAsset* Skill, bool bIsUltimate)
{
	//清理残留
	ClearActionAnimationWaitState();

	//战斗已结束或施法者无效直接安全收口
	if (IsBattleEnded())
		return;
	if (!IsValid(Caster)) {
		if (bIsUltimate)
			FinishCurrentUltimate();
		else
			EndCurrentTurn();
		return;
	}

	const uint64 WaitSeq = ++NextActionAnimSeq;
	ActiveActionAnimSeq = WaitSeq;
	bIsWaitingForActionAnimation = true;
	bActiveActionAnimIsUltimate = bIsUltimate;
	ActiveActionAnimCaster = Caster;
	Caster->OnActionMontageEnded.AddUniqueDynamic(this, &ABattleManager::HandleUnitActionMontageEnded);

	//播放蒙太奇并计算兜底时间
	const float PlayedDuration = Caster->PlaySkillMontage(Skill);
	float FallbackTimeout = bIsUltimate
		? FMath::Max(0.05f, UltimateActionDelay)
		: FMath::Max(0.05f, DefaultActionDuration);

	if (PlayedDuration > 0.0f) {
		const float SafeMaxTimeout = FMath::Max(0.15f, MaxActionAnimationTimeout);
		FallbackTimeout = FMath::Clamp(PlayedDuration + ActionAnimationFallbackBuffer, 0.15f, SafeMaxTimeout);
	}

	// 若当前存在待命中结算的伤害技能：严格区分为 3 种互斥策略，彻底消除兜底定时器与精确 Notify 的竞争（P1-04）
	// 1) Skill->HitImpactDelay > 0：固定延迟模式（HandleUnitSkillHitImpact 会忽略 Notify）
	// 2) 蒙太奇或其底层 AnimSequence 含 AnimNotify_BattleSkillHit：精确帧 Notify 模式（不启竞争定时，仅由动作结束兜底）
	// 3) 无 Notify 且未配固定延迟：按 FallbackImpactRatio 比例定时兜底
	if (bHasPendingSkillImpact && PendingImpactCaster.Get() == Caster && PendingImpactSkill == Skill) {
		if (PlayedDuration <= 0.0f) {
			CommitPendingSkillImpact();
		}
		else if (UWorld* World = GetWorld()) {
			auto HasSkillHitNotifyInRange = [](const UAnimSequenceBase* AnimAsset, float RangeStart, float RangeEnd) -> bool
			{
				if (AnimAsset == nullptr)
					return false;
				for (const FAnimNotifyEvent& NotifyEvent : AnimAsset->Notifies) {
					if (Cast<UAnimNotify_BattleSkillHit>(NotifyEvent.Notify.Get()) != nullptr) {
						const float TriggerTime = NotifyEvent.GetTriggerTime();
						if (TriggerTime >= RangeStart - KINDA_SMALL_NUMBER && TriggerTime <= RangeEnd + KINDA_SMALL_NUMBER)
							return true;
					}
				}
				return false;
			};

			bool bMontageHasSkillHitNotify = false;
			if (Skill->HitImpactDelay <= 0.0f && Skill->SkillMontage != nullptr) {
				bMontageHasSkillHitNotify = HasSkillHitNotifyInRange(Skill->SkillMontage, 0.0f, Skill->SkillMontage->GetPlayLength());
				if (!bMontageHasSkillHitNotify) {
					// 扫描底层 AnimSequence 时严格校验 Notify 是否落在裁剪片段 [AnimStartTime, AnimEndTime] 内（P1-02）
					for (const FSlotAnimationTrack& SlotTrack : Skill->SkillMontage->SlotAnimTracks) {
						for (const FAnimSegment& Segment : SlotTrack.AnimTrack.AnimSegments) {
							if (HasSkillHitNotifyInRange(Segment.GetAnimReference(), Segment.AnimStartTime, Segment.AnimEndTime)) {
								bMontageHasSkillHitNotify = true;
								break;
							}
						}
						if (bMontageHasSkillHitNotify)
							break;
					}
				}
			}

			if (Skill->HitImpactDelay > 0.0f) {
				const float ImpactDelay = FMath::Clamp(Skill->HitImpactDelay, 0.02f, FMath::Max(0.05f, PlayedDuration));
				const uint64 ExpectedImpactSeq = ActiveSkillImpactSeq;
				World->GetTimerManager().SetTimer(
					SkillImpactTimerHandle,
					FTimerDelegate::CreateUObject(this, &ABattleManager::HandleSkillImpactTimerExpired, ExpectedImpactSeq),
					ImpactDelay,
					false
				);
			}
			else if (!bMontageHasSkillHitNotify) {
				const float ImpactDelay = FMath::Clamp(PlayedDuration * FMath::Clamp(Skill->FallbackImpactRatio, 0.05f, 0.95f), 0.05f, FMath::Max(0.05f, PlayedDuration));
				const uint64 ExpectedImpactSeq = ActiveSkillImpactSeq;
				World->GetTimerManager().SetTimer(
					SkillImpactTimerHandle,
					FTimerDelegate::CreateUObject(this, &ABattleManager::HandleSkillImpactTimerExpired, ExpectedImpactSeq),
					ImpactDelay,
					false
				);
			}
		}
		else {
			CommitPendingSkillImpact();
		}
	}

	//防同步重入与战斗提前结束
	if (IsBattleEnded() || !bIsWaitingForActionAnimation || ActiveActionAnimSeq != WaitSeq)
		return;

	//启动兜底定时器
	FTimerHandle& TargetHandle = bIsUltimate ? UltimateActionTimerHandle : ActionAnimationTimerHandle;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			TargetHandle,
			FTimerDelegate::CreateUObject(this, &ABattleManager::HandleActionAnimationFallbackTimeout, WaitSeq),
			FallbackTimeout,
			false
		);
	}
	else {
		NotifyActionAnimationFinished(Caster);
	}
}

void ABattleManager::ClearActionAnimationWaitState()
{
	//清理两个动作兜底定时器
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(ActionAnimationTimerHandle);
		World->GetTimerManager().ClearTimer(UltimateActionTimerHandle);
	}

	//解绑委托，并兜底归位处于近战瞬移攻击位的单位（防提前中断导致怪物留在玩家阵前）
	if (IsValid(ActiveActionAnimCaster)) {
		ActiveActionAnimCaster->OnActionMontageEnded.RemoveDynamic(this,
			&ABattleManager::HandleUnitActionMontageEnded);
		if (ActiveActionAnimCaster->IsAtMeleeAttackPosition()) {
			ActiveActionAnimCaster->RestoreDefaultBattleTransform();
		}
	}

	 bIsWaitingForActionAnimation = false;
	 bActiveActionAnimIsUltimate = false;
	 ActiveActionAnimCaster = nullptr;
	 ActiveActionAnimSeq = 0;
}

void ABattleManager::NotifyActionAnimationFinished(ABattleUnit* InCaster)
{
	//防重入
	if (!bIsWaitingForActionAnimation)
		return;

	if (InCaster != nullptr && ActiveActionAnimCaster != nullptr
		&& InCaster != ActiveActionAnimCaster)
		return;
	
	const bool bWasUltimate = bActiveActionAnimIsUltimate;
	ABattleUnit* FinishedCaster = ActiveActionAnimCaster.Get();
	const bool bShouldRestoreFacing = IsValid(FinishedCaster) && FinishedCaster->bIsAlive && !FinishedCaster->IsAtMeleeAttackPosition();

	// 先封闭当前动画等待态（防 CommitPendingSkillImpact 内死亡/事件广播同步重入 NotifyActionAnimationFinished）
	ClearActionAnimationWaitState();

	// 动作结束/兜底超时前，若待命中结算尚未触发（如蒙太奇被打断），强制补结算一次防止漏伤害
	if (bHasPendingSkillImpact) {
		CommitPendingSkillImpact();
	}

	if (bShouldRestoreFacing && IsValid(FinishedCaster) && FinishedCaster->bIsAlive) {
		FinishedCaster->ScheduleRestoreDefaultFacing(0.5f);
	}
	
	if (IsBattleEnded())
		return;
	if (bWasUltimate)
		FinishCurrentUltimate();
	else
		EndCurrentTurn();
}

void ABattleManager::HandleUnitActionMontageEnded(ABattleUnit* Unit)
{
	NotifyActionAnimationFinished(Unit);
}

void ABattleManager::HandleActionAnimationFallbackTimeout(uint64 ExpectedSeq)
{
	if (!bIsWaitingForActionAnimation || ActiveActionAnimSeq != ExpectedSeq)
		return;

	UE_LOG(LogTemp, Display, TEXT("[BattleManager] 动作兜底定时器触发，自动推进状态机"));
	NotifyActionAnimationFinished(ActiveActionAnimCaster);
}

void ABattleManager::SchedulePendingSkillImpact(ABattleUnit* Caster, USkillDataAsset* Skill, const TArray<ABattleUnit*>& Targets, float PlayedMontageDuration)
{
	ClearPendingSkillImpact();

	if (!IsValid(Caster) || Skill == nullptr || Targets.IsEmpty())
		return;

	PendingImpactCaster = Caster;
	PendingImpactSkill = Skill;
	PendingImpactTargets.Reset();
	for (ABattleUnit* Target : Targets) {
		if (IsValid(Target)) {
			PendingImpactTargets.Add(Target);
		}
	}
	if (PendingImpactTargets.IsEmpty())
		return;

	ActiveSkillImpactSeq = ++NextSkillImpactSeq;
	bHasPendingSkillImpact = true;
	Caster->OnSkillHitImpact.AddUniqueDynamic(this, &ABattleManager::HandleUnitSkillHitImpact);

	// 若调用方已传入有效的蒙太奇时长，则直接启动兜底命中定时（常规路径会在 BeginActionAnimationWait 播完蒙太奇后启动）
	if (PlayedMontageDuration > 0.0f) {
		if (UWorld* World = GetWorld()) {
			const float ImpactDelay = (Skill->HitImpactDelay > 0.0f)
				? FMath::Clamp(Skill->HitImpactDelay, 0.02f, FMath::Max(0.05f, PlayedMontageDuration))
				: FMath::Clamp(PlayedMontageDuration * FMath::Clamp(Skill->FallbackImpactRatio, 0.05f, 0.95f), 0.05f, FMath::Max(0.05f, PlayedMontageDuration));
			const uint64 ExpectedImpactSeq = ActiveSkillImpactSeq;
			World->GetTimerManager().SetTimer(
				SkillImpactTimerHandle,
				FTimerDelegate::CreateUObject(this, &ABattleManager::HandleSkillImpactTimerExpired, ExpectedImpactSeq),
				ImpactDelay,
				false
			);
		}
	}
}

void ABattleManager::CommitPendingSkillImpact()
{
	if (!bHasPendingSkillImpact)
		return;

	ABattleUnit* Caster = PendingImpactCaster.Get();
	USkillDataAsset* Skill = PendingImpactSkill.Get();
	TArray<ABattleUnit*> ValidTargets;
	ValidTargets.Reserve(PendingImpactTargets.Num());
	for (const TWeakObjectPtr<ABattleUnit>& WeakTarget : PendingImpactTargets) {
		if (ABattleUnit* Target = WeakTarget.Get()) {
			if (IsValid(Target)) {
				ValidTargets.Add(Target);
			}
		}
	}

	// 立即关锁清理，防止同一次出手被 Notify 与定时器重复结算
	ClearPendingSkillImpact();

	if (IsBattleEnded() || !IsValid(Caster) || Skill == nullptr)
		return;

	const float CasterAttack = Caster->GetEffectiveAttack();
	for (ABattleUnit* Target : ValidTargets) {
		if (IsBattleEnded())
			break;
		if (!IsValid(Target) || !Target->bIsAlive)
			continue;

		switch (Skill->EffectType)
		{
		case ESkillEffectType::Damage:
		{
			const float RawDamage = CasterAttack * FMath::Max(0.0f, Skill->Multiplier);
			const float TargetDefense = FMath::Max(0.0f, Target->GetEffectiveDefense());
			constexpr float DefenseConstant = 100.0f;
			const float FinalDamage = FMath::Max(1.0f, RawDamage * (DefenseConstant / (DefenseConstant + TargetDefense)));

			Target->ApplyDamage(FinalDamage);
			if (Target->bIsAlive)
				Target->PlayHitReaction();

			if (Target->bIsAlive && HitEnergyGain > 0)
				Target->AddEnergy(HitEnergyGain);
			break;
		}
		case ESkillEffectType::Heal:
		{
			const float FinalHeal = FMath::Max(1.0f, CasterAttack * FMath::Max(0.0f, Skill->Multiplier));
			Target->ApplyHeal(FinalHeal);
			break;
		}
		case ESkillEffectType::Buff:
		{
			break;
		}
		}

		if (Skill->bAppliesBuff && Target->bIsAlive) {
			const float OldSpeed = Target->GetEffectiveSpeed();
			Target->AddOrRefreshBuff(Skill->BuffToApply);
			const float NewSpeed = Target->GetEffectiveSpeed();
			if (!FMath::IsNearlyEqual(OldSpeed, NewSpeed))
				AdjustSlotActionValueOnSpeedChange(Target, OldSpeed, NewSpeed);
		}
	}

	if (IsValid(Caster) && Caster->bIsAlive && Skill->EnergyGain > 0.0f)
		Caster->AddEnergy(Skill->EnergyGain);

	// 命中帧统一播放对应类别的 2D 反馈音效（伤害重/轻击 vs 治疗/增益）
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this)) {
		if (Skill->EffectType == ESkillEffectType::Damage) {
			const bool bHeavyImpact = (Skill->Multiplier >= 1.45f || Skill->TargetType == ESkillTargetType::AllEnemies);
			Audio->PlaySFX(bHeavyImpact ? EGameplaySFX::HitHeavy : EGameplaySFX::HitLight);
		}
		else {
			Audio->PlaySFX(EGameplaySFX::HealBuff);
		}
	}

	OnSkillExecuted.Broadcast(Caster, Skill, ValidTargets);

	// 自动战斗开启时，若本次攻击或受击让任意我方角色刚刚充满能量，立刻自动排入终结技插队队列
	if (bIsAutoBattleEnabled && !IsBattleEnded()) {
		TryAutoQueueReadyUltimates();
	}
}

void ABattleManager::ClearPendingSkillImpact()
{
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(SkillImpactTimerHandle);
	}
	if (ABattleUnit* Caster = PendingImpactCaster.Get()) {
		if (IsValid(Caster)) {
			Caster->OnSkillHitImpact.RemoveDynamic(this, &ABattleManager::HandleUnitSkillHitImpact);
		}
	}
	PendingImpactCaster.Reset();
	PendingImpactSkill = nullptr;
	PendingImpactTargets.Reset();
	ActiveSkillImpactSeq = 0;
	bHasPendingSkillImpact = false;
}

void ABattleManager::HandleUnitSkillHitImpact(ABattleUnit* Unit)
{
	if (!bHasPendingSkillImpact || !bIsWaitingForActionAnimation || !IsValid(Unit)
		|| PendingImpactCaster.Get() != Unit || ActiveActionAnimCaster.Get() != Unit)
	{
		return;
	}

	// 若技能明确指定了固定命中延迟（HitImpactDelay > 0），由定时策略主导，忽略蒙太奇内早到的 Notify
	if (PendingImpactSkill != nullptr && PendingImpactSkill->HitImpactDelay > 0.0f)
		return;

	// 校验当前施法者正在播放的蒙太奇与待结算技能蒙太奇一致，防旧动作残留 Notify 串台
	if (PendingImpactSkill != nullptr && PendingImpactSkill->SkillMontage != nullptr
		&& Unit->GetActiveActionMontage() != PendingImpactSkill->SkillMontage)
	{
		return;
	}

	CommitPendingSkillImpact();
}

void ABattleManager::HandleSkillImpactTimerExpired(uint64 ExpectedSeq)
{
	if (!bHasPendingSkillImpact || ActiveSkillImpactSeq != ExpectedSeq)
		return;

	CommitPendingSkillImpact();
}

void ABattleManager::UpdateBattleTargetReticles()
{
	// 1. 先默认隐藏全部槽位单位的准星
	for (const FBattleSlot& Slot : BattleSlots) {
		if (IsValid(Slot.Unit))
			Slot.Unit->SetTargetReticleMode(0);
	}

	// 2. 仅在我方回合等待玩家输入（且未处于终结技插队/确认演出）时显示锁定准星
	if (CurrentPhase != EBattlePhase::WaitPlayerInput
		|| bIsExecutingUltimate
		|| IsWaitingUltimateConfirm()
		|| !IsValid(CurrentActiveUnit)
		|| CurrentActiveUnit->Team != EBattleTeam::Ally
		|| !CurrentActiveUnit->bIsAlive)
	{
		return;
	}

	USkillDataAsset* PreviewSkill = (CurrentActionSelection == EBattleActionSelection::CombatSkill)
		? CurrentActiveUnit->GetCombatSkill()
		: CurrentActiveUnit->GetNormalAttackSkill();
	if (PreviewSkill == nullptr)
		PreviewSkill = CurrentActiveUnit->GetNormalAttackSkill();

	const bool bIsAllySkill = (PreviewSkill != nullptr) && (
		PreviewSkill->TargetType == ESkillTargetType::SingleAlly
		|| PreviewSkill->TargetType == ESkillTargetType::AllAllies
		|| PreviewSkill->TargetType == ESkillTargetType::Self
	);
	const bool bIsAllAlliesSkill = (PreviewSkill != nullptr) && (PreviewSkill->TargetType == ESkillTargetType::AllAllies);

	TArray<ABattleUnit*> PreviewTargets = CollectSkillTargets(CurrentActiveUnit, PreviewSkill, SelectedTarget.Get());
	for (ABattleUnit* Target : PreviewTargets) {
		if (!IsValid(Target) || !Target->bIsAlive)
			continue;
		const bool bIsPrimary = bIsAllAlliesSkill || (Target == SelectedTarget.Get()) || (PreviewTargets.Num() == 1);
		Target->SetTargetReticleMode(bIsPrimary ? 2 : 1, bIsAllySkill);
	}
}

// =================================================================================================
// 战斗辅助系统：二倍速（1x / 2x） + 崩铁风格自动战斗 AI（战技点预留 / Buff 续杯 / 满能开大）
// =================================================================================================

void ABattleManager::SetBattleSpeedDouble(bool bEnable)
{
	const bool bChanged = (bIsDoubleSpeed != bEnable);
	bIsDoubleSpeed = bEnable;

	if (UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance()))
	{
		GI->bPreferredDoubleSpeed = bIsDoubleSpeed;
	}

	ApplyBattleTimeDilation();

	if (bChanged)
	{
		OnBattleAssistStateChanged.Broadcast(bIsDoubleSpeed, bIsAutoBattleEnabled);
		UE_LOG(LogTemp, Display, TEXT("[BattleManager] 战斗倍速切换为：%s"), bIsDoubleSpeed ? TEXT("2.0x 加速") : TEXT("1.0x 原速"));
	}
}

void ABattleManager::ToggleBattleSpeed()
{
	SetBattleSpeedDouble(!bIsDoubleSpeed);
}

void ABattleManager::SetAutoBattleEnabled(bool bEnable)
{
	const bool bChanged = (bIsAutoBattleEnabled != bEnable);
	bIsAutoBattleEnabled = bEnable;

	if (UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance()))
	{
		GI->bPreferredAutoBattle = bIsAutoBattleEnabled;
	}

	if (bIsAutoBattleEnabled)
	{
		// 开启自动战斗瞬间，如果当前正卡在手选战技准备态，先安全取消以免状态错位
		if (CurrentPhase == EBattlePhase::WaitPlayerInput && CurrentActionSelection == EBattleActionSelection::CombatSkill)
		{
			CancelCombatSkillSelection(true);
		}
		TryScheduleAutoBattleAction();
	}
	else
	{
		// 关闭自动战斗瞬间立即停掉 AI 定时器，并撤回尚未进入确认阶段的 AI 自动预约大招（保留玩家手动预约）
		ClearAutoBattleTimers();
		if (!AutoQueuedUltimateSlots.IsEmpty())
		{
			const int32 RemovedCount = UltimateQueue.RemoveAll([this](int32 SlotIdx) {
				return AutoQueuedUltimateSlots.Contains(SlotIdx);
			});
			AutoQueuedUltimateSlots.Reset();
			if (RemovedCount > 0)
			{
				OnUltimateQueueChanged.Broadcast();
			}
		}
	}

	if (bChanged)
	{
		OnBattleAssistStateChanged.Broadcast(bIsDoubleSpeed, bIsAutoBattleEnabled);
		UE_LOG(LogTemp, Display, TEXT("[BattleManager] 自动战斗状态：%s"), bIsAutoBattleEnabled ? TEXT("已开启") : TEXT("已关闭（手动接管）"));
	}
}

void ABattleManager::ToggleAutoBattle()
{
	SetAutoBattleEnabled(!bIsAutoBattleEnabled);
}

void ABattleManager::ApplyBattleTimeDilation()
{
	UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		return;
	}

	// 仅在战斗进行期间生效；未开战或已结束时一律强制 1.0x，防止加速泄露到箱庭大世界
	const bool bBattleActive = (CurrentPhase != EBattlePhase::NotStarted && !IsBattleEnded());
	const float DesiredDilation = (bBattleActive && bIsDoubleSpeed) ? 2.0f : 1.0f;
	UGameplayStatics::SetGlobalTimeDilation(World, DesiredDilation);
}

void ABattleManager::ResetBattleTimeDilation()
{
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGlobalTimeDilation(World, 1.0f);
	}
}

void ABattleManager::ClearAutoBattleTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoBattleActionTimerHandle);
		World->GetTimerManager().ClearTimer(AutoUltimateConfirmTimerHandle);
	}
}

void ABattleManager::TryScheduleAutoBattleAction()
{
	if (!bIsAutoBattleEnabled || IsBattleEnded() || CurrentPhase == EBattlePhase::NotStarted)
	{
		return;
	}

	// 正在释放终结技动画期间只需等待播完回调，不提前干预
	if (bIsExecutingUltimate)
	{
		return;
	}

	auto EnsureAutoUltimateConfirmTimer = [this](float NormalDelay, float DoubleSpeedDelay)
	{
		if (UWorld* World = GetWorld(); IsValid(World) && !World->GetTimerManager().IsTimerActive(AutoUltimateConfirmTimerHandle))
		{
			const float SplashDelay = bIsDoubleSpeed ? DoubleSpeedDelay : NormalDelay;
			World->GetTimerManager().SetTimer(
				AutoUltimateConfirmTimerHandle,
				this,
				&ABattleManager::ExecuteAutoUltimateConfirm,
				SplashDelay,
				false
			);
		}
	};

	// 1. 若当前已在 WaitUltimateConfirm（例如手动按开黄泉大招后点 V 开启自动战斗），
	//    先补齐当前确认定时器，再顺手将其他满能队友入队，杜绝提前返回导致永久停在确认界面（P0-01）
	if (IsWaitingUltimateConfirm())
	{
		EnsureAutoUltimateConfirmTimer(0.35f, 0.60f);
		TryAutoQueueReadyUltimates();
		return;
	}

	// 2. 扫描全队是否有能量已满的终结技（自动战斗规则：终结技只要有就立刻排入插队队列）
	if (TryAutoQueueReadyUltimates())
	{
		if (IsWaitingUltimateConfirm())
		{
			EnsureAutoUltimateConfirmTimer(0.55f, 0.90f);
			return;
		}
		if (bIsExecutingUltimate)
		{
			return;
		}
	}

	// 3. 若当前正处于我方回合等待输入，延迟短暂间隔后由 AI 自动决策出手（避免画面瞬跳看不清是谁行动）
	if (CurrentPhase == EBattlePhase::WaitPlayerInput
		&& IsValid(CurrentActiveUnit)
		&& CurrentActiveUnit->Team == EBattleTeam::Ally
		&& CurrentActiveUnit->bIsAlive)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(AutoBattleActionTimerHandle);
			const float ThinkDelay = bIsDoubleSpeed ? 0.56f : 0.36f;
			World->GetTimerManager().SetTimer(
				AutoBattleActionTimerHandle,
				this,
				&ABattleManager::ExecuteAutoBattleAllyTurn,
				ThinkDelay,
				false
			);
		}
	}
}

bool ABattleManager::TryAutoQueueReadyUltimates()
{
	if (!bIsAutoBattleEnabled || IsBattleEnded() || CurrentPhase == EBattlePhase::NotStarted)
	{
		return false;
	}

	bool bQueuedAny = false;
	// 按槽位顺序扫描存活我方角色，只要能量充满、可支付消耗且未排队，立即插队预约终结技
	for (const FBattleSlot& Slot : BattleSlots)
	{
		if (Slot.Team != EBattleTeam::Ally || !IsValid(Slot.Unit) || !Slot.Unit->bIsAlive)
		{
			continue;
		}

		if (CanRequestUltimate(Slot.Unit))
		{
			const int32 SlotIndex = Slot.Unit->SlotIndex;
			if (RequestUltimate(Slot.Unit))
			{
				// 若仍停留在待处理队列（尚未立刻出队），记为自动预约以便关闭自动时精确撤回
				if (UltimateQueue.Contains(SlotIndex))
				{
					AutoQueuedUltimateSlots.Add(SlotIndex);
				}
				bQueuedAny = true;
			}
		}
	}
	return bQueuedAny;
}

void ABattleManager::ExecuteAutoUltimateConfirm()
{
	if (!bIsAutoBattleEnabled || !IsWaitingUltimateConfirm() || bIsExecutingUltimate)
	{
		return;
	}

	// 单体攻击型终结技在确认前同样做一次智能目标优选（优先补刀残血或锁定高血量精英）
	if (IsValid(CurrentUltimateUnit))
	{
		if (USkillDataAsset* UltSkill = CurrentUltimateUnit->GetUltimateSkill())
		{
			if (UltSkill->TargetType == ESkillTargetType::SingleEnemy)
			{
				if (ABattleUnit* SmartEnemy = SelectAutoBattleEnemyTarget())
				{
					SelectTarget(SmartEnemy);
				}
			}
			else if (UltSkill->TargetType == ESkillTargetType::SingleAlly)
			{
				if (ABattleUnit* LowestAlly = SelectAutoBattleLowestHPAlly())
				{
					SelectTarget(LowestAlly);
				}
			}
		}
	}

	ConfirmCurrentUltimate();
}

/**
 * 崩铁风格我方自动战斗核心决策（战技点经济 + 动态预留 + Buff 续杯 + 奶妈应急）。
 *
 * 【规则分层（与《崩坏：星穹铁道》实战手感对齐）】
 * 1. 奶妈（风堇 / Heal 类战技）：
 *    - 只要任意存活队友血量 < 65% 且 SP >= 1 -> 立刻战技群奶救人（保命最高优先级，不受预留限制）；
 *    - 全队血线健康（>= 65%）-> 稳健打普攻产点（+1 SP），避免满血空转浪费点数。
 * 2. 增益辅助（星 / Buff 类战技）：
 *    - 实时检测全队目标身上是否缺失该 Buff 或剩余回合数 <= 1（即将断档）：
 *      * 缺 Buff / 即将断档且 SP >= 1 -> 立刻放战技续 Buff，保证增益不断档；
 *      * 全队 Buff 仍充裕（剩余 >= 2 回合）-> 打普攻产点（+1 SP）。
 * 3. 核心输出（萨姆 / 黄泉 / Damage 类战技）：
 *    - 动态计算“团队应急预留点数 ReservedSP”（0 或 1）：
 *      * 若队伍里有存活奶妈且有人血量 < 75%，或者有存活辅助且其 Buff 缺失/剩余 <= 1 回合 -> 预留 1 点 SP；
 *      * 否则无需预留（ReservedSP = 0）。
 *    - 仅当 CurrentSkillPoints >= SkillCost + ReservedSP 时放战技打爆发；点数吃紧时打普攻为奶妈/辅助蓄点。
 */
bool ABattleManager::DecideAutoBattleUseCombatSkill(ABattleUnit* Caster, FString& OutReason) const
{
	OutReason = TEXT("默认普攻");
	if (!IsValid(Caster))
	{
		return false;
	}

	USkillDataAsset* CombatSkill = Caster->GetCombatSkill();
	if (CombatSkill == nullptr)
	{
		OutReason = TEXT("未配置战技 -> 普攻");
		return false;
	}

	if (!CanAffordSkill(CombatSkill))
	{
		OutReason = FString::Printf(TEXT("战技点不足 (SP=%d) -> 普攻产点"), CurrentSkillPoints);
		return false;
	}

	const int32 SkillCost = FMath::Max(0, -CombatSkill->SkillPointDelta);
	const TArray<ABattleUnit*> AliveAllies = GetAliveUnitsByTeam(EBattleTeam::Ally);

	// 分支 1：治疗型角色（风堇）—— 无论是否消耗 SP，均先按团队最低血量决定救人还是产点（避免满血空转）
	if (CombatSkill->EffectType == ESkillEffectType::Heal)
	{
		float LowestRatio = 1.0f;
		for (ABattleUnit* Ally : AliveAllies)
		{
			if (IsValid(Ally) && Ally->MaxHP > KINDA_SMALL_NUMBER)
			{
				LowestRatio = FMath::Min(LowestRatio, Ally->CurrentHP / Ally->MaxHP);
			}
		}

		constexpr float HealTriggerThreshold = 0.65f;
		if (LowestRatio < HealTriggerThreshold)
		{
			OutReason = FString::Printf(TEXT("队友最低血量 %.0f%% < 65%% -> 战技群奶救人"), LowestRatio * 100.0f);
			return true;
		}

		OutReason = FString::Printf(TEXT("全队血量健康 (最低 %.0f%%) -> 普攻产点 (+1 SP)"), LowestRatio * 100.0f);
		return false;
	}

	// 统一辅助增益技能判定（主动决策分支与输出 SP 预留分支复用同一规则，P2-02）
	auto IsSupportBuffSkill = [](const USkillDataAsset* Skill) -> bool
	{
		if (Skill == nullptr)
			return false;
		if (Skill->EffectType == ESkillEffectType::Buff)
			return true;
		return Skill->bAppliesBuff && (
			Skill->TargetType == ESkillTargetType::AllAllies
			|| Skill->TargetType == ESkillTargetType::SingleAlly
			|| Skill->TargetType == ESkillTargetType::Self);
	};

	// 分支 2：增益型辅助（星）—— 严格检查 Buff 是否缺失或剩余 <= 1 回合（及时续杯，不重复浪费）
	if (IsSupportBuffSkill(CombatSkill))
	{
		ABattleUnit* IntendedTarget = (CombatSkill->TargetType == ESkillTargetType::SingleAlly)
			? SelectAutoBattleLowestHPAlly()
			: Caster;
		if (DoesBuffSkillNeedRefresh(Caster, CombatSkill, IntendedTarget))
		{
			OutReason = TEXT("队伍 Buff 缺失或剩余 <= 1 回合 -> 战技及时续 Buff");
			return true;
		}

		OutReason = TEXT("队伍 Buff 剩余回合充裕 -> 普攻产点 (+1 SP)");
		return false;
	}

	// 零消耗攻击型战技可直接释放
	if (SkillCost == 0)
	{
		OutReason = TEXT("零消耗攻击战技 -> 直接释放战技");
		return true;
	}

	// 分支 3：输出型角色（流萤/萨姆、黄泉等）—— 按奶妈/辅助实际技能费用动态预留战技点
	int32 ReservedSP = 0;
	bool bNeedHealReserve = false;
	bool bNeedBuffReserve = false;

	for (ABattleUnit* Ally : AliveAllies)
	{
		if (!IsValid(Ally) || Ally == Caster)
		{
			continue;
		}

		const USkillDataAsset* AllyCombat = Ally->GetCombatSkill();
		if (AllyCombat == nullptr)
		{
			continue;
		}
		const int32 AllySkillCost = FMath::Max(0, -AllyCombat->SkillPointDelta);
		if (AllySkillCost <= 0)
		{
			continue;
		}

		// 检查是否有存活奶妈即将需要救人（预留门槛比奶妈出手门槛略宽：75%）
		if (AllyCombat->EffectType == ESkillEffectType::Heal)
		{
			for (ABattleUnit* CheckUnit : AliveAllies)
			{
				if (IsValid(CheckUnit) && CheckUnit->MaxHP > KINDA_SMALL_NUMBER
					&& (CheckUnit->CurrentHP / CheckUnit->MaxHP) < 0.75f)
				{
					bNeedHealReserve = true;
					ReservedSP = FMath::Max(ReservedSP, AllySkillCost);
					break;
				}
			}
		}

		// 检查是否有存活辅助即将需要续全队/单体 Buff（与分支 2 共用 IsSupportBuffSkill）
		if (IsSupportBuffSkill(AllyCombat))
		{
			ABattleUnit* AllyBuffTarget = (AllyCombat->TargetType == ESkillTargetType::SingleAlly)
				? SelectAutoBattleLowestHPAlly()
				: Ally;
			if (DoesBuffSkillNeedRefresh(Ally, AllyCombat, AllyBuffTarget))
			{
				bNeedBuffReserve = true;
				ReservedSP = FMath::Max(ReservedSP, AllySkillCost);
			}
		}
	}

	if (CurrentSkillPoints >= SkillCost + ReservedSP)
	{
		OutReason = FString::Printf(TEXT("输出爆发 (当前 SP=%d >= 消耗 %d + 预留 %d) -> 释放战技"),
			CurrentSkillPoints, SkillCost, ReservedSP);
		return true;
	}

	OutReason = FString::Printf(TEXT("为%s预留战技点 (当前 SP=%d, 需预留 %d) -> 普攻产点 (+1 SP)"),
		bNeedHealReserve ? TEXT("治疗救人") : TEXT("辅助续 Buff"), CurrentSkillPoints, ReservedSP);
	return false;
}

bool ABattleManager::DoesBuffSkillNeedRefresh(ABattleUnit* Caster, const USkillDataAsset* BuffSkill, ABattleUnit* ExplicitTarget) const
{
	if (!IsValid(Caster) || BuffSkill == nullptr || !BuffSkill->bAppliesBuff)
	{
		return false;
	}

	const FText TargetBuffName = BuffSkill->BuffToApply.BuffName;
	const EBuffStatType TargetStatType = BuffSkill->BuffToApply.StatType;

	ABattleUnit* Primary = IsValid(ExplicitTarget) ? ExplicitTarget : Caster;
	const TArray<ABattleUnit*> Recipients = CollectSkillTargets(Caster, BuffSkill, Primary);
	if (Recipients.IsEmpty())
	{
		return false;
	}

	// 只要有任意合法受众缺少该 Buff，或者剩余回合 <= 1（即将失效），即视为需要立刻续杯
	// 身份匹配规则与 ABattleUnit::AddOrRefreshBuff 完全一致（同时比对 StatType 与 BuffName.EqualTo，P2-02）
	for (ABattleUnit* Unit : Recipients)
	{
		if (!IsValid(Unit) || !Unit->bIsAlive)
		{
			continue;
		}

		bool bHasFreshBuff = false;
		for (const FBuffInstance& ActiveBuff : Unit->ActiveBuffs)
		{
			if (ActiveBuff.StatType == TargetStatType
				&& ActiveBuff.BuffName.EqualTo(TargetBuffName)
				&& ActiveBuff.RemainingTurns >= 2)
			{
				bHasFreshBuff = true;
				break;
			}
		}

		if (!bHasFreshBuff)
		{
			return true;
		}
	}

	return false;
}

ABattleUnit* ABattleManager::SelectAutoBattleEnemyTarget() const
{
	const TArray<ABattleUnit*> AliveEnemies = GetAliveUnitsByTeam(EBattleTeam::Enemy);
	if (AliveEnemies.IsEmpty())
	{
		return nullptr;
	}

	// 优先 1：残血斩杀（<= 25% 血量优先收掉，直接减少敌方出手频率）
	ABattleUnit* ExecuteCandidate = nullptr;
	float LowestExecuteHP = TNumericLimits<float>::Max();
	for (ABattleUnit* Enemy : AliveEnemies)
	{
		if (!IsValid(Enemy) || !Enemy->bIsAlive || Enemy->MaxHP <= KINDA_SMALL_NUMBER)
		{
			continue;
		}
		const float HPRatio = Enemy->CurrentHP / Enemy->MaxHP;
		if (HPRatio <= 0.25f && Enemy->CurrentHP < LowestExecuteHP)
		{
			LowestExecuteHP = Enemy->CurrentHP;
			ExecuteCandidate = Enemy;
		}
	}
	if (IsValid(ExecuteCandidate))
	{
		return ExecuteCandidate;
	}

	// 优先 2：锁定当前血量最高的精英 / 主目标，集中火力
	ABattleUnit* HighestHPEnemy = AliveEnemies[0];
	float BestHP = -1.0f;
	for (ABattleUnit* Enemy : AliveEnemies)
	{
		if (IsValid(Enemy) && Enemy->bIsAlive && Enemy->CurrentHP > BestHP)
		{
			BestHP = Enemy->CurrentHP;
			HighestHPEnemy = Enemy;
		}
	}
	return HighestHPEnemy;
}

ABattleUnit* ABattleManager::SelectAutoBattleLowestHPAlly() const
{
	const TArray<ABattleUnit*> AliveAllies = GetAliveUnitsByTeam(EBattleTeam::Ally);
	ABattleUnit* BestAlly = nullptr;
	float LowestRatio = TNumericLimits<float>::Max();

	for (ABattleUnit* Ally : AliveAllies)
	{
		if (!IsValid(Ally) || !Ally->bIsAlive || Ally->MaxHP <= KINDA_SMALL_NUMBER)
		{
			continue;
		}
		const float Ratio = Ally->CurrentHP / Ally->MaxHP;
		if (Ratio < LowestRatio)
		{
			LowestRatio = Ratio;
			BestAlly = Ally;
		}
	}
	return BestAlly;
}

void ABattleManager::ExecuteAutoBattleAllyTurn()
{
	if (!bIsAutoBattleEnabled || IsBattleEnded() || bIsExecutingUltimate || IsWaitingUltimateConfirm())
	{
		return;
	}

	if (CurrentPhase != EBattlePhase::WaitPlayerInput || !IsValid(CurrentActiveUnit)
		|| CurrentActiveUnit->Team != EBattleTeam::Ally || !CurrentActiveUnit->bIsAlive)
	{
		return;
	}

	// 先检查是否已有满能大招需要插队（插队结束后会自动回到本回合）
	if (TryAutoQueueReadyUltimates() && (IsWaitingUltimateConfirm() || bIsExecutingUltimate))
	{
		return;
	}

	FString DecisionReason;
	const bool bUseCombatSkill = DecideAutoBattleUseCombatSkill(CurrentActiveUnit, DecisionReason);

	USkillDataAsset* ChosenSkill = bUseCombatSkill
		? CurrentActiveUnit->GetCombatSkill()
		: CurrentActiveUnit->GetNormalAttackSkill();

	if (ChosenSkill == nullptr)
	{
		ChosenSkill = CurrentActiveUnit->GetNormalAttackSkill();
	}
	if (ChosenSkill == nullptr)
	{
		EndCurrentTurn();
		return;
	}

	// 按技能目标类型优选合法目标
	ABattleUnit* ChosenTarget = SelectedTarget.Get();
	if (ChosenSkill->TargetType == ESkillTargetType::SingleEnemy || ChosenSkill->TargetType == ESkillTargetType::AllEnemies)
	{
		ChosenTarget = SelectAutoBattleEnemyTarget();
		if (IsValid(ChosenTarget))
		{
			SelectTarget(ChosenTarget);
		}
	}
	else if (ChosenSkill->TargetType == ESkillTargetType::SingleAlly)
	{
		ChosenTarget = SelectAutoBattleLowestHPAlly();
		if (IsValid(ChosenTarget))
		{
			SelectTarget(ChosenTarget);
		}
	}
	else if (ChosenSkill->TargetType == ESkillTargetType::Self || ChosenSkill->TargetType == ESkillTargetType::AllAllies)
	{
		ChosenTarget = CurrentActiveUnit;
	}

	UE_LOG(LogTemp, Log, TEXT("[AutoBattle AI] [%s] 决定释放 [%s] | 依据：%s"),
		*CurrentActiveUnit->GetUnitName().ToString(),
		*ChosenSkill->SkillName.ToString(),
		*DecisionReason);

	// 自动战斗直接提交技能，不走手动两段 E 预瞄等待
	ResetActionSelectionState(true, false, false);
	if (!ExecuteSkill(CurrentActiveUnit, ChosenSkill, ChosenTarget, true))
	{
		// 若战技执行意外失败，安全回退至普攻防卡死
		if (USkillDataAsset* FallbackNormal = CurrentActiveUnit->GetNormalAttackSkill())
		{
			if (FallbackNormal != ChosenSkill)
			{
				ExecuteSkill(CurrentActiveUnit, FallbackNormal, SelectAutoBattleEnemyTarget(), true);
				return;
			}
		}
		EndCurrentTurn();
	}
}




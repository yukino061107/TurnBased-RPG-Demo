#include "Battle/BattleUnit.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Data/SkillDataAsset.h"
#include "Data/BattleUnitDataAsset.h"
#include "UI/BattleUnitFeedbackWidgets.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"

ABattleUnit::ABattleUnit()
{
	PrimaryActorTick.bCanEverTick = false;  //回合制单位不需要每帧Tick

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));  //创建根组件并设为 RootComponent
	RootComponent = SceneRoot;

	CharacterMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("CharacterMesh")); //创建骨骼网格体并挂到SceneRoot下
	CharacterMesh->SetupAttachment(SceneRoot);

	// 敌方头顶精致悬浮血条（Screen 空间，字体/边框锐利清晰）
	OverheadHPWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("OverheadHPWidgetComp"));
	OverheadHPWidgetComp->SetupAttachment(SceneRoot);
	OverheadHPWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
	OverheadHPWidgetComp->SetDrawSize(FVector2D(130.0f, 36.0f));
	OverheadHPWidgetComp->SetPivot(FVector2D(0.5f, 1.0f));
	OverheadHPWidgetComp->SetRelativeLocation(FVector(0.0f, 0.0f, 215.0f));
	OverheadHPWidgetComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OverheadHPWidgetComp->SetWidgetClass(UBattleUnitOverheadWidget::StaticClass());
	OverheadHPWidgetComp->SetVisibility(false);

	// 胸口红橙旋转锁定准星（Screen 空间，仅玩家回合锁定目标时亮起）
	TargetReticleWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("TargetReticleWidgetComp"));
	TargetReticleWidgetComp->SetupAttachment(SceneRoot);
	TargetReticleWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
	TargetReticleWidgetComp->SetDrawSize(FVector2D(116.0f, 116.0f));
	TargetReticleWidgetComp->SetPivot(FVector2D(0.5f, 0.5f));
	TargetReticleWidgetComp->SetRelativeLocation(FVector(0.0f, 0.0f, 110.0f));
	TargetReticleWidgetComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TargetReticleWidgetComp->SetWidgetClass(UBattleTargetReticleWidget::StaticClass());
	TargetReticleWidgetComp->SetVisibility(false);
}

void ABattleUnit::BeginPlay()
{
	Super::BeginPlay();

	// 记录战斗站位初始位置与朝向，供近战瞬移攻击与出手转向后精准归位
	DefaultBattleLocation = GetActorLocation();
	DefaultBattleRotation = GetActorRotation();
	bIsAtMeleeAttackPosition = false;

	if (SlotIndex == INDEX_NONE) {
		InitializeFromData(UnitData, INDEX_NONE);
	}
}

void ABattleUnit::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(FacingRestoreTimerHandle);
		World->GetTimerManager().ClearTimer(DeathFreezeTimerHandle);
		World->GetTimerManager().ClearTimer(DeathDissolveTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

//数据初始化
void ABattleUnit::InitializeFromData(UBattleUnitDataAsset* InUnitData, int32 InSlotIndex)
{
	if (InUnitData != nullptr) { 
		UnitData = InUnitData; 
	}
	if (UnitData == nullptr) {
		UE_LOG(LogTemp, Warning, TEXT("[Battle|Combat] InUnitData为空!"));
		return;
	}

	//同步面板
	SlotIndex = InSlotIndex;
	Team = UnitData->DefaultTeam;
	MaxHP = FMath::Max(1.0f, UnitData->MaxHP);
	CurrentHP = MaxHP;
	MaxEnergy = FMath::Max(0.0f, UnitData->MaxEnergy);
	CurrentEnergy = 0.0f;
	bIsAlive = true;
	bIsInUltimateForm = false;
	
	ActiveBuffs.Reset(); //清空单位身上的buff

	// 清理可能残留的阵亡消散状态，确保重开战斗时模型完整可见且动画正常播放
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(DeathFreezeTimerHandle);
		World->GetTimerManager().ClearTimer(DeathDissolveTimerHandle);
	}
	DeathDissolveElapsed = 0.0f;
	DefaultBattleLocation = GetActorLocation();
	DefaultBattleRotation = GetActorRotation();
	bIsAtMeleeAttackPosition = false;
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);

	if (CharacterMesh != nullptr) {
		CharacterMesh->bPauseAnims = false;
		CharacterMesh->SetVisibility(true, true);
		CharacterMesh->SetOverlayMaterial(nullptr);
		if (!bCachedBaseMeshScale) {
			BaseMeshRelativeScale = CharacterMesh->GetRelativeScale3D();
			bCachedBaseMeshScale = true;
		}
		if (UnitData->SkeletalMesh != nullptr)
			CharacterMesh->SetSkeletalMesh(UnitData->SkeletalMesh);
		if (UnitData->AnimBlueprintClass != nullptr)
			CharacterMesh->SetAnimInstanceClass(UnitData->AnimBlueprintClass);

		// 战斗内基于蓝图原始缩放对暮光双刀精英怪应用 1.55x，既不覆盖其他单位缩放也不重复叠乘（P2-01）
		const bool bIsDuskMeleeElite = (Team == EBattleTeam::Enemy)
			&& UnitData->GetName().Contains(TEXT("Elite_Dusk"), ESearchCase::IgnoreCase);
		CharacterMesh->SetRelativeScale3D(BaseMeshRelativeScale * (bIsDuskMeleeElite ? 1.55f : 1.0f));
	}

	RefreshOverheadHealthWidget();
	SetTargetReticleMode(0);
	OnStatsChanged.Broadcast(this);  //触发动态多播委托，通知所有已经绑定该事件的监听者
}

//受击扣血
float ABattleUnit::ApplyDamage(float DamageAmount)
{
	if (!bIsAlive || DamageAmount <= 0.0f)
		return 0.0f;

	float OldHP = CurrentHP;  //受击前血量
	CurrentHP = FMath::Clamp(CurrentHP - DamageAmount, 0.0f, MaxHP);  //受击后血量
	float ActualDamage = OldHP - CurrentHP;  //实际扣血量
	const bool bDiedNow = (CurrentHP <= 0.0f);
	if (bDiedNow) {
		bIsAlive = false;
		SetTargetReticleMode(0);
	}

	if (ActualDamage > 0.0f) {
		SpawnFloatingCombatNumber(ActualDamage, false);
	}
	RefreshOverheadHealthWidget();

	OnStatsChanged.Broadcast(this);
	if (bDiedNow) {
		PlayDeathAnimation();
		OnUnitDied.Broadcast(this);
	}

	return ActualDamage;
}

//治疗回血
float ABattleUnit::ApplyHeal(float HealAmount)
{
	if (!bIsAlive || HealAmount <= 0.0f)
		return 0.0f;

	float OldHP = CurrentHP;
	CurrentHP = FMath::Clamp(CurrentHP + HealAmount, 0.0f, MaxHP);
	float ActualHeal = CurrentHP - OldHP;

	if (ActualHeal > 0.0f) {
		SpawnFloatingCombatNumber(ActualHeal, true);
		RefreshOverheadHealthWidget();
		OnStatsChanged.Broadcast(this);
	}
	return ActualHeal;
}

//回复能量
void ABattleUnit::AddEnergy(float Amount)
{
	if (!bIsAlive || Amount <= 0.0f)
		return;

	float OldEnergy = CurrentEnergy;
	CurrentEnergy = FMath::Clamp(CurrentEnergy + Amount, 0.0f, MaxEnergy);

	if(CurrentEnergy != OldEnergy)
	    OnStatsChanged.Broadcast(this);
}

//能否释放终结技
bool ABattleUnit::CanCastUltimate()const
{
	if (bIsAlive && MaxEnergy > 0.0f && CurrentEnergy >= MaxEnergy && GetUltimateSkill() != nullptr)
		return true;
	return false;
}

//释放终结技
void ABattleUnit::ConsumeUltimateEnergy()
{
	if (FMath::IsNearlyZero(CurrentEnergy))
		return;
	CurrentEnergy = 0.0f;
	OnStatsChanged.Broadcast(this);
}

//单位有效攻击力接口
float ABattleUnit::GetEffectiveAttack()const
{
	if (UnitData == nullptr)
		return 0.0f;

	float AttackPercentBonus = 0.0f;
	for (const FBuffInstance& Buff : ActiveBuffs) {        //累计当前单位 BUFF列表中攻击力加成
		if (Buff.StatType == EBuffStatType::AttackPercent)
			AttackPercentBonus += Buff.Value;   
	}

	return UnitData->BaseAttack * FMath::Max(0.1f, 1.0f + AttackPercentBonus);
}

//单位有效防御力接口
float ABattleUnit::GetEffectiveDefense()const
{
	if (UnitData == nullptr)
		return 0.0f;

	float DefensePercentBonus = 0.0f;
	for (const FBuffInstance& Buff : ActiveBuffs) {      //累计当前单位 BUFF列表中防御力加成
		if (Buff.StatType == EBuffStatType::DefensePercent)
			DefensePercentBonus += Buff.Value;
	}

	return UnitData->BaseDefense * FMath::Max(0.0f, 1.0f + DefensePercentBonus);
}

//单位有效速度接口
float ABattleUnit::GetEffectiveSpeed()const
{
	if (UnitData == nullptr)
		return 1.0f;

	float SpeedFlatBonus = 0.0f;
	for (const FBuffInstance& Buff : ActiveBuffs) {      //累计当前单位 BUFF列表中 固定速度值加成
		if (Buff.StatType == EBuffStatType::SpeedFlat)
			SpeedFlatBonus += Buff.Value;
	}

	return FMath::Max(1.0f, UnitData->BaseSpeed + SpeedFlatBonus);
}

//单位名称接口
FText ABattleUnit::GetUnitName()const
{
	return UnitData != nullptr ? UnitData->UnitName : FText::GetEmpty();
}

//普攻获取接口
USkillDataAsset* ABattleUnit::GetNormalAttackSkill()const
{
	return UnitData != nullptr ? UnitData->NormalAttackSkill.Get() : nullptr;
}

//战技获取接口
USkillDataAsset* ABattleUnit::GetCombatSkill()const
{
	return UnitData != nullptr ? UnitData->CombatSkill.Get() : nullptr;
}

//终结技获取接口
USkillDataAsset* ABattleUnit::GetUltimateSkill()const
{
	return UnitData != nullptr ? UnitData->UltimateSkill.Get() : nullptr;
}

//施加或刷新buff
void ABattleUnit::AddOrRefreshBuff(const FBuffInstance& NewBuff)
{
	if (!bIsAlive || NewBuff.RemainingTurns <= 0)
		return;
	bool bFound = false;
	for (FBuffInstance& ExistingBuff : ActiveBuffs) {
		if (ExistingBuff.StatType == NewBuff.StatType && ExistingBuff.BuffName.EqualTo(NewBuff.BuffName)) {
			ExistingBuff.Value = NewBuff.Value;
			ExistingBuff.RemainingTurns = FMath::Max(ExistingBuff.RemainingTurns, NewBuff.RemainingTurns);
			bFound = true;
			break;
		}
	}
	if(!bFound)
		ActiveBuffs.Add(NewBuff);

	OnStatsChanged.Broadcast(this);
}

//回合结束 结算Buff
bool ABattleUnit::TickBuffsOnTurnEnd()
{
	if (!bIsAlive || ActiveBuffs.IsEmpty())
		return false;

	bool bSpeedBuffChanged = false;
	for (int32 i = ActiveBuffs.Num() - 1;i >= 0;--i) {
		ActiveBuffs[i].RemainingTurns--;
		if (ActiveBuffs[i].RemainingTurns <= 0) {
			if (ActiveBuffs[i].StatType == EBuffStatType::SpeedFlat)
				bSpeedBuffChanged = true;
			ActiveBuffs.RemoveAt(i);
		}
	}

	OnStatsChanged.Broadcast(this);
	return bSpeedBuffChanged;
}


USkeletalMeshComponent* ABattleUnit::GetCharacterMesh() const
{
	return CharacterMesh.Get();
}

float ABattleUnit::PlaySkillMontage(USkillDataAsset* Skill)
{
	// 若此前处于战况详情或大招待确认的独立展示态，先清理标记防止旧展示蒙太奇残留
	if (bInDetailInspectShowcase) {
		bInDetailInspectShowcase = false;
		bWasInCombatSkillBeforeDetail = false;
		ActiveDetailInspectMontage = nullptr;
	}

	// 无论新技能是否配置蒙太奇，先把上一动作的蒙太奇追踪标记清空，防止旧动作残留回调串台
	ActiveActionMontage = nullptr;
	ActiveActionMontageSeq = 0;

	BP_OnSkillActionStarted(Skill);

	if (CharacterMesh == nullptr || Skill == nullptr || Skill->SkillMontage == nullptr) {
		//正式释放未配置蒙太奇时，显式收回可能残留的战技准备姿势
		StopCombatSkillPrepareMontage(0.15f);
		return 0.0f;
	}
	UAnimInstance* AnimInst = CharacterMesh->GetAnimInstance();
	if (!IsValid(AnimInst)) {
		UE_LOG(LogTemp, Warning, TEXT("[BattleUnit] %s 未配置 AnimBlueprintClass，无法播放技能蒙太奇"), *GetUnitName().ToString());
		return 0.0f;
	}

	const uint64 PlaySeq = ++NextActionMontageSeq;
	ActiveActionMontage = Skill->SkillMontage;
	ActiveActionMontageSeq = PlaySeq;

	const float PlayedDuration = AnimInst->Montage_Play(Skill->SkillMontage, 1.0f, EMontagePlayReturnType::Duration);
	if (PlayedDuration > 0.0f) {
		FOnMontageEnded EndDelegate;
		EndDelegate.BindUObject(this, &ABattleUnit::HandleActionMontageEnded, PlaySeq);
		AnimInst->Montage_SetEndDelegate(EndDelegate, Skill->SkillMontage);
		return PlayedDuration;
	}
	ActiveActionMontage = nullptr;
	ActiveActionMontageSeq = 0;
	//正式蒙太奇播放失败（如骨架不兼容）时，兜底收回战技准备姿势，避免角色永久卡在准备末端
	StopCombatSkillPrepareMontage(0.15f);
	return 0.0f;
}

float ABattleUnit::PlayCombatSkillPrepareMontage()
{
	if (CharacterMesh == nullptr || UnitData == nullptr || UnitData->CombatSkillPrepareMontage == nullptr)
		return 0.0f;

	UAnimInstance* AnimInst = CharacterMesh->GetAnimInstance();
	if (!IsValid(AnimInst))
		return 0.0f;

	UAnimMontage* PrepareMontage = UnitData->CombatSkillPrepareMontage;

	//形态切换（如二阶段变身）后先校验骨架兼容性，避免不兼容蒙太奇播放异常
	USkeletalMesh* CurrentMesh = CharacterMesh->GetSkeletalMeshAsset();
	if (CurrentMesh == nullptr || CurrentMesh->GetSkeleton() == nullptr
		|| PrepareMontage->GetSkeleton() != CurrentMesh->GetSkeleton())
	{
		UE_LOG(LogTemp, Warning, TEXT("[BattleUnit] %s 的战技准备蒙太奇与当前形态骨架不匹配，跳过准备动画"), *GetUnitName().ToString());
		return 0.0f;
	}

	ActiveCombatSkillIdleMontage = nullptr;

	//注意：不修改 ActiveActionMontage / ActiveActionMontageSeq，也不绑定 OnActionMontageEnded，与正式动作等待完全隔离
	//显式使用 EMontagePlayReturnType::Duration，确保蒙太奇配置 RateScale != 1.0 时返回真实播放秒数
	const float PlayedDuration = AnimInst->Montage_Play(PrepareMontage, 1.0f, EMontagePlayReturnType::Duration);
	return (PlayedDuration > 0.0f) ? PlayedDuration : 0.0f;
}

void ABattleUnit::StartCombatSkillIdleLoop()
{
	if (CharacterMesh == nullptr || UnitData == nullptr || UnitData->CombatSkillIdleAnim == nullptr)
		return;

	UAnimInstance* AnimInst = CharacterMesh->GetAnimInstance();
	if (!IsValid(AnimInst))
		return;

	USkeletalMesh* CurrentMesh = CharacterMesh->GetSkeletalMeshAsset();
	if (CurrentMesh == nullptr || CurrentMesh->GetSkeleton() == nullptr
		|| UnitData->CombatSkillIdleAnim->GetSkeleton() != CurrentMesh->GetSkeleton())
	{
		return;
	}

	// 在 DefaultSlot 上以动态蒙太奇无限循环播放战技待机呼吸动作，零闪烁衔接准备过渡末端
	ActiveCombatSkillIdleMontage = AnimInst->PlaySlotAnimationAsDynamicMontage(
		UnitData->CombatSkillIdleAnim,
		FName(TEXT("DefaultSlot")),
		0.08f,
		0.15f,
		1.0f,
		9999
	);
}

void ABattleUnit::StopCombatSkillPrepareMontage(float BlendOutTime, bool bPlayCancelTransition)
{
	if (CharacterMesh == nullptr || UnitData == nullptr)
		return;

	UAnimInstance* AnimInst = CharacterMesh->GetAnimInstance();
	if (!IsValid(AnimInst))
		return;

	// 若由玩家按 Q 主动取消战技且配置了复位过渡蒙太奇（如星重新戴帽），直接在同一 DefaultSlot 接管播放，播完自动混出回普攻待机
	if (bPlayCancelTransition && UnitData->CombatSkillCancelMontage != nullptr)
	{
		USkeletalMesh* CurrentMesh = CharacterMesh->GetSkeletalMeshAsset();
		if (CurrentMesh != nullptr && CurrentMesh->GetSkeleton() != nullptr
			&& UnitData->CombatSkillCancelMontage->GetSkeleton() == CurrentMesh->GetSkeleton())
		{
			ActiveCombatSkillIdleMontage = nullptr;
			AnimInst->Montage_Play(UnitData->CombatSkillCancelMontage, 1.0f);
			return;
		}
	}

	if (ActiveCombatSkillIdleMontage != nullptr)
	{
		if (AnimInst->Montage_IsActive(ActiveCombatSkillIdleMontage))
		{
			AnimInst->Montage_Stop(FMath::Max(0.0f, BlendOutTime), ActiveCombatSkillIdleMontage);
		}
		ActiveCombatSkillIdleMontage = nullptr;
	}

	if (UAnimMontage* PrepareMontage = UnitData->CombatSkillPrepareMontage)
	{
		//关闭 AutoBlendOut 的蒙太奇停在最后一帧时 Montage_IsPlaying 可能为 false，必须用 Montage_IsActive 判断
		if (AnimInst->Montage_IsActive(PrepareMontage))
		{
			AnimInst->Montage_Stop(FMath::Max(0.0f, BlendOutTime), PrepareMontage);
		}
	}
}

bool ABattleUnit::IsCombatSkillPrepareMontageActive() const
{
	if (CharacterMesh == nullptr || UnitData == nullptr)
		return false;

	UAnimInstance* AnimInst = CharacterMesh->GetAnimInstance();
	if (!IsValid(AnimInst))
		return false;

	if (ActiveCombatSkillIdleMontage != nullptr && AnimInst->Montage_IsActive(ActiveCombatSkillIdleMontage))
		return true;

	return (UnitData->CombatSkillPrepareMontage != nullptr)
		&& AnimInst->Montage_IsActive(UnitData->CombatSkillPrepareMontage);
}

void ABattleUnit::SetDetailInspectShowcaseActive(bool bEnable)
{
	if (bInDetailInspectShowcase == bEnable)
		return;

	UAnimInstance* AnimInst = (CharacterMesh != nullptr) ? CharacterMesh->GetAnimInstance() : nullptr;

	if (bEnable)
	{
		bInDetailInspectShowcase = true;
		SavedBattleRotationBeforeDetail = GetActorRotation();
		bWasInCombatSkillBeforeDetail = IsCombatSkillPrepareMontageActive();

		// 详情面板正面展示时强制回正默认正面朝向，避免战斗中斜向瞄准敌人导致面板特写歪头侧身
		SetActorRotation(FRotator(0.0f, DefaultBattleRotation.Yaw, 0.0f));

		if (IsValid(AnimInst) && UnitData != nullptr)
		{
			USkeletalMesh* CurrentMesh = CharacterMesh->GetSkeletalMeshAsset();
			// 队列中已经在播同一段 V6，查看详情时保持原播放进度。
			if (bShowTeamIdle && IsValid(TeamIdleMontage) && AnimInst->Montage_IsPlaying(TeamIdleMontage))
				return;
			if (UnitData->DetailInspectIdleAnim != nullptr
				&& CurrentMesh != nullptr && CurrentMesh->GetSkeleton() != nullptr
				&& UnitData->DetailInspectIdleAnim->GetSkeleton() == CurrentMesh->GetSkeleton())
			{
				// 播放独立的详情面板正面展示待机（彻底与战斗普攻/战技待机隔离）
				ActiveDetailInspectMontage = AnimInst->PlaySlotAnimationAsDynamicMontage(
					UnitData->DetailInspectIdleAnim,
					FName(TEXT("DefaultSlot")),
					0.06f,
					0.10f,
					1.0f,
					9999
				);
			}
			else
			{
				// 未单独配置详情动画的单位，至少临时收起战斗战技准备姿势，确保详情面板展示干净基础待机
				StopCombatSkillPrepareMontage(0.08f, false);
			}
		}
		return;
	}

	// 退出战况详情特写：停止详情独立待机、恢复进详情前的战斗朝向与战技准备态
	bInDetailInspectShowcase = false;
	SetActorRotation(SavedBattleRotationBeforeDetail);

	if (IsValid(AnimInst) && ActiveDetailInspectMontage != nullptr)
	{
		if (AnimInst->Montage_IsActive(ActiveDetailInspectMontage))
		{
			AnimInst->Montage_Stop(0.10f, ActiveDetailInspectMontage);
		}
		ActiveDetailInspectMontage = nullptr;
	}

	if (bShowTeamIdle || IsValid(TeamIdleMontage))
	{
		bWasInCombatSkillBeforeDetail = false;
		RefreshTeamIdle();
		return;
	}

	if (bWasInCombatSkillBeforeDetail)
	{
		bWasInCombatSkillBeforeDetail = false;
		if (UnitData != nullptr && UnitData->CombatSkillIdleAnim != nullptr)
		{
			StartCombatSkillIdleLoop();
		}
		else if (IsValid(AnimInst) && UnitData != nullptr && UnitData->CombatSkillPrepareMontage != nullptr)
		{
			AnimInst->Montage_Play(UnitData->CombatSkillPrepareMontage, 1.0f);
			const float Len = UnitData->CombatSkillPrepareMontage->GetPlayLength();
			if (Len > 0.02f)
			{
				AnimInst->Montage_SetPosition(UnitData->CombatSkillPrepareMontage, Len - 0.01f);
			}
		}
	}
}

void ABattleUnit::UpdateTeamIdleForTurn(ABattleUnit* ActingUnit)
{
	bShowTeamIdle = ActingUnit != this;
	RefreshTeamIdle();
}

void ABattleUnit::EndTurnPresentation(ABattleUnit* EndedUnit)
{
	if (EndedUnit == this)
		UpdateTeamIdleForTurn(nullptr);
}

void ABattleUnit::HandleTeamIdleMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage == TeamIdleMontage)
		TeamIdleMontage = nullptr;
	if (bShowTeamIdle)
		RefreshTeamIdle();
}

void ABattleUnit::RefreshTeamIdle()
{
	if (!bIsAlive || bInDetailInspectShowcase || !IsValid(CharacterMesh) || !IsValid(UnitData))
		return;
	UAnimInstance* Anim = CharacterMesh->GetAnimInstance();
	if (!IsValid(Anim))
		return;

	if (!bShowTeamIdle)
	{
		if (IsValid(TeamIdleMontage) && Anim->Montage_IsActive(TeamIdleMontage))
			Anim->Montage_Stop(0.16f, TeamIdleMontage);
		TeamIdleMontage = nullptr;
		return;
	}

	// 让受击、施法等动画先播完，再恢复队列姿势。详情特写独立管理。
	Anim->OnMontageEnded.AddUniqueDynamic(this, &ABattleUnit::HandleTeamIdleMontageEnded);
	USkeletalMesh* Mesh = CharacterMesh->GetSkeletalMeshAsset();
	UAnimSequence* Idle = UnitData->DetailInspectIdleAnim;
	if (Anim->IsAnyMontagePlaying() || !IsValid(Idle) || !IsValid(Mesh)
		|| !Mesh->GetSkeleton() || Idle->GetSkeleton() != Mesh->GetSkeleton())
		return;

	RestoreDefaultFacing();
	TeamIdleMontage = Anim->PlaySlotAnimationAsDynamicMontage(
		Idle, TEXT("DefaultSlot"), 0.16f, 0.12f, 1.0f, 9999);
}

void ABattleUnit::PlayHitReaction()
{
	if (!bIsAlive)
		return;

	BP_OnHitReact();
	if (CharacterMesh != nullptr && UnitData != nullptr && UnitData->HitReactMontage != nullptr) {
		USkeletalMesh* CurrentMesh = CharacterMesh->GetSkeletalMeshAsset();
		if (CurrentMesh != nullptr && CurrentMesh->GetSkeleton() != nullptr
			&& UnitData->HitReactMontage->GetSkeleton() == CurrentMesh->GetSkeleton())
		{
			if (UAnimInstance* AnimInst = CharacterMesh->GetAnimInstance()) {
				AnimInst->Montage_Play(UnitData->HitReactMontage, 1.0f);
			}
		}
	}
}

void ABattleUnit::PlayDeathAnimation()
{
	BP_OnUnitDied();

	// 立刻关闭碰撞与头顶 UI/准星，防止阵亡尸体干扰鼠标点选
	SetActorEnableCollision(false);
	SetTargetReticleMode(0);
	RefreshOverheadHealthWidget();

	UWorld* World = GetWorld();
	if (IsValid(World)) {
		World->GetTimerManager().ClearTimer(FacingRestoreTimerHandle);
		World->GetTimerManager().ClearTimer(DeathFreezeTimerHandle);
		World->GetTimerManager().ClearTimer(DeathDissolveTimerHandle);
	}

	float DeathDuration = 0.0f;
	if (CharacterMesh != nullptr && UnitData != nullptr && UnitData->DeathMontage != nullptr) {
		USkeletalMesh* CurrentMesh = CharacterMesh->GetSkeletalMeshAsset();
		if (CurrentMesh != nullptr && CurrentMesh->GetSkeleton() != nullptr
			&& UnitData->DeathMontage->GetSkeleton() == CurrentMesh->GetSkeleton())
		{
			CharacterMesh->bPauseAnims = false;
			if (UAnimInstance* AnimInst = CharacterMesh->GetAnimInstance()) {
				DeathDuration = AnimInst->Montage_Play(UnitData->DeathMontage, 1.0f, EMontagePlayReturnType::Duration);
			}
		}
	}

	if (!IsValid(World))
		return;

	// 在倒地蒙太奇即将结束（尚未触发 AutoBlendOut 弹回 Idle）前提前 0.16 秒定格并开始消散
	const float FreezeDelay = (DeathDuration > 0.30f)
		? FMath::Clamp(DeathDuration - 0.16f, 0.18f, 3.0f)
		: 0.25f;

	World->GetTimerManager().SetTimer(
		DeathFreezeTimerHandle,
		this,
		&ABattleUnit::BeginDeathDissolve,
		FreezeDelay,
		false
	);
}

void ABattleUnit::BeginDeathDissolve()
{
	if (bIsAlive)
		return;

	UWorld* World = GetWorld();
	if (CharacterMesh != nullptr) {
		// 1. 彻底冻结在倒地末帧，绝对不会因为 AutoBlendOut 重新站起来
		CharacterMesh->bPauseAnims = true;
		PreDeathMeshRelativeLocation = CharacterMesh->GetRelativeLocation();
		PreDeathMeshRelativeScale = CharacterMesh->GetRelativeScale3D();

		// 2. 叠加一层青蓝灵光描边，强化消散瞬间的崩铁质感
		if (CachedAllyOutlineMaterial == nullptr) {
			CachedAllyOutlineMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_BattleOutline_Ally.M_BattleOutline_Ally"));
		}
		if (CachedAllyOutlineMaterial != nullptr) {
			CharacterMesh->SetOverlayMaterial(CachedAllyOutlineMaterial);
		}
	}

	// 3. 在倒地位置生成上升的青金灵光光屑消散粒子控件（0.95 秒后自动回收）
	if (IsValid(World) && SceneRoot != nullptr) {
		if (UWidgetComponent* DissolveComp = NewObject<UWidgetComponent>(this)) {
			DissolveComp->SetupAttachment(SceneRoot);
			DissolveComp->SetWidgetSpace(EWidgetSpace::Screen);
			DissolveComp->SetDrawSize(FVector2D(260.0f, 240.0f));
			DissolveComp->SetPivot(FVector2D(0.5f, 0.6f));
			DissolveComp->SetRelativeLocation(FVector(0.0f, 0.0f, 55.0f));
			DissolveComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			DissolveComp->SetWidgetClass(UBattleDeathDissolveWidget::StaticClass());
			DissolveComp->RegisterComponent();
			DissolveComp->InitWidget();

			TWeakObjectPtr<UWidgetComponent> WeakComp(DissolveComp);
			TWeakObjectPtr<ABattleUnit> WeakSelf(this);
			FTimerHandle CleanupHandle;
			World->GetTimerManager().SetTimer(
				CleanupHandle,
				[WeakComp, WeakSelf]() {
					if (UWidgetComponent* Comp = WeakComp.Get()) {
						Comp->DestroyComponent();
					}
					if (ABattleUnit* Self = WeakSelf.Get()) {
						if (!Self->bIsAlive) {
							Self->SetActorHiddenInGame(true);
						}
					}
				},
				0.95f,
				false
			);
		}

		// 4. 启动 0.45 秒倒地消散收缩淡出定时器，结束后彻底隐藏尸体
		DeathDissolveElapsed = 0.0f;
		World->GetTimerManager().SetTimer(
			DeathDissolveTimerHandle,
			this,
			&ABattleUnit::TickDeathDissolve,
			0.016f,
			true
		);
	}
}

void ABattleUnit::TickDeathDissolve()
{
	if (bIsAlive) {
		if (UWorld* World = GetWorld()) {
			World->GetTimerManager().ClearTimer(DeathDissolveTimerHandle);
		}
		return;
	}

	constexpr float DissolveDuration = 0.45f;
	DeathDissolveElapsed += 0.016f;
	const float T = FMath::Clamp(DeathDissolveElapsed / DissolveDuration, 0.0f, 1.0f);
	const float EaseIn = T * T;

	if (CharacterMesh != nullptr) {
		// 平滑沉降并收拢消散
		const FVector NewLoc = PreDeathMeshRelativeLocation - FVector(0.0f, 0.0f, 22.0f * EaseIn);
		const float ScaleFactor = FMath::Lerp(1.0f, 0.05f, EaseIn);
		CharacterMesh->SetRelativeLocation(NewLoc);
		CharacterMesh->SetRelativeScale3D(PreDeathMeshRelativeScale * ScaleFactor);
	}

	if (T >= 1.0f) {
		if (UWorld* World = GetWorld()) {
			World->GetTimerManager().ClearTimer(DeathDissolveTimerHandle);
		}
		if (CharacterMesh != nullptr) {
			CharacterMesh->SetOverlayMaterial(nullptr);
			CharacterMesh->SetVisibility(false, true);
			// 复原 Mesh 相对变换，防止同一 Actor 复盘重用时残留缩放
			CharacterMesh->SetRelativeLocation(PreDeathMeshRelativeLocation);
			CharacterMesh->SetRelativeScale3D(PreDeathMeshRelativeScale);
		}
	}
}

void ABattleUnit::SetUltimateFormActive(bool bEnable)
{
	//没有配置变身模型的普通角色直接静默跳过
	if (CharacterMesh == nullptr || UnitData == nullptr || UnitData->UltimateTransformedMesh == nullptr)
		return;
	if (bIsInUltimateForm == bEnable)
		return;

	//按目标形态选出对应 Mesh 与 AnimBlueprintClass
	USkeletalMesh* TargetMesh = bEnable
		? UnitData->UltimateTransformedMesh.Get()
		: UnitData->SkeletalMesh.Get();

	TSubclassOf<UAnimInstance> TargetAnimClass = bEnable
		? (UnitData->UltimateAnimBlueprintClass ? UnitData->UltimateAnimBlueprintClass : UnitData->AnimBlueprintClass)
		: UnitData->AnimBlueprintClass;
	

	//按顺序切换模型与动画蓝图，更新状态并通知蓝图特效
	if (TargetMesh != nullptr)
		CharacterMesh->SetSkeletalMesh(TargetMesh);
	if (TargetAnimClass != nullptr)
		CharacterMesh->SetAnimInstanceClass(TargetAnimClass);
	bIsInUltimateForm = bEnable;

	UE_LOG(LogTemp, Display, TEXT("[BattleUnit] %s 切换终结技形态 -> %s"),
		*GetUnitName().ToString(),
		bIsInUltimateForm ? TEXT("二阶段变身") : TEXT("一阶段常态"));
	BP_OnUltimateFormChanged(bIsInUltimateForm);
}

void ABattleUnit::HandleActionMontageEnded(UAnimMontage* Montage, bool bInterrupted, uint64 ExpectedSeq)
{
	if (ExpectedSeq != ActiveActionMontageSeq || Montage != ActiveActionMontage)
		return;
	ActiveActionMontage = nullptr;
	ActiveActionMontageSeq = 0;
	OnActionMontageEnded.Broadcast(this);
}

void ABattleUnit::FaceTargetUnit(const AActor* TargetActor)
{
	if (!IsValid(TargetActor) || TargetActor == this)
		return;

	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(FacingRestoreTimerHandle);

	const FVector Dir = (TargetActor->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (Dir.IsNearlyZero())
		return;

	SetActorRotation(FRotator(0.0f, Dir.Rotation().Yaw, 0.0f));
}

void ABattleUnit::TeleportInFrontOfTarget(const FVector& TargetLocation, float StandDistance)
{
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(FacingRestoreTimerHandle);

	// 沿着“目标 -> 自身原站位”水平方向退开 StandDistance，站在目标正前方不穿模、且保持自身原本贴地高度 Z
	FVector ApproachDir = (DefaultBattleLocation - TargetLocation).GetSafeNormal2D();
	if (ApproachDir.IsNearlyZero()) {
		ApproachDir = -GetActorForwardVector().GetSafeNormal2D();
	}
	if (ApproachDir.IsNearlyZero()) {
		ApproachDir = FVector::ForwardVector;
	}

	const float SafeDist = FMath::Clamp(StandDistance, 95.0f, 380.0f);
	const FVector AttackLoc(
		TargetLocation.X + ApproachDir.X * SafeDist,
		TargetLocation.Y + ApproachDir.Y * SafeDist,
		DefaultBattleLocation.Z
	);
	const FVector FaceDir = (TargetLocation - AttackLoc).GetSafeNormal2D();
	const FRotator AttackRot = FaceDir.IsNearlyZero()
		? DefaultBattleRotation
		: FRotator(0.0f, FaceDir.Rotation().Yaw, 0.0f);

	SetActorLocationAndRotation(AttackLoc, AttackRot, false, nullptr, ETeleportType::TeleportPhysics);
	bIsAtMeleeAttackPosition = true;
}

void ABattleUnit::RestoreDefaultBattleTransform()
{
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(FacingRestoreTimerHandle);

	if (bIsAtMeleeAttackPosition) {
		SetActorLocationAndRotation(
			DefaultBattleLocation,
			FRotator(0.0f, DefaultBattleRotation.Yaw, 0.0f),
			false,
			nullptr,
			ETeleportType::TeleportPhysics
		);
		bIsAtMeleeAttackPosition = false;
	}
	else {
		SetActorRotation(FRotator(0.0f, DefaultBattleRotation.Yaw, 0.0f));
	}
}

void ABattleUnit::RestoreDefaultFacing()
{
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(FacingRestoreTimerHandle);
	SetActorRotation(FRotator(0.0f, DefaultBattleRotation.Yaw, 0.0f));
}

void ABattleUnit::ScheduleRestoreDefaultFacing(float DelaySeconds)
{
	if (DelaySeconds <= 0.0f) {
		RestoreDefaultFacing();
		return;
	}
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(FacingRestoreTimerHandle);
		World->GetTimerManager().SetTimer(
			FacingRestoreTimerHandle,
			this,
			&ABattleUnit::RestoreDefaultFacing,
			DelaySeconds,
			false
		);
	}
}

void ABattleUnit::NotifySkillHitImpact(const UAnimSequenceBase* SourceAnimation)
{
	if (!bIsAlive || ActiveActionMontage == nullptr)
		return;

	// 确认当前活跃技能蒙太奇仍在播放（防止旧动作混出/结束后的残留通知串台，P1-02）
	UAnimInstance* AnimInst = (CharacterMesh != nullptr) ? CharacterMesh->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInst) || !AnimInst->Montage_IsPlaying(ActiveActionMontage))
		return;

	// 校验通知来源：必须匹配当前活跃 Montage 本身，或是其 SlotAnimTracks 中引用的底层 AnimSequence（P1-02）
	if (SourceAnimation != nullptr && SourceAnimation != ActiveActionMontage)
	{
		if (Cast<UAnimMontage>(SourceAnimation) != nullptr)
		{
			return;
		}

		bool bBelongsToActiveMontage = false;
		for (const FSlotAnimationTrack& SlotTrack : ActiveActionMontage->SlotAnimTracks)
		{
			for (const FAnimSegment& Segment : SlotTrack.AnimTrack.AnimSegments)
			{
				if (Segment.GetAnimReference() == SourceAnimation)
				{
					bBelongsToActiveMontage = true;
					break;
				}
			}
			if (bBelongsToActiveMontage)
				break;
		}

		if (!bBelongsToActiveMontage)
		{
			return;
		}
	}

	OnSkillHitImpact.Broadcast(this);
}

void ABattleUnit::RefreshOverheadHealthWidget()
{
	if (OverheadHPWidgetComp == nullptr)
		return;

	// 仅存活且未被镜头隐藏的敌方单位显示头顶悬浮血条（我方血条已在底部状态卡清晰呈现）
	const bool bShow = (Team == EBattleTeam::Enemy) && bIsAlive && !IsHidden();
	OverheadHPWidgetComp->SetVisibility(bShow);
	if (!bShow)
		return;

	// 按模型实际包围盒高度自动定位到头顶正上方，兼容小兵与高大精英怪
	float HeadZ = 215.0f;
	if (CharacterMesh != nullptr && CharacterMesh->GetSkeletalMeshAsset() != nullptr) {
		const FBoxSphereBounds LocalBounds = CharacterMesh->CalcLocalBounds();
		const float MeshTopZ = CharacterMesh->GetRelativeLocation().Z
			+ (LocalBounds.Origin.Z + LocalBounds.BoxExtent.Z) * CharacterMesh->GetRelativeScale3D().Z;
		HeadZ = FMath::Clamp(MeshTopZ + 22.0f, 130.0f, 360.0f);
	}
	OverheadHPWidgetComp->SetRelativeLocation(FVector(0.0f, 0.0f, HeadZ));

	if (OverheadHPWidgetComp->GetUserWidgetObject() == nullptr)
		OverheadHPWidgetComp->InitWidget();

	if (UBattleUnitOverheadWidget* OverheadWidget = Cast<UBattleUnitOverheadWidget>(OverheadHPWidgetComp->GetUserWidgetObject())) {
		OverheadWidget->UpdateHealthBar(CurrentHP, MaxHP, ActiveBuffs.Num());
	}
}

void ABattleUnit::SetTargetReticleMode(int32 Mode, bool bIsAllyTarget)
{
	if (TargetReticleWidgetComp == nullptr)
		return;

	const int32 FinalMode = (bIsAlive && !IsHidden()) ? FMath::Clamp(Mode, 0, 2) : 0;
	TargetReticleWidgetComp->SetVisibility(FinalMode > 0);

	// 同步切换骨骼网格体的 Fresnel 轮廓发光描边（友方冰蓝描边 / 敌方炽红描边 / 未选中清除）
	if (CharacterMesh != nullptr) {
		if (FinalMode > 0) {
			if (bIsAllyTarget) {
				if (CachedAllyOutlineMaterial == nullptr) {
					CachedAllyOutlineMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_BattleOutline_Ally.M_BattleOutline_Ally"));
				}
				CharacterMesh->SetOverlayMaterial(CachedAllyOutlineMaterial);
			}
			else {
				if (CachedEnemyOutlineMaterial == nullptr) {
					CachedEnemyOutlineMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_BattleOutline_Enemy.M_BattleOutline_Enemy"));
				}
				CharacterMesh->SetOverlayMaterial(CachedEnemyOutlineMaterial);
			}
		}
		else {
			CharacterMesh->SetOverlayMaterial(nullptr);
		}
	}

	if (FinalMode <= 0)
		return;

	// 自动定位到角色胸口中上部（约模型总高的 56% 处）
	float ChestZ = 110.0f;
	if (CharacterMesh != nullptr && CharacterMesh->GetSkeletalMeshAsset() != nullptr) {
		const FBoxSphereBounds LocalBounds = CharacterMesh->CalcLocalBounds();
		const float MeshTopZ = CharacterMesh->GetRelativeLocation().Z
			+ (LocalBounds.Origin.Z + LocalBounds.BoxExtent.Z) * CharacterMesh->GetRelativeScale3D().Z;
		ChestZ = FMath::Clamp(MeshTopZ * 0.56f, 65.0f, 220.0f);
	}
	TargetReticleWidgetComp->SetRelativeLocation(FVector(0.0f, 0.0f, ChestZ));

	if (TargetReticleWidgetComp->GetUserWidgetObject() == nullptr)
		TargetReticleWidgetComp->InitWidget();

	if (UBattleTargetReticleWidget* ReticleWidget = Cast<UBattleTargetReticleWidget>(TargetReticleWidgetComp->GetUserWidgetObject())) {
		ReticleWidget->SetReticleMode(FinalMode, bIsAllyTarget);
	}
}

void ABattleUnit::SpawnFloatingCombatNumber(float Amount, bool bIsHeal)
{
	if (Amount <= 0.0f)
		return;

	UWorld* World = GetWorld();
	if (!IsValid(World) || SceneRoot == nullptr)
		return;

	UWidgetComponent* FloatComp = NewObject<UWidgetComponent>(this);
	if (!IsValid(FloatComp))
		return;

	float SpawnZ = 145.0f;
	if (CharacterMesh != nullptr && CharacterMesh->GetSkeletalMeshAsset() != nullptr) {
		const FBoxSphereBounds LocalBounds = CharacterMesh->CalcLocalBounds();
		const float MeshTopZ = CharacterMesh->GetRelativeLocation().Z
			+ (LocalBounds.Origin.Z + LocalBounds.BoxExtent.Z) * CharacterMesh->GetRelativeScale3D().Z;
		SpawnZ = FMath::Clamp(MeshTopZ * 0.72f, 95.0f, 270.0f);
	}

	FloatComp->SetupAttachment(SceneRoot);
	FloatComp->SetWidgetSpace(EWidgetSpace::Screen);
	FloatComp->SetDrawSize(FVector2D(260.0f, 96.0f));
	FloatComp->SetPivot(FVector2D(0.5f, 0.5f));
	FloatComp->SetRelativeLocation(FVector(FMath::FRandRange(-20.0f, 20.0f), FMath::FRandRange(-20.0f, 20.0f), SpawnZ));
	FloatComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FloatComp->SetWidgetClass(UBattleFloatingTextWidget::StaticClass());
	FloatComp->RegisterComponent();
	FloatComp->InitWidget();

	const bool bIsHeavy = !bIsHeal && (Amount >= MaxHP * 0.25f || Amount >= 35.0f);
	if (UBattleFloatingTextWidget* FloatWidget = Cast<UBattleFloatingTextWidget>(FloatComp->GetUserWidgetObject())) {
		FloatWidget->SetupFloatingNumber(Amount, bIsHeal, bIsHeavy);
	}

	// 1.05 秒后自动销毁临时飘字组件，防止残留
	TWeakObjectPtr<UWidgetComponent> WeakFloat(FloatComp);
	FTimerHandle CleanupHandle;
	World->GetTimerManager().SetTimer(
		CleanupHandle,
		[WeakFloat]() {
			if (UWidgetComponent* Comp = WeakFloat.Get()) {
				Comp->DestroyComponent();
			}
		},
		1.08f,
		false
	);
}

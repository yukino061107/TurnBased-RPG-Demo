#include "Explore/ExploreEnemy.h"
#include "Explore/ExploreCharacter.h"
#include "Explore/GameplayGameInstance.h"
#include "Data/BattleUnitDataAsset.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/PrimitiveComponent.h"
#include "UI/ExploreEnemyAlertWidget.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Engine/HitResult.h"
#include "TimerManager.h"

AExploreEnemy::AExploreEnemy()
{
	//开启 Tick 能力但默认休眠(仅在 Alerting / Chasing 状态动态打开)
    PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	//创建根碰撞胶囊体 CollisionCapsule 并设为 RootComponent
	CollisionCapsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("CollisionCapsule"));
	RootComponent = CollisionCapsule;
	CollisionCapsule->InitCapsuleSize(42.0f, 96.0f);
	CollisionCapsule->SetCollisionObjectType(ECC_Pawn);
	CollisionCapsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionCapsule->SetCollisionResponseToAllChannels(ECR_Block);
	CollisionCapsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	//创建外观骨骼网格体 EnemyMesh 并 SetupAttachment(CollisionCapsule)
	EnemyMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("EnemyMesh"));
	EnemyMesh->SetupAttachment(CollisionCapsule);
	EnemyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EnemyMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -96.0f));
	EnemyMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));

	//创建警戒感知球体 AlertSphere 并 SetupAttachment(CollisionCapsule)：
	AlertSphere = CreateDefaultSubobject<USphereComponent>(TEXT("AlertSphere"));
	AlertSphere->SetupAttachment(CollisionCapsule);
	AlertSphere->InitSphereRadius(AlertRadius);
	AlertSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	AlertSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	AlertSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);

	//创建头顶警戒 UI 挂点组件（屏幕空间，始终朝向镜头）
	AlertWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("AlertWidgetComp"));
	AlertWidgetComp->SetupAttachment(CollisionCapsule);
	AlertWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
	AlertWidgetComp->SetRelativeLocation(AlertWidgetOffset);
	AlertWidgetComp->SetDrawSize(AlertWidgetDrawSize);
	AlertWidgetComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AExploreEnemy::BeginPlay()
{
	Super::BeginPlay();

	//记录初始位置与朝向
	InitialLocation = GetActorLocation();
	InitialRotation = GetActorRotation();
	bReturningHome = false;
	
	//绑定警戒球进出重叠事件
	if (AlertSphere != nullptr) {
		AlertSphere->SetSphereRadius(AlertRadius);
		AlertSphere->OnComponentBeginOverlap.AddUniqueDynamic(this, &AExploreEnemy::HandleAlertSphereBeginOverlap);
		AlertSphere->OnComponentEndOverlap.AddUniqueDynamic(this, &AExploreEnemy::HandleAlertSphereEndOverlap);
	}

	//补齐默认模型
	if (EnemyMesh != nullptr && EnemyMesh->GetSkeletalMeshAsset() == nullptr) {
		TArray<UBattleUnitDataAsset*> EnemyParty = GetEncounterEnemyParty();
		if (!EnemyParty.IsEmpty())
			for (auto& Data : EnemyParty) {
				if (IsValid(Data) && Data->SkeletalMesh != nullptr) {
					EnemyMesh->SetSkeletalMesh(Data->SkeletalMesh);
					break;
				}
			}
	}

	AutoResolveExploreMoveAnimations();

	// 暮光双刀精英怪（Minion_Lane_Melee_Core_Dusk / DA_Unit_Enemy_Elite_Dusk）默认原始体型接近普通小兵：
	// 精确识别并同步放大模型至 1.55x、加宽胶囊半径并适当拉大主动攻击距离，保持视觉与碰撞一致（P2-02）
	if (EnemyMesh != nullptr && EnemyMesh->GetSkeletalMeshAsset() != nullptr && IsEliteEnemy()) {
		const FString MeshName = EnemyMesh->GetSkeletalMeshAsset()->GetName();
		bool bIsDuskMeleeElite = MeshName.Contains(TEXT("Melee_Core_Dusk"), ESearchCase::IgnoreCase);
		if (!bIsDuskMeleeElite) {
			for (const TObjectPtr<UBattleUnitDataAsset>& PartyData : EncounterEnemyParty) {
				if (IsValid(PartyData) && PartyData->GetName().Contains(TEXT("Elite_Dusk"), ESearchCase::IgnoreCase)) {
					bIsDuskMeleeElite = true;
					break;
				}
			}
		}
		if (bIsDuskMeleeElite) {
			const FVector CurWorldScale = EnemyMesh->GetComponentScale();
			if (CurWorldScale.Z < 1.35f) {
				const float BoostRatio = 1.55f / FMath::Max(0.1f, CurWorldScale.Z);
				EnemyMesh->SetRelativeScale3D(EnemyMesh->GetRelativeScale3D() * BoostRatio);
				if (CollisionCapsule != nullptr) {
					CollisionCapsule->SetCapsuleRadius(FMath::Max(CollisionCapsule->GetUnscaledCapsuleRadius(), 60.0f), true);
				}
				AttackTriggerRange = FMath::Max(AttackTriggerRange, 138.0f);
				AlertWidgetOffset.Z += 65.0f;
			}
		}
	}

	if (AlertWidgetComp != nullptr) {
		AlertWidgetComp->SetRelativeLocation(AlertWidgetOffset);
		AlertWidgetComp->SetDrawSize(AlertWidgetDrawSize);
		TSubclassOf<UExploreEnemyAlertWidget> ClassToUse = AlertWidgetClass != nullptr
			? AlertWidgetClass
			: TSubclassOf<UExploreEnemyAlertWidget>(UExploreEnemyAlertWidget::StaticClass());
		AlertWidgetComp->SetWidgetClass(ClassToUse);
		AlertWidgetComp->InitWidget();
		RefreshAlertWidget();
	}

	// 若开局玩家已站在警戒球内，主动触发一次警戒检测
	if (bEnableAlertAndChase && AlertSphere != nullptr && CanTriggerEncounter()) {
		TArray<AActor*> OverlappingActors;
		AlertSphere->GetOverlappingActors(OverlappingActors, AExploreCharacter::StaticClass());
		for (AActor* OverlappedActor : OverlappingActors) {
			AExploreCharacter* PlayerChar = Cast<AExploreCharacter>(OverlappedActor);
			if (IsValid(PlayerChar) && PlayerChar->IsExploreInputAllowed() && !PlayerChar->IsStealthedFromEnemies()) {
				AlertTarget = PlayerChar;
				SetAlertState(EExploreEnemyAlertState::Alerting);
				break;
			}
		}
	}
}

void AExploreEnemy::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// TODO 3: 调用 SetAlertState(EExploreEnemyAlertState::Idle);
	//解绑警戒球事件
	if (AlertSphere != nullptr) {
		AlertSphere->OnComponentBeginOverlap.RemoveDynamic(this, &AExploreEnemy::HandleAlertSphereBeginOverlap);
		AlertSphere->OnComponentEndOverlap.RemoveDynamic(this, &AExploreEnemy::HandleAlertSphereEndOverlap);
		AlertSphere = nullptr;
	}

	//清理冷却定时器
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(EncounterCooldownTimerHandle);
	
	SetAlertState(EExploreEnemyAlertState::Idle);

	Super::EndPlay(EndPlayReason);
}


void AExploreEnemy::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bEnableAlertAndChase || !CanTriggerEncounter()) {
		bReturningHome = false;
		SetAlertState(EExploreEnemyAlertState::Idle);
		return;
	}
	// 玩家普攻已命中该怪、正处于短暂受击停顿待切战窗口：暂停追击位移并禁止怪物反抢先手（P1-01）
	if (bPendingPlayerAmbush) {
		return;
	}
	if (AlertState == EExploreEnemyAlertState::Chasing && (!IsValid(AlertTarget) || !AlertTarget->IsExploreInputAllowed() || AlertTarget->IsStealthedFromEnemies())) {
		bReturningHome = (FVector::Dist2D(GetActorLocation(), InitialLocation) > 20.0f);
		SetAlertState(EExploreEnemyAlertState::Idle);
		if (bReturningHome)
			SetActorTickEnabled(true);
		UpdateLocomotionAnimation();
		return;
	}
	if (AlertState == EExploreEnemyAlertState::Alerting && IsValid(AlertTarget) && (!AlertTarget->IsExploreInputAllowed() || AlertTarget->IsStealthedFromEnemies())) {
		AlertTarget = nullptr;
	}

	// 脱战后平滑返回原出生点（回程中若玩家再次靠近触发警戒会被自动打断）
	if (AlertState == EExploreEnemyAlertState::Idle && bReturningHome) {
		const FVector MyLoc = GetActorLocation();
		const float DistHome2D = FVector::Dist2D(MyLoc, InitialLocation);
		if (DistHome2D <= 18.0f) {
			SetActorLocation(FVector(InitialLocation.X, InitialLocation.Y, MyLoc.Z), false);
			SetActorRotation(InitialRotation);
			bReturningHome = false;
			SetActorTickEnabled(false);
			UpdateLocomotionAnimation();
		}
		else {
			FaceTargetHorizontally(InitialLocation, DeltaTime);
			const FVector HomeDir = (InitialLocation - MyLoc).GetSafeNormal2D();
			const float Step = FMath::Min(DistHome2D, ChaseSpeed * 1.15f * DeltaTime);
			AddActorWorldOffset(HomeDir * Step, false);
		}
		return;
	}

	//警戒机制
	if (AlertState == EExploreEnemyAlertState::Alerting) {           //警戒蓄力与离开消退
		if (IsValid(AlertTarget)) {             //玩家仍在警戒圈内
			const FVector TargetLoc = AlertTarget->GetActorLocation(); 
			FaceTargetHorizontally(TargetLoc, DeltaTime);
			CurrentAlertTime += DeltaTime;
			if (CurrentAlertTime >= AlertDuration) {
				UE_LOG(LogTemp, Warning, TEXT("[ExploreEnemy] 【%s】警戒值已满(%.1fs)，开始主动追击玩家！"),
					*GetEnemyDisplayName().ToString(), AlertDuration);
				SetAlertState(EExploreEnemyAlertState::Chasing);
			}
			else {
				RefreshAlertWidget();
			}
		}
		else {
			AlertTarget = nullptr;         //玩家已离开警戒圈
			CurrentAlertTime = FMath::Max(0.0f, CurrentAlertTime - AlertDecayRate * DeltaTime);
			if (CurrentAlertTime <= 0.0f) {
				UE_LOG(LogTemp, Warning, TEXT("[ExploreEnemy] 【%s】警戒值已完全消退，恢复待机。"),
					*GetEnemyDisplayName().ToString());
				SetAlertState(EExploreEnemyAlertState::Idle);
			}
			else {
				RefreshAlertWidget();
			}
		}
	}
	else if (AlertState == EExploreEnemyAlertState::Chasing) {   //
		const FVector MyLoc = GetActorLocation();
		const FVector TargetLoc = AlertTarget->GetActorLocation();
		const float Dist2D = FVector::Dist2D(MyLoc, TargetLoc);
		const float DistFromHome2D = FVector::Dist2D(MyLoc, InitialLocation);

		if (Dist2D > MaxChaseDistance || DistFromHome2D > MaxChaseDistance) { //双重脱战判定：脱战并走回原出生点
			bReturningHome = (DistFromHome2D > 20.0f);
			SetAlertState(EExploreEnemyAlertState::Idle);
			if (bReturningHome)
				SetActorTickEnabled(true);
			UpdateLocomotionAnimation();
			return;
		}
		FaceTargetHorizontally(TargetLoc, DeltaTime); //平滑转向面向玩家
		if (Dist2D <= AttackTriggerRange) {
			BP_OnEnemyExploreAttack();
			TriggerEncounterInternal(AlertTarget,false);
			return;
		}
		else {
			const FVector MoveDir = (TargetLoc - MyLoc).GetSafeNormal2D();
			FHitResult MoveHit;
			AddActorWorldOffset(MoveDir * ChaseSpeed * DeltaTime, true, &MoveHit);
			// 若因贴地胶囊摩擦被地面微小法线卡住（非垂直墙壁），则回退为纯水平滑动避免原地卡死不追击
			if (MoveHit.bBlockingHit && MoveHit.ImpactNormal.Z > 0.5f) {
				AddActorWorldOffset(MoveDir * ChaseSpeed * DeltaTime * (1.0f - MoveHit.Time), false);
			}
		}
	}
}


bool AExploreEnemy::CanTriggerEncounter() const
{
	if (bTriggerEncounterOnHit && !bIsDefeated && !bEncounterTriggered)
		return true;
	return false;
}

bool AExploreEnemy::ReceiveExploreHit(AExploreCharacter* Attacker)
{
	return TriggerEncounterInternal(Attacker,true);
}

bool AExploreEnemy::TriggerEncounterInternal(AExploreCharacter* PlayerCharacter, bool bIsPlayerAmbush)
{
	if (!CanTriggerEncounter())
		return false;

	// 若已被玩家普攻先手命中正在等切入战斗，拒绝怪物追击反抢先手（P1-01）
	if (!bIsPlayerAmbush && bPendingPlayerAmbush)
		return false;

	bPendingPlayerAmbush = false;

	//上锁并停止警戒追击
	bEncounterTriggered = true;
	SetAlertState(EExploreEnemyAlertState::Idle);

	//收集阵容并写入 GameInstance
	TArray<UBattleUnitDataAsset*> ValidParty = GetEncounterEnemyParty();
	UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance());
	if (IsValid(GI))
		GI->SetPendingEnemyParty(ValidParty);

	TArray<FString> PartyNames;
	for (auto& EnemyData : ValidParty) {
		if (IsValid(EnemyData))
			PartyNames.Add(EnemyData->UnitName.ToString());
	}
	const FString PartySummary = PartyNames.IsEmpty()
		? TEXT("空阵容(请在蓝图配置 EncounterEnemyParty)")
		: FString::Join(PartyNames, TEXT(", "));

	const TCHAR* ModeStr = bIsPlayerAmbush ? TEXT("我方先手偷袭") : TEXT("怪物警戒追击后主动攻击");
	UE_LOG(LogTemp, Display, TEXT("[ExploreEnemy] [%s] 触发遇敌【%s】 | 玩家: %s | 待进战阵容(%d): %s"),
		ModeStr, *GetEnemyDisplayName().ToString(), *GetNameSafe(PlayerCharacter),
		ValidParty.Num(), *PartySummary);
	
	if(bIsPlayerAmbush)
		BP_OnExploreHit(PlayerCharacter);

	// 若当前关卡未绑定任何遇敌接收者（例如纯探索测试场景），回滚开场秘技伤害与待战阵容，避免污染后续正常战斗（P1-03）
	if (!OnEncounterTriggered.IsBound()) {
		if (IsValid(GI)) {
			GI->ClearPendingOpeningEnemyDamage();
			GI->ClearPendingEnemyParty();
		}
		if (bAutoResetTriggerAfterCooldown && !bIsDefeated) {
			if (UWorld* World = GetWorld()) {
				World->GetTimerManager().ClearTimer(EncounterCooldownTimerHandle);
				World->GetTimerManager().SetTimer(
					EncounterCooldownTimerHandle,
					this,
					&AExploreEnemy::ResetEncounterTrigger,
					EncounterCooldown,
					false
				);
			}
		}
		return false;
	}

	OnEncounterTriggered.Broadcast(this, PlayerCharacter, bIsPlayerAmbush);
	return true;
}

float AExploreEnemy::GetAlertProgress() const
{
	if (AlertState == EExploreEnemyAlertState::Chasing)
		return 1.0f;
	else if (AlertState == EExploreEnemyAlertState::Alerting && AlertDuration > 0)
		return FMath::Clamp(CurrentAlertTime / AlertDuration, 0.0f, 1.0f);
	else
		return 0.0f;
}

void AExploreEnemy::SetAlertState(EExploreEnemyAlertState NewState)
{
	if (AlertState == NewState)
		return;
	const EExploreEnemyAlertState OldState = AlertState;
	AlertState = NewState;

	switch (AlertState)
	{
	case EExploreEnemyAlertState::Idle:
	{
		CurrentAlertTime = 0.0f; 
		AlertTarget = nullptr; 
		SetActorTickEnabled(false);
		break;
	}
	case EExploreEnemyAlertState::Chasing:
	case EExploreEnemyAlertState::Alerting:
		bReturningHome = false;
		SetActorTickEnabled(true);
		break;
	}
	BP_OnAlertStateChanged(OldState, NewState);
	RefreshAlertWidget();
	UpdateLocomotionAnimation();
}

void AExploreEnemy::AutoResolveExploreMoveAnimations()
{
	if (EnemyMesh == nullptr || EnemyMesh->GetSkeletalMeshAsset() == nullptr)
		return;

	const FString MeshName = EnemyMesh->GetSkeletalMeshAsset()->GetName();
	if (MeshName.Contains(TEXT("Super"), ESearchCase::IgnoreCase)) {
		if (ChaseMoveAnim == nullptr)
			ChaseMoveAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ParagonMinions/Characters/Minions/Down_Minions/Animations/Super/Combat_Jog_Aggro_Minion.Combat_Jog_Aggro_Minion"));
		if (ReturnMoveAnim == nullptr)
			ReturnMoveAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ParagonMinions/Characters/Minions/Down_Minions/Animations/Super/NonCombat_Jog_Fwd.NonCombat_Jog_Fwd"));
		if (ExploreHitAnim == nullptr)
			ExploreHitAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ParagonMinions/Characters/Minions/Down_Minions/Animations/Super/Hit_React_Front.Hit_React_Front"));
	}
	else if (MeshName.Contains(TEXT("Melee"), ESearchCase::IgnoreCase)) {
		if (ChaseMoveAnim == nullptr)
			ChaseMoveAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ParagonMinions/Characters/Minions/Down_Minions/Animations/Melee/Combat_JogFwd_AggroMinion.Combat_JogFwd_AggroMinion"));
		if (ReturnMoveAnim == nullptr)
			ReturnMoveAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ParagonMinions/Characters/Minions/Down_Minions/Animations/Melee/NonCombat_JogFwd.NonCombat_JogFwd"));
		if (ExploreHitAnim == nullptr)
			ExploreHitAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ParagonMinions/Characters/Minions/Down_Minions/Animations/Melee/HitReact_Front.HitReact_Front"));
	}
	else if (MeshName.Contains(TEXT("Prime_Helix"), ESearchCase::IgnoreCase)) {
		if (ExploreHitAnim == nullptr)
			ExploreHitAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ParagonMinions/Characters/Minions/Prime_Helix/Animations/Hitreact_Fwd.Hitreact_Fwd"));
	}
}

void AExploreEnemy::UpdateLocomotionAnimation()
{
	if (EnemyMesh == nullptr)
		return;
	UAnimInstance* AnimInst = EnemyMesh->GetAnimInstance();
	if (!IsValid(AnimInst))
		return;

	UAnimSequence* DesiredAnim = nullptr;
	float PlayRate = 1.0f;
	if (!bIsDefeated && !bEncounterTriggered) {
		if (AlertState == EExploreEnemyAlertState::Chasing) {
			DesiredAnim = (ChaseMoveAnim != nullptr) ? ChaseMoveAnim.Get() : ReturnMoveAnim.Get();
			PlayRate = 1.15f;
		}
		else if (AlertState == EExploreEnemyAlertState::Idle && bReturningHome) {
			DesiredAnim = (ReturnMoveAnim != nullptr) ? ReturnMoveAnim.Get() : ChaseMoveAnim.Get();
			PlayRate = 1.0f;
		}
	}

	if (DesiredAnim == nullptr) {
		if (ActiveLocomotionMontage != nullptr && AnimInst->Montage_IsPlaying(ActiveLocomotionMontage)) {
			AnimInst->Montage_Stop(0.20f, ActiveLocomotionMontage);
		}
		ActiveLocomotionMontage = nullptr;
		ActiveLocomotionAnim = nullptr;
		return;
	}

	if (ActiveLocomotionAnim == DesiredAnim && ActiveLocomotionMontage != nullptr && AnimInst->Montage_IsPlaying(ActiveLocomotionMontage)) {
		return;
	}

	ActiveLocomotionAnim = DesiredAnim;
	ActiveLocomotionMontage = AnimInst->PlaySlotAnimationAsDynamicMontage(
		DesiredAnim,
		TEXT("DefaultSlot"),
		0.15f,
		0.15f,
		PlayRate,
		999
	);
}

void AExploreEnemy::PlayExploreHitReaction()
{
	if (EnemyMesh == nullptr)
		return;
	UAnimInstance* AnimInst = EnemyMesh->GetAnimInstance();
	if (!IsValid(AnimInst))
		return;

	if (ActiveLocomotionMontage != nullptr && AnimInst->Montage_IsPlaying(ActiveLocomotionMontage)) {
		AnimInst->Montage_Stop(0.08f, ActiveLocomotionMontage);
		ActiveLocomotionMontage = nullptr;
		ActiveLocomotionAnim = nullptr;
	}

	if (ExploreHitAnim != nullptr) {
		AnimInst->PlaySlotAnimationAsDynamicMontage(ExploreHitAnim, TEXT("DefaultSlot"), 0.05f, 0.15f, 1.0f, 1);
	}
}

void AExploreEnemy::RefreshAlertWidget()
{
	if (AlertWidgetComp == nullptr)
		return;

	if (bIsDefeated) {
		AlertWidgetComp->SetVisibility(false);
		return;
	}

	AlertWidgetComp->SetVisibility(true);
	if (UExploreEnemyAlertWidget* AlertWidget = Cast<UExploreEnemyAlertWidget>(AlertWidgetComp->GetUserWidgetObject())) {
		AlertWidget->RefreshAlertVisual(AlertState, GetAlertProgress());
	}
}

void AExploreEnemy::FaceTargetHorizontally(const FVector& TargetLocation, float DeltaTime)
{    
	const FVector Dir = (TargetLocation - GetActorLocation()).GetSafeNormal2D();  //由怪物指向玩家的纯属平方方向向量
	if (Dir.IsNearlyZero())
		return;

	const FRotator TargetRot = Dir.Rotation(); //旋转角度
	const FRotator NewRot = FMath::RInterpTo(GetActorRotation(), FRotator(0.0f, TargetRot.Yaw, 0.0f), DeltaTime, AlertRotationSpeed); 
	SetActorRotation(NewRot);
}

void AExploreEnemy::HandleAlertSphereBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!bEnableAlertAndChase || !CanTriggerEncounter())
		return;
	AExploreCharacter* PlayerChar = Cast<AExploreCharacter>(OtherActor);
	if (!IsValid(PlayerChar) || !PlayerChar->IsExploreInputAllowed() || PlayerChar->IsStealthedFromEnemies())
		return;

	if (AlertState == EExploreEnemyAlertState::Idle || 
		(AlertState == EExploreEnemyAlertState::Alerting && !IsValid(AlertTarget))) {
		AlertTarget = PlayerChar;
		SetAlertState(EExploreEnemyAlertState::Alerting);
		UE_LOG(LogTemp, Display, TEXT("[ExploreEnemy] 【%s】发现玩家，开始/继续警戒（当前 %.1f / %.1f 秒）！"),
			*GetEnemyDisplayName().ToString(), CurrentAlertTime, AlertDuration);
	}
}

void AExploreEnemy::HandleAlertSphereEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (OtherActor == AlertTarget && AlertState == EExploreEnemyAlertState::Alerting) {
		AlertTarget = nullptr;
		UE_LOG(LogTemp, Display, TEXT("[ExploreEnemy] 玩家离开警戒范围，【%s】警戒值开始消退。"), *GetEnemyDisplayName().ToString());

	}
}

TArray<UBattleUnitDataAsset*> AExploreEnemy::GetEncounterEnemyParty() const
{
	// TODO: 遍历 EncounterEnemyParty，过滤掉 !IsValid(EnemyData) 的空项，把有效裸指针（EnemyData.Get()）加入 Result 并返回
	TArray<UBattleUnitDataAsset*> Result;
	for (const auto& EnemyData : EncounterEnemyParty) {
		if (!IsValid(EnemyData))
			continue;
		Result.Add(EnemyData.Get());
	}
	return Result;
}

FText AExploreEnemy::GetEnemyDisplayName() const
{
	if (!EnemyDisplayName.IsEmpty())
		return EnemyDisplayName;
	TArray<UBattleUnitDataAsset*> Enemies = GetEncounterEnemyParty();
	if (!Enemies.IsEmpty()) {
		for (auto& E : Enemies) {
			if (IsValid(E) && !E->UnitName.IsEmpty())
				return E->UnitName;
		}
	}
	return FText::FromString(GetName());
}

bool AExploreEnemy::IsEliteEnemy() const
{
	if (bIsElite)
		return true;
	for (const TObjectPtr<UBattleUnitDataAsset>& Data : EncounterEnemyParty) {
		if (IsValid(Data) && Data->GetName().Contains(TEXT("Elite"), ESearchCase::IgnoreCase))
			return true;
	}
	return false;
}

bool AExploreEnemy::ExecuteByTechnique(AExploreCharacter* Executor)
{
	if (!CanTriggerEncounter())
		return false;

	UE_LOG(LogTemp, Display, TEXT("[ExploreEnemy] 【%s】被秘技直接箱庭斩杀（不进入战斗）！执行者: %s"),
		*GetEnemyDisplayName().ToString(), *GetNameSafe(Executor));

	BP_OnExecutedInExplore(Executor);
	MarkDefeated();
	return true;
}

void AExploreEnemy::MarkDefeated()
{
	bIsDefeated = true;
	bEncounterTriggered = true;
	bPendingPlayerAmbush = false;
	SetAlertState(EExploreEnemyAlertState::Idle);
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(EncounterCooldownTimerHandle);
	SetActorEnableCollision(false); //关闭碰撞
	SetActorHiddenInGame(true); //隐藏模型
}

void AExploreEnemy::ResetEncounterTrigger()
{
	if (bIsDefeated)
		return;
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(EncounterCooldownTimerHandle);
	bEncounterTriggered = false;
	bPendingPlayerAmbush = false;

	RefreshAlertFromOverlaps();
}

void AExploreEnemy::SetPendingPlayerAmbush(bool bPending)
{
	if (bIsDefeated)
	{
		bPendingPlayerAmbush = false;
		return;
	}
	bPendingPlayerAmbush = bPending;
	if (!bPending)
	{
		RefreshAlertFromOverlaps();
	}
}

void AExploreEnemy::RefreshAlertFromOverlaps()
{
	if (!bEnableAlertAndChase || !CanTriggerEncounter() || AlertSphere == nullptr)
		return;

	if (AlertState == EExploreEnemyAlertState::Chasing && IsValid(AlertTarget))
		return;

	TArray<AActor*> OverlappingActors;
	AlertSphere->GetOverlappingActors(OverlappingActors, AExploreCharacter::StaticClass());
	for (AActor* OverlappedActor : OverlappingActors) {
		AExploreCharacter* PlayerChar = Cast<AExploreCharacter>(OverlappedActor);
		if (IsValid(PlayerChar) && PlayerChar->IsExploreInputAllowed() && !PlayerChar->IsStealthedFromEnemies()) {
			if (AlertState == EExploreEnemyAlertState::Idle
				|| (AlertState == EExploreEnemyAlertState::Alerting && !IsValid(AlertTarget))) {
				AlertTarget = PlayerChar;
				SetAlertState(EExploreEnemyAlertState::Alerting);
			}
			break;
		}
	}
}
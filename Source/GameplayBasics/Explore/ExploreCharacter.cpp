#include "Explore/ExploreCharacter.h"
#include "Explore/ExploreEnemy.h"
#include "Explore/GameplayGameInstance.h"
#include "Data/BattleUnitDataAsset.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapResult.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "DrawDebugHelpers.h"
#include "TimerManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/WidgetComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Audio/GameplayAudioSubsystem.h"
#include "Materials/MaterialInterface.h"
#include "Engine/Texture2D.h"

namespace
{
	bool IsAcheronV3TechniqueClip(const UAnimationAsset* Clip)
	{
		if (!Clip)
			return false;
		static const FName Clips[] = {
			TEXT("A_Acheron_Technique_V3_InPlace_01"), TEXT("A_Acheron_Technique_V3_InPlace_02"),
			TEXT("A_Acheron_Technique_V3_InPlace_03"), TEXT("A_Acheron_Technique_V3_InPlace_04")
		};
		for (const FName Name : Clips)
			if (Clip->GetFName() == Name)
				return true;
		return false;
	}

	// The authored poses still hold the blade here. Chain before the sheath motion begins.
	float GetAcheronChainTime(const UAnimationAsset* Clip, bool bSheatheStart)
	{
		static const FName FourthClip(TEXT("A_Acheron_Technique_V3_InPlace_04"));
		const bool bFourthClip = Clip->GetFName() == FourthClip;
		const int32 Frame = bSheatheStart ? (bFourthClip ? 100 : 64) : (bFourthClip ? 93 : 57);
		return (Frame - 1) / 60.0f;
	}

	UAnimSingleNodeInstance* GetAcheronTechniquePresentation(USkeletalMeshComponent* Mesh)
	{
		UAnimSingleNodeInstance* Instance = Mesh ? Mesh->GetSingleNodeInstance() : nullptr;
		const UAnimationAsset* Clip = Instance ? Instance->GetCurrentAsset() : nullptr;
		static const FName Clips[] = {
			TEXT("A_Acheron_Technique_01"), TEXT("A_Acheron_Technique_02"),
			TEXT("A_Acheron_Technique_03"), TEXT("A_Acheron_Technique_04")
		};
		if (Clip && !Instance->IsLooping() && IsAcheronV3TechniqueClip(Clip))
			return Instance;
		if (Clip && !Instance->IsLooping())
			for (const FName Name : Clips)
				if (Clip->GetFName() == Name)
					return Instance;
		return nullptr;
	}

	// 轻量预热探索角色的当前画质贴图（短时常驻 25s + TSet 去重，兼顾首次切人 0 帧高清与小显存电脑流畅度，P1-01）
	void PrestreamSkeletalMeshTextures(USkeletalMesh* Mesh, ERHIFeatureLevel::Type FeatureLevel,
		TSet<UTexture2D*>& VisitedTextures, float ResidentSeconds = 25.0f)
	{
		if (!IsValid(Mesh))
			return;
		TArray<UTexture*> UsedTextures;
		for (const FSkeletalMaterial& MatSlot : Mesh->GetMaterials())
		{
			if (!IsValid(MatSlot.MaterialInterface))
				continue;
			UsedTextures.Reset();
			// 仅查询当前画质等级与 FeatureLevel，避免把未使用的质量档贴图全部拉入显存池
			MatSlot.MaterialInterface->GetUsedTextures(
				UsedTextures,
				EMaterialQualityLevel::High,
				false,
				FeatureLevel,
				false);
			for (UTexture* Tex : UsedTextures)
			{
				if (UTexture2D* Tex2D = Cast<UTexture2D>(Tex); IsValid(Tex2D) && !VisitedTextures.Contains(Tex2D))
				{
					VisitedTextures.Add(Tex2D);
					Tex2D->SetForceMipLevelsToBeResident(ResidentSeconds);
				}
			}
		}
	}
}
#include "UI/FireflyDiveZoneWidget.h"

AExploreCharacter::AExploreCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	//配置第三人称朝向规则
	bUseControllerRotationPitch = false;  //鼠标视角无法影响人物朝向
	bUseControllerRotationRoll = false;
	bUseControllerRotationYaw = false;
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement()) {
		MoveComp->bOrientRotationToMovement = true;  //角色自动朝向当前移动方向
		MoveComp->RotationRate = FRotator(0.0f, 540.0f, 0.0f);
		MoveComp->MaxWalkSpeed = RunSpeed; //默认奔跑态开始
	}

	//角色模型位置与朝向对齐
	if (GetMesh() != nullptr) {
		GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -88.0f));
		GetMesh()->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	}

	//创建弹簧臂 CameraBoom 并挂到 RootComponent（Y=0 居中对齐画面中心轴，滚轮推拉时画面中心不偏斜）
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 380.0f;
	CameraBoom->SocketOffset = FVector(0.0f, 0.0f, 52.0f);
	CameraBoom->bUsePawnControlRotation = true;  //允许鼠标控制弹簧臂旋转
	CameraBoom->bDoCollisionTest = true;  //防止镜头穿墙看不到角色

	//创建跟随摄像机 FollowCamera 并挂到 CameraBoom 末端
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom,USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;  //弹簧臂带动镜头转，摄像机本事不需要

	//创建流萤滞空秘技地面法阵贴图组件（平时隐藏，升空时展开贴地并随倒计时越来越亮）
	AerialDiveZoneWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("AerialDiveZoneWidgetComp"));
	AerialDiveZoneWidgetComp->SetupAttachment(RootComponent);
	AerialDiveZoneWidgetComp->SetWidgetSpace(EWidgetSpace::World);
	AerialDiveZoneWidgetComp->SetDrawSize(FVector2D(1024.0f, 1024.0f));
	AerialDiveZoneWidgetComp->SetPivot(FVector2D(0.5f, 0.5f));
	AerialDiveZoneWidgetComp->SetTwoSided(true);
	AerialDiveZoneWidgetComp->SetCastShadow(false);
	AerialDiveZoneWidgetComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AerialDiveZoneWidgetComp->SetBlendMode(EWidgetBlendMode::Transparent);
	AerialDiveZoneWidgetComp->SetWidgetClass(UFireflyDiveZoneWidget::StaticClass());
	AerialDiveZoneWidgetComp->SetVisibility(false);

	//创建流萤下落砸地天降金焰光柱组件（底部锚点贴地，竖直冲天面向玩家）
	AerialDiveBeamWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("AerialDiveBeamWidgetComp"));
	AerialDiveBeamWidgetComp->SetupAttachment(RootComponent);
	AerialDiveBeamWidgetComp->SetWidgetSpace(EWidgetSpace::World);
	AerialDiveBeamWidgetComp->SetDrawSize(FVector2D(460.0f, 1200.0f));
	AerialDiveBeamWidgetComp->SetPivot(FVector2D(0.5f, 1.0f));
	AerialDiveBeamWidgetComp->SetTwoSided(true);
	AerialDiveBeamWidgetComp->SetCastShadow(false);
	AerialDiveBeamWidgetComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AerialDiveBeamWidgetComp->SetBlendMode(EWidgetBlendMode::Transparent);
	AerialDiveBeamWidgetComp->SetWidgetClass(UFireflyDiveBeamWidget::StaticClass());
	AerialDiveBeamWidgetComp->SetVisibility(false);

	//创建星秘技专属临时同谐礼帽组件（平时隐藏，星按 E 发动秘技时自动附着到 Head 骨骼佩戴）
	StelleTechniqueHatComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StelleTechniqueHatComp"));
	StelleTechniqueHatComp->SetupAttachment(GetMesh());
	StelleTechniqueHatComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StelleTechniqueHatComp->SetCastShadow(false);
	StelleTechniqueHatComp->SetVisibility(false);
	StelleTechniqueHatComp->SetHiddenInGame(true);
}

void AExploreCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (GetMesh() != nullptr)
		DefaultMeshZ = GetMesh()->GetRelativeLocation().Z;
	if (CameraBoom != nullptr) {
		CameraBoom->SocketOffset = FVector(0.0f, 0.0f, 52.0f);
		SavedCameraArmLength = CameraBoom->TargetArmLength;
		TargetCameraArmLength = CameraBoom->TargetArmLength;
		SavedCameraSocketOffset = CameraBoom->SocketOffset;
	}

	//同步移动速度
	UpdateMovementSpeed();
	//绑定玩家控制器
	BindPlayerController(GetController());

	//初始化角色队伍并统一执行一次全队 4 人去重预热（P2-02 避免开局领队重复遍历）
	InitializeExploreMemberFromGameInstance();
	PrestreamExplorePartyTextures(25.0f);
}

void AExploreCharacter::PrestreamExplorePartyTextures(float ResidentSeconds)
{
	if (UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance())) {
		const ERHIFeatureLevel::Type FeatureLevel = GetWorld() ? GetWorld()->GetFeatureLevel() : ERHIFeatureLevel::SM5;
		TSet<UTexture2D*> VisitedTextures;
		for (UBattleUnitDataAsset* MemberData : GI->GetAllyParty()) {
			if (!IsValid(MemberData))
				continue;
			USkeletalMesh* ExploreMesh = (MemberData->ExploreSkeletalMesh != nullptr)
				? MemberData->ExploreSkeletalMesh.Get()
				: MemberData->SkeletalMesh.Get();
			PrestreamSkeletalMeshTextures(ExploreMesh, FeatureLevel, VisitedTextures, ResidentSeconds);
		}
	}
}

void AExploreCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{   
	CancelActiveTechniqueState();
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(AttackCooldownTimerHandle);
		World->GetTimerManager().ClearTimer(TechniqueCooldownTimerHandle);
		bIsAttackOnCooldown = false;
		bIsTechniqueOnCooldown = false;
	}

	UnbindPlayerController();

	Super::EndPlay(EndPlayReason);
}

void AExploreCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	BindPlayerController(NewController);
}

void AExploreCharacter::UnPossessed()
{
	UnbindPlayerController();
	Super::UnPossessed();
}

void AExploreCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);

	if (!IsValid(EnhancedInput)) {
		UE_LOG(LogTemp, Warning, TEXT("[ExploreCharacter] EnhancedInput非法!"));
		return;
	}
	if(IsValid(MoveAction)) {
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AExploreCharacter::HandleMove);
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Completed, this, &AExploreCharacter::HandleMoveCompleted);
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Canceled, this, &AExploreCharacter::HandleMoveCompleted);
	}
	if (IsValid(LookAction))
		EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &AExploreCharacter::HandleLook);
	if(IsValid(ToggleWalkRunAction))
		EnhancedInput->BindAction(ToggleWalkRunAction, ETriggerEvent::Started, this, &AExploreCharacter::HandleToggleWalkRun);
	if (IsValid(SprintAction)) {
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &AExploreCharacter::HandleSprintStarted);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &AExploreCharacter::HandleSprintCompleted);
		EnhancedInput->BindAction(SprintAction, ETriggerEvent::Canceled, this, &AExploreCharacter::HandleSprintCompleted);
	}
	if (IsValid(AttackAction))
		EnhancedInput->BindAction(AttackAction, ETriggerEvent::Started, this, &AExploreCharacter::HandleAttack);
	if (IsValid(TechniqueAction))
		EnhancedInput->BindAction(TechniqueAction, ETriggerEvent::Started, this, &AExploreCharacter::HandleTechnique);

	if (IsValid(SwitchMember1Action))
		EnhancedInput->BindAction(SwitchMember1Action, ETriggerEvent::Started, this, &AExploreCharacter::HandleSwitchMember1);
	if (IsValid(SwitchMember2Action))
		EnhancedInput->BindAction(SwitchMember2Action, ETriggerEvent::Started, this, &AExploreCharacter::HandleSwitchMember2);
	if (IsValid(SwitchMember3Action))
		EnhancedInput->BindAction(SwitchMember3Action, ETriggerEvent::Started, this, &AExploreCharacter::HandleSwitchMember3);
	if (IsValid(SwitchMember4Action))
		EnhancedInput->BindAction(SwitchMember4Action, ETriggerEvent::Started, this, &AExploreCharacter::HandleSwitchMember4);
}

void AExploreCharacter::ToggleWalkRun()
{
	if (!IsExploreInputAllowed())
		return;
	if (MoveState == EExploreMoveState::Walk)
		SetMoveState(EExploreMoveState::Run);
	else
		SetMoveState(EExploreMoveState::Walk);
}

void AExploreCharacter::SetSprinting(bool bEnable)
{
	if (bEnable) {
		const bool bIsMovingNow = GetVelocity().SizeSquared2D() > 100.0f;
		if (IsExploreInputAllowed() && MoveState == EExploreMoveState::Run && bIsMovingNow)
			SetMoveState(EExploreMoveState::Sprint);
	}
	else if (MoveState == EExploreMoveState::Sprint) {
		SetMoveState(EExploreMoveState::Run);
	}
}

void AExploreCharacter::SetMoveState(EExploreMoveState NewMoveState)
{
	if (MoveState == NewMoveState)
		return;
	MoveState = NewMoveState;
	UpdateMovementSpeed();
	UE_LOG(LogTemp, Display, TEXT("[ExploreCharacter] 移动档位切换: %s (MaxWalkSpeed=%.0f)"),
		*UEnum::GetValueAsString(MoveState),
		GetCharacterMovement() ? GetCharacterMovement()->MaxWalkSpeed : 0.0f);
	BP_OnMoveStateChanged(MoveState);
	OnMoveStateChanged.Broadcast(MoveState);
}

bool AExploreCharacter::SwitchExploreMember(int32 MemberIndex, bool bForceRefresh)
{
	//秘技突进/升空/下砸/增益演出或普攻待结算期间禁止切人，防止外观、状态与延迟进战错乱（P1-01）
	if (!bForceRefresh && (bIsInAerialTechnique || bIsDashingTechnique || bIsDivingDown || bIsPlayingBuffTechnique
		|| bPendingExploreAttackHit || PendingEncounterEnemy.IsValid()))
		return false;

	//读取全局小队档案
	UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance());
	if (!IsValid(GI)) {
		UE_LOG(LogTemp, Warning, TEXT("检查项目设置里的 GameInstanceClass 是否已配为 BP_GameplayGameInstance"));
		return false;
	}
	TArray<UBattleUnitDataAsset*> AllyParty = GI->GetAllyParty();
	if (!AllyParty.IsValidIndex(MemberIndex)) {
		UE_LOG(LogTemp, Warning, TEXT("小队人数不足"));
		return false;
	}

	//避免重复切换
	UBattleUnitDataAsset* TargetData = AllyParty[MemberIndex];
	if (!bForceRefresh && MemberIndex == CurrentMemberIndex && CurrentMemberData == TargetData)
		return false;

	//同步状态与回写 GameInstance
	CurrentMemberData = TargetData;
	CurrentMemberIndex = MemberIndex;
	GI->SetActiveExploreMemberIndex(CurrentMemberIndex);
	
	// A character swap must not carry over Stelle's technique-only prop.
	HideStelleTechniqueHat();

	//按需替换骨骼网格体(未配模型时保持原外观不置空)
	USkeletalMesh* MeshToUse = (TargetData != nullptr && TargetData->ExploreSkeletalMesh != nullptr)
		? TargetData->ExploreSkeletalMesh.Get()
		: (TargetData != nullptr ? TargetData->SkeletalMesh.Get() : nullptr);
	if (GetMesh() != nullptr && MeshToUse != nullptr) {
		// 仅在玩家手动切人（!bForceRefresh）时续期该角色贴图，避免开局初始化重复预热（P2-02）
		if (!bForceRefresh) {
			const ERHIFeatureLevel::Type FeatureLevel = GetWorld() ? GetWorld()->GetFeatureLevel() : ERHIFeatureLevel::SM5;
			TSet<UTexture2D*> VisitedTextures;
			PrestreamSkeletalMeshTextures(MeshToUse, FeatureLevel, VisitedTextures, 20.0f);
		}
		GetMesh()->SetSkeletalMesh(MeshToUse);
		if (TargetData->ExploreAnimBlueprintClass != nullptr) {
			GetMesh()->SetAnimInstanceClass(TargetData->ExploreAnimBlueprintClass);
		}
	}
	
	//=打印日志 ,通知蓝图表现与 UI 委托
	FString MemberName = TargetData ? TargetData->UnitName.ToString() : TEXT("Unknown");
	UE_LOG(LogTemp, Display, TEXT("[ExploreCharacter] 切换探索领队 -> [%d号位] %s"), CurrentMemberIndex + 1, *MemberName);
	BP_OnExploreMemberSwitched(CurrentMemberIndex, CurrentMemberData);
	OnExploreMemberChanged.Broadcast(CurrentMemberIndex, CurrentMemberData);
	if (!bForceRefresh) {
		if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
			Audio->PlaySFX(EGameplaySFX::UIClick, 0.85f, 1.12f);
	}
	return true;
}

bool AExploreCharacter::PerformExploreAttack()
{
	// 流萤升空隐身态时，点击鼠标左键直接确认释放萨姆下踢砸地
	if (bIsInAerialTechnique && !bIsDivingDown) {
		TriggerAerialDiveImpact();
		return true;
	}

	//模式与冷却入口防护（待结算普攻窗口内同样防重入，避免高攻速配置覆盖已命中定时器，P2-01）
	if (!IsExploreInputAllowed() || bIsAttackOnCooldown || bIsDashingTechnique || bIsDivingDown || bIsPlayingBuffTechnique
		|| bPendingExploreAttackHit || PendingEncounterEnemy.IsValid())
		return false;
	UWorld* World = GetWorld();
	if (!IsValid(World))
		return false;
	
	//立即进入冷却并开启定时器
	bIsAttackOnCooldown = true;
	bPendingExploreAttackHit = true;
	PendingEncounterEnemy.Reset();
	World->GetTimerManager().ClearTimer(AttackCooldownTimerHandle);
	World->GetTimerManager().ClearTimer(AttackHitFrameTimerHandle);
	World->GetTimerManager().ClearTimer(AttackEnterBattleTimerHandle);
	World->GetTimerManager().SetTimer(
		AttackCooldownTimerHandle,
		this,
		&AExploreCharacter::ResetAttackCooldown,
		AttackCooldown,
		false
	);

	OnExploreActionFeedback.Broadcast(TEXT("NormalAttack"));
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::ExploreAttack);

	//触发蓝图挥刀表现（先让角色播完挥刀前摇，到达接触命中帧后再扫范围与爆特效）
	BP_OnExploreAttack();

	World->GetTimerManager().SetTimer(
		AttackHitFrameTimerHandle,
		this,
		&AExploreCharacter::ResolveExploreAttackHitFrame,
		FMath::Max(0.05f, ExploreAttackHitDelay),
		false
	);
	return true;
}

void AExploreCharacter::NotifyExploreAttackHit()
{
	if (!bPendingExploreAttackHit)
		return;
	ResolveExploreAttackHitFrame();
}

void AExploreCharacter::ResolveExploreAttackHitFrame()
{
	if (!bPendingExploreAttackHit)
		return;
	bPendingExploreAttackHit = false;

	UWorld* World = GetWorld();
	if (!IsValid(World))
		return;
	World->GetTimerManager().ClearTimer(AttackHitFrameTimerHandle);

	if (!IsExploreInputAllowed())
		return;

	//计算身前扫描区域并执行球形/盒体 OverlapMultiByChannel
	const FVector Center = GetActorLocation() + GetActorForwardVector() * AttackForwardOffset;
	const FQuat Rotation = GetActorQuat();
	const FCollisionShape Shape = (AttackShape == EExploreAttackShape::Box)
		? FCollisionShape::MakeBox(AttackBoxHalfExtent)
		: FCollisionShape::MakeSphere(AttackSphereRadius);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ExploreAttackOverlap), false, this);
	TArray<FOverlapResult> OverlapResults;
	World->OverlapMultiByChannel(OverlapResults, Center, Rotation, ECC_Pawn, Shape, QueryParams);

	//去重并找出距离最近的可触发遇敌 AExploreEnemy
	TSet<AExploreEnemy*> VisitedEnemies;
	AExploreEnemy* NearestEnemy = nullptr;
	float NearestDistSq = TNumericLimits<float>::Max();
	for (auto& Result : OverlapResults) {
		AExploreEnemy* Enemy = Cast<AExploreEnemy>(Result.GetActor());
		if (!IsValid(Enemy) || Result.GetComponent() != Enemy->CollisionCapsule || VisitedEnemies.Contains(Enemy))
			continue;
		VisitedEnemies.Add(Enemy);
		if (!Enemy->CanTriggerEncounter())
			continue;
		const float DistSq = FVector::DistSquared(GetActorLocation(), Enemy->GetActorLocation());
		if (DistSq < NearestDistSq) {
			NearestDistSq = DistSq;
			NearestEnemy = Enemy;
		}
	}

	//可选绘制调试图形(命中画绿，空挥画红)
	if (bDrawDebugAttackShape) {
		const FColor DebugColor = IsValid(NearestEnemy) ? FColor::Green : FColor::Red;
		if (AttackShape == EExploreAttackShape::Box)
			DrawDebugBox(World, Center, AttackBoxHalfExtent, Rotation, DebugColor, false, DebugDrawDuration, 0, 2.0f);
		else
			DrawDebugSphere(World, Center, AttackSphereRadius, 16, DebugColor, false, DebugDrawDuration, 0, 2.0f);
	}

	//接触帧命中：先锁住目标防止追击反抢先手（P1-01），再爆出击中特效 + 怪物受击动作，短暂停顿后切入战斗
	if (IsValid(NearestEnemy)) {
		NearestEnemy->SetPendingPlayerAmbush(true);
		const FVector ImpactLoc = NearestEnemy->GetActorLocation() + FVector(0.0f, 0.0f, 20.0f);
		SpawnExploreHitImpactVFX(NearestEnemy, ImpactLoc);
		NearestEnemy->PlayExploreHitReaction();
		BP_OnExploreAttackHitImpact(NearestEnemy, ImpactLoc);

		PendingEncounterEnemy = NearestEnemy;
		World->GetTimerManager().SetTimer(
			AttackEnterBattleTimerHandle,
			this,
			&AExploreCharacter::CommitPendingExploreEncounter,
			FMath::Max(0.05f, ExploreHitToBattleDelay),
			false
		);
	}
	else {
		UE_LOG(LogTemp, Display, TEXT("[ExploreCharacter] 箱庭普攻挥空（未检测到可触发遇敌的敌人）"));
	}
}

void AExploreCharacter::CommitPendingExploreEncounter()
{
	AExploreEnemy* HitEnemy = PendingEncounterEnemy.Get();
	PendingEncounterEnemy.Reset();
	if (!IsValid(HitEnemy))
		return;
	if (!IsExploreInputAllowed()) {
		HitEnemy->SetPendingPlayerAmbush(false);
		return;
	}

	if (HitEnemy->ReceiveExploreHit(this)) {
		OnExploreEnemyHit.Broadcast(HitEnemy);
	}
	else {
		HitEnemy->SetPendingPlayerAmbush(false);
	}
}

void AExploreCharacter::SpawnExploreHitImpactVFX(AExploreEnemy* HitEnemy, const FVector& ImpactLocation)
{
	UWorld* World = GetWorld();
	if (!IsValid(World) || !IsValid(HitEnemy))
		return;

	UWidgetComponent* HitVfxComp = NewObject<UWidgetComponent>(HitEnemy);
	if (!IsValid(HitVfxComp))
		return;

	HitVfxComp->SetupAttachment(HitEnemy->GetRootComponent());
	HitVfxComp->SetWidgetSpace(EWidgetSpace::Screen);
	HitVfxComp->SetDrawSize(FVector2D(220.0f, 220.0f));
	HitVfxComp->SetPivot(FVector2D(0.5f, 0.5f));
	HitVfxComp->SetWorldLocation(ImpactLocation);
	HitVfxComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitVfxComp->SetWidgetClass(UExploreHitVFXWidget::StaticClass());
	HitVfxComp->RegisterComponent();
	HitVfxComp->InitWidget();

	TWeakObjectPtr<UWidgetComponent> WeakComp(HitVfxComp);
	FTimerHandle CleanupHandle;
	World->GetTimerManager().SetTimer(
		CleanupHandle,
		[WeakComp]() {
			if (UWidgetComponent* Comp = WeakComp.Get()) {
				Comp->DestroyComponent();
			}
		},
		0.36f,
		false
	);
}

bool AExploreCharacter::IsExploreInputAllowed() const
{
	if(IsValid(BoundController))
		return BoundController->CurrentControlMode == EGameplayControlMode::Explore;
	return true;
}

void AExploreCharacter::BindPlayerController(AController* NewController)
{
	UnbindPlayerController();
	BoundController = Cast<AGameplayPlayerController>(NewController);
	if (IsValid(BoundController)) {
		BoundController->OnControlModeChanged.AddUniqueDynamic(this, &AExploreCharacter::HandleControlModeChanged);
		SyncExploreInputMapping(BoundController->CurrentControlMode);
	}
	else {
		if(Cast<APlayerController>(NewController) != nullptr)
			SyncExploreInputMapping(EGameplayControlMode::Explore);
	}
}

void AExploreCharacter::UnbindPlayerController()
{
	SyncExploreInputMapping(EGameplayControlMode::Battle);

	if (IsValid(BoundController)) {
		BoundController->OnControlModeChanged.RemoveDynamic(this, &AExploreCharacter::HandleControlModeChanged);
		BoundController = nullptr;
	}
}

void AExploreCharacter::SyncExploreInputMapping(EGameplayControlMode Mode)
{
	if (ExploreMappingContext == nullptr)
		return;
	APlayerController* PC = IsValid(BoundController)
		? Cast<APlayerController>(BoundController.Get())
		: Cast<APlayerController>(GetController());
	if (!IsValid(PC))
		return;
	ULocalPlayer* LocalPlayer = PC->GetLocalPlayer();
	if (!IsValid(LocalPlayer))
		return;
	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer);
	if (!IsValid(Subsystem))
		return;

	if (Mode == EGameplayControlMode::Explore) {
		if (!Subsystem->HasMappingContext(ExploreMappingContext))
			Subsystem->AddMappingContext(ExploreMappingContext, ExploreMappingPriority);
	}
	else {
		if(MoveState == EExploreMoveState::Sprint)
			SetMoveState(EExploreMoveState::Run);
		Subsystem->RemoveMappingContext(ExploreMappingContext);
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
			MoveComp->StopMovementImmediately();
	}
}

void AExploreCharacter::InitializeExploreMemberFromGameInstance()
{
	UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance());
	if(IsValid(GI)&&!GI->GetAllyParty().IsEmpty())
		SwitchExploreMember(GI->ActiveExploreMemberIndex, true);
}

void AExploreCharacter::UpdateMovementSpeed()
{
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement()) {
		switch (MoveState) {
		case EExploreMoveState::Walk:
			MoveComp->MaxWalkSpeed = WalkSpeed;
			break;
		case EExploreMoveState::Run:
			MoveComp->MaxWalkSpeed = RunSpeed;
			break;
		case EExploreMoveState::Sprint:
			MoveComp->MaxWalkSpeed = SprintSpeed;
			break;
		}
	}
}

void AExploreCharacter::ResetAttackCooldown()
{
	bIsAttackOnCooldown = false;
}

void AExploreCharacter::HandleControlModeChanged(EGameplayControlMode NewMode)
{
	if (NewMode != EGameplayControlMode::Explore)
		CancelActiveTechniqueState();
	SyncExploreInputMapping(NewMode);
}

void AExploreCharacter::HandleTechnique()
{
	PerformExploreTechnique();
}

void AExploreCharacter::ResetTechniqueCooldown()
{
	bIsTechniqueOnCooldown = false;
}

EExploreTechniqueType AExploreCharacter::ResolveTechniqueType(const UBattleUnitDataAsset* UnitData) const
{
	if (!IsValid(UnitData))
		return EExploreTechniqueType::None;
	if (UnitData->TechniqueType != EExploreTechniqueType::None)
		return UnitData->TechniqueType;

	// 未在 DataAsset 显式配置时，按 4 位主角资产名自动匹配默认秘技原型
	const FName AssetName = UnitData->GetFName();
	if (AssetName == FName(TEXT("DA_Unit_Ally_Buffer")) || AssetName == FName(TEXT("DA_Unit_Ally_Healer")))
		return EExploreTechniqueType::BuffOnBattleStart;
	if (AssetName == FName(TEXT("DA_Unit_Ally_AOEDPS")))
		return EExploreTechniqueType::DashSlashExecute;
	if (AssetName == FName(TEXT("DA_Unit_Ally_SingleDPS")))
		return EExploreTechniqueType::AerialDiveAmbush;
	return EExploreTechniqueType::None;
}

FBuffInstance AExploreCharacter::ResolveTechniqueStartBuff(const UBattleUnitDataAsset* UnitData) const
{
	if (IsValid(UnitData) && !UnitData->TechniqueStartBuff.BuffName.IsEmpty())
		return UnitData->TechniqueStartBuff;

	FBuffInstance DefaultBuff;
	const FName AssetName = IsValid(UnitData) ? UnitData->GetFName() : NAME_None;
	if (AssetName == FName(TEXT("DA_Unit_Ally_Healer"))) {
		DefaultBuff.BuffName = FText::FromString(TEXT("微风加护"));
		DefaultBuff.StatType = EBuffStatType::SpeedFlat;
		DefaultBuff.Value = 15.0f;
		DefaultBuff.RemainingTurns = 2;
	}
	else {
		DefaultBuff.BuffName = FText::FromString(TEXT("星之鼓舞"));
		DefaultBuff.StatType = EBuffStatType::AttackPercent;
		DefaultBuff.Value = 0.20f;
		DefaultBuff.RemainingTurns = 2;
	}
	return DefaultBuff;
}

bool AExploreCharacter::PerformExploreTechnique()
{
	if (!IsExploreInputAllowed())
		return false;

	// 1. 流萤升空隐身态：再次按 E 立即确认释放萨姆空中下踢砸地（不再二次扣秘技点）
	if (bIsInAerialTechnique) {
		if (!bIsDivingDown)
			TriggerAerialDiveImpact();
		return true;
	}

	// One E press per future slash. Buffer presses during the current slash, not during sheathing.
	if (bIsDashingTechnique) {
		UAnimSingleNodeInstance* Presentation = GetAcheronTechniquePresentation(GetMesh());
		const UAnimationAsset* Clip = Presentation ? Presentation->GetCurrentAsset() : nullptr;
		if (IsAcheronV3TechniqueClip(Clip) && Presentation->IsPlaying()
			&& Presentation->GetCurrentTime() < GetAcheronChainTime(Clip, true)
			&& QueuedAcheronSlashes < MaxQueuedAcheronSlashes) {
			++QueuedAcheronSlashes;
			return true;
		}
		return false;
	}

	if (bIsTechniqueOnCooldown || bIsDivingDown || bIsPlayingBuffTechnique
		|| bPendingExploreAttackHit || PendingEncounterEnemy.IsValid() || !IsValid(CurrentMemberData))
		return false;

	const EExploreTechniqueType TechType = ResolveTechniqueType(CurrentMemberData);
	if (TechType == EExploreTechniqueType::None)
		return false;

	UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance());
	if (!IsValid(GI))
		return false;

	// 黄泉突进斩杀秘技：空挥不扣秘技点，只有命中怪物才消耗 1 点；但秘技点为 0 时不允许发动
	if (TechType == EExploreTechniqueType::DashSlashExecute) {
		if (GI->GetTechniquePoints() < 1) {
			UE_LOG(LogTemp, Warning, TEXT("[ExploreCharacter] 秘技点不足，无法发动【%s】秘技！"), *CurrentMemberData->UnitName.ToString());
			OnExploreActionFeedback.Broadcast(TEXT("TechniqueNoPoints"));
			return false;
		}
	}
	else if (!GI->ConsumeTechniquePoints(1)) {
		UE_LOG(LogTemp, Warning, TEXT("[ExploreCharacter] 秘技点不足，无法发动【%s】秘技！"), *CurrentMemberData->UnitName.ToString());
		OnExploreActionFeedback.Broadcast(TEXT("TechniqueNoPoints"));
		return false;
	}

	OnExploreActionFeedback.Broadcast(TEXT("Technique"));
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::ExploreTechnique);

	// 启动短暂秘技冷却防连点重入
	bIsTechniqueOnCooldown = true;
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(TechniqueCooldownTimerHandle);
		World->GetTimerManager().SetTimer(TechniqueCooldownTimerHandle, this, &AExploreCharacter::ResetTechniqueCooldown, 0.45f, false);
	}

	BP_OnExploreTechnique(CurrentMemberData, TechType);

	switch (TechType)
	{
	case EExploreTechniqueType::BuffOnBattleStart:
		ExecuteBuffTechnique(GI, CurrentMemberData);
		break;
	case EExploreTechniqueType::DashSlashExecute:
		BeginDashSlashTechnique(CurrentMemberData);
		break;
	case EExploreTechniqueType::AerialDiveAmbush:
		BeginAerialTechnique(CurrentMemberData);
		break;
	default:
		break;
	}
	return true;
}

void AExploreCharacter::ExecuteBuffTechnique(UGameplayGameInstance* GI, UBattleUnitDataAsset* UnitData)
{
	if (!IsValid(GI) || !IsValid(UnitData))
		return;

	const bool bIsStelle = (UnitData->GetFName() == FName(TEXT("DA_Unit_Ally_Buffer")));
	UAnimMontage* MontageToPlay = UnitData->TechniqueMontage.Get();
	if (MontageToPlay == nullptr && bIsStelle) {
		MontageToPlay = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/Characters/Allies/Stelle/Animation/AM_Stelle_Explore_Technique.AM_Stelle_Explore_Technique"));
	}

	float PlayDuration = 1.55f;

	// 星「即兴！独奏团」专属舞台演出：先在当前站立帧以世界空间精准扣帽到头顶，再 KeepWorldTransform 绑定 Head 骨骼
	//（彻底免疫星骨架 10x 缩放与 Y-up 本地轴差异导致的礼帽飞到远处公转问题）
	if (bIsStelle && GetMesh() != nullptr) {
		if (StelleTechniqueHatComp != nullptr) {
			if (StelleTechniqueHatComp->GetStaticMesh() == nullptr) {
				if (UStaticMesh* HatMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/Allies/Stelle/Props/ExploreAttack/SM_Stelle_Harmony_Hat.SM_Stelle_Harmony_Hat"))) {
					StelleTechniqueHatComp->SetStaticMesh(HatMesh);
				}
			}
			if (UStaticMesh* HatMesh = StelleTechniqueHatComp->GetStaticMesh()) {
				const FName HeadBone = GetMesh()->DoesSocketExist(TEXT("Head")) ? FName(TEXT("Head")) : FName(NAME_None);
				StelleTechniqueHatComp->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);

				const FBox HatBox = HatMesh->GetBoundingBox();
				const FVector HatSize = HatBox.GetSize();
				const float MaxHoriz = FMath::Max(1.0f, FMath::Max(HatSize.X, HatSize.Y));
				// 控制帽檐实际世界直径约为 47 cm，完整罩住星头顶蓬松头发不穿模
				const float DesiredWorldScale = FMath::Clamp(47.0f / MaxHoriz, 0.05f, 10.0f);

				// 精确读取头骨世界位置，在世界正上方 24.5cm 处扣帽（帽檐落在眉梢上方、帽冠完整罩住头顶头发）
				const FVector HeadWorldPos = (HeadBone != NAME_None)
					? GetMesh()->GetSocketLocation(HeadBone)
					: (GetActorLocation() + FVector(0.0f, 0.0f, 152.0f));
				const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
				const FVector Right = GetActorRightVector().GetSafeNormal2D();
				const FRotator HatWorldRot = GetActorRotation() + FRotator(6.0f, 0.0f, -10.0f);
				const FVector LocalCenterComp = HatWorldRot.RotateVector(HatBox.GetCenter() * DesiredWorldScale);
				const FVector HatWorldPos = HeadWorldPos + FVector(0.0f, 0.0f, 24.5f) + Fwd * 1.5f + Right * (-1.0f) - LocalCenterComp;

				StelleTechniqueHatComp->SetWorldLocationAndRotation(HatWorldPos, HatWorldRot);
				StelleTechniqueHatComp->SetWorldScale3D(FVector(DesiredWorldScale));
				StelleTechniqueHatComp->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepWorldTransform, HeadBone);
				StelleTechniqueHatComp->SetVisibility(true);
				StelleTechniqueHatComp->SetHiddenInGame(false);
			}
		}
	}

	const uint64 BuffSeq = ++NextBuffTechniqueSeq;
	ActiveBuffTechniqueSeq = BuffSeq;

	if (MontageToPlay != nullptr && GetMesh() != nullptr) {
		if (UAnimInstance* AnimInst = GetMesh()->GetAnimInstance()) {
			const float Len = AnimInst->Montage_Play(MontageToPlay, 1.0f, EMontagePlayReturnType::Duration);
			if (Len > 0.2f) {
				PlayDuration = Len;
				// 优先通过蒙太奇结束/打断委托精准解锁移动并收帽，定时器仅作兜底保险（P1-11）
				FOnMontageEnded EndDelegate;
				EndDelegate.BindUObject(this, &AExploreCharacter::HandleBuffTechniqueMontageEnded, BuffSeq);
				AnimInst->Montage_SetEndDelegate(EndDelegate, MontageToPlay);
			}
		}
	}

	// 星/风堇播放增益秘技动作期间立即刹停并锁定 WSAD 移动，直至蒙太奇自然结束/被打断（定时器兜底防卡死）
	bIsPlayingBuffTechnique = true;
	if (MoveState == EExploreMoveState::Sprint) {
		SetMoveState(EExploreMoveState::Run);
	}
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement()) {
		MoveComp->StopMovementImmediately();
	}
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(BuffTechniqueMoveLockTimerHandle);
		World->GetTimerManager().SetTimer(
			BuffTechniqueMoveLockTimerHandle,
			this,
			&AExploreCharacter::UnlockBuffTechniqueMovement,
			FMath::Max(0.35f, PlayDuration + 0.15f),
			false
		);
	}

	if (bIsStelle) {
		if (UWorld* World = GetWorld()) {
			World->GetTimerManager().ClearTimer(StelleHatHideTimerHandle);
			World->GetTimerManager().ClearTimer(StellePartyVFXTimerHandle);
			World->GetTimerManager().SetTimer(
				StellePartyVFXTimerHandle,
				this,
				&AExploreCharacter::SpawnStelleTechniquePartyVFX,
				0.35f,
				false
			);
			World->GetTimerManager().SetTimer(
				StelleHatHideTimerHandle,
				this,
				&AExploreCharacter::HideStelleTechniqueHat,
				FMath::Max(0.35f, PlayDuration + 0.15f),
				false
			);
		}
	}

	const FBuffInstance StartBuff = ResolveTechniqueStartBuff(UnitData);
	GI->AddPendingBattleStartBuff(StartBuff, UnitData);
	UE_LOG(LogTemp, Display, TEXT("[ExploreCharacter] 【%s】发动增益秘技，已缓存进战 Buff【%s】(剩余秘技点: %d)"),
		*UnitData->UnitName.ToString(), *StartBuff.BuffName.ToString(), GI->GetTechniquePoints());
}

void AExploreCharacter::SpawnStelleTechniquePartyVFX()
{
	UWorld* World = GetWorld();
	if (!IsValid(World) || !IsExploreInputAllowed())
		return;

	UWidgetComponent* PartyComp = NewObject<UWidgetComponent>(this);
	if (!IsValid(PartyComp))
		return;

	PartyComp->SetupAttachment(RootComponent);
	PartyComp->SetWidgetSpace(EWidgetSpace::Screen);
	PartyComp->SetDrawSize(FVector2D(420.0f, 360.0f));
	PartyComp->SetPivot(FVector2D(0.5f, 0.5f));
	PartyComp->SetRelativeLocation(FVector(0.0f, 0.0f, 75.0f));
	PartyComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PartyComp->SetWidgetClass(UStelleTechniquePartyVFXWidget::StaticClass());
	PartyComp->RegisterComponent();
	PartyComp->InitWidget();

	if (UStelleTechniquePartyVFXWidget* PartyWidget = Cast<UStelleTechniquePartyVFXWidget>(PartyComp->GetUserWidgetObject())) {
		PartyWidget->SetupBannerText(FText::FromString(TEXT("✦ 击破特攻提高")));
	}

	TWeakObjectPtr<UWidgetComponent> WeakComp(PartyComp);
	FTimerHandle CleanupHandle;
	World->GetTimerManager().SetTimer(
		CleanupHandle,
		[WeakComp]() {
			if (UWidgetComponent* Comp = WeakComp.Get()) {
				Comp->DestroyComponent();
			}
		},
		1.75f,
		false
	);
}

void AExploreCharacter::HideStelleTechniqueHat()
{
	if (StelleTechniqueHatComp != nullptr) {
		StelleTechniqueHatComp->SetVisibility(false);
		StelleTechniqueHatComp->SetHiddenInGame(true);
	}
}

void AExploreCharacter::ZoomCamera(float WheelDelta)
{
	if (!IsExploreInputAllowed() || CameraBoom == nullptr || FMath::IsNearlyZero(WheelDelta))
		return;
	if (bIsInAerialTechnique || bIsDivingDown)
		return;

	const float NewLength = FMath::Clamp(
		TargetCameraArmLength - WheelDelta * CameraZoomStep,
		MinCameraArmLength,
		MaxCameraArmLength
	);
	TargetCameraArmLength = NewLength;
	SavedCameraArmLength = NewLength;
	// 唤醒 Tick 执行平滑插值，插值到位后由 UpdateCameraZoom 自动休眠
	SetActorTickEnabled(true);
}

void AExploreCharacter::UpdateCameraZoom(float DeltaTime)
{
	if (CameraBoom == nullptr || bIsInAerialTechnique || bIsDivingDown)
		return;

	const float ZoomAlpha = FMath::Clamp(
		(CameraBoom->TargetArmLength - MinCameraArmLength) / FMath::Max(1.0f, MaxCameraArmLength - MinCameraArmLength),
		0.0f, 1.0f
	);
	// 画面中心轴推拉：Y 恒为 0 保持角色居中，近景略抬 Z 对准上半身、远景略降 Z 兼顾全身与环境
	const FVector DesiredOffset(0.0f, 0.0f, FMath::Lerp(64.0f, 36.0f, ZoomAlpha));

	if (!FMath::IsNearlyEqual(CameraBoom->TargetArmLength, TargetCameraArmLength, 0.5f)
		|| !CameraBoom->SocketOffset.Equals(DesiredOffset, 0.5f))
	{
		CameraBoom->TargetArmLength = FMath::FInterpTo(
			CameraBoom->TargetArmLength,
			TargetCameraArmLength,
			DeltaTime,
			CameraZoomInterpSpeed
		);
		CameraBoom->SocketOffset = FMath::VInterpTo(
			CameraBoom->SocketOffset,
			DesiredOffset,
			DeltaTime,
			CameraZoomInterpSpeed
		);
		SavedCameraSocketOffset = CameraBoom->SocketOffset;
	}
	else
	{
		CameraBoom->TargetArmLength = TargetCameraArmLength;
		CameraBoom->SocketOffset = DesiredOffset;
		SavedCameraSocketOffset = DesiredOffset;
		if (!bIsDashingTechnique && !bIsInAerialTechnique && !bIsDivingDown)
		{
			SetActorTickEnabled(false);
		}
	}
}

bool AExploreCharacter::TryContinueAcheronTechnique()
{
	if (QueuedAcheronSlashes == 0 || !IsExploreInputAllowed() || !IsValid(CurrentMemberData)
		|| ResolveTechniqueType(CurrentMemberData) != EExploreTechniqueType::DashSlashExecute)
		return false;

	UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance());
	if (!IsValid(GI) || GI->GetTechniquePoints() < 1) {
		QueuedAcheronSlashes = 0;
		if (IsValid(GI))
			OnExploreActionFeedback.Broadcast(TEXT("TechniqueNoPoints"));
		return false;
	}

	--QueuedAcheronSlashes;
	OnExploreActionFeedback.Broadcast(TEXT("Technique"));
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::ExploreTechnique);
	BP_OnExploreTechnique(CurrentMemberData, EExploreTechniqueType::DashSlashExecute);
	BeginDashSlashTechnique(CurrentMemberData, true);
	return true;
}

void AExploreCharacter::BeginDashSlashTechnique(UBattleUnitDataAsset* UnitData, bool bIsFollowUp)
{
	if (!IsValid(UnitData))
		return;

	// Only the first slash enters the transformed form; chained slashes keep the same mesh.
	if (!bIsFollowUp && GetMesh() != nullptr && UnitData->UltimateTransformedMesh != nullptr) {
		GetMesh()->SetSkeletalMesh(UnitData->UltimateTransformedMesh);
		if (UnitData->UltimateAnimBlueprintClass != nullptr)
			GetMesh()->SetAnimInstanceClass(UnitData->UltimateAnimBlueprintClass);
	}
	if (!bIsFollowUp && UnitData->TechniqueMontage != nullptr && GetMesh() != nullptr) {
		if (UAnimInstance* AnimInst = GetMesh()->GetAnimInstance())
			AnimInst->Montage_Play(UnitData->TechniqueMontage);
	}

	// V3 is authored at its final rate. Keep the older slowdown only for the backup clips.
	if (UAnimSingleNodeInstance* Presentation = GetAcheronTechniquePresentation(GetMesh()))
		if (!IsAcheronV3TechniqueClip(Presentation->GetCurrentAsset()))
			Presentation->SetPlayRate(Presentation->GetPlayRate() * 0.32f);

	// WASD must not carry velocity into the dash. Keep gravity and the scripted dash intact.
	ConsumeMovementInputVector();
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement()) {
		MoveComp->Velocity.X = 0.0f;
		MoveComp->Velocity.Y = 0.0f;
	}

	bIsDashingTechnique = true;
	bDashConsumedTechniquePoint = false;
	DashElapsed = 0.0f;
	DashDuration = 0.24f;
	ActiveDashRadius = FMath::Max(60.0f, UnitData->TechniqueDashRadius);
	ActiveOpeningDamageRatio = FMath::Clamp(UnitData->TechniqueOpeningDamageRatio, 0.0f, 0.5f);
	DashVisitedEnemies.Reset();

	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	DashVelocity = Forward * (FMath::Max(120.0f, UnitData->TechniqueDashDistance) / DashDuration);
	SetActorTickEnabled(true);

	UE_LOG(LogTemp, Display, TEXT("[ExploreCharacter] 【%s】发动突进斩杀秘技！"), *UnitData->UnitName.ToString());
}

void AExploreCharacter::FinishDashSlashTechnique()
{
	bIsDashingTechnique = false;
	QueuedAcheronSlashes = 0;
	DashVisitedEnemies.Reset();
	if (!bIsInAerialTechnique && !bIsDivingDown)
		SetActorTickEnabled(false);
	RestoreCurrentExploreAppearance();
}

void AExploreCharacter::BeginAerialTechnique(UBattleUnitDataAsset* UnitData)
{
	if (!IsValid(UnitData))
		return;

	bIsInAerialTechnique = true;
	bIsDivingDown = false;
	ActiveDiveRadius = FMath::Max(150.0f, UnitData->TechniqueDiveRadius);
	ActiveOpeningDamageRatio = FMath::Clamp(UnitData->TechniqueOpeningDamageRatio, 0.0f, 0.5f);
	AerialElapsed = 0.0f;
	AerialMaxDuration = FMath::Max(1.5f, UnitData->TechniqueAerialMaxDuration);

	// 隐藏角色本体，玩家视角看不到模型，只看到地面巨大的圆形攻击范围，且怪物无法识别玩家
	if (GetMesh() != nullptr)
		GetMesh()->SetVisibility(false, true);

	if (CameraBoom != nullptr) {
		SavedCameraArmLength = CameraBoom->TargetArmLength;
		SavedCameraSocketOffset = CameraBoom->SocketOffset;
		CameraBoom->TargetArmLength = 760.0f;
		CameraBoom->SocketOffset = FVector(0.0f, 0.0f, 240.0f);
	}

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		MoveComp->MaxWalkSpeed = SprintSpeed;

	// 展开贴地法阵贴图，按判定半径精准缩放并重置为初始暗红状态（Progress = 0）
	if (AerialDiveZoneWidgetComp != nullptr) {
		if (AerialDiveZoneWidgetComp->GetUserWidgetObject() == nullptr)
			AerialDiveZoneWidgetComp->InitWidget();
		// 贴图外环约占 1024 画布的 92%，乘 1.08 让外圈光环与实际砸地判定半径严格对齐
		const float WorldScale = (ActiveDiveRadius * 2.0f / 1024.0f) * 1.08f;
		AerialDiveZoneWidgetComp->SetWorldScale3D(FVector(WorldScale, WorldScale, 1.0f));
		AerialDiveZoneWidgetComp->SetVisibility(true);
		if (UFireflyDiveZoneWidget* ZoneWidget = Cast<UFireflyDiveZoneWidget>(AerialDiveZoneWidgetComp->GetUserWidgetObject()))
			ZoneWidget->UpdateCountdownVisual(0.0f, 0.0f);
	}
	if (AerialDiveBeamWidgetComp != nullptr)
		AerialDiveBeamWidgetComp->SetVisibility(false);

	SetActorTickEnabled(true);
	OnAerialTechniqueStateChanged.Broadcast(true, ActiveDiveRadius, 0.0f);
	BP_OnAerialTechniqueStateChanged(true, ActiveDiveRadius);

	// 设置最大升空时间兜底，超时自动下踢落地
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(AerialTechniqueTimeoutHandle);
		World->GetTimerManager().SetTimer(
			AerialTechniqueTimeoutHandle,
			this,
			&AExploreCharacter::TriggerAerialDiveImpact,
			AerialMaxDuration,
			false
		);
	}

	UE_LOG(LogTemp, Display, TEXT("[ExploreCharacter] 【%s】升空进入萨姆隐身瞄准态（攻击半径=%.0f），再次按 E 或左键砸地释放！"),
		*UnitData->UnitName.ToString(), ActiveDiveRadius);
}

void AExploreCharacter::TriggerAerialDiveImpact()
{
	if (!bIsInAerialTechnique || bIsDivingDown)
		return;

	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(AerialTechniqueTimeoutHandle);
		World->GetTimerManager().ClearTimer(AttackHitFrameTimerHandle);
		World->GetTimerManager().ClearTimer(AttackEnterBattleTimerHandle);
		World->GetTimerManager().ClearTimer(StelleHatHideTimerHandle);
		World->GetTimerManager().ClearTimer(StellePartyVFXTimerHandle);
	}
	HideStelleTechniqueHat();
	bPendingExploreAttackHit = false;
	if (AExploreEnemy* StaggeredEnemy = PendingEncounterEnemy.Get(); IsValid(StaggeredEnemy)) {
		StaggeredEnemy->SetPendingPlayerAmbush(false);
	}
	PendingEncounterEnemy.Reset();

	bIsDivingDown = true;
	DiveElapsed = 0.0f;
	DiveDuration = 0.28f;
	// 起砸瞬间锁定最终落点坐标（下砸期间已屏蔽 WSAD，保证地面特效与碰撞判定 100% 吻合）
	PendingDiveImpactCenter = GetActorLocation();

	// 下落瞬间：地面法阵转为金焰爆裂冲击波，同时中心劈下耀眼金黄天降光柱
	FVector ImpactGround = GetActorLocation() - FVector(0.f, 0.f, 84.f);
	if (UWorld* World = GetWorld()) {
		FHitResult GroundHit;
		if (World->LineTraceSingleByChannel(GroundHit, GetActorLocation(), GetActorLocation() - FVector(0.f, 0.f, 400.f), ECC_Visibility))
			ImpactGround = GroundHit.ImpactPoint + FVector(0.f, 0.f, 3.5f);
	}
	if (AerialDiveZoneWidgetComp != nullptr) {
		AerialDiveZoneWidgetComp->SetWorldLocation(ImpactGround);
		AerialDiveZoneWidgetComp->SetVisibility(true);
		if (UFireflyDiveZoneWidget* ZoneWidget = Cast<UFireflyDiveZoneWidget>(AerialDiveZoneWidgetComp->GetUserWidgetObject()))
			ZoneWidget->UpdateImpactBurst(0.0f);
	}
	if (AerialDiveBeamWidgetComp != nullptr) {
		if (AerialDiveBeamWidgetComp->GetUserWidgetObject() == nullptr)
			AerialDiveBeamWidgetComp->InitWidget();
		const float FacingYaw = IsValid(Controller) ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw;
		AerialDiveBeamWidgetComp->SetWorldLocation(ImpactGround);
		AerialDiveBeamWidgetComp->SetWorldRotation(FRotator(0.0f, FacingYaw + 180.0f, 0.0f));
		AerialDiveBeamWidgetComp->SetVisibility(true);
		if (UFireflyDiveBeamWidget* BeamWidget = Cast<UFireflyDiveBeamWidget>(AerialDiveBeamWidgetComp->GetUserWidgetObject()))
			BeamWidget->SetBeamProgress(0.0f);
	}
	OnAerialTechniqueStateChanged.Broadcast(false, ActiveDiveRadius, 1.0f);

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		MoveComp->StopMovementImmediately();

	// 切出萨姆模型从高空下踢砸向地面
	if (GetMesh() != nullptr && IsValid(CurrentMemberData)) {
		USkeletalMesh* SamMesh = CurrentMemberData->SkeletalMesh != nullptr
			? CurrentMemberData->SkeletalMesh.Get()
			: CurrentMemberData->UltimateTransformedMesh.Get();
		if (SamMesh != nullptr)
			GetMesh()->SetSkeletalMesh(SamMesh);
		if (CurrentMemberData->AnimBlueprintClass != nullptr)
			GetMesh()->SetAnimInstanceClass(CurrentMemberData->AnimBlueprintClass);

		FVector MeshLoc = GetMesh()->GetRelativeLocation();
		MeshLoc.Z = DiveStartMeshZ;
		GetMesh()->SetRelativeLocation(MeshLoc);
		GetMesh()->SetVisibility(true, true);

		if (CurrentMemberData->TechniqueMontage != nullptr) {
			if (UAnimInstance* AnimInst = GetMesh()->GetAnimInstance())
				AnimInst->Montage_Play(CurrentMemberData->TechniqueMontage);
		}
	}

	SetActorTickEnabled(true);
}

void AExploreCharacter::FinishAerialDiveAndResolveEnemies()
{
	const FVector ImpactLoc = PendingDiveImpactCenter.IsNearlyZero() ? GetActorLocation() : PendingDiveImpactCenter;
	PendingDiveImpactCenter = FVector::ZeroVector;
	const float DiveRadius = ActiveDiveRadius;
	const float OpeningRatio = ActiveOpeningDamageRatio;

	bIsDivingDown = false;
	bIsInAerialTechnique = false;
	SetActorTickEnabled(false);

	// 恢复相机与模型位置
	if (CameraBoom != nullptr) {
		CameraBoom->TargetArmLength = SavedCameraArmLength;
		CameraBoom->SocketOffset = SavedCameraSocketOffset;
	}
	if (GetMesh() != nullptr) {
		FVector MeshLoc = GetMesh()->GetRelativeLocation();
		MeshLoc.Z = DefaultMeshZ;
		GetMesh()->SetRelativeLocation(MeshLoc);
		GetMesh()->SetVisibility(true, true);
	}
	if (AerialDiveZoneWidgetComp != nullptr)
		AerialDiveZoneWidgetComp->SetVisibility(false);
	if (AerialDiveBeamWidgetComp != nullptr)
		AerialDiveBeamWidgetComp->SetVisibility(false);
	UpdateMovementSpeed();
	OnAerialTechniqueStateChanged.Broadcast(false, DiveRadius, 1.0f);
	BP_OnAerialTechniqueStateChanged(false, DiveRadius);
	BP_OnAerialDiveImpact(ImpactLoc, DiveRadius);

	// 收集圆形砸地范围内的全部可进战敌人
	TArray<AExploreEnemy*> HitEnemies;
	if (UWorld* World = GetWorld()) {
		DrawDebugCircle(World, ImpactLoc - FVector(0.f, 0.f, 84.f), DiveRadius, 48, FColor(255, 110, 40), false, 0.65f, 0, 6.0f, FVector(1, 0, 0), FVector(0, 1, 0), false);

		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ExploreAerialDive), false, this);
		World->OverlapMultiByChannel(Overlaps, ImpactLoc, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(DiveRadius), Params);
		TSet<AExploreEnemy*> Visited;
		for (const FOverlapResult& Res : Overlaps) {
			AExploreEnemy* Enemy = Cast<AExploreEnemy>(Res.GetActor());
			if (!IsValid(Enemy) || Res.GetComponent() != Enemy->CollisionCapsule || Visited.Contains(Enemy))
				continue;
			Visited.Add(Enemy);
			if (Enemy->CanTriggerEncounter())
				HitEnemies.Add(Enemy);
		}
	}

	RestoreCurrentExploreAppearance();

	if (!HitEnemies.IsEmpty()) {
		UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance());
		if (IsValid(GI))
			GI->SetPendingOpeningEnemyDamageRatio(OpeningRatio);

		bool bEncounterStarted = false;
		if (IsValid(BoundController)) {
			bEncounterStarted = BoundController->StartMultiEnemyEncounterBattle(HitEnemies, true);
		}
		else {
			bEncounterStarted = HitEnemies[0]->ReceiveExploreHit(this);
		}

		// 若进战被拒绝或失败，立即回滚开场伤害缓存（保留星/风堇 Buff）并刷新周围怪物警戒（P1-08 / P1-10）
		if (!bEncounterStarted) {
			if (IsValid(GI)) {
				GI->ClearPendingOpeningEnemyDamage();
				GI->ClearPendingEnemyParty();
			}
			RefreshNearbyEnemiesAlert();
		}
	}
	else {
		UE_LOG(LogTemp, Display, TEXT("[ExploreCharacter] 萨姆砸地范围内未命中敌人，恢复探索常态。"));
		// 解除隐身落地且未触发战斗时，立刻通知当前警戒球已覆盖到玩家的敌人恢复警戒（P1-08）
		RefreshNearbyEnemiesAlert();
	}
}

void AExploreCharacter::RestoreCurrentExploreAppearance()
{
	if (!IsValid(CurrentMemberData) || GetMesh() == nullptr)
		return;
	USkeletalMesh* ExploreMesh = CurrentMemberData->ExploreSkeletalMesh != nullptr
		? CurrentMemberData->ExploreSkeletalMesh.Get()
		: CurrentMemberData->SkeletalMesh.Get();
	if (ExploreMesh != nullptr) {
		GetMesh()->SetSkeletalMesh(ExploreMesh);
		if (CurrentMemberData->ExploreAnimBlueprintClass != nullptr)
			GetMesh()->SetAnimInstanceClass(CurrentMemberData->ExploreAnimBlueprintClass);
	}
	FVector MeshLoc = GetMesh()->GetRelativeLocation();
	MeshLoc.Z = DefaultMeshZ;
	GetMesh()->SetRelativeLocation(MeshLoc);
	GetMesh()->SetVisibility(true, true);
}

void AExploreCharacter::UnlockBuffTechniqueMovement()
{
	bIsPlayingBuffTechnique = false;
	ActiveBuffTechniqueSeq = 0;
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(BuffTechniqueMoveLockTimerHandle);
		World->GetTimerManager().ClearTimer(StelleHatHideTimerHandle);
		World->GetTimerManager().ClearTimer(StellePartyVFXTimerHandle);
	}
	HideStelleTechniqueHat();
}

void AExploreCharacter::HandleBuffTechniqueMontageEnded(UAnimMontage* Montage, bool bInterrupted, uint64 ExpectedSeq)
{
	if (ExpectedSeq != ActiveBuffTechniqueSeq)
	{
		return;
	}
	UnlockBuffTechniqueMovement();
}

void AExploreCharacter::RefreshNearbyEnemiesAlert()
{
	if (!IsExploreInputAllowed() || IsStealthedFromEnemies())
	{
		return;
	}

	TSet<AExploreEnemy*> OverlappingEnemies;
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		TArray<AActor*> OverlappedActors;
		Capsule->GetOverlappingActors(OverlappedActors, AExploreEnemy::StaticClass());
		for (AActor* Actor : OverlappedActors)
		{
			if (AExploreEnemy* Enemy = Cast<AExploreEnemy>(Actor); IsValid(Enemy))
			{
				OverlappingEnemies.Add(Enemy);
			}
		}
	}

	for (AExploreEnemy* Enemy : OverlappingEnemies)
	{
		Enemy->RefreshAlertFromOverlaps();
	}
}

void AExploreCharacter::CancelActiveTechniqueState()
{
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(AerialTechniqueTimeoutHandle);
		World->GetTimerManager().ClearTimer(AttackHitFrameTimerHandle);
		World->GetTimerManager().ClearTimer(AttackEnterBattleTimerHandle);
		World->GetTimerManager().ClearTimer(StelleHatHideTimerHandle);
		World->GetTimerManager().ClearTimer(StellePartyVFXTimerHandle);
		World->GetTimerManager().ClearTimer(BuffTechniqueMoveLockTimerHandle);
	}
	bIsPlayingBuffTechnique = false;
	ActiveBuffTechniqueSeq = 0;
	HideStelleTechniqueHat();
	bPendingExploreAttackHit = false;
	if (AExploreEnemy* StaggeredEnemy = PendingEncounterEnemy.Get(); IsValid(StaggeredEnemy)) {
		StaggeredEnemy->SetPendingPlayerAmbush(false);
	}
	PendingEncounterEnemy.Reset();
	PendingDiveImpactCenter = FVector::ZeroVector;

	const bool bHadAerial = bIsInAerialTechnique || bIsDivingDown;
	const bool bHadDash = bIsDashingTechnique;
	bIsInAerialTechnique = false;
	bIsDivingDown = false;
	bIsDashingTechnique = false;
	QueuedAcheronSlashes = 0;
	DashVisitedEnemies.Reset();
	SetActorTickEnabled(false);

	if (bHadAerial) {
		if (AerialDiveZoneWidgetComp != nullptr)
			AerialDiveZoneWidgetComp->SetVisibility(false);
		if (AerialDiveBeamWidgetComp != nullptr)
			AerialDiveBeamWidgetComp->SetVisibility(false);
		if (CameraBoom != nullptr) {
			CameraBoom->TargetArmLength = SavedCameraArmLength;
			CameraBoom->SocketOffset = SavedCameraSocketOffset;
		}
		UpdateMovementSpeed();
		OnAerialTechniqueStateChanged.Broadcast(false, ActiveDiveRadius, 1.0f);
		BP_OnAerialTechniqueStateChanged(false, ActiveDiveRadius);
	}
	if (bHadAerial || bHadDash)
		RestoreCurrentExploreAppearance();
	if (bHadAerial && IsExploreInputAllowed())
		RefreshNearbyEnemiesAlert();
}

void AExploreCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UWorld* World = GetWorld();
	if (!IsValid(World))
		return;

	// 0. 平滑更新箱庭鼠标滚轮缩放臂长
	UpdateCameraZoom(DeltaTime);

	// 1. 黄泉秘技突进斩击：平滑前冲 + 路径扫描（小兵秒杀不进战 / 精英拉入战斗并带开场微量伤害）
	if (bIsDashingTechnique) {
		// The original movement and hit phase is over. Give the slower clip a visual
		// recovery tail without taking another movement step or scanning for hits.
		if (DashElapsed >= DashDuration) {
			DashElapsed += DeltaTime;
			UAnimSingleNodeInstance* Presentation = GetAcheronTechniquePresentation(GetMesh());
			const UAnimationAsset* Clip = Presentation ? Presentation->GetCurrentAsset() : nullptr;
			if (IsAcheronV3TechniqueClip(Clip) && Presentation->IsPlaying()
				&& Presentation->GetCurrentTime() >= GetAcheronChainTime(Clip, false)
				&& TryContinueAcheronTechnique())
				return;

			const float VisualFinishLimit = IsAcheronV3TechniqueClip(Clip)
				? FMath::Max(DashDuration, Presentation->GetLength()) + 0.20f
				: DashDuration + 0.62f;
			if (!Presentation || !Presentation->IsPlaying() || DashElapsed >= VisualFinishLimit)
				FinishDashSlashTechnique();
			return;
		}

		// 钳制最后一帧步长到剩余突进时长，确保不同帧率下总突进距离完全一致（P1-09）
		const float RemainingDashTime = FMath::Max(0.0f, DashDuration - DashElapsed);
		const float EffectiveStepTime = FMath::Min(DeltaTime, RemainingDashTime);
		const FVector PrevScanCenter = GetActorLocation() + GetActorForwardVector() * 75.0f;

		DashElapsed += DeltaTime;
		const FVector StepDelta = DashVelocity * EffectiveStepTime;
		AddActorWorldOffset(StepDelta, true);

		const FVector CurrScanCenter = GetActorLocation() + GetActorForwardVector() * 75.0f;

		// 使用 SweepMultiByObjectType(ECC_Pawn) 沿“上帧 -> 本帧”连续扫掠：
		// 相比 SweepMultiByChannel，遇到首个 Blocking 胶囊不会截断后续目标，确保成排多个小兵全部命中（P1-02）
		TArray<FHitResult> SweepHits;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ExploreDashTechnique), false, this);
		FCollisionObjectQueryParams ObjParams(ECC_Pawn);
		World->SweepMultiByObjectType(SweepHits, PrevScanCenter, CurrScanCenter, FQuat::Identity, ObjParams, FCollisionShape::MakeSphere(ActiveDashRadius), Params);

		for (const FHitResult& Hit : SweepHits) {
			AExploreEnemy* Enemy = Cast<AExploreEnemy>(Hit.GetActor());
			if (!IsValid(Enemy) || Hit.GetComponent() != Enemy->CollisionCapsule || DashVisitedEnemies.Contains(Enemy))
				continue;
			DashVisitedEnemies.Add(Enemy);
			if (!Enemy->CanTriggerEncounter())
				continue;

			// 黄泉秘技首次命中有效怪物时先校验扣点成功，再标记已消耗（防止异常资源态白嫖斩杀）
			UGameplayGameInstance* GI = Cast<UGameplayGameInstance>(GetGameInstance());
			if (!bDashConsumedTechniquePoint) {
				if (!IsValid(GI) || !GI->ConsumeTechniquePoints(1)) {
					FinishDashSlashTechnique();
					return;
				}
				bDashConsumedTechniquePoint = true;
			}

			if (Enemy->IsEliteEnemy()) {
				// 精英怪：写入开场敌方全体微量伤害并立刻拉入战斗（若进战失败则回滚开场伤害缓存）
				if (IsValid(GI))
					GI->SetPendingOpeningEnemyDamageRatio(ActiveOpeningDamageRatio);
				FinishDashSlashTechnique();
				if (Enemy->ReceiveExploreHit(this)) {
					OnExploreEnemyHit.Broadcast(Enemy);
				}
				else if (IsValid(GI)) {
					GI->ClearPendingOpeningEnemyDamage();
					GI->ClearPendingEnemyParty();
				}
				return;
			}
			else {
				// 普通小兵：直接在箱庭斩杀销毁，不进入战斗
				Enemy->ExecuteByTechnique(this);
			}
		}

		if (DashElapsed >= DashDuration && !GetAcheronTechniquePresentation(GetMesh())) {
			FinishDashSlashTechnique();
		}
		return;
	}

	// 2. 流萤升空隐身态：贴地投影焦土陨击蝶翼法阵，亮度随倒计时推进从暗红平滑升至炽烈金橙
	if (bIsInAerialTechnique && !bIsDivingDown) {
		AerialElapsed += DeltaTime;
		const float CountdownProgress = FMath::Clamp(AerialElapsed / FMath::Max(0.1f, AerialMaxDuration), 0.0f, 1.0f);

		FVector GroundCenter = GetActorLocation() - FVector(0.f, 0.f, 84.f);
		FHitResult GroundHit;
		if (World->LineTraceSingleByChannel(GroundHit, GetActorLocation(), GetActorLocation() - FVector(0.f, 0.f, 400.f), ECC_Visibility))
			GroundCenter = GroundHit.ImpactPoint + FVector(0.f, 0.f, 3.5f);

		if (AerialDiveZoneWidgetComp != nullptr) {
			AerialDiveZoneWidgetComp->SetWorldLocation(GroundCenter);
			// 水平贴地且蝶翼正前方始终与当前视角/角色朝向对齐（Pitch=90 使 Widget 正面朝上）
			const float FacingYaw = IsValid(Controller) ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw;
			AerialDiveZoneWidgetComp->SetWorldRotation(FRotator(90.0f, FacingYaw + 180.0f, 0.0f));
			if (UFireflyDiveZoneWidget* ZoneWidget = Cast<UFireflyDiveZoneWidget>(AerialDiveZoneWidgetComp->GetUserWidgetObject()))
				ZoneWidget->UpdateCountdownVisual(CountdownProgress, AerialElapsed);
		}
		return;
	}

	// 3. 萨姆高空下踢砸地插值 + 金焰天降光柱与地面冲击波爆散
	if (bIsDivingDown) {
		DiveElapsed += DeltaTime;
		const float Alpha = FMath::Clamp(DiveElapsed / FMath::Max(0.05f, DiveDuration), 0.0f, 1.0f);
		const float EaseAlpha = Alpha * Alpha;
		if (GetMesh() != nullptr) {
			FVector MeshLoc = GetMesh()->GetRelativeLocation();
			MeshLoc.Z = FMath::Lerp(DiveStartMeshZ, DefaultMeshZ, EaseAlpha);
			GetMesh()->SetRelativeLocation(MeshLoc);
		}
		if (AerialDiveZoneWidgetComp != nullptr) {
			if (UFireflyDiveZoneWidget* ZoneWidget = Cast<UFireflyDiveZoneWidget>(AerialDiveZoneWidgetComp->GetUserWidgetObject()))
				ZoneWidget->UpdateImpactBurst(Alpha);
		}
		if (AerialDiveBeamWidgetComp != nullptr) {
			if (UFireflyDiveBeamWidget* BeamWidget = Cast<UFireflyDiveBeamWidget>(AerialDiveBeamWidgetComp->GetUserWidgetObject()))
				BeamWidget->SetBeamProgress(Alpha);
		}
		if (Alpha >= 1.0f) {
			FinishAerialDiveAndResolveEnemies();
		}
	}
}

void AExploreCharacter::AddMovementInput(FVector WorldDirection, float ScaleValue, bool bForce)
{
	// 突进、增益演出与流萤下砸期间均屏蔽移动输入（保留流萤升空瞄准期自由移动）
	if ((!bIsDashingTechnique && !bIsPlayingBuffTechnique && !bIsDivingDown) || bForce)
		Super::AddMovementInput(WorldDirection, ScaleValue, bForce);
}

void AExploreCharacter::HandleMove(const FInputActionValue& Value)
{
	//仅取控制器水平偏航角 Yaw(忽略抬头低头 Pitch，防止角色往天上或地下斜推)

	if (!IsExploreInputAllowed() || bIsPlayingBuffTechnique || bIsDivingDown || !IsValid(Controller))
		return;
	const FVector2D MoveAxis = Value.Get<FVector2D>();
	if (MoveAxis.IsNearlyZero())
		return;
	const FRotator YawRot(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
	const FVector ForwardDir = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
	const FVector RightDir = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);
	AddMovementInput(ForwardDir, MoveAxis.Y);
	AddMovementInput(RightDir, MoveAxis.X);
}

void AExploreCharacter::HandleLook(const FInputActionValue& Value)
{
	if (!IsExploreInputAllowed())
		return;
	const FVector2D LookAxis = Value.Get<FVector2D>();
	
	AddControllerYawInput(LookAxis.X * LookSensitivity);
    const float PitchSign = bInvertLookY ? 1.0f : -1.0f;
	AddControllerPitchInput(LookAxis.Y * LookSensitivity * PitchSign);
}

void AExploreCharacter::HandleMoveCompleted()
{
	SetSprinting(false);
}

void AExploreCharacter::HandleToggleWalkRun()
{
	ToggleWalkRun();
}

void AExploreCharacter::HandleSprintStarted()
{
	SetSprinting(true);
}

void AExploreCharacter::HandleSprintCompleted()
{
	SetSprinting(false);
}

void AExploreCharacter::HandleAttack()
{
	PerformExploreAttack();
}

void AExploreCharacter::HandleSwitchMember1()
{
	if (IsExploreInputAllowed())
		SwitchExploreMember(0);
}

void AExploreCharacter::HandleSwitchMember2()
{
	if (IsExploreInputAllowed())
		SwitchExploreMember(1);
}

void AExploreCharacter::HandleSwitchMember3()
{
	if (IsExploreInputAllowed())
		SwitchExploreMember(2);
}

void AExploreCharacter::HandleSwitchMember4()
{
	if (IsExploreInputAllowed())
		SwitchExploreMember(3);
}
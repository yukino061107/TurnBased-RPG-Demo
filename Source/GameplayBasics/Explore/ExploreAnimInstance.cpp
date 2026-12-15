#include "Explore/ExploreAnimInstance.h"
#include "GameFramework/CharacterMovementComponent.h"

void UExploreAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	// 先清空旧状态，确保新建或切人重建动画实例时不会残留脏数据
	ResetAnimationState();

	// 尝试获取并缓存所属的箱庭探索主角，开局第一帧即同步 MoveState 与当前速度
	CachedExploreCharacter = Cast<AExploreCharacter>(TryGetPawnOwner());
	if (IsValid(CachedExploreCharacter))
	{
		SyncFromExploreCharacter(CachedExploreCharacter);
	}
}

void UExploreAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	// 每次更新都以 TryGetPawnOwner() 为准；若尚未缓存或宿主切换了，实时刷新缓存引用
	APawn* OwnerPawn = TryGetPawnOwner();
	if (!IsValid(OwnerPawn))
	{
		CachedExploreCharacter = nullptr;
		ResetAnimationState();
		return;
	}

	if (CachedExploreCharacter != OwnerPawn)
	{
		CachedExploreCharacter = Cast<AExploreCharacter>(OwnerPawn);
	}

	// 在动画编辑器预览窗口或非 AExploreCharacter 宿主下，回退安全默认值不报错
	if (!IsValid(CachedExploreCharacter))
	{
		ResetAnimationState();
		return;
	}

	SyncFromExploreCharacter(CachedExploreCharacter);
}

void UExploreAnimInstance::ResetAnimationState()
{
	Speed = 0.0f;
	MoveState = EExploreMoveState::Run;
	bHasAcceleration = false;
	bShouldMove = false;
}

void UExploreAnimInstance::SyncFromExploreCharacter(AExploreCharacter* ExploreChar)
{
	if (!IsValid(ExploreChar))
	{
		ResetAnimationState();
		return;
	}

	// 1. 水平移动速率（只取 X/Y 平面大小，避免起跳或上下坡 Z 轴速度干扰 BlendSpace）
	Speed = ExploreChar->GetVelocity().Size2D();

	// 2. 直接镜像角色本体的三档移动状态（Walk / Run / Sprint），动画层不独立维护副本
	MoveState = ExploreChar->MoveState;

	// 3. 通过移动组件实时加速度判断玩家当前是否按住了移动键（切入战斗/UIOnly 停步时该值会立即归零）
	const UCharacterMovementComponent* MoveComp = ExploreChar->GetCharacterMovement();
	bHasAcceleration = IsValid(MoveComp) && !MoveComp->GetCurrentAcceleration().IsNearlyZero();

	// 4. 只有同时满足“有输入加速度”且“确实在向前移动（>3 cm/s）”才算有效移动，避免顶墙死锁起跑
	bShouldMove = bHasAcceleration && (Speed > 3.0f);
}

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Explore/ExploreCharacter.h"
#include "ExploreAnimInstance.generated.h"

class AExploreCharacter;

/**
 * 箱庭探索角色共用动画实例基类：
 * 为流萤、黄泉、风堇、开拓者等不同骨架的探索动画蓝图（ABP_Explore_*）提供统一的数据采集层，
 * 避免在每份动画蓝图的 EventGraph 中重复连线获取速度、加速度与移动档位。
 */
UCLASS(BlueprintType, Blueprintable)
class GAMEPLAYBASICS_API UExploreAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:

	// 角色当前水平移动速率（cm/s，忽略 Z 轴跳跃/下落速度），直接喂给一维混合空间 BS_Explore_* 的 Speed 轴（0 / 240 / 500 / 750）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Animation")
	float Speed = 0.0f;

	// 角色当前的探索移动档位（Walk=240 / Run=500 / Sprint=750），用于在状态机中阻止 Walk 慢走误触发跑步起跑/急停刹车动画
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Animation")
	EExploreMoveState MoveState = EExploreMoveState::Run;

	// 玩家当前是否有主动移动输入加速度（true=正在按住 WASD；false=已松开方向键或在战斗/UI模式下被刹停），用于触发刹车与打断刹车
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Animation")
	bool bHasAcceleration = false;

	// 角色是否处于“有输入且实际产生水平位移”的有效移动中（防止原地顶墙时反复触发起跑动画）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Explore|Animation")
	bool bShouldMove = false;

protected:

	// 动画实例初始化时触发（开局创建或按 1~4 切人调用 SetAnimInstanceClass 换新实例时都会立刻执行一次，确保首帧档位同步）
	virtual void NativeInitializeAnimation() override;

	// 每帧在游戏线程中采集角色最新移动状态（预览窗口无 Pawn 时安全回退默认值）
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	// 将所有暴露给动画蓝图的运行时字段复位为安全默认值（用于预览或宿主无效时防残留）
	void ResetAnimationState();

	// 从有效的箱庭主角同步速度、加速度与移动档位（同时供初始化与每帧更新复用）
	void SyncFromExploreCharacter(AExploreCharacter* ExploreChar);

	// 缓存当前所属的箱庭探索主角（使用 UPROPERTY(Transient) 受 GC 管理；若宿主变化会在每帧刷新时自动重绑）
	UPROPERTY(Transient)
	TObjectPtr<AExploreCharacter> CachedExploreCharacter = nullptr;
};

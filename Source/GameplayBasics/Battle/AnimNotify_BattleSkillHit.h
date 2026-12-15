#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AnimNotify_BattleSkillHit.generated.h"

// 战斗技能命中帧通知（挂在技能 AnimMontage 的刀刃/弹道接触帧上）
// 定位：当动作播到该帧时通知 ABattleUnit -> ABattleManager，在真正命中瞬间才结算伤害并触发敌方受击动画
UCLASS(DisplayName = "Battle Skill Hit (命中结算帧)")
class GAMEPLAYBASICS_API UAnimNotify_BattleSkillHit : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual FString GetNotifyName_Implementation() const override;

	virtual void Notify(
		USkeletalMeshComponent* MeshComp,
		UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};

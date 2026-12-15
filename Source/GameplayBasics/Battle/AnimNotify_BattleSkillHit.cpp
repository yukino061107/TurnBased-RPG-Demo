#include "Battle/AnimNotify_BattleSkillHit.h"
#include "Battle/BattleUnit.h"
#include "Components/SkeletalMeshComponent.h"

FString UAnimNotify_BattleSkillHit::GetNotifyName_Implementation() const
{
	return TEXT("BattleSkillHit");
}

void UAnimNotify_BattleSkillHit::Notify(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (MeshComp == nullptr)
	{
		return;
	}

	if (ABattleUnit* CasterUnit = Cast<ABattleUnit>(MeshComp->GetOwner()))
	{
		CasterUnit->NotifySkillHitImpact(Animation);
	}
}

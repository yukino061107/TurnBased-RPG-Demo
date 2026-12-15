#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "HyacineStaffNotifyState.generated.h"

class UStaticMesh;

// 风堇秘技的持杖时段。随动画结束或中断清理，只负责表现。
UCLASS(meta=(DisplayName="Hyacine Technique Staff"))
class GAMEPLAYBASICS_API UHyacineStaffNotifyState : public UAnimNotifyState
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category="Staff")
    TObjectPtr<UStaticMesh> StaffMesh;

    virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
        float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
    virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
        const FAnimNotifyEventReference& EventReference) override;
};

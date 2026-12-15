#include "HyacineStaffNotifyState.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

namespace
{
    const FName StaffTag(TEXT("HyacineTechniqueStaff"));
    const FName Wrist(TEXT("Right-wrist"));
    const FName IndexBase(TEXT("IndexFinger1_R"));
    const FName LittleBase(TEXT("LittleFinger1_R"));

    void RemoveStaff(USkeletalMeshComponent* Mesh)
    {
        if (!IsValid(Mesh)) return;
        // 通知对象会被多个实例共用，按当前角色的挂接关系查找。
        TArray<USceneComponent*> Children;
        Mesh->GetChildrenComponents(false, Children);
        for (USceneComponent* Child : Children)
        {
            if (IsValid(Child) && Child->ComponentHasTag(StaffTag))
                Child->DestroyComponent();
        }
    }
}

void UHyacineStaffNotifyState::NotifyBegin(USkeletalMeshComponent* MeshComp,
    UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
    Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
    if (!IsValid(MeshComp) || !IsValid(StaffMesh.Get()) || !IsValid(MeshComp->GetOwner())
        || !MeshComp->DoesSocketExist(Wrist) || !MeshComp->DoesSocketExist(IndexBase)
        || !MeshComp->DoesSocketExist(LittleBase)) return;

    RemoveStaff(MeshComp);
    const FVector I = MeshComp->GetSocketLocation(IndexBase);
    const FVector L = MeshComp->GetSocketLocation(LittleBase);
    const FVector Mid = (I + L) * 0.5;
    const FVector Axis = (I - L).GetSafeNormal();
    const FVector Palm = FVector::CrossProduct(Mid - MeshComp->GetSocketLocation(Wrist), Axis).GetSafeNormal();
    if (Axis.IsNearlyZero() || Palm.IsNearlyZero()) return;

    UStaticMeshComponent* Prop = NewObject<UStaticMeshComponent>(MeshComp->GetOwner(), NAME_None, RF_Transient);
    if (!IsValid(Prop)) return;
    Prop->ComponentTags.Add(StaffTag);
    Prop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Prop->SetGenerateOverlapEvents(false);
    Prop->SetCanEverAffectNavigation(false);
    Prop->SetStaticMesh(StaffMesh.Get());
    // 在组件坐标中重建 V2 握点，抵消腕骨继承的十倍缩放。
    const FTransform& Component = MeshComp->GetComponentTransform();
    const FVector LocalAxis = Component.InverseTransformVectorNoScale(Axis);
    const FVector LocalGrip = Component.InverseTransformPosition(Mid)
        + Component.InverseTransformVectorNoScale(Palm) * 3.4 + LocalAxis * 0.6;
    const FTransform Grip(FQuat::FindBetweenNormals(FVector::UpVector, LocalAxis), LocalGrip, FVector(1.13));
    Prop->SetupAttachment(MeshComp, Wrist);
    Prop->SetRelativeTransform(Grip.GetRelativeTransform(MeshComp->GetSocketTransform(Wrist, RTS_Component)));
    Prop->RegisterComponent();
}

void UHyacineStaffNotifyState::NotifyEnd(USkeletalMeshComponent* MeshComp,
    UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
    RemoveStaff(MeshComp);
    Super::NotifyEnd(MeshComp, Animation, EventReference);
}

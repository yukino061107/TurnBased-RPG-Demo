#pragma once

//技能配置类

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Data/BattleTypes.h"
#include "SkillDataAsset.generated.h"

class UTexture2D;  //2D图片纹理
class UAnimMontage;  //动画蒙太奇

UCLASS(BlueprintType)
class GAMEPLAYBASICS_API USkillDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	//Basic  基础信息分类
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Basic")
	FText SkillName;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Basic")
	FText Description;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Basic")
	TObjectPtr<UTexture2D> SkillIcon = nullptr;  //技能图标纹理

	//技能底部极简标签（如“单攻”“弹射”“扩散”“回复”“强化”；留空时由 UI 按效果与目标类型自动推断）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Basic")
	FText SkillTag;

	//Combat  核心战斗数值分类
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	ESkillTargetType TargetType = ESkillTargetType::SingleEnemy;   //技能目标选择范围
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	ESkillEffectType EffectType = ESkillEffectType::Damage;  //技能效果类型
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	int32 SkillPointDelta = 0;  //战技点变化量
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	float EnergyGain = 20.0f;   //终结技能量获取
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	float Multiplier = 1.0f;  //伤害或治疗倍率(乘区)

	//Buff分类
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff")
	bool bAppliesBuff = false;  //是否施加buff
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff")
	FBuffInstance BuffToApply;  //具体的Buff配置面板
	
	//Visual 分类
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual")
	TObjectPtr<UAnimMontage> SkillMontage = nullptr;  //战技动画

	//攻击命中结算延迟（秒）：
	// > 0 时按指定秒数在挥击命中瞬间结算伤害并触发目标受击；
	// = 0 时优先等待蒙太奇里的 AnimNotify_BattleSkillHit 精确命中帧，若蒙太奇未插通知则自动按 FallbackImpactRatio 兜底触发
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "0.0"))
	float HitImpactDelay = 0.0f;

	//未填 HitImpactDelay 且蒙太奇未插命中通知时，默认在蒙太奇总时长的该比例处触发受击与扣血（默认 0.40 = 40% 挥中位置）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual", meta = (ClampMin = "0.05", ClampMax = "0.95"))
	float FallbackImpactRatio = 0.40f;
};
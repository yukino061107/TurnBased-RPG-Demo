#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Data/BattleTypes.h"
#include "BattleUnitDataAsset.generated.h"

class UTexture2D;
class USkillDataAsset;
class USkeletalMesh;
class UAnimInstance;
class UAnimMontage;
class UAnimSequence;

UCLASS(BlueprintType)
class GAMEPLAYBASICS_API UBattleUnitDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	//Identity  身份分类
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	FText UnitName;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	EBattleTeam DefaultTeam = EBattleTeam::Ally;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	TObjectPtr<UTexture2D> Portrait = nullptr;  //角色/怪物头像纹理，用于底部状态栏半身像展示

	//左上角行动条专用头像（可选；未配置时自动回退使用 Portrait）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	TObjectPtr<UTexture2D> TurnOrderPortrait = nullptr;

	//角色属性徽记图标（可选；用于战斗右下角技能底部标签胶囊，如火/雷/风/虚数）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	TObjectPtr<UTexture2D> ElementIcon = nullptr;

	//首次点击终结技时的全屏立绘插画（可选；触发终结技预约时全屏闪现 0.9 秒后再自然转入 3D 二次确认画面）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	TObjectPtr<UTexture2D> UltimateSplashTexture = nullptr;

	//终结技全屏立绘专属主题辉光色（用于斜切光束、标题底边与飘散星屑配色，如星=璨金、流萤=翠金、黄泉=绯紫、风堇=青虹）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	FLinearColor UltimateThemeColor = FLinearColor(1.0f, 0.82f, 0.34f, 1.0f);

	//Stats 基础面板属性分类
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats", meta = (ClampMin = "1.0"))
	float MaxHP = 100.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats", meta = (ClampMin = "1.0"))
	float BaseAttack = 20.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats", meta = (ClampMin = "1.0"))
	float BaseDefense = 10.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats",meta = (ClampMin = "1.0"))
	float BaseSpeed = 100.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats", meta = (ClampMin = "1.0"))
	float MaxEnergy = 100.0f;

	//Skills 技能槽分类
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skills")
	TObjectPtr<USkillDataAsset> NormalAttackSkill = nullptr;  //普攻配置
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skills")
	TObjectPtr<USkillDataAsset> CombatSkill = nullptr; //战技配置
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skills")
	TObjectPtr<USkillDataAsset> UltimateSkill = nullptr; //终结技配置

	//visual 分类
	
	//单位使用的3D骨骼网格体模型
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual")
	TObjectPtr<USkeletalMesh> SkeletalMesh = nullptr; 


	//箱庭探索专用骨骼网格体
	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category = "Visual|Explore")
	TObjectPtr<USkeletalMesh> ExploreSkeletalMesh = nullptr;

	//箱庭探索专用动画蓝图
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual|Explore")
	TSubclassOf<UAnimInstance> ExploreAnimBlueprintClass;

	// 探索形态独立配置。例如流萤在箱庭中使用自己的图标，进战后仍可使用机甲。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|HUD")
	TObjectPtr<UTexture2D> ExploreNormalIcon = nullptr;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|HUD")
	TObjectPtr<UTexture2D> ExploreTechniqueIcon = nullptr;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|HUD")
	TObjectPtr<UTexture2D> ExploreUltimateIcon = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|HUD")
	FText ExploreNormalElement;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|HUD")
	FText ExploreTechniqueTag;

	// -------------------- 箱庭秘技配置（按 E 消耗秘技点发动） --------------------

	// 秘技行为原型（留为 None 时，C++ 会按默认 4 人阵容名自动兜底：星/风堇=增益，黄泉=突进斩杀，流萤=升空砸地）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Technique")
	EExploreTechniqueType TechniqueType = EExploreTechniqueType::None;

	// 秘技动作蒙太奇（可选：如星/风堇祈祷动作、黄泉拔刀突进动作、萨姆空中下踢动作）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Technique")
	TObjectPtr<UAnimMontage> TechniqueMontage = nullptr;

	// 增益型秘技（BuffOnBattleStart）进入战斗后施加给全体我方的 Buff
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Technique")
	FBuffInstance TechniqueStartBuff;

	// 攻击型秘技（黄泉精英进战 / 流萤砸地进战）开场对敌方全体造成的微量伤害比例（按敌方最大生命值，默认 12%）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Technique", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float TechniqueOpeningDamageRatio = 0.12f;

	// 突进斩杀型（黄泉）前冲距离（cm）与路径扫描半径（cm）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Technique", meta = (ClampMin = "100.0"))
	float TechniqueDashDistance = 520.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Technique", meta = (ClampMin = "40.0"))
	float TechniqueDashRadius = 115.0f;

	// 升空砸地型（流萤/萨姆）地面圆形攻击范围半径（cm）与最大升空持续时间（秒）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Technique", meta = (ClampMin = "120.0"))
	float TechniqueDiveRadius = 420.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|Technique", meta = (ClampMin = "1.0"))
	float TechniqueAerialMaxDuration = 6.0f;

	//回合战斗常态动画蓝图
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual|Battle")
	TSubclassOf<UAnimInstance> AnimBlueprintClass;

	//终结技变身后的二阶段骨骼网格体
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual|UltimateForm")
	TObjectPtr<USkeletalMesh> UltimateTransformedMesh = nullptr;

	//终结技变身形态专用动画蓝图
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual|UltimateForm")
	TSubclassOf<UAnimInstance> UltimateAnimBlueprintClass;

	//开大变身二阶段后，是否在本场战斗剩余回合内持续保持二阶段外观
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual|UltimateForm")
	bool bPersistUltimateFormInBattle = true;

	//受到攻击且仍存活时播放的受击反应蒙太奇
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual|Animation")
	TObjectPtr<UAnimMontage> HitReactMontage = nullptr;

	//阵亡时播放的倒地/退场蒙太奇
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual|Animation")
	TObjectPtr<UAnimMontage> DeathMontage = nullptr;

	//战技准备姿势蒙太奇（可选）：玩家首次按 E 选中战技时播放并在末端保持姿势（需关闭蒙太奇的 Auto Blend Out）
	//例如：萨姆配置 AM_Sam_Prepare（A_Sam_NormalToSkill），星配置 AM_Stelle_Battle_NormalToSkill
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual|Animation")
	TObjectPtr<UAnimMontage> CombatSkillPrepareMontage = nullptr;

	//战技待机循环呼吸动画（可选）：当 CombatSkillPrepareMontage 播完进入 Ready 态后自动无缝循环播放，直到确认释放或按 Q 取消
	//例如：星配置 A_Stelle_Battle_SkillIdle（左侧垂持礼帽循环呼吸）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual|Animation")
	TObjectPtr<UAnimSequence> CombatSkillIdleAnim = nullptr;

	//取消战技复位过渡蒙太奇（可选）：从战技态按 Q 退回普攻态时播放，播完自动混出回普攻待机
	//例如：星配置 AM_Stelle_Battle_SkillToNormal（举帽重新戴回头顶）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual|Animation")
	TObjectPtr<UAnimMontage> CombatSkillCancelMontage = nullptr;

	//战况详情面板（敌我双方正面特写）专用展示待机动画（可选，完全独立于战斗内普攻待机与战技姿势，绝不混用）
	//例如：星配置 A_Stelle_Detail_Idle（端正面向镜头、双手自然垂落、礼帽正戴头顶）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual|Animation")
	TObjectPtr<UAnimSequence> DetailInspectIdleAnim = nullptr;
};

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "Data/BattleTypes.h"
#include "GameplayGameInstance.generated.h"


class UBattleUnitDataAsset;

//箱庭秘技点变化时广播（供 ExploreHUDWidget 实时刷新 5 颗菱形点与数字）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTechniquePointsChanged, int32, CurrentPoints, int32, MaxPoints);

//箱庭待生效秘技 Buff 列表变化时广播（供 ExploreHUDWidget 在buff类角色头像左侧显示或隐藏发光秘技 Buff 图标）
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPendingTechniqueBuffsChanged);

/**
 * 全局游戏实例（整个游戏进程的“持久化行李箱”）：
 * 只要游戏没关闭，跨关卡或同关反复遇敌时里面的阵容和战绩都不会丢失。
 */

UCLASS(BlueprintType,Blueprintable)
class GAMEPLAYBASICS_API UGameplayGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:

	//Game|Party 我方固定阵容配置
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Game|Party")  //我方默认出战的4人小队档案表
	TArray<TObjectPtr<UBattleUnitDataAsset>> AllyPartyData;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Game|Party")    //当前遇敌暂存的敌方阵容表(箱庭中攻击敌人，附带的怪物)
	TArray<TObjectPtr<UBattleUnitDataAsset>> PendingEnemyParty;

	
	//Game|Explore 箱庭探索与结算记录
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Game|Explore")  //箱庭探索时当前所选角色下表
	int32 ActiveExploreMemberIndex = 0;

	//箱庭探索共享秘技点上限与当前值（默认满 5 点，后续释放秘技时扣减，跨遇敌保留）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Game|Explore", meta = (ClampMin = "1", ClampMax = "5"))
	int32 MaxTechniquePoints = 5;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Game|Explore")
	int32 CurrentTechniquePoints = 5;

	//箱庭增益型秘技（如星、风堇）暂存的开场 Buff，进战时自动施加给全体我方并清空
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Game|Explore")
	TArray<FBuffInstance> PendingBattleStartBuffs;

	//已激活箱庭增益秘技的角色列表（供 ExploreHUDWidget 在对应角色行左侧展示发光 Buff 图标，进战消费后清空）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Game|Explore")
	TSet<TObjectPtr<UBattleUnitDataAsset>> ActiveTechniqueBuffCasters;

	//箱庭攻击型秘技（黄泉精英进战 / 流萤砸地进战）暂存的开场敌方全体伤害比例（按敌方 MaxHP），进战开场自动结算并清零
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Game|Explore")
	float PendingOpeningEnemyDamageRatio = 0.0f;

	//箱庭秘技点变更委托
	UPROPERTY(BlueprintAssignable, Category = "Game|Explore")
	FOnTechniquePointsChanged OnTechniquePointsChanged;

	//箱庭待生效秘技 Buff 变更委托
	UPROPERTY(BlueprintAssignable, Category = "Game|Explore")
	FOnPendingTechniqueBuffsChanged OnPendingTechniqueBuffsChanged;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Game|Battle")  //战斗的胜负结果
	EBattleResult LastBattleResult = EBattleResult::None;

	//跨场记忆玩家的战斗二倍速偏好（例如上一场开启了 2x 加速，下场开战自动延续；返回箱庭时由控制器强制复位为 1x）
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Game|Battle")
	bool bPreferredDoubleSpeed = false;

	//跨场记忆玩家的自动战斗偏好（例如上一场开启了自动战斗，下场开战自动延续）
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Game|Battle")
	bool bPreferredAutoBattle = false;

	//记录我方各角色在探索/战后同步的剩余血量比例（0~1，未记录时默认满血 1.0，供探索 HUD 血条显示）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Game|Party")
	TMap<TObjectPtr<UBattleUnitDataAsset>, float> PartyHealthRatios;



public:

	//设置我方出战阵容
	UFUNCTION(BlueprintCallable, Category = "Game|Party")
	void SetAllyParty(const TArray<UBattleUnitDataAsset*>& InAllyParty);

	//获取我方出战阵容裸指针数组
	UFUNCTION(BlueprintPure, Category = "Game|Party")
	TArray<UBattleUnitDataAsset*> GetAllyParty() const;

	//写入即将开打的敌方阵容
	UFUNCTION(BlueprintCallable, Category = "Game|Party")
	void SetPendingEnemyParty(const TArray<UBattleUnitDataAsset*>& InEnemyParty);

	//读取待开战的敌方阵容裸指针数组
	UFUNCTION(BlueprintPure, Category = "Game|Party")
	TArray<UBattleUnitDataAsset*> GetPendingEnemyParty()const;

	//清空待开战敌方阵容(战斗结束切回箱庭时清空)
	UFUNCTION(BlueprintCallable, Category = "Game|Party")
	void ClearPendingEnemyParty();

	//设置箱庭当前领队下标
	UFUNCTION(BlueprintCallable, Category = "Game|Explore")
	void SetActiveExploreMemberIndex(int32 NewIndex);

	//获取箱庭当前领队角色的档案资产
	UFUNCTION(BlueprintPure, Category = "Game|Explore")
	UBattleUnitDataAsset* GetActiveExploreMemberUnitData()const;

	//记录最近一场战斗的胜负结果
	UFUNCTION(BlueprintCallable, Category = "Game|Battle")
	void SetLastBattleResult(EBattleResult InResult);

	//写入某位我方角色的血量比例（战斗结束返回箱庭时由控制器同步，确保探索 HUD 与战斗血量一致）
	UFUNCTION(BlueprintCallable, Category = "Game|Party")
	void SetPartyMemberHealthRatio(UBattleUnitDataAsset* UnitData, float HealthRatio);

	//读取某位我方角色的血量比例（未进战记录过时默认返回 1.0 满血）
	UFUNCTION(BlueprintPure, Category = "Game|Party")
	float GetPartyMemberHealthRatio(const UBattleUnitDataAsset* UnitData) const;

	//获取/设置当前箱庭共享秘技点（0 ~ MaxTechniquePoints）
	UFUNCTION(BlueprintPure, Category = "Game|Explore")
	int32 GetTechniquePoints() const { return FMath::Clamp(CurrentTechniquePoints, 0, MaxTechniquePoints); }

	UFUNCTION(BlueprintCallable, Category = "Game|Explore")
	void SetTechniquePoints(int32 NewPoints);

	//尝试消耗指定数量的箱庭秘技点（不足返回 false）
	UFUNCTION(BlueprintCallable, Category = "Game|Explore")
	bool ConsumeTechniquePoints(int32 Cost = 1);

	//添加一条待进战生效的箱庭秘技 Buff（按 BuffName 去重，同时记录施放者供探索 HUD 显示图标）
	UFUNCTION(BlueprintCallable, Category = "Game|Explore")
	void AddPendingBattleStartBuff(const FBuffInstance& InBuff, UBattleUnitDataAsset* CasterData = nullptr);

	//查询某位角色当前是否有已激活的箱庭秘技 Buff（供 ExploreHUDWidget 判断是否亮起左侧图标）
	UFUNCTION(BlueprintPure, Category = "Game|Explore")
	bool HasPendingTechniqueBuffFor(const UBattleUnitDataAsset* CasterData) const;

	//写入/累加开场敌方全体微量伤害比例（钳制在 0~0.5）
	UFUNCTION(BlueprintCallable, Category = "Game|Explore")
	void SetPendingOpeningEnemyDamageRatio(float InRatio);

	//进战失败回滚时仅清空攻击型秘技的开场伤害缓存（保留星/风堇已消耗秘技点获得的开场 Buff）
	UFUNCTION(BlueprintCallable, Category = "Game|Explore")
	void ClearPendingOpeningEnemyDamage();

	//进战时一次性取出并清空全部秘技开场效果
	void ConsumePendingTechniqueBattleEffects(TArray<FBuffInstance>& OutStartBuffs, float& OutOpeningDamageRatio);
};
#include "Explore/GameplayGameInstance.h"
#include "Data/BattleUnitDataAsset.h"

//设置我方出战阵容
void UGameplayGameInstance::SetAllyParty(const TArray<UBattleUnitDataAsset*>& InAllyParty)
{
	AllyPartyData.Reset();
	for (auto Ally : InAllyParty) {
		if (Ally == nullptr)
			continue;
		AllyPartyData.Add(Ally);
	}
	SetActiveExploreMemberIndex(ActiveExploreMemberIndex);
}

//获取我方出战阵容裸指针数组
TArray<UBattleUnitDataAsset*> UGameplayGameInstance::GetAllyParty() const
{
	TArray<UBattleUnitDataAsset*> Result;
	for (auto Ally : AllyPartyData) {
		if (Ally == nullptr || !IsValid(Ally))
			continue;
		Result.Add(Ally.Get());
	}
	return Result;
}

//写入即将开打的敌方阵容
void UGameplayGameInstance::SetPendingEnemyParty(const TArray<UBattleUnitDataAsset*>& InEnemyParty)
{
	PendingEnemyParty.Reset();
	for (auto Enemy : InEnemyParty) {
		if (Enemy == nullptr)
			continue;
		PendingEnemyParty.Add(Enemy);
	}
}

//读取待开战的敌方阵容裸指针数组
TArray<UBattleUnitDataAsset*> UGameplayGameInstance::GetPendingEnemyParty() const
{
	TArray<UBattleUnitDataAsset*> Result;
	for (auto Enemy : PendingEnemyParty) {
		if (Enemy == nullptr || !IsValid(Enemy))
			continue;
		Result.Add(Enemy.Get());
	}
	return Result;
}

//清空待开战敌方阵容(战斗结束切回箱庭时清空)
void UGameplayGameInstance::ClearPendingEnemyParty()
{
	PendingEnemyParty.Reset();
}

//设置箱庭当前领队下标
void UGameplayGameInstance::SetActiveExploreMemberIndex(int32 NewIndex)
{
	if (AllyPartyData.IsEmpty()) {
		ActiveExploreMemberIndex = 0;
		return;
	}
	ActiveExploreMemberIndex = FMath::Clamp(NewIndex, 0, AllyPartyData.Num() - 1);
}

//获取箱庭当前领队角色的档案资产
UBattleUnitDataAsset* UGameplayGameInstance::GetActiveExploreMemberUnitData() const
{
	if (AllyPartyData.IsValidIndex(ActiveExploreMemberIndex))
		return AllyPartyData[ActiveExploreMemberIndex].Get();
	return nullptr;
}

//记录最近一场战斗的胜负结果
void UGameplayGameInstance::SetLastBattleResult(EBattleResult InResult)
{
	LastBattleResult = InResult;
}

void UGameplayGameInstance::SetPartyMemberHealthRatio(UBattleUnitDataAsset* UnitData, float HealthRatio)
{
	if (!IsValid(UnitData))
		return;
	PartyHealthRatios.Add(UnitData, FMath::Clamp(HealthRatio, 0.0f, 1.0f));
}

float UGameplayGameInstance::GetPartyMemberHealthRatio(const UBattleUnitDataAsset* UnitData) const
{
	if (!IsValid(UnitData))
		return 1.0f;
	if (const float* Found = PartyHealthRatios.Find(const_cast<UBattleUnitDataAsset*>(UnitData)))
		return FMath::Clamp(*Found, 0.0f, 1.0f);
	return 1.0f;
}

void UGameplayGameInstance::SetTechniquePoints(int32 NewPoints)
{
	const int32 ClampedMax = FMath::Max(1, MaxTechniquePoints);
	const int32 ClampedVal = FMath::Clamp(NewPoints, 0, ClampedMax);
	if (CurrentTechniquePoints != ClampedVal) {
		CurrentTechniquePoints = ClampedVal;
		OnTechniquePointsChanged.Broadcast(CurrentTechniquePoints, ClampedMax);
	}
}

bool UGameplayGameInstance::ConsumeTechniquePoints(int32 Cost)
{
	if (Cost <= 0)
		return true;
	if (CurrentTechniquePoints < Cost)
		return false;
	SetTechniquePoints(CurrentTechniquePoints - Cost);
	return true;
}

void UGameplayGameInstance::AddPendingBattleStartBuff(const FBuffInstance& InBuff, UBattleUnitDataAsset* CasterData)
{
	if (IsValid(CasterData))
		ActiveTechniqueBuffCasters.Add(CasterData);

	bool bUpdated = false;
	for (FBuffInstance& Existing : PendingBattleStartBuffs) {
		if (Existing.BuffName.EqualTo(InBuff.BuffName) && Existing.StatType == InBuff.StatType) {
			Existing = InBuff;
			bUpdated = true;
			break;
		}
	}
	if (!bUpdated)
		PendingBattleStartBuffs.Add(InBuff);

	OnPendingTechniqueBuffsChanged.Broadcast();
}

bool UGameplayGameInstance::HasPendingTechniqueBuffFor(const UBattleUnitDataAsset* CasterData) const
{
	if (!IsValid(CasterData))
		return false;
	return ActiveTechniqueBuffCasters.Contains(const_cast<UBattleUnitDataAsset*>(CasterData));
}

void UGameplayGameInstance::SetPendingOpeningEnemyDamageRatio(float InRatio)
{
	PendingOpeningEnemyDamageRatio = FMath::Clamp(FMath::Max(PendingOpeningEnemyDamageRatio, InRatio), 0.0f, 0.5f);
}

void UGameplayGameInstance::ClearPendingOpeningEnemyDamage()
{
	PendingOpeningEnemyDamageRatio = 0.0f;
}

void UGameplayGameInstance::ConsumePendingTechniqueBattleEffects(TArray<FBuffInstance>& OutStartBuffs, float& OutOpeningDamageRatio)
{
	OutStartBuffs = MoveTemp(PendingBattleStartBuffs);
	PendingBattleStartBuffs.Reset();
	const bool bHadCasters = !ActiveTechniqueBuffCasters.IsEmpty();
	ActiveTechniqueBuffCasters.Reset();
	OutOpeningDamageRatio = PendingOpeningEnemyDamageRatio;
	PendingOpeningEnemyDamageRatio = 0.0f;
	if (bHadCasters)
		OnPendingTechniqueBuffsChanged.Broadcast();
}
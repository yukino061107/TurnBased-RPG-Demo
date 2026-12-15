#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BattleUnitFeedbackWidgets.generated.h"

class UBorder;
class UProgressBar;
class UTextBlock;

/**
 * 敌方头顶精致悬浮血条（带白色/淡黄扣血残影条 + Buff 数量角标，贴近崩铁原版怪物血条质感）。
 */
UCLASS(BlueprintType, Blueprintable)
class GAMEPLAYBASICS_API UBattleUnitOverheadWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 立即刷新目标血量百分比与 Buff 数量（红条瞬减，残影条在 Tick 中平滑追上）
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void UpdateHealthBar(float InCurrentHP, float InMaxHP, int32 BuffCount);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> Progress_Trail = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> Progress_HP = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Text_BuffBadge = nullptr;

	float TargetPercent = 1.0f;
	float TrailPercent = 1.0f;
	bool bInitializedPercent = false;
};

/**
 * 战斗目标胸口锁定准星（复刻原版崩铁红橙科技双环 + 旋转四向缺口瞄准框 + 呼吸缩放）。
 * 支持主目标（Primary，醒目大红环）与群攻/扩散副目标（Secondary，精致橙环）。
 */
UCLASS(BlueprintType, Blueprintable)
class GAMEPLAYBASICS_API UBattleTargetReticleWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Mode: 0 = 隐藏, 1 = 副目标（群攻波及）, 2 = 主锁定目标；bIsAllyTarget = true 时显示崩铁青蓝色友方准星
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void SetReticleMode(int32 InMode, bool bIsAllyTarget = false);

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled
	) const override;

	int32 ReticleMode = 0;
	bool bAllyTheme = false;
	float AnimTime = 0.0f;
};

/**
 * 3D 空间弹跳伤害 / 暴击 / 治疗飘字控件（挂载在临时 Screen 空间 WidgetComponent 上，播完自动淡出）。
 */
UCLASS(BlueprintType, Blueprintable)
class GAMEPLAYBASICS_API UBattleFloatingTextWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 配置飘字内容与风格（bIsHeal = 亮绿治疗；bIsHeavy = 高额/暴击金橙放大；否则为锐利亮白伤害）
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void SetupFloatingNumber(float Amount, bool bIsHeal, bool bIsHeavy);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Text_Value = nullptr;

	float Elapsed = 0.0f;
	float Lifetime = 0.88f;
	float BaseFontScale = 1.0f;
	float DriftX = 0.0f;
};

/**
 * 敌方单位阵亡倒地后的“崩铁风灵光粒子消散”特效控件
 * 由 ABattleUnit::BeginDeathDissolve 在角色倒地定格瞬间挂载，0.85 秒内向上飘散青金光屑并淡出。
 */
UCLASS()
class GAMEPLAYBASICS_API UBattleDeathDissolveWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;

	struct FMote
	{
		float XNorm = 0.0f;
		float YStart = 0.0f;
		float RiseDist = 100.0f;
		float DriftX = 0.0f;
		float Size = 6.0f;
		float Delay = 0.0f;
		FLinearColor Color = FLinearColor::White;
	};

	TArray<FMote> Motes;
	float Elapsed = 0.0f;
	float Duration = 0.85f;
};

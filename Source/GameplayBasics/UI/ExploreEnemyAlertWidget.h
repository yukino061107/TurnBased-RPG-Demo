#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Explore/ExploreEnemy.h"
#include "ExploreEnemyAlertWidget.generated.h"

class UImage;
class UProgressBar;
class UTextBlock;
class UMaterialInstanceDynamic;

// 箱庭怪物头顶警戒 UI 基类（挂载于 AExploreEnemy 的头顶 WidgetComponent）
// 定位：展示“靠近警戒读条（圆形进度圈） -> 满格弹出红色感叹号并追击”的头顶提示表现
UCLASS(BlueprintType, Blueprintable)
class GAMEPLAYBASICS_API UExploreEnemyAlertWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 圆形进度条图片（推荐绑定带 RadialProgress 材质的 UImage，通过 AlertPercentParamName 控制 0~1 进度）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_AlertRing = nullptr;

	// 可选备用线性进度条（若暂未制作圆形材质，在 UMG 中放置同名 ProgressBar 也可直接生效）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ProgressBar_Alert = nullptr;

	// 警戒蓄满进入追击时弹出的红色感叹号文本（例如 "!"）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Txt_AlertExclamation = nullptr;

	// 可选感叹号图标（若希望用贴图代替文字 "!"，在 UMG 中放置同名 Image 即可）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_AlertExclamation = nullptr;

	// 圆形进度材质中控制 0~1 填充进度的标量参数名
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|AlertUI")
	FName AlertPercentParamName = TEXT("Percent");

	// 警戒读条起始颜色（刚发现玩家）与临近满格颜色
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|AlertUI")
	FLinearColor AlertStartColor = FLinearColor(1.0f, 0.85f, 0.15f, 1.0f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|AlertUI")
	FLinearColor AlertFullColor = FLinearColor(1.0f, 0.2f, 0.12f, 1.0f);

	// 进入 Chasing 弹出感叹号瞬间的最大缩放倍率与回弹速度
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|AlertUI", meta = (ClampMin = "1.0"))
	float PopInitialScale = 1.65f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Explore|AlertUI", meta = (ClampMin = "1.0"))
	float PopRecoverSpeed = 10.0f;

	// 由 AExploreEnemy 在状态变化或警戒 Tick 时驱动刷新
	UFUNCTION(BlueprintCallable, Category = "Explore|AlertUI")
	void RefreshAlertVisual(EExploreEnemyAlertState NewState, float AlertProgress);

	// 蓝图表现钩子：满格弹出感叹号瞬间触发（可播放提示音或 UMG 额外动效）
	UFUNCTION(BlueprintImplementableEvent, Category = "Explore|AlertUI")
	void BP_OnExclamationPopped();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	void BuildDefaultAlertLayout();

private:
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Txt_AlertQuestion = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> Panel_AlertFillContainer = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> AlertRingMID = nullptr;

	EExploreEnemyAlertState CachedState = EExploreEnemyAlertState::Idle;
	float CurrentPopScale = 1.0f;
	bool bIsPopAnimating = false;
};

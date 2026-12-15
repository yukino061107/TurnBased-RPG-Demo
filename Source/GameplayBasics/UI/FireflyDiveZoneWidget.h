#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "FireflyDiveZoneWidget.generated.h"

class UImage;
class UTexture2D;

/**
 * 流萤「Δ指令 - 焦土陨击」地面范围法阵控件（挂载在 World 空间 WidgetComponent 上贴地投影）。
 * 1:1 复刻原版动态视觉：
 *  - 柔和暗红焦土领域底晕（无硬边）
 *  - 中央对称蝶翼徽记随倒计时从暗红升温至耀眼金黄
 *  - 外圈发光倒计时光弧从正上方 12 点钟方向向左右对称展开，直至正下方 6 点钟合拢闭环
 *  - 外围环绕流动的炽焰气流弧带 + 下落瞬间的金焰冲击波扩散
 */
UCLASS(BlueprintType, Blueprintable)
class GAMEPLAYBASICS_API UFireflyDiveZoneWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 根据倒计时进度（0.0 = 刚升空暗红，1.0 = 即将合拢最亮）与流逝时间实时驱动光弧与亮度
	UFUNCTION(BlueprintCallable, Category = "Explore|Technique")
	void UpdateCountdownVisual(float Progress, float ElapsedSeconds);

	// 兼容旧接口：仅传入 Progress
	UFUNCTION(BlueprintCallable, Category = "Explore|Technique")
	void UpdateCountdownBrightness(float Progress);

	// 下落砸地瞬间触发爆亮冲击波（BurstAlpha: 0.0 -> 1.0）
	UFUNCTION(BlueprintCallable, Category = "Explore|Technique")
	void UpdateImpactBurst(float BurstAlpha);

protected:
	virtual void NativeOnInitialized() override;
	virtual int32 NativePaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled
	) const override;

	UPROPERTY(Transient)
	TObjectPtr<UImage> Img_DiveEmblem = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> DiveZoneTexture = nullptr;

	// 当前倒计时进度（0..1）
	float CurrentProgress = 0.0f;

	// 累计运行秒数（驱动外圈炽焰气流弧线旋转与微脉冲）
	float CurrentElapsed = 0.0f;

	// 砸地冲击波进度（< 0 表示未处于砸地爆裂阶段，0..1 表示爆裂扩散中）
	float ImpactBurstAlpha = -1.0f;
};

/**
 * 流萤「Δ指令 - 焦土陨击」下落瞬间天降金焰光柱控件（挂载在竖直面向相机的 World 空间 WidgetComponent 上）。
 * 复刻原版 00:06 -> 00:07 耀眼金黄火焰光柱从天砸下并迅速爆散的视觉冲击。
 */
UCLASS(BlueprintType, Blueprintable)
class GAMEPLAYBASICS_API UFireflyDiveBeamWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Alpha: 0.0（光柱劈下瞬间最粗最亮） -> 1.0（收束消散）
	UFUNCTION(BlueprintCallable, Category = "Explore|Technique")
	void SetBeamProgress(float InAlpha);

protected:
	virtual int32 NativePaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled
	) const override;

	float BeamAlpha = 0.0f;
};

/**
 * 箱庭普攻接触命中瞬间的打击爆发特效控件（Screen 空间临时挂载在受击怪物胸口，0.26 秒爆发消散）。
 * 绘制炽白十字斩击星芒 + 放射火花 + 扩张冲击光环，增强先手攻击接触反馈。
 */
UCLASS(BlueprintType, Blueprintable)
class GAMEPLAYBASICS_API UExploreHitVFXWidget : public UUserWidget
{
	GENERATED_BODY()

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

	float Elapsed = 0.0f;
	float Duration = 0.28f;
};

/**
 * 星「即兴！独奏团」秘技舞台派对特效控件（Screen 空间临时挂在星头顶与身体周围，1.65 秒飘落消散）。
 * 复刻原版视频中的金色垂落五角星 + 光束拖尾 + 彩色螺旋彩带纸屑 + “击破特攻提高” 提示条。
 */
UCLASS(BlueprintType, Blueprintable)
class GAMEPLAYBASICS_API UStelleTechniquePartyVFXWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Explore|Technique")
	void SetupBannerText(const FText& InText);

protected:
	virtual void NativeOnInitialized() override;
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

	UPROPERTY(Transient)
	TObjectPtr<class UBorder> Border_Banner = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<class UTextBlock> Text_Banner = nullptr;

	float Elapsed = 0.0f;
	float Duration = 1.65f;
};

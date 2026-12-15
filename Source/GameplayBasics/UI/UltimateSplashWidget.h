#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UltimateSplashWidget.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;
class UBorder;

/**
 * 终结技首次触发时的“全屏立绘爆发切入”演出控件
 *
 * 定位：玩家在战斗中首次按下角色终结技（1~4 键或点击终结技按钮）进入二次确认时，
 * 立即在屏幕最上层全屏弹出对应角色的高清立绘，持续约 0.90 秒后自动淡出，
 * 无缝露出背后已就位的 3D 终结技二次确认特写镜头（全程 HitTestInvisible，不阻塞玩家提前按 Space 或取消）。
 */
UCLASS()
class GAMEPLAYBASICS_API UUltimateSplashWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 启动一次全屏立绘演出（传入角色立绘、角色名、终结技名、主题光效色与持续秒数）
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void PlayUltimateSplash(
		UTexture2D* SplashTexture,
		const FText& CharacterName,
		const FText& SkillName,
		const FLinearColor& InThemeColor,
		float InDuration = 0.90f);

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

	UPROPERTY(Transient)
	TObjectPtr<UImage> Image_Splash = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Border_TitleBlock = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Text_CharacterName = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Text_SkillName = nullptr;

	struct FSparkLine
	{
		float YNorm = 0.5f;
		float StartX = 0.0f;
		float Length = 260.0f;
		float Speed = 1.8f;
		float Thickness = 2.0f;
		float Delay = 0.0f;
	};

	TArray<FSparkLine> SparkLines;
	FLinearColor ThemeColor = FLinearColor(1.0f, 0.82f, 0.34f, 1.0f);
	float Elapsed = 0.0f;
	float Duration = 0.90f;
	bool bPlaying = false;
};

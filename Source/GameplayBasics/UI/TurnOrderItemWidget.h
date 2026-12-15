#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Data/BattleTypes.h"
#include "TurnOrderItemWidget.generated.h"

class UTextBlock;
class UImage;
class UBorder;
class UTexture2D;

/**
 * 左上角行动条单项控件
 * 例：显示“SingleDPS | AV: 0”，并用金框高亮当前正在行动者、蓝底区分我方、红底区分敌方。
 */

UCLASS(BlueprintType,Blueprintable)
class GAMEPLAYBASICS_API UTurnOrderItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	//从行动条预告中填充本行显示内容
	UFUNCTION(BlueprintCallable, Category = "Battle|UI")
	void SetupFromPreviewEntry(const FTurnPreviewEntry& Entry);

	// 沿用普通行动的头像和名称，右侧显示终结技状态。
	void SetupUltimateRow(ABattleUnit* Unit, const FText& Status, double SlideStart);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	void BuildTurnOrderLayout();
	UTexture2D* ResolveTexture(UTexture2D* Configured, const FString& RelativePath);

	double SlideStartTime = -1.0;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTexture2D>> RuntimeTextures;

	//控件 显示该行动条目的单位名称
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_UnitName = nullptr;

	//控件 显示该行动条目的行动值
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Text_ActionValue = nullptr;

	//我方行动条异形底框纹理（带左侧青色定位点，可选）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Style")
	TObjectPtr<UTexture2D> AllyFrameTexture = nullptr;

	//敌方行动条异形底框纹理（带左侧红色定位点，可选）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battle|UI|Style")
	TObjectPtr<UTexture2D> EnemyFrameTexture = nullptr;

	//美化控件 行动条底框图片（配置后自动按阵营切换蓝/红异形底框）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_FrameBackground = nullptr;

	//美化控件 角色/怪物头像
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Img_Portrait = nullptr;

	//美化控件 条目的底色/高亮边框 (当前行动者显示金色，我方待机显示浅蓝，敌方待机显示暗红)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Border_Highlight = nullptr;
};

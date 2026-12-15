#pragma once

//战斗系统共用的数据类型

#include "CoreMinimal.h"
#include "BattleTypes.generated.h"

class ABattleUnit;

//战斗状态机阶段
UENUM(BlueprintType)
enum class EBattlePhase : uint8
{
	NotStarted,        //未开始
	TurnCalculate,     //算回合 
	WaitPlayerInput,   //等待玩家操作
	ExecutingAction,   //播放动作与结算
	CheckInterrupt,    //检查终结技插队
	TurnEnd,           //回合结束
	BattleEnd,         //战斗结束
	//终结技已出队轮到当前角色，进入正面特写等待玩家按 Space 确认或点击取消（例如流萤插队开大前等待确认）
	WaitUltimateConfirm UMETA(DisplayName = "等待终结技确认"),
};

//战斗胜负结算结果
UENUM(BlueprintType)
enum class EBattleResult : uint8
{
	None,
	Victory,
	Defeat
};

//所属阵营
UENUM(BlueprintType)
enum class EBattleTeam : uint8
{
	Ally, Enemy
};

//技能目标类型
UENUM(BlueprintType)
enum class ESkillTargetType : uint8
{
	SingleEnemy, AllEnemies,
	SingleAlly, AllAllies,
	Self
};

//技能核心效果
UENUM(BlueprintType)
enum class ESkillEffectType : uint8
{
	Damage, Heal, Buff
};

//Buff附加的效果
UENUM(BlueprintType)
enum class EBuffStatType : uint8
{
	AttackPercent,
	DefensePercent,
	SpeedFlat
};

//玩家回合当前选中的行动类型（决定按 Q/E 时是切选技还是直接出手）
//例如：轮到萨姆行动时默认处于 Normal；第一次按 E 切到 CombatSkill 进入准备姿势，再按 Q 会退回 Normal
UENUM(BlueprintType)
enum class EBattleActionSelection : uint8
{
	Normal,       //默认选中普攻：按 Q 或点普攻按钮立即释放，按 E 切入战技准备
	CombatSkill   //已选中战技：按 E 确认释放（或缓存一次确认），按 Q 撤销并退回普攻
};

//战技准备姿势与输入缓存状态（仅在选中 CombatSkill 时有意义，选中 Normal 时恒为 None）
//例如：萨姆第一次按 E 播准备蒙太奇进入 Preparing；若准备还没播完就再按一次 E，转入 Buffered 等播完自动出手；
//若等准备播完再停住选目标，则处于 Ready，等玩家第二次按 E 立即释放。
UENUM(BlueprintType)
enum class ECombatSkillPrepareState : uint8
{
	None,         //未在战技准备态（通常对应 Normal 选中态）
	Preparing,    //正在播放战技准备蒙太奇（允许按 Q 取消、切目标，或再按 E 缓存一次确认）
	Ready,        //准备蒙太奇已到位并定格在末端姿势（允许切目标、按 Q 取消、按 E 立即释放）
	Buffered      //准备期间玩家已提前按了第二次 E，锁定目标等待准备播完后自动释放（按 Q 仍可撤销）
};



//箱庭探索秘技原型（数据驱动，决定按 E 发动秘技时的行为分支）
UENUM(BlueprintType)
enum class EExploreTechniqueType : uint8
{
	None UMETA(DisplayName = "无秘技"),
	// 增益型（如星、风堇）：播放动作并缓存一层 Buff，下次进战自动生效
	BuffOnBattleStart UMETA(DisplayName = "进战增益型"),
	// 突进斩杀型（如黄泉）：切换二形态向前斩击；小兵直接箱庭斩杀不进战，精英怪进战并附带开场全体微量伤害
	DashSlashExecute UMETA(DisplayName = "突进斩杀型"),
	// 升空砸地型（如流萤/萨姆）：首次按 E 升空隐身+地面大圆范围移动，再次按 E/左键下踢砸地拉入范围内全部怪物并造成开场全体微量伤害
	AerialDiveAmbush UMETA(DisplayName = "升空砸地型")
};

//Buff类
USTRUCT(BlueprintType)
struct FBuffInstance
{
	GENERATED_BODY()
    
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FText BuffName;         //Buff名

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EBuffStatType StatType = EBuffStatType::AttackPercent; //Buff类型

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Value = 0.0f;    //Buff提供的加成幅度

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 RemainingTurns = 2; //Buff持续回合
};

//队伍参战槽位
USTRUCT(BlueprintType)
struct FBattleSlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 SlotIndex = INDEX_NONE;  //该单位在全局槽位数组中的编号

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EBattleTeam Team = EBattleTeam::Ally;  //该槽位所属阵营

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<ABattleUnit> Unit = nullptr;  

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float ActionValue = 0.0f;   //该单位当前行动值

};

//行动条单行预告
USTRUCT(BlueprintType)
struct FTurnPreviewEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 SlotIndex = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FText UnitName;         

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EBattleTeam Team = EBattleTeam::Ally;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float ActionValue = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bIsCurrent = false;

	//关联的单位实例，供行动条 UI 直接读取头像和实时状态
	UPROPERTY(EditAnywhere,BlueprintReadWrite)
	TObjectPtr<ABattleUnit> Unit = nullptr;
};
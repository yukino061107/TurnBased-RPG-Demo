// Fill out your copyright notice in the Description page of Project Settings.

using System.IO;
using UnrealBuildTool;

public class GameplayBasics : ModuleRules
{
	public GameplayBasics(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicIncludePaths.AddRange(new string[] { ModuleDirectory });

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "UMG", "EnhancedInput" });

		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "MediaAssets" });

		// M15 独立打包：仅将 UI 运行时读取的 7 个轻量 PNG 图标目录随包部署（不打包 Blender/FBX 制作源文件）
		string AssetsExportRoot = Path.GetFullPath(Path.Combine(ModuleDirectory, "../../Assets_Export"));
		string[] RuntimeIconDirs = new string[]
		{
			"BattleDetail_Icons",
			"BattleHUD_Icons",
			"Character_Portraits",
			"Element_Icons",
			"ExploreHUD_Icons",
			"TechniquePoints",
			"Ultimate_Icons"
		};
		foreach (string DirName in RuntimeIconDirs)
		{
			string FullDir = Path.Combine(AssetsExportRoot, DirName);
			if (Directory.Exists(FullDir))
			{
				RuntimeDependencies.Add(Path.Combine(FullDir, "*.png"), StagedFileType.NonUFS);
			}
			else
			{
				System.Console.WriteLine("GameplayBasics Warning: Runtime icon directory missing for staging: " + FullDir);
			}
		}
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}


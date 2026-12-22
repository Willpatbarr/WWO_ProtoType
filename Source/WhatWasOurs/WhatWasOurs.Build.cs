using System;
using System.Diagnostics;
using System.IO;
using UnrealBuildTool;

public class WhatWasOurs : ModuleRules
{
	public WhatWasOurs(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Files the game reads at runtime from Config/ (not assets), staged into packaged builds.
		// ShippedSettings.json is a copy of your saved Settings values (Tools/package_mac.sh makes it),
		// the defaults a packaged build starts from; ShippedKeybinds.json the same for key and button bindings.
		foreach (string Name in new string[] { "WeaponModels.json", "WeaponMods.json", "CharacterModels.json", "DefaultLoadout.json", "Sounds.json", "ShippedSettings.json", "ShippedKeybinds.json" })
		{
			RuntimeDependencies.Add("$(ProjectDir)/Config/" + Name, StagedFileType.UFS);
		}
		// The flora graft recipes, and each shell part's graft anchors (one file per part, exported from Blender).
		RuntimeDependencies.Add("$(ProjectDir)/Config/GraftRecipes.json", StagedFileType.UFS);
		RuntimeDependencies.Add("$(ProjectDir)/Config/ShellAnchors/*.json", StagedFileType.UFS);
		// Windows: MSVC's shadow checks (errors under these build settings) also count a local that
		// has the name of a class member, which the UI code does all over (a "Slot" local in a
		// widget, where UWidget has a Slot member). Clang's check doesn't, and stays on for Mac builds.
		if (Target.Platform.IsInGroup(UnrealPlatformGroup.Windows))
		{
			CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Off;
		}
		bUseUnity = false; // files use same-named helpers in anonymous namespaces

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "RHI", "RenderCore", "InputCore", "EnhancedInput",
			"UMG", "Slate", "SlateCore", "AIModule", "NavigationSystem",
			"Json", "JsonUtilities", "ApplicationCore", "ProceduralMeshComponent", "IKRig",
			"NetCore", "OnlineSubsystem", "OnlineSubsystemUtils", "Sockets", "MeshDescription", "StaticMeshDescription"
		});

		PublicIncludePaths.Add(ModuleDirectory);
		WriteBuildCommit(Target);

		if (Target.Platform == UnrealTargetPlatform.Mac)
		{
			PublicFrameworks.Add("GameController"); // the DualSense Create button (see UI/WWOMenuCursor)
		}
	}

	// The git commit this build is made from, into Intermediate/WWOBuildVersion/WWOBuildCommit.h
	// (WWOVersion.cpp includes it). It is the game's network version: a joiner whose build differs
	// from the host's is turned away (WWOVersion.h). The file is rewritten only when the commit
	// changes, so only WWOVersion.cpp recompiles. No git (or not a clone): "unknown".
	private void WriteBuildCommit(ReadOnlyTargetRules Target)
	{
		string ProjectDir = Target.ProjectFile != null ? Target.ProjectFile.Directory.FullName : Path.GetFullPath(Path.Combine(ModuleDirectory, "..", ".."));
		string Commit = "unknown";
		try
		{
			ProcessStartInfo Info = new ProcessStartInfo("git", "rev-parse --short=7 HEAD")
			{
				WorkingDirectory = ProjectDir, RedirectStandardOutput = true, RedirectStandardError = true,
				UseShellExecute = false, CreateNoWindow = true
			};
			using (Process Git = Process.Start(Info))
			{
				string Output = Git.StandardOutput.ReadToEnd().Trim();
				Git.WaitForExit(10000);
				if (Git.ExitCode == 0 && Output.Length > 0) Commit = Output;
			}
		}
		catch (Exception) { }
		string Dir = Path.Combine(ProjectDir, "Intermediate", "WWOBuildVersion");
		string File = Path.Combine(Dir, "WWOBuildCommit.h");
		string Text = "#pragma once\n// Written by WhatWasOurs.Build.cs: the git commit of this build.\n#define WWO_BUILD_COMMIT TEXT(\"" + Commit + "\")\n";
		Directory.CreateDirectory(Dir);
		if (!System.IO.File.Exists(File) || System.IO.File.ReadAllText(File) != Text) System.IO.File.WriteAllText(File, Text);
		PrivateIncludePaths.Add(Dir);
	}
}

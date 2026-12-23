using System;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;
using System.Text;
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

	// The build's version, into Intermediate/WWOBuildVersion/WWOBuildCommit.h (WWOVersion.cpp includes
	// it). It is the game's network version: a joiner whose build differs from the host's is turned
	// away (WWOVersion.h). It names the source, not the commit: the first 7 hex digits of the SHA-1 of
	// `git ls-tree HEAD` without its Tools and docs lines, so a commit that only touches Tools/ or
	// docs/ (a release script, release.txt, a doc) keeps the number, and a shallow clone (the Windows
	// release script fetches one commit) gets the same number as a full one. By hand:
	//   git ls-tree HEAD | grep -v -E $'\t(Tools|docs)$' | shasum | cut -c1-7
	// "-dirty" follows when Source/ has changes that aren't committed (the code may differ from
	// another build of the same commit). No git (or not a clone): "unknown". The commit itself goes in
	// too, for the log. The file is rewritten only when it changes, so only WWOVersion.cpp recompiles.
	private static string RunGit(string Dir, string Args)
	{
		try
		{
			ProcessStartInfo Info = new ProcessStartInfo("git", Args)
			{
				WorkingDirectory = Dir, RedirectStandardOutput = true, RedirectStandardError = true,
				UseShellExecute = false, CreateNoWindow = true
			};
			using (Process Git = Process.Start(Info))
			{
				string Output = Git.StandardOutput.ReadToEnd();
				Git.WaitForExit(10000);
				return Git.ExitCode == 0 ? Output.Replace("\r", "") : null;
			}
		}
		catch (Exception) { return null; }
	}

	private void WriteBuildCommit(ReadOnlyTargetRules Target)
	{
		string ProjectDir = Target.ProjectFile != null ? Target.ProjectFile.Directory.FullName : Path.GetFullPath(Path.Combine(ModuleDirectory, "..", ".."));
		string Version = "unknown", Commit = "unknown";
		string Tree = RunGit(ProjectDir, "ls-tree HEAD");
		string Head = RunGit(ProjectDir, "rev-parse --short=7 HEAD");
		if (Tree != null && Tree.Length > 0)
		{
			StringBuilder Kept = new StringBuilder();
			foreach (string Line in Tree.Split('\n'))
			{
				if (Line.Length == 0 || Line.EndsWith("\tTools") || Line.EndsWith("\tdocs")) continue;
				Kept.Append(Line).Append('\n');
			}
			using (SHA1 Sha = SHA1.Create())
			{
				byte[] Hash = Sha.ComputeHash(Encoding.UTF8.GetBytes(Kept.ToString()));
				Version = BitConverter.ToString(Hash).Replace("-", "").ToLowerInvariant().Substring(0, 7);
			}
			string Changed = RunGit(ProjectDir, "status --porcelain -- Source");
			if (Changed == null || Changed.Trim().Length > 0) Version += "-dirty";
		}
		if (Head != null && Head.Trim().Length > 0) Commit = Head.Trim();
		string Dir = Path.Combine(ProjectDir, "Intermediate", "WWOBuildVersion");
		string File = Path.Combine(Dir, "WWOBuildCommit.h");
		string Text = "#pragma once\n// Written by WhatWasOurs.Build.cs: this build's version (its source) and git commit.\n#define WWO_BUILD_COMMIT TEXT(\"" + Version + "\")\n#define WWO_BUILD_GIT_COMMIT TEXT(\"" + Commit + "\")\n";
		Directory.CreateDirectory(Dir);
		if (!System.IO.File.Exists(File) || System.IO.File.ReadAllText(File) != Text) System.IO.File.WriteAllText(File, Text);
		PrivateIncludePaths.Add(Dir);
	}
}

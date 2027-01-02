using UnrealBuildTool;

public class Offroad : ModuleRules
{
	public Offroad(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false;   // sinon des fichiers reunis au hasard se genent : deux noms identiques et rien ne compile

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine", "RenderCore", "RHI",
			"InputCore",
			"AudioMixer",
			"EnhancedInput",
			"ImageWrapper",
			"MeshDescription",
			"StaticMeshDescription",
			"OffroadSim",
			"PhysicsCore",
			"Chaos",
			"ProceduralMeshComponent",
			"Slate",
			"Sockets",
			"SlateCore"
		});
		if (Target.Platform == UnrealTargetPlatform.Win64) { PublicSystemLibraries.Add("iphlpapi.lib"); }
	}
}

using UnrealBuildTool;

// Coeur de simulation en C++ pur : aucune dependance a Unreal dans le code,
// pour pouvoir le tester en quelques secondes avec Tests/run-tests.ps1.
public class OffroadSim : ModuleRules
{
	public OffroadSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;

		PrivateDependencyModuleNames.Add("Core");
	}
}

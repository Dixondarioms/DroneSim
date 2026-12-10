using UnrealBuildTool;

public class DroneSim : ModuleRules
{
	public DroneSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "Json",
			// el modelo de vuelo (simulador/dronesim.py) y la vista se hablan por UDP
			"Sockets", "Networking",
			// los escenarios reales (Mundo/): el parche de foto del suelo y la espera a los materiales
			"ProceduralMeshComponent", "RenderCore", "RHI",
		});
	}
}

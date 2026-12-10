#pragma once

#include "CoreMinimal.h"

/**
 * Paso entre los ejes del núcleo de física y los del mundo de Unreal.
 *
 * Núcleo (DSMCore): X norte, Y este, Z altitud sobre el mar, en metros. Rumbo de brújula en radianes.
 * Mundo (los escenarios de Venezuela, igual que AeroEscuela y el Igla): X este, Y sur, Z sobre el origen del
 * escenario (en SVBS, 432,9 m sobre el mar), en centímetros.
 */
namespace DSMMundo
{
	/**
	 * Dónde está en el mundo el blanco de la zona de salto (centímetros, sin altura). La física trabaja siempre con
	 * el blanco en su origen; al cambiar de zona (la Base Sucre, La Placera...) solo cambia este desplazamiento.
	 */
	inline FVector& ZonaCm()
	{
		static FVector Zona = FVector::ZeroVector;
		return Zona;
	}

	inline FVector AUnreal(const FVector& Nucleo, double Z0m)
	{
		return FVector(Nucleo.Y * 100.0, -Nucleo.X * 100.0, (Nucleo.Z - Z0m) * 100.0) + ZonaCm();
	}

	inline FVector ANucleo(const FVector& Unreal, double Z0m)
	{
		const FVector Local = Unreal - ZonaCm();
		return FVector(-Local.Y / 100.0, Local.X / 100.0, Local.Z / 100.0 + Z0m);
	}

	/** Rumbo de brújula -> guiñada de Unreal: mirar al norte (rumbo 0) es mirar hacia -Y, o sea guiñada -90. */
	inline double GuinadaDeRumbo(double RumboRad)
	{
		return FMath::RadiansToDegrees(RumboRad) - 90.0;
	}
}

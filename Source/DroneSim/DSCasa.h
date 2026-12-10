#pragma once

#include "CoreMinimal.h"

/**
 * Donde esta la casa del dron en el mundo y que escenario se usa. El modelo de vuelo trabaja siempre con la casa en
 * su origen (X adelante = norte, Y derecha = este, Z arriba); esto lo lleva al mundo de Unreal. En el campo de
 * entrenamiento es la identidad; en los escenarios reales (X este, Y sur) la casa va a un punto del lugar, girada
 * -90 grados y apoyada en el terreno.
 */
namespace DSCasa
{
	inline FTransform& T()
	{
		static FTransform Casa = FTransform::Identity;
		return Casa;
	}

	/** "campo" (el de formas, sin contenido) o "svbs" (Base Aerea Mariscal Sucre, Maracay). */
	inline FString& Escenario()
	{
		static FString Id;
		return Id;
	}

	inline const TCHAR* MapaSvbs() { return TEXT("/Game/Mapas/SVBS"); }
}

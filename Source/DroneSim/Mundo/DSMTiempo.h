#pragma once

#include "CoreMinimal.h"

/**
 * El tiempo del escenario: hora, nubes, visibilidad y viento. En AeroEscuela llegaba por UDP desde el simulador
 * de vuelo; aquí lo fijará la estación del instructor. ADSMCieloActor lo aplica al sol, las nubes y la bruma.
 */
struct FDSMTiempo
{
	/** Hora local (0..24). Negativa = no tocar el sol. */
	double Hora = -1.0;
	/** Cobertura de nubes 0..1 y su capa, en pies sobre el mar. */
	double Nubes = 0.35, BaseFt = 4500.0, TopeFt = 6000.0;
	double VisibilidadM = 30000.0;
	/** Viento: de dónde sopla (grados) y nudos. */
	double VientoDir = 0.0, VientoKt = 0.0;
	double Lluvia = 0.0;
};

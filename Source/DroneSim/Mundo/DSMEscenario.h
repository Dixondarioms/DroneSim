#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Un escenario = un mapa con su zona 3D (celdas modeladas), el relieve y la ciudad de un lugar del Igla
 * (Content/Data/escenarios.json). El origen del mundo es el de la zona 3D: el lugar (lat/lon de lugar.json) corrido
 * por zona3d.centro (X este, Y sur), a altura_puesto_m + zona3d.dz_m sobre el mar. Asi las celdas, el relieve de
 * Pendiente/terreno_glb.py, la ciudad y los objetos caen en el mismo sitio.
 */
struct FDSMEscenario
{
	FString Id, Codigo, Nombre, Mapa, Lugar, Zona, Objetos;
	double Lat0 = 0.0, Lon0 = 0.0, Z0m = 0.0;
	/** Datos del lugar del Igla: su altura sobre el mar y donde cae la zona 3D en sus ejes (m). */
	double AlturaLugarM = 0.0;
	FVector2D CentroZona = FVector2D::ZeroVector;
	float ExtensionZonaM = 1800.f;
	/**
	 * Cuánto hay que estirar en planta (X e Y, desde el origen) la zona 3D y sus props para que caigan sobre la foto:
	 * el .blend de BaseSucre3D quedó a la mitad (su foto "de 6 km" cubre 12), así que en SVBS es 2. Las alturas
	 * del modelo sí son las reales y no se tocan. ExtensionZonaM ya viene multiplicada por ella.
	 */
	float EscalaPlanoZona = 1.f;
	/** Pistas para el mapa del MFD: (este, norte) de cada punta, en metros del mundo. */
	TArray<TPair<FVector2D, FVector2D>> Pistas;
	/** Asfalto que le falta a la zona 3D: (este1, norte1, este2, norte2) en metros del mundo y su ancho. */
	struct FLosa
	{
		FVector2D A, B;
		float AnchoM = 30.f;
	};
	TArray<FLosa> Losas;

	FString CarpetaLugar() const;
	FString CarpetaZona() const;

	/** Todos los escenarios (se leen una vez). */
	static const TArray<FDSMEscenario>& Todos();

	/** El del mapa abierto (por el nombre del mapa); si no hay, el primero (SVBS). */
	static const FDSMEscenario& DelMundo(const UWorld* Mundo);

	/** El escenario cuyo origen esta mas cerca de esa posicion, y a cuantos km. */
	static const FDSMEscenario* MasCercano(double Lat, double Lon, double& DistKm);

	/** Distancia aproximada en km (plano tangente; sobra para elegir escenario). */
	static double DistanciaKm(double Lat1, double Lon1, double Lat2, double Lon2);
};

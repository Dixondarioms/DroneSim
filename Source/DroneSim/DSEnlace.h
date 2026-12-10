#pragma once

#include "CoreMinimal.h"

class FSocket;

/** Marca de un ejercicio: tipo 0 esfera activa, 1 esfera pendiente, 2 circulo en el suelo, 3 objetivo, 4 circulo gris. */
struct FDSMarca
{
	FVector Pos = FVector::ZeroVector;     // cm del mundo
	float RadioCm = 100.f;
	int32 Tipo = 0;
};

/** Lo que el modelo de vuelo (simulador/dronesim.py) dice del dron en un instante. */
struct FDSMuestra
{
	double Llegada = 0.0, T = 0.0;
	FVector Pos = FVector::ZeroVector;         // cm del mundo: X adelante, Y derecha, Z arriba; la casa en el origen
	double Rumbo = 0.0, Cabeceo = 0.0, Alabeo = 0.0;
	double Rpm[4] = { 0.0, 0.0, 0.0, 0.0 };
	bool bEnTierra = true;
	double Bateria = 100.0, CasaM = 0.0, AltoM = 0.0, VelMs = 0.0, VzMs = 0.0, Gimbal = 0.0, WpM = 0.0, TVuelo = 0.0, Senal = 100.0;
	int32 Wp = 0, WpTotal = 0, Sats = 0, Fin = 0;      // Fin: 0 en curso, 1 aprobado, 2 no aprobado
	bool bCongelado = false;
	FString Modo, Aviso, Ej, Linea;
	/** "multirrotor" o un tipo de ala fija; su velocidad respecto al aire y la que pide el operador (m/s). */
	FString Tipo;
	double VelAire = 0.0, VObj = 0.0;
	/** La rampa de lanzamiento del dron (catapulta o cohete): inclinacion (grados), largo del riel y alto de su pie (m); 0 = sin rampa. */
	double RampaAngulo = 0.0, RampaLargoM = 0.0, RampaAltoM = 0.0;
	/** El cohete de arranque esta encendido. */
	bool bCohete = false;
	/** El carro de despegue: alto del suelo a la panza del dron (m; 0 = no usa carro) y si el dron sigue encima. */
	double CarroAltoM = 0.0;
	bool bEnCarro = false;
	TArray<FDSMarca> Marcas;
	double Hora = 10.0, Nubes = 0.2;
};

/** Enlace UDP con el modelo de vuelo: recibe el estado del dron (puerto 49030) y le manda las palancas (49032). */
class FDSEnlace
{
public:
	static constexpr int32 PUERTO_ESTADO = 49030;
	static constexpr int32 PUERTO_PALANCAS = 49032;

	bool Abrir();
	void Cerrar();
	/** Lee lo que haya llegado; devuelve cuantas muestras nuevas. */
	int32 Leer();
	/** El estado en un instante (interpolado entre muestras). */
	bool Muestrear(double Instante, FDSMuestra& Salida) const;
	void Enviar(const FString& Json);
	int32 Recibidas() const { return Total; }
	double UltimaLlegada() const { return Muestras.Num() > 0 ? Muestras.Last().Llegada : 0.0; }

private:
	static bool Interpretar(const FString& Json, FDSMuestra& M);
	FSocket* Socket = nullptr;
	FSocket* SocketEnvio = nullptr;
	TArray<FDSMuestra> Muestras;
	int32 Total = 0;
};

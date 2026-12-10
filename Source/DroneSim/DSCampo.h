#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DSCampo.generated.h"

class ADirectionalLight;
class ASkyLight;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * El campo de entrenamiento: se construye en el arranque con formas del motor (no hay mapa guardado). Un terreno llano
 * de 4 km con una cuadricula de 25 m pintada alrededor de la casa (da referencia de distancia y de velocidad), la
 * plataforma de despegue en el origen, contenedores, postes, galpones y arboles como obstaculos, y el cielo.
 */
UCLASS()
class DRONESIM_API ADSCampo : public AActor
{
	GENERATED_BODY()

public:
	ADSCampo();
	virtual void BeginPlay() override;

	/**
	 * En un escenario real solo quedan la plataforma de casa y el objetivo, puestos donde este la casa (DSCasa); el
	 * terreno, los obstaculos y el cielo los pone el escenario.
	 */
	void Situar(bool bEscenarioReal, bool bEnPista);

	/** Hora del dia (0-24) y nubosidad (0-1): mueve el sol. */
	void PonerCielo(double Hora, double Nubes);

	/** El objetivo de los ejercicios de camara (un vehiculo). */
	void PonerObjetivo(bool bVisible, const FVector& PosCm);

private:
	UInstancedStaticMeshComponent* Grupo(const TCHAR* Forma, const FName& Nombre, const FLinearColor& Color);

	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Grupos;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Objetivo;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materiales;

	UPROPERTY()
	TObjectPtr<ADirectionalLight> Sol;

	UPROPERTY()
	TObjectPtr<ASkyLight> LuzCielo;

	UPROPERTY()
	TArray<TObjectPtr<AActor>> Cielo;

	TArray<FLinearColor> Colores;
	double HoraPuesta = -1.0;
	bool bSoloCasa = false;
};

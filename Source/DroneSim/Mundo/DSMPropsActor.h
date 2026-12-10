#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DSMPropsActor.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
struct FDSMEscenario;

/**
 * Los objetos repetidos de la Base Sucre (mangos, palmas, setos, crotos, pasto): Content/Data/zonas/basesucre/props.*
 * (o los de La Carlota: Data/zonas/lacarlota, segun el escenario) de la exportacion de BaseSucre3D (scripts/exporta_igla.py), como en AIglaCiudadActor::ColocarPropsZona del Igla.
 * props.bin: por copia 13 float = tipo, matriz 3x3 (filas) y posicion en cm, en los ejes del mundo.
 *
 * Tambien pone el asfalto que le falta a la zona 3D ("losas" de Content/Data/escenarios.json).
 */
UCLASS()
class DRONESIM_API ADSMPropsActor : public AActor
{
	GENERATED_BODY()

public:
	ADSMPropsActor();
	virtual void BeginPlay() override;

	UPROPERTY()
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Componentes;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> FeriaG19;

private:
	void PonerLosas(const FDSMEscenario& Esc);
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DSMLucesActor.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * Luces de las pistas iluminadas del escenario (Content/Data/pistas_<id>.json, de OurAirports con Pendiente/pistas.py):
 * bordes blancos cada 60 m, umbral verde (el desplazado, si lo hay), fin de pista rojo, luces de aproximacion (linea
 * central de 420 m con una barra a 300 m) y PAPI de 4 luces a la izquierda, a 300 m del umbral, que se ven rojas o
 * blancas segun el angulo desde el ojo del piloto (3,5 / 3,17 / 2,83 / 2,5 grados: en la senda de 3, dos y dos).
 *
 * Luces en ISM simples (no jerarquicos): son ~200 y se agrandan cada 0,2 s; con HISM no se veian.
 * Como en los simuladores, cada luz crece con la distancia para seguir ocupando un par de pixeles; las de la pista se
 * encienden con poca luz (atardecer y noche), el PAPI siempre.
 */
UCLASS()
class DRONESIM_API ADSMLucesActor : public AActor
{
	GENERATED_BODY()

public:
	ADSMLucesActor();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FPapi
	{
		TObjectPtr<UStaticMeshComponent> Luz;
		TObjectPtr<UMaterialInstanceDynamic> Material;
		float AnguloGrados = 3.f;
	};

	UInstancedStaticMeshComponent* Capa(const TCHAR* Nombre, const FLinearColor& Color);
	bool Suelo(const FVector2D& EsteNorte, FVector& Out) const;

	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Capas;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MaterialesPista;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> ComponentesPapi;

	/** Donde va cada luz de cada capa (para agrandarlas con la distancia). */
	TArray<TArray<FVector>> Posiciones;
	TArray<FPapi> Papis;
	double UltimoAjuste = 0.0;
};

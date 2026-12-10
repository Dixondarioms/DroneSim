#pragma once

#include "CoreMinimal.h"
#include "Enlace/AeroEnlaceUdp.h"
#include "GameFramework/Actor.h"
#include "AeroDronActor.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * Un cuadricoptero en X hecho con las formas basicas del motor (prototipo del simulador de operador de drones):
 * cuerpo, cuatro brazos con su motor y su helice, patas y la camara en su estabilizador debajo de la nariz.
 * El actor esta en el centro del dron con los ejes del avion (X adelante, Y derecha, Z arriba). La fisica la hace
 * Pendiente/dron/vuelo_dron_udp.py y llega por el mismo UDP que los aviones (-aeroavion=dron).
 */
UCLASS()
class AEROESCUELAUE_API AAeroDronActor : public AActor
{
	GENERATED_BODY()

public:
	AAeroDronActor();
	virtual void BeginPlay() override;

	/** Coloca el dron, gira las helices con las rpm de cada motor y apunta la camara. */
	void Actualizar(const FVector& PosCm, const FQuat& Rot, const FAeroMuestra& M, float Dt);

	/** Desde su propia camara no se ve el dron (la camara va por delante y debajo del cuerpo). */
	void VerDesdeLaCamara(bool bCamara);

	/** Referencias en el terreno: la plataforma de casa y el objetivo de los ejercicios de camara (posiciones del mundo). */
	void PonerReferencias(bool bCasa, const FVector& Casa, float YawBase, bool bObjetivo, const FVector& Objetivo);

	/** Donde va la camara (ejes del dron, cm) y la altura del centro sobre el suelo con el dron posado (cm). */
	static constexpr float CAMARA_X = 11.f;
	static constexpr float CAMARA_Z = -6.5f;
	static constexpr float ALTO_CENTRO = 11.f;

private:
	UStaticMeshComponent* Pieza(const TCHAR* Forma, const FName& Nombre, USceneComponent* Padre, const FVector& Pos,
		const FRotator& Rot, const FVector& Escala, const FLinearColor& Color);

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Helices;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Todas;

	UPROPERTY()
	TObjectPtr<USceneComponent> Estabilizador;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materiales;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Referencias;     // plataforma (2 piezas) y objetivo (2 piezas)

	TArray<FLinearColor> Colores;
	float Angulos[4] = { 0.f, 90.f, 45.f, 135.f };
};

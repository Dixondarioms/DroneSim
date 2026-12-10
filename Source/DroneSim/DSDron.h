#pragma once

#include "CoreMinimal.h"
#include "DSEnlace.h"
#include "GameFramework/Actor.h"
#include "DSDron.generated.h"

class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * El dron que se ve. Puede ser uno de los modelos de la biblioteca (una malla importada con herramientas/) o el dron
 * basico de entrenamiento, hecho con formas del motor y con helices que giran. El actor esta en el punto de apoyo del
 * dron (el suelo bajo su centro), con X adelante, Y a la derecha y Z arriba.
 */
UCLASS()
class DRONESIM_API ADSDron : public AActor
{
	GENERATED_BODY()

public:
	ADSDron();
	virtual void BeginPlay() override;

	/** Cambia de modelo: una malla de la biblioteca con sus medidas (m), o nullptr para el dron basico. */
	void Poner(UStaticMesh* Malla, const FVector& MedidasM);

	/** Coloca el dron, gira las helices (dron basico) y apunta la camara. */
	void Actualizar(const FVector& PosCm, const FQuat& Rot, const FDSMuestra& M, float Dt);

	/** Desde su propia camara no se ve el dron. */
	void Ocultar(bool bOculto);

	/** Donde va la lente de la camara (ejes del dron, cm) y el tamano del dron (cm): largo, ancho y alto. */
	FVector Lente = FVector(15.f, 0.f, 4.5f);
	FVector Medidas = FVector(55.f, 55.f, 17.f);

private:
	UStaticMeshComponent* Pieza(const TCHAR* Forma, const FName& Nombre, USceneComponent* Padre, const FVector& Pos,
		const FRotator& Rot, const FVector& Escala, const FLinearColor& Color);

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Modelo;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Helices;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Basico;

	UPROPERTY()
	TObjectPtr<USceneComponent> Estabilizador;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materiales;

	TArray<FLinearColor> Colores;
	float Angulos[4] = { 0.f, 90.f, 45.f, 135.f };
	bool bConModelo = false;
	bool bOcultoAhora = false;
};

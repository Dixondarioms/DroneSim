#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DSMPastoActor.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

/**
 * El pasto de las zonas de salto con foto (La Placera, la BAEL, la Base Sucre): matas bajas sembradas alrededor de la
 * cámara cuando baja de 350 m sobre el suelo, solo donde la máscara de la zona dice que hay pasto
 * (Content/Data/zonas/pasto/<zona>.bin, de Herramientas/pasto_de_foto.py), y pintadas con el color de la foto en su
 * punto (/Game/Zonas/M_PastoZona). Dixon (02-12): "no tiene que ser un pasto muy volumetrico pero si que se note
 * cuando aterrice". Se vuelve a sembrar si la cámara se aleja más de 90 m de donde se sembró.
 */
UCLASS()
class DRONESIM_API ADSMPastoActor : public AActor
{
	GENERATED_BODY()

public:
	ADSMPastoActor();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FMascara
	{
		double EsteM = 0.0, NorteM = 0.0, LadoM = 0.0;
		int32 Ancho = 0, Alto = 0;
		TArray<uint8> Datos;
		FString Textura;
	};
	void Sembrar(const FVector& CentroCm);

	TArray<FMascara> Mascaras;
	UPROPERTY()
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Matas;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Material;
	FVector Sembrado = FVector(1.0e12);
	int32 ZonaMaterial = INDEX_NONE;
};

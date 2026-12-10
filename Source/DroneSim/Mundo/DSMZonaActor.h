#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DSMZonaActor.generated.h"

class UProceduralMeshComponent;

/**
 * El suelo de la zona de salto visto de cerca, cuando la zona queda lejos de la base (La Placera): un parche de
 * 2 km de lado tendido sobre el relieve alrededor del blanco, con la textura de detalle que fabrica
 * Herramientas/generar_zona_detalle.py (medio metro por píxel, frente a los 10 m de la foto del relieve). Se
 * amolda al terreno con rayos, va un palmo por encima y se desvanece en el borde, donde vuelve a verse la foto.
 * Además marca el blanco con una T de paneles naranja, como en una zona de lanzamiento.
 *
 * Solo se arma si existe /Game/Zonas/T_Zona_<id> para la zona elegida; si no, no hace nada.
 */
UCLASS()
class DRONESIM_API ADSMZonaActor : public AActor
{
	GENERATED_BODY()

public:
	ADSMZonaActor();
	virtual void Tick(float DeltaSeconds) override;

	/**
	 * La zona número I con foto de detalle: su centro (metros al este y al norte del origen del escenario), el lado del
	 * cuadrado (m) y la ruta de su textura. false pasado la última. (La ciudad pinta con ella los techos de dentro.)
	 */
	static bool ZonaConDetalle(int32 I, double& EsteM, double& NorteM, double& LadoM, FString& Textura);

private:
	void Armar(const FVector& CentroCm);

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Parche;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Paneles;
	FVector CentroArmado = FVector(1.0e12);
};

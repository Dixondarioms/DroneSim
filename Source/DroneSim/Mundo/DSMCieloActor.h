#pragma once

#include "CoreMinimal.h"
#include "Mundo/DSMTiempo.h"
#include "GameFramework/Actor.h"
#include "DSMCieloActor.generated.h"

class UMaterialInstanceDynamic;

/**
 * El mismo cielo que el simulador: con la hora, las nubes y la visibilidad que manda AeroEscuela en el datagrama
 * pequeno (puerto + 1) mueve el sol del mapa, cambia la capa y la cantidad de nubes volumetricas y la bruma, como
 * AIglaCieloActor del Igla. Usa los actores del mapa SVBS (Sol, Nubes, Bruma, Luz_cielo).
 */
UCLASS()
class DRONESIM_API ADSMCieloActor : public AActor
{
	GENERATED_BODY()

public:
	ADSMCieloActor();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Aplica el tiempo (se llama con cada cambio; barato si no cambio nada). */
	void Aplicar(const FDSMTiempo& T);

	/**
	 * La hora local a la que el sol está a esa altura sobre el horizonte, por la mañana o por la tarde, hoy en
	 * Maracay. Para pedir "amanecer" o "atardecer" sin saber a qué hora cae en cada época del año.
	 */
	static double HoraDeAltura(double AlturaDeg, bool bManana);

	/** 1 de dia, 0 de noche (con el crepusculo entre medio): la usan la exposicion de la cabina y las luces. */
	float Luz = 1.f;

	/**
	 * La nube que se atraviesa en caída libre: la primera de las de cerca se pone con su centro aquí (cm, mundo) y con
	 * este ancho (m), en la línea de caída. Desde fuera se ve venir como un cúmulo de verdad; dentro, el blanco lo pone
	 * la nube de paso del saltador. bPoner=false la devuelve a su sitio.
	 */
	void PonerNubeDePaso(bool bPoner, const FVector& Centro = FVector::ZeroVector, double AnchoM = 1200.0);

	/** Hora para probar sin el simulador (-aerohora=). */
	double HoraPrueba = -1.0;

private:
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MaterialNubes;

	/** Los cirros: una cúpula que acompaña a la cámara con la foto de cielo (Herramientas/generar_cirros.py). */
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> Cirros;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MaterialCirros;
	/**
	 * Los cúmulos de cerca: copias de la nube de Disney (Walt Disney Animation Studios Cloud Data Set, CC BY-SA 3.0),
	 * una nube real hecha para cine, como volumen de verdad. Se reparten alrededor de la cámara a la altura de la
	 * capa; más lejos siguen las volumétricas del cielo. (Dixon, 01-12: "las nubes se ven muy poco realistas".)
	 */
	UPROPERTY()
	TArray<TObjectPtr<class UHeterogeneousVolumeComponent>> NubesCerca;
	/** Dónde se repartieron por última vez (cm); se vuelven a repartir si la cámara se aleja. */
	FVector CentroNubesCerca = FVector(1.0e12);
	/** La nube de paso pedida por el saltador (ver PonerNubeDePaso). */
	bool bNubeDePaso = false;
	FVector CentroNubeDePaso = FVector::ZeroVector;
	double AnchoNubeDePasoM = 1200.0;
	/** Base de la capa (m sobre el mar) y cantidad de nubes (0..1), para colocar las de cerca. */
	double BaseNubesM = 1372.0, CoberturaNubes = 0.4;
	/** Cuántos cirros: 0..1 según las nubes pedidas. */
	float CantidadCirros = 0.6f;

	float NocheCiudad = 0.f, NocheAplicada = -1.f;
	double UltimaHora = -100.0, UltimasNubes = -1.0, UltimaVis = -1.0, UltimaBase = -1.0;
};

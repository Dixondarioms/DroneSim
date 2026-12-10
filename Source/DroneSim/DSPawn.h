#pragma once

#include "CoreMinimal.h"
#include "DSEnlace.h"
#include "GameFramework/Pawn.h"
#include "DSPawn.generated.h"

class ADSCampo;
class ADSDron;
class ADSMCieloActor;
class ADSMCiudadActor;
class UCameraComponent;

/** Un dron de la lista (Datos/drones.json, que escribe herramientas/preparar_modelos.py). */
struct FDSDronInfo
{
	FString Clave, Nombre, Categoria, Autor, Licencia, Malla;
	/** Con que modelo de vuelo va: "multirrotor", "ala", "male", "reaccion" o "merodeador" (simulador/ala_fija.py). */
	FString Tipo = TEXT("multirrotor");
	/** Como sale un ala fija: "pista", "carro", "catapulta", "cohete" o "mano". */
	FString Lanzamiento;
	FVector MedidasM = FVector(0.55, 0.55, 0.17);
};

/**
 * El operador: la pantalla de eleccion de dron y el vuelo. Coloca el dron donde dice el modelo de vuelo
 * (simulador/dronesim.py, por UDP), le manda las palancas (teclado o control de consola) y pone la camara en una de
 * tres vistas (tecla C): la camara del dron, el operador de pie junto a la casa, o una camara que lo sigue.
 * Ejes del mundo: X adelante, Y a la derecha, Z arriba; la casa en el origen.
 */
UCLASS()
class DRONESIM_API ADSPawn : public APawn
{
	GENERATED_BODY()

public:
	ADSPawn();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Motivo) override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camara;

	UPROPERTY()
	TObjectPtr<ADSDron> Dron;

	UPROPERTY()
	TObjectPtr<ADSCampo> Campo;

	/** El cielo de los escenarios reales (en el campo de entrenamiento lo pone ADSCampo). */
	UPROPERTY()
	TObjectPtr<ADSMCieloActor> Cielo;

	UPROPERTY()
	TObjectPtr<ADSMCiudadActor> Ciudad;

	/** Altura del suelo (o del techo, o de la copa) bajo el dron, en metros sobre la casa: va al modelo de vuelo. */
	double SueloM = 0.0;
	/** Lo mas alto del suelo en los proximos segundos de vuelo (ala fija), en metros sobre la casa. */
	double SueloAdelanteM = 0.0;

	UPROPERTY()
	TObjectPtr<AActor> Rampa;

	UPROPERTY()
	TArray<TObjectPtr<class UStaticMeshComponent>> PiezasRampa;

	/** Con que medidas se armo la rampa (para no rehacerla en cada cuadro). */
	FVector4 RampaPuesta = FVector4(0, 0, 0, 0);
	FVector RampaEn = FVector::ZeroVector;

	UPROPERTY()
	TObjectPtr<AActor> Efectos;

	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> Llama;

	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> CoheteSuelto;

	UPROPERTY()
	TObjectPtr<class UPointLightComponent> LuzLlama;

	UPROPERTY()
	TArray<TObjectPtr<class UStaticMeshComponent>> Humo;

	UPROPERTY()
	TArray<TObjectPtr<class UMaterialInstanceDynamic>> HumoMat;

	TArray<float> HumoEdad;
	TArray<float> HumoTam, HumoVida;
	TArray<FRotator> HumoGiro;
	TArray<FVector> HumoVel;
	int32 HumoSiguiente = 0;
	FVector ToberaAntes = FVector::ZeroVector, CoheteVel = FVector::ZeroVector;
	bool bCoheteAntes = false;
	bool bLlamaDePrueba = false;

	UPROPERTY()
	TObjectPtr<AActor> Carro;

	UPROPERTY()
	TArray<TObjectPtr<class UStaticMeshComponent>> PiezasCarro;

	FVector CarroVel = FVector::ZeroVector, CarroAntes = FVector::ZeroVector;
	FVector2D CarroPuesto = FVector2D::ZeroVector;
	float CoheteCayendoS = -1.f;

	/** El dron elegido es de ala fija: sale de la pista. Y el rumbo de esa pista (grados, 0 = norte), para el modelo de vuelo. */
	bool bEnPista = false;
	double RumboPista = 0.0;

	/** true en un escenario real (la Base Sucre); false en el campo de entrenamiento. */
	bool bReal = false;

	/** Donde va la casa en la Base Sucre: metros al este y al norte del centro de la base. */
	static constexpr double CASA_ESTE_M = 0.0;
	static constexpr double CASA_NORTE_M = 0.0;

	FDSEnlace Enlace;
	FDSMuestra Actual;
	bool bHayDatos = false;

	/** Pantalla de eleccion de dron (al arrancar y con Escape) y la lista. */
	bool bMenu = true;
	TArray<FDSDronInfo> Drones;
	int32 Elegido = 0;

	/** Vista: 0 camara del dron, 1 operador en tierra, 2 exterior. */
	int32 Vista = 0;
	float MiradaYaw = 0.f, MiradaPitch = 0.f, DistanciaM = 3.f;

	/** La plataforma de casa esta 10 cm sobre el terreno: el dron se dibuja esa altura mas arriba. */
	static constexpr float ALTO_PLATAFORMA = 10.f;

private:
	void CargarLista();
	void Elegir(int32 Indice);
	void TeclasMenu(const APlayerController* Pc);
	void EnviarPalancas(const APlayerController* Pc);
	void Colocar(const FDSMuestra& M, float Dt);
	void ArrancarModelo();
	void PrepararEscenarioReal();
	/** Pone la casa: la plataforma (multirrotores) o la cabecera de la pista (ala fija). */
	void SituarCasa(bool bEnPista);
	/** La rampa de lanzamiento (catapulta o cohete), que se queda en el punto de salida cuando el dron sale. */
	void PonerRampa(const FDSMuestra& M);
	/** La llama, el humo y la caida del cohete de arranque. */
	void PonerCohete(const FDSMuestra& M, float Dt);
	/** El carro de despegue: rueda bajo el dron y se queda en la pista cuando este se va al aire. */
	void PonerCarro(const FDSMuestra& M, float Dt);
	void CambiarEscenario();
	double SueloBajo(const FVector& MundoCm) const;

	bool bCambiando = false;
	/** Al cambiar de escenario se abre otro mapa y el peon nace de nuevo: esto conserva el dron elegido. */
	static inline int32 ElegidoAlAbrir = 0;
	static inline bool bVolarAlAbrir = false;

	FProcHandle Modelo;
	double UltimoEnvio = 0.0;
	uint32 OrdenesAntes = 0;
	FString OrdenPendiente;
	float GiroMenu = 150.f;

	/** -catalogo: recorre la lista guardando una captura de cada dron (Saved/Screenshots/cat_NN.png) y cierra. */
	bool bCatalogo = false;
	double TCatalogo = 0.0;
	bool bCapturado = false;
};

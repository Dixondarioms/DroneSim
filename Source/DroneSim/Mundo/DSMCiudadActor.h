#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DSMCiudadActor.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;

/**
 * Maracay alrededor de la Base Sucre: edificios, calles, rios y arboles de OpenStreetMap, con los datos del lugar
 * "maracay_sucre" del simulador Igla (Content/Data/lugares/maracay_sucre: edificios.bin, calles.bin, arboles.bin,
 * relieve.bin), como AIglaCiudadActor::ConstruirLugar. Todo con instancias (cubos, cilindros y el mango de la
 * Base Sucre) para que 17 000 edificios no pesen. Las fachadas son las del Igla (/Game/Ciudad: texturas de ambientCG
 * para oficinas y el material procedural para casas, ranchos, galpones y residenciales, con ventanas que se encienden
 * de noche) y en los techos van tanques de agua, casetas y aires (AIglaCiudadActor::AgregarTechos). Dentro de las celdas de la Base Sucre (+-1800 m) no se pone nada:
 * ahi estan los edificios modelados.
 *
 * Ejes del lugar: X este, Y sur, metros, centrado en su origen; se corren al marco del mundo (origen SVBS) con el
 * centro de la zona 3D de lugar.json, y la altura con altura_puesto_m (igual que Pendiente/terreno_glb.py).
 */
UCLASS()
class DRONESIM_API ADSMCiudadActor : public AActor
{
	GENERATED_BODY()

public:
	ADSMCiudadActor();
	virtual void BeginPlay() override;

	/** De noche (0..1): ventanas encendidas en los edificios y alumbrado naranja en las calles. */
	void Noche(float N);

	/**
	 * Sobre qué se cae en ese punto del mundo (cm): los edificios, árboles y calles de la ciudad son instancias sin
	 * colisión, así que el rayo al suelo del saltador los atraviesa; esto lo dice con los mismos datos con que se
	 * dibujan. TopeCm: la altura (del mundo) del techo o de la copa, si es un edificio o un árbol.
	 */
	enum class ESuperficie : uint8 { Suelo, Via, Arbol, Edificio, Agua };
	ESuperficie SuperficieEn(const FVector& MundoCm, double& TopeCm) const;

private:
	UHierarchicalInstancedStaticMeshComponent* Capa(const TCHAR* Nombre, UStaticMesh* Malla, const FLinearColor& Color,
		float Rugosidad, int32 HastaM, bool bSombra, UMaterialInterface* Material = nullptr);
	/** Los 8 materiales de fachada del Igla (0-3 ambientCG, 4 casas, 5 ranchos, 6 galpones, 7 residenciales). */
	TArray<UMaterialInterface*> MaterialesFachada();
	void AgregarTechos(const FVector2D& Centro, float Cos, float Sin, const FVector2D& Medio, float TechoCm, float AltoM,
		int32 Fachada, FRandomStream& Azar, TArray<FTransform>& Cajas, TArray<FTransform>& Cilindros) const;

	/** Materiales con parametro "Noche" (las ventanas). */
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MaterialesNoche;
	float AlturaM(float X, float Y) const;      // relieve en ejes del lugar (m sobre el origen del mundo)

	UPROPERTY()
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Capas;

	/** Las huellas de lo dibujado (ejes del actor, cm), en celdas de 64 m, para SuperficieEn. */
	struct FObstaculo
	{
		FVector2f Centro, Eje, Medio;
		float TopeCm;
		ESuperficie Tipo;
		bool bRedondo;
	};
	TArray<FObstaculo> Obstaculos;
	TMap<FIntPoint, TArray<int32>> ObstaculosPorCelda;
	void Registrar(ESuperficie Tipo, const UStaticMesh* Malla, const TArray<FTransform>& Instancias, bool bRedondo, float Encoger = 1.f);
	/** La máscara de agua de la foto y el agua plana del relieve (X este, Y sur, m: como en BeginPlay). */
	bool AguaEn(float X, float Y) const;
	TArray<uint8> AguaMascara;
	double AguaMarco[4] = { 0.0, 0.0, 0.0, 0.0 };     // este0, norte1, píxeles por metro al este y al norte

	TArray<int16> Relieve;
	int32 Muestras = 0;
	float PasoM = 30.f;
	float DzM = 0.f;
};

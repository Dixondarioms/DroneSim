#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "DSGameMode.generated.h"

/** Lo que se ve encima de la imagen: la eleccion de dron y, en vuelo, los datos de la pantalla del operador. */
UCLASS()
class DRONESIM_API ADSHud : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};

UCLASS()
class DRONESIM_API ADSGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADSGameMode();
	virtual void BeginPlay() override;

private:
	/** -captura=<s>: guarda Saved/Screenshots/dronesim.png a esos segundos y cierra (para probar sin mirar la pantalla). */
	void Capturar();
	void Salir();
	FTimerHandle Temporizador;
};

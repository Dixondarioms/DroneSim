#include "DSDron.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

ADSDron::ADSDron()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Raiz"));
	Modelo = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Modelo"));
	Modelo->SetupAttachment(RootComponent);
	Modelo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Modelo->SetMobility(EComponentMobility::Movable);
	Modelo->SetVisibility(false);

	// el dron basico (las formas del motor miden 100 cm: la escala es el tamano en metros); su centro va a 11 cm del suelo
	const float Z0 = 11.f;
	const FLinearColor Gris(0.035f, 0.038f, 0.045f), Claro(0.55f, 0.57f, 0.60f), Negro(0.008f, 0.008f, 0.010f);
	Pieza(TEXT("Cube"), TEXT("Cuerpo"), RootComponent, FVector(0.f, 0.f, Z0), FRotator::ZeroRotator, FVector(0.24f, 0.11f, 0.055f), Gris);
	Pieza(TEXT("Cube"), TEXT("Bateria"), RootComponent, FVector(-3.f, 0.f, Z0 + 3.4f), FRotator::ZeroRotator, FVector(0.15f, 0.08f, 0.022f), Claro);
	const float D = 15.5f;     // cm del centro a cada motor por eje (22 cm en diagonal)
	const FVector Motores[4] = { FVector(D, D, 0.f), FVector(-D, -D, 0.f), FVector(D, -D, 0.f), FVector(-D, D, 0.f) };
	for (int32 I = 0; I < 4; ++I)
	{
		const FVector P = Motores[I];
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(P.Y, P.X));
		Pieza(TEXT("Cube"), *FString::Printf(TEXT("Brazo%d"), I), RootComponent, FVector(P.X * 0.5f, P.Y * 0.5f, Z0 + 1.f),
			FRotator(0.f, Yaw, 0.f), FVector(0.22f, 0.024f, 0.018f), Gris);
		Pieza(TEXT("Cylinder"), *FString::Printf(TEXT("Motor%d"), I), RootComponent, FVector(P.X, P.Y, Z0 + 3.2f), FRotator::ZeroRotator,
			FVector(0.034f, 0.034f, 0.032f), Negro);
		// los de delante con la punta roja, los de atras verde: se sabe hacia donde mira el dron desde lejos
		Pieza(TEXT("Sphere"), *FString::Printf(TEXT("Luz%d"), I), RootComponent, FVector(P.X, P.Y, Z0 - 0.4f), FRotator::ZeroRotator,
			FVector(0.022f), P.X > 0.f ? FLinearColor(0.9f, 0.03f, 0.02f) : FLinearColor(0.03f, 0.8f, 0.08f));
		Helices.Add(Pieza(TEXT("Cube"), *FString::Printf(TEXT("Helice%d"), I), RootComponent, FVector(P.X, P.Y, Z0 + 5.2f),
			FRotator(0.f, Angulos[I], 0.f), FVector(0.235f, 0.022f, 0.004f), Claro));
		Pieza(TEXT("Cube"), *FString::Printf(TEXT("Pata%d"), I), RootComponent, FVector(P.X * 0.82f, P.Y * 0.82f, Z0 - 5.f), FRotator::ZeroRotator,
			FVector(0.014f, 0.014f, 0.12f), Gris);
	}
	Estabilizador = CreateDefaultSubobject<USceneComponent>(TEXT("Estabilizador"));
	Estabilizador->SetupAttachment(RootComponent);
	Estabilizador->SetRelativeLocation(FVector(11.f, 0.f, Z0 - 6.5f));
	Pieza(TEXT("Sphere"), TEXT("CamaraBola"), Estabilizador, FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.052f), Negro);
	Pieza(TEXT("Cylinder"), TEXT("CamaraLente"), Estabilizador, FVector(2.6f, 0.f, 0.f), FRotator(90.f, 0.f, 0.f), FVector(0.026f, 0.026f, 0.012f),
		FLinearColor(0.02f, 0.03f, 0.06f));
	Pieza(TEXT("Cube"), TEXT("CamaraSoporte"), RootComponent, FVector(11.f, 0.f, Z0 - 3.4f), FRotator::ZeroRotator, FVector(0.02f, 0.066f, 0.014f), Gris);
}

UStaticMeshComponent* ADSDron::Pieza(const TCHAR* Forma, const FName& Nombre, USceneComponent* Padre, const FVector& Pos,
	const FRotator& Rot, const FVector& Escala, const FLinearColor& Color)
{
	UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Nombre);
	C->SetupAttachment(Padre);
	C->SetRelativeLocationAndRotation(Pos, Rot);
	C->SetRelativeScale3D(Escala);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetMobility(EComponentMobility::Movable);
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Forma, Forma)))
	{
		C->SetStaticMesh(M);
	}
	Colores.Add(Color);     // (el material se pone en BeginPlay: en el constructor aun no se pueden crear instancias)
	Basico.Add(C);
	return C;
}

void ADSDron::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	for (int32 I = 0; Base != nullptr && I < Basico.Num() && I < Colores.Num(); ++I)
	{
		if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this))
		{
			Mid->SetVectorParameterValue(TEXT("Color"), Colores[I]);
			Basico[I]->SetMaterial(0, Mid);
			Materiales.Add(Mid);
		}
	}
}

void ADSDron::Poner(UStaticMesh* Malla, const FVector& MedidasM)
{
	bConModelo = Malla != nullptr;
	if (bConModelo)
	{
		Modelo->SetStaticMesh(Malla);
		Medidas = MedidasM * 100.0;
		// la camara: delante y un poco por debajo de la mitad de la altura (donde suelen llevarla)
		Lente = FVector(Medidas.X * 0.5f + 3.f, 0.f, Medidas.Z * 0.35f);
		if (Medidas.GetMax() > 150.f)
		{
			// los aviones llevan la camara en una torreta bajo el morro
			Lente = FVector(Medidas.X * 0.30f, 0.f, Medidas.Z * 0.15f);
		}
	}
	else
	{
		Medidas = FVector(55.f, 55.f, 17.f);
		Lente = FVector(15.f, 0.f, 4.5f);
	}
	Ocultar(bOcultoAhora);
}

void ADSDron::Actualizar(const FVector& PosCm, const FQuat& Rot, const FDSMuestra& M, float Dt)
{
	SetActorLocationAndRotation(PosCm, Rot);
	for (int32 I = 0; I < Helices.Num(); ++I)
	{
		// (con una velocidad tope: a las rpm reales se verian quietas por el muestreo de la imagen)
		const float Sentido = I < 2 ? 1.f : -1.f;
		Angulos[I] = FMath::Fmod(Angulos[I] + Sentido * (float)FMath::Min(M.Rpm[I], 1150.0) * 6.f * Dt, 360.f);
		Helices[I]->SetRelativeRotation(FRotator(0.f, Angulos[I], 0.f));
	}
	if (Estabilizador != nullptr)
	{
		// la camara se queda nivelada aunque el dron se incline
		Estabilizador->SetWorldRotation(FRotator(0.f, Rot.Rotator().Yaw, 0.f).Quaternion() * FRotator((float)M.Gimbal, 0.f, 0.f).Quaternion());
	}
}

void ADSDron::Ocultar(bool bOculto)
{
	bOcultoAhora = bOculto;
	Modelo->SetVisibility(bConModelo && !bOculto);
	for (UStaticMeshComponent* C : Basico)
	{
		C->SetVisibility(!bConModelo && !bOculto);
	}
}

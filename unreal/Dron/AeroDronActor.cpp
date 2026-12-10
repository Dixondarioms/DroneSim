#include "Dron/AeroDronActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

AAeroDronActor::AAeroDronActor()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Raiz"));
	const FLinearColor Gris(0.035f, 0.038f, 0.045f);
	const FLinearColor Claro(0.55f, 0.57f, 0.60f);
	const FLinearColor Negro(0.008f, 0.008f, 0.010f);
	// (las formas basicas miden 100 cm: la escala es el tamano en metros)
	// cuerpo: una caja baja y alargada, con la tapa de la bateria encima
	Pieza(TEXT("Cube"), TEXT("Cuerpo"), RootComponent, FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(0.24f, 0.11f, 0.055f), Gris);
	Pieza(TEXT("Cube"), TEXT("Bateria"), RootComponent, FVector(-3.f, 0.f, 3.4f), FRotator::ZeroRotator, FVector(0.15f, 0.08f, 0.022f), Claro);
	// cuatro brazos en X; en cada punta el motor y su helice de dos palas
	const float D = 15.5f;     // cm del centro a cada motor por eje (22 cm en diagonal)
	const FVector Motores[4] = { FVector(D, D, 2.f), FVector(-D, -D, 2.f), FVector(D, -D, 2.f), FVector(-D, D, 2.f) };
	for (int32 I = 0; I < 4; ++I)
	{
		const FVector P = Motores[I];
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(P.Y, P.X));
		Pieza(TEXT("Cube"), *FString::Printf(TEXT("Brazo%d"), I), RootComponent, FVector(P.X * 0.5f, P.Y * 0.5f, 1.f),
			FRotator(0.f, Yaw, 0.f), FVector(0.22f, 0.024f, 0.018f), Gris);
		Pieza(TEXT("Cylinder"), *FString::Printf(TEXT("Motor%d"), I), RootComponent, FVector(P.X, P.Y, 3.2f), FRotator::ZeroRotator,
			FVector(0.034f, 0.034f, 0.032f), Negro);
		// los de delante con la punta roja, los de atras verde: se sabe hacia donde mira el dron desde lejos
		Pieza(TEXT("Sphere"), *FString::Printf(TEXT("Luz%d"), I), RootComponent, FVector(P.X, P.Y, -0.4f), FRotator::ZeroRotator,
			FVector(0.022f), P.X > 0.f ? FLinearColor(0.9f, 0.03f, 0.02f) : FLinearColor(0.03f, 0.8f, 0.08f));
		UStaticMeshComponent* H = Pieza(TEXT("Cube"), *FString::Printf(TEXT("Helice%d"), I), RootComponent, FVector(P.X, P.Y, 5.2f),
			FRotator(0.f, Angulos[I], 0.f), FVector(0.235f, 0.022f, 0.004f), Claro);
		Helices.Add(H);
		// pata debajo de cada motor
		Pieza(TEXT("Cube"), *FString::Printf(TEXT("Pata%d"), I), RootComponent, FVector(P.X * 0.82f, P.Y * 0.82f, -5.f), FRotator::ZeroRotator,
			FVector(0.014f, 0.014f, 0.12f), Gris);
	}
	// camara estabilizada debajo de la nariz
	Estabilizador = CreateDefaultSubobject<USceneComponent>(TEXT("Estabilizador"));
	Estabilizador->SetupAttachment(RootComponent);
	Estabilizador->SetRelativeLocation(FVector(CAMARA_X, 0.f, CAMARA_Z));
	Pieza(TEXT("Sphere"), TEXT("CamaraBola"), Estabilizador, FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.052f), Negro);
	Pieza(TEXT("Cylinder"), TEXT("CamaraLente"), Estabilizador, FVector(2.6f, 0.f, 0.f), FRotator(90.f, 0.f, 0.f), FVector(0.026f, 0.026f, 0.012f),
		FLinearColor(0.02f, 0.03f, 0.06f));
	Pieza(TEXT("Cube"), TEXT("CamaraSoporte"), RootComponent, FVector(CAMARA_X, 0.f, -3.4f), FRotator::ZeroRotator, FVector(0.02f, 0.066f, 0.014f), Gris);
	// referencias en el terreno (no se mueven con el dron): plataforma de casa de 1,5 m con el centro blanco de 1 m,
	// y el objetivo de los ejercicios de camara (un vehiculo: caja de 4,4 x 1,9 m con la cabina encima)
	Referencias.Add(Pieza(TEXT("Cylinder"), TEXT("CasaFuera"), RootComponent, FVector::ZeroVector, FRotator::ZeroRotator, FVector(1.5f, 1.5f, 0.02f), FLinearColor(0.9f, 0.28f, 0.02f)));
	Referencias.Add(Pieza(TEXT("Cylinder"), TEXT("CasaCentro"), RootComponent, FVector::ZeroVector, FRotator::ZeroRotator, FVector(1.0f, 1.0f, 0.03f), FLinearColor(0.85f, 0.85f, 0.85f)));
	Referencias.Add(Pieza(TEXT("Cube"), TEXT("ObjetivoCaja"), RootComponent, FVector::ZeroVector, FRotator::ZeroRotator, FVector(4.4f, 1.9f, 0.9f), FLinearColor(0.75f, 0.06f, 0.04f)));
	Referencias.Add(Pieza(TEXT("Cube"), TEXT("ObjetivoCabina"), RootComponent, FVector::ZeroVector, FRotator::ZeroRotator, FVector(2.2f, 1.7f, 0.7f), FLinearColor(0.08f, 0.09f, 0.11f)));
	for (UStaticMeshComponent* C : Referencias)
	{
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true);
		C->SetVisibility(false);
	}
}

void AAeroDronActor::PonerReferencias(bool bCasa, const FVector& Casa, float YawBase, bool bObjetivo, const FVector& Objetivo)
{
	if (Referencias.Num() < 4)
	{
		return;
	}
	const FRotator Rot(0.f, YawBase, 0.f);
	Referencias[0]->SetVisibility(bCasa);
	Referencias[1]->SetVisibility(bCasa);
	Referencias[2]->SetVisibility(bObjetivo);
	Referencias[3]->SetVisibility(bObjetivo);
	if (bCasa)
	{
		Referencias[0]->SetWorldLocationAndRotation(Casa + FVector(0.f, 0.f, 1.f), Rot);
		Referencias[1]->SetWorldLocationAndRotation(Casa + FVector(0.f, 0.f, 1.6f), Rot);
	}
	if (bObjetivo)
	{
		Referencias[2]->SetWorldLocationAndRotation(Objetivo + FVector(0.f, 0.f, 75.f), Rot + FRotator(0.f, 35.f, 0.f));
		Referencias[3]->SetWorldLocationAndRotation(Objetivo + FVector(0.f, 0.f, 155.f), Rot + FRotator(0.f, 35.f, 0.f));
	}
}

UStaticMeshComponent* AAeroDronActor::Pieza(const TCHAR* Forma, const FName& Nombre, USceneComponent* Padre, const FVector& Pos,
	const FRotator& Rot, const FVector& Escala, const FLinearColor& Color)
{
	UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Nombre);
	C->SetupAttachment(Padre);
	C->SetRelativeLocationAndRotation(Pos, Rot);
	C->SetRelativeScale3D(Escala);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetMobility(EComponentMobility::Movable);
	const FString Ruta = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Forma, Forma);
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Ruta))
	{
		C->SetStaticMesh(M);
	}
	Colores.Add(Color);     // (el material se pone en BeginPlay: en el constructor aun no se pueden crear instancias)
	Todas.Add(C);
	return C;
}

void AAeroDronActor::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	for (int32 I = 0; Base != nullptr && I < Todas.Num() && I < Colores.Num(); ++I)
	{
		if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this))
		{
			Mid->SetVectorParameterValue(TEXT("Color"), Colores[I]);
			Todas[I]->SetMaterial(0, Mid);
			Materiales.Add(Mid);
		}
	}
}

void AAeroDronActor::Actualizar(const FVector& PosCm, const FQuat& Rot, const FAeroMuestra& M, float Dt)
{
	SetActorLocationAndRotation(PosCm, Rot);
	for (int32 I = 0; I < Helices.Num(); ++I)
	{
		const double Rpm = M.Rpm.IsValidIndex(I) ? M.Rpm[I] : 0.0;
		// (con una velocidad tope, como la helice de los aviones: a las rpm reales se veria quieta por el muestreo)
		const float Sentido = I < 2 ? 1.f : -1.f;
		Angulos[I] = FMath::Fmod(Angulos[I] + Sentido * (float)FMath::Min(Rpm, 1150.0) * 6.f * Dt, 360.f);
		Helices[I]->SetRelativeRotation(FRotator(0.f, Angulos[I], 0.f));
	}
	if (Estabilizador != nullptr)
	{
		// la camara se queda nivelada aunque el dron se incline: se deshace el cabeceo y el alabeo del cuerpo
		const FQuat Nivel = FRotator(0.f, Rot.Rotator().Yaw, 0.f).Quaternion();
		const FQuat Mira = Nivel * FRotator((float)M.DronGimbal, 0.f, 0.f).Quaternion();
		Estabilizador->SetWorldRotation(Mira);
	}
}

void AAeroDronActor::VerDesdeLaCamara(bool bCamara)
{
	for (UStaticMeshComponent* C : Todas)
	{
		if (C != nullptr && !Referencias.Contains(C))
		{
			C->SetVisibility(!bCamara);
		}
	}
}

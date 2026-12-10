#include "DSCampo.h"

#include "DSCasa.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"

ADSCampo::ADSCampo()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Raiz"));
	// (las formas del motor miden 100 cm: la escala es el tamano en metros). Lo pintado en el suelo son losas medio
	// enterradas de distinto grosor: asi sus caras no coinciden y no parpadean de lejos. La plataforma queda a 10 cm.
	auto T = [](const FVector& PosM, const FVector& TamM, float Yaw = 0.f)
	{
		return FTransform(FRotator(0.f, Yaw, 0.f), PosM * 100.0, TamM);
	};
	// terreno: una losa de 4 km (su cara de arriba en z = 0)
	Grupo(TEXT("Cube"), TEXT("Terreno"), FLinearColor(0.060f, 0.105f, 0.040f))->AddInstance(T(FVector(0, 0, -0.5), FVector(4000, 4000, 1)));
	// zona de trabajo de 100 m alrededor de la casa, algo mas clara, y una pista de 300 m por delante
	Grupo(TEXT("Cube"), TEXT("Zona"), FLinearColor(0.085f, 0.135f, 0.055f))->AddInstance(T(FVector(0, 0, 0), FVector(200, 200, 0.04)));
	UInstancedStaticMeshComponent* Asfalto = Grupo(TEXT("Cube"), TEXT("Asfalto"), FLinearColor(0.030f, 0.030f, 0.033f));
	Asfalto->AddInstance(T(FVector(250, -60, 0), FVector(300, 12, 0.07)));
	Asfalto->AddInstance(T(FVector(0, 0, 0), FVector(6, 6, 0.07)));
	// cuadricula de 25 m hasta 500 m: lineas claras de 12 cm (cada 100 m, de 25 cm)
	UInstancedStaticMeshComponent* Lineas = Grupo(TEXT("Cube"), TEXT("Lineas"), FLinearColor(0.42f, 0.46f, 0.36f));
	for (int32 I = -20; I <= 20; ++I)
	{
		const float An = I % 4 == 0 ? 0.25f : 0.12f;
		Lineas->AddInstance(T(FVector(I * 25.f, 0, 0), FVector(An, 1000, 0.10)));
		Lineas->AddInstance(T(FVector(0, I * 25.f, 0), FVector(1000, An, 0.10)));
	}
	// rayas de la pista
	for (int32 I = 0; I < 12; ++I)
	{
		Lineas->AddInstance(T(FVector(112.f + I * 25.f, -60, 0), FVector(10, 0.3, 0.12)));
	}
	// plataforma de casa: aro naranja de 1,5 m y centro blanco de 1 m
	Grupo(TEXT("Cylinder"), TEXT("CasaFuera"), FLinearColor(0.90f, 0.28f, 0.02f))->AddInstance(T(FVector(0, 0, 0), FVector(1.5, 1.5, 0.18)));
	Grupo(TEXT("Cylinder"), TEXT("CasaCentro"), FLinearColor(0.85f, 0.85f, 0.85f))->AddInstance(T(FVector(0, 0, 0), FVector(1.0, 1.0, 0.20)));
	// obstaculos y referencias: contenedores de 6 m, postes de 8 m, galpones y una torre
	UInstancedStaticMeshComponent* Azul = Grupo(TEXT("Cube"), TEXT("ContAzul"), FLinearColor(0.03f, 0.12f, 0.33f));
	UInstancedStaticMeshComponent* Rojo = Grupo(TEXT("Cube"), TEXT("ContRojo"), FLinearColor(0.42f, 0.05f, 0.03f));
	UInstancedStaticMeshComponent* Ocre = Grupo(TEXT("Cube"), TEXT("ContOcre"), FLinearColor(0.55f, 0.36f, 0.06f));
	Azul->AddInstance(T(FVector(60, 40, 1.3), FVector(6.1, 2.4, 2.6), 20.f));
	Rojo->AddInstance(T(FVector(63, 44, 3.9), FVector(6.1, 2.4, 2.6), 20.f));
	Rojo->AddInstance(T(FVector(72, 36, 1.3), FVector(6.1, 2.4, 2.6), -35.f));
	Ocre->AddInstance(T(FVector(-45, 55, 1.3), FVector(6.1, 2.4, 2.6), 80.f));
	Azul->AddInstance(T(FVector(-52, 51, 1.3), FVector(6.1, 2.4, 2.6), 80.f));
	Ocre->AddInstance(T(FVector(110, -25, 1.3), FVector(6.1, 2.4, 2.6), 5.f));
	UInstancedStaticMeshComponent* Galpon = Grupo(TEXT("Cube"), TEXT("Galpon"), FLinearColor(0.50f, 0.52f, 0.54f));
	UInstancedStaticMeshComponent* Techo = Grupo(TEXT("Cube"), TEXT("Techo"), FLinearColor(0.20f, 0.07f, 0.05f));
	const FVector Galpones[3] = { FVector(-70, -95, 0), FVector(150, 120, 0), FVector(330, 60, 0) };
	for (int32 I = 0; I < 3; ++I)
	{
		Galpon->AddInstance(T(Galpones[I] + FVector(0, 0, 3.5), FVector(30, 18, 7), I * 25.f));
		Techo->AddInstance(T(Galpones[I] + FVector(0, 0, 7.3), FVector(31, 19, 0.6), I * 25.f));
	}
	Galpon->AddInstance(T(FVector(220, -140, 12), FVector(5, 5, 24)));     // torre
	Techo->AddInstance(T(FVector(220, -140, 24.5), FVector(7, 7, 1)));
	UInstancedStaticMeshComponent* Poste = Grupo(TEXT("Cylinder"), TEXT("Postes"), FLinearColor(0.75f, 0.75f, 0.72f));
	UInstancedStaticMeshComponent* Punta = Grupo(TEXT("Sphere"), TEXT("Puntas"), FLinearColor(0.90f, 0.10f, 0.05f));
	for (int32 I = 0; I < 8; ++I)
	{
		const FVector P(FMath::Cos(I * PI / 4.f) * 100.f, FMath::Sin(I * PI / 4.f) * 100.f, 0.f);
		Poste->AddInstance(T(P + FVector(0, 0, 4), FVector(0.14, 0.14, 8)));
		Punta->AddInstance(T(P + FVector(0, 0, 8.1), FVector(0.4, 0.4, 0.4)));
	}
	// arboles (tronco y copa) repartidos a partir de 130 m, siempre los mismos
	UInstancedStaticMeshComponent* Tronco = Grupo(TEXT("Cylinder"), TEXT("Troncos"), FLinearColor(0.10f, 0.065f, 0.035f));
	UInstancedStaticMeshComponent* Copa = Grupo(TEXT("Sphere"), TEXT("Copas"), FLinearColor(0.035f, 0.115f, 0.030f));
	UInstancedStaticMeshComponent* Copa2 = Grupo(TEXT("Sphere"), TEXT("Copas2"), FLinearColor(0.060f, 0.150f, 0.035f));
	FRandomStream Azar(20261210);
	for (int32 I = 0; I < 420; ++I)
	{
		const float R = 130.f + 1500.f * FMath::Square(Azar.FRand());
		const float A = Azar.FRand() * 2.f * PI;
		const FVector P(FMath::Cos(A) * R, FMath::Sin(A) * R, 0.f);
		// fuera de la pista y de los galpones
		if ((P.X > 90.f && P.X < 410.f && FMath::Abs(P.Y + 60.f) < 25.f) || FVector::Dist2D(P, Galpones[1]) < 30.f || FVector::Dist2D(P, Galpones[2]) < 30.f)
		{
			continue;
		}
		const float H = 5.f + 7.f * Azar.FRand();
		Tronco->AddInstance(T(P + FVector(0, 0, H * 0.3f), FVector(0.35, 0.35, H * 0.6f)));
		(I % 2 == 0 ? Copa : Copa2)->AddInstance(T(P + FVector(0, 0, H * 0.75f), FVector(H * 0.7f, H * 0.7f, H * 0.65f)));
	}
	// el objetivo de los ejercicios de camara: un vehiculo rojo (caja de 4,4 x 1,9 m con la cabina oscura encima)
	const FVector Tam[2] = { FVector(4.4f, 1.9f, 0.9f), FVector(2.2f, 1.7f, 0.7f) };
	for (int32 I = 0; I < 2; ++I)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Objetivo%d"), I));
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		C->SetRelativeScale3D(Tam[I]);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetVisibility(false);
		Objetivo.Add(C);
	}
}

UInstancedStaticMeshComponent* ADSCampo::Grupo(const TCHAR* Forma, const FName& Nombre, const FLinearColor& Color)
{
	UInstancedStaticMeshComponent* C = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Nombre);
	C->SetupAttachment(RootComponent);
	C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Forma, Forma)));
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetMobility(EComponentMobility::Movable);
	Grupos.Add(C);
	Colores.Add(Color);
	return C;
}

void ADSCampo::Situar(bool bEscenarioReal, bool bEnPista)
{
	if (!bEscenarioReal)
	{
		return;
	}
	bSoloCasa = true;
	SetActorTransform(DSCasa::T());
	for (UInstancedStaticMeshComponent* G : Grupos)
	{
		const FString N = G->GetName();
		// (los de ala fija salen de la pista: sin plataforma)
		G->SetVisibility(!bEnPista && (N == TEXT("CasaFuera") || N == TEXT("CasaCentro")));
	}
	// el cielo que puso BeginPlay sobra: el mapa trae el suyo
	for (AActor* A : Cielo)
	{
		if (A != nullptr)
		{
			A->Destroy();
		}
	}
	Cielo.Reset();
	Sol = nullptr;
	LuzCielo = nullptr;
}

void ADSCampo::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	auto Color = [this, Base](UMeshComponent* C, const FLinearColor& Col)
	{
		if (UMaterialInstanceDynamic* Mid = Base != nullptr ? UMaterialInstanceDynamic::Create(Base, this) : nullptr)
		{
			Mid->SetVectorParameterValue(TEXT("Color"), Col);
			C->SetMaterial(0, Mid);
			Materiales.Add(Mid);
		}
	};
	for (int32 I = 0; I < Grupos.Num(); ++I)
	{
		Color(Grupos[I], Colores[I]);
	}
	Color(Objetivo[0], FLinearColor(0.75f, 0.06f, 0.04f));
	Color(Objetivo[1], FLinearColor(0.08f, 0.09f, 0.11f));

	// el cielo: sol, atmosfera, luz del cielo, bruma y nubes
	UWorld* W = GetWorld();
	Sol = W->SpawnActor<ADirectionalLight>();
	Cielo.Add(Sol);
	if (UDirectionalLightComponent* L = Sol != nullptr ? Cast<UDirectionalLightComponent>(Sol->GetLightComponent()) : nullptr)
	{
		L->SetMobility(EComponentMobility::Movable);
		L->SetAtmosphereSunLight(true);
		L->SetIntensity(8.f);
		L->SetDynamicShadowDistanceMovableLight(60000.f);
	}
	if (AActor* Atm = W->SpawnActor<AActor>())
	{
		Cielo.Add(Atm);
		USkyAtmosphereComponent* C = NewObject<USkyAtmosphereComponent>(Atm, TEXT("Atmosfera"));
		Atm->SetRootComponent(C);
		C->RegisterComponent();
		UVolumetricCloudComponent* N = NewObject<UVolumetricCloudComponent>(Atm, TEXT("Nubes"));
		N->SetupAttachment(C);
		N->RegisterComponent();
	}
	LuzCielo = W->SpawnActor<ASkyLight>();
	Cielo.Add(LuzCielo);
	if (USkyLightComponent* S = LuzCielo != nullptr ? LuzCielo->GetLightComponent() : nullptr)
	{
		S->SetMobility(EComponentMobility::Movable);
		S->SetRealTimeCapture(true);
	}
	if (AExponentialHeightFog* Bruma = W->SpawnActor<AExponentialHeightFog>())
	{
		Cielo.Add(Bruma);
		if (UExponentialHeightFogComponent* F = Bruma->GetComponent())
		{
			F->SetFogDensity(0.004f);
		}
	}
	PonerCielo(10.0, 0.2);
}

void ADSCampo::PonerCielo(double Hora, double Nubes)
{
	if (Sol == nullptr || FMath::Abs(Hora - HoraPuesta) < 0.01)
	{
		return;
	}
	HoraPuesta = Hora;
	// el sol sale a las 6 por delante-derecha, pasa alto al mediodia y se pone a las 18 (de noche queda bajo el horizonte)
	const double Fase = (Hora - 6.0) / 12.0 * PI;
	const float Altura = (float)(68.0 * FMath::Sin(Fase));
	const float Rumbo = (float)(60.0 + (Hora - 6.0) * 15.0);
	Sol->SetActorRotation(FRotator(-Altura, Rumbo + 180.f, 0.f));
}

void ADSCampo::PonerObjetivo(bool bVisible, const FVector& PosCm)
{
	const float Altos[2] = { 75.f, 155.f };
	for (int32 I = 0; I < Objetivo.Num(); ++I)
	{
		Objetivo[I]->SetVisibility(bVisible);
		if (bVisible)
		{
			Objetivo[I]->SetWorldLocationAndRotation(FVector(PosCm.X, PosCm.Y, DSCasa::T().GetLocation().Z + Altos[I]), FRotator(0.f, 35.f, 0.f));
		}
	}
}

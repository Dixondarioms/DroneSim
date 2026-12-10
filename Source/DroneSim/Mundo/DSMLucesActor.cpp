#include "Mundo/DSMLucesActor.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Mundo/DSMCieloActor.h"
#include "Mundo/DSMEscenario.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	// tamano angular de una luz (rad): ~3,5 pixeles en 1920 px con 75 grados de campo (con 1,7 casi no se veian)
	constexpr float AnguloLuz = 0.0024f;
	constexpr float MinimoM = 0.35f;
	const FLinearColor Blanco(1.f, 0.9f, 0.72f), Verde(0.2f, 1.f, 0.35f), Rojo(1.f, 0.08f, 0.04f), Ambar(1.f, 0.65f, 0.2f);
}

ADSMLucesActor::ADSMLucesActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Raiz"));
}

UInstancedStaticMeshComponent* ADSMLucesActor::Capa(const TCHAR* Nombre, const FLinearColor& Color)
{
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, Nombre);
	C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	C->SetupAttachment(RootComponent);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materiales/M_Color.M_Color")))
	{
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Base, this);
		D->SetVectorParameterValue(TEXT("Color"), FLinearColor::Black);
		D->SetVectorParameterValue(TEXT("ColorEmisivo"), Color);
		D->SetScalarParameterValue(TEXT("Emisivo"), 0.f);
		C->SetMaterial(0, D);
		MaterialesPista.Add(D);
	}
	C->RegisterComponent();
	Capas.Add(C);
	Posiciones.AddDefaulted();
	return C;
}

bool ADSMLucesActor::Suelo(const FVector2D& EsteNorte, FVector& Out) const
{
	const FVector Xy(EsteNorte.X * 100.0, -EsteNorte.Y * 100.0, 0.0);
	FHitResult Hit;
	FCollisionQueryParams P(SCENE_QUERY_STAT(AeroLuz), /*bTraceComplex=*/true, this);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Xy + FVector(0, 0, 500000), Xy - FVector(0, 0, 500000), ECC_Visibility, P))
	{
		return false;
	}
	Out = Hit.ImpactPoint + FVector(0, 0, 40.f);     // la luz, 40 cm sobre el suelo
	return true;
}

void ADSMLucesActor::BeginPlay()
{
	Super::BeginPlay();
	const FDSMEscenario& Esc = FDSMEscenario::DelMundo(GetWorld());
	FString Texto;
	TSharedPtr<FJsonObject> Raiz;
	const FString Ruta = FPaths::ProjectContentDir() / FString::Printf(TEXT("Data/pistas_%s.json"), *Esc.Id);
	if (!FFileHelper::LoadFileToString(Texto, *Ruta) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Texto), Raiz) || !Raiz.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("DRONESIM-LUCES falta %s (Pendiente/pistas.py)"), *Ruta);
		return;
	}
	UInstancedStaticMeshComponent* Bordes = Capa(TEXT("Bordes"), Blanco);
	UInstancedStaticMeshComponent* Umbrales = Capa(TEXT("Umbrales"), Verde);
	UInstancedStaticMeshComponent* Fines = Capa(TEXT("Fines"), Rojo);
	UInstancedStaticMeshComponent* Aproximacion = Capa(TEXT("Aproximacion"), Blanco);
	UStaticMesh* Esfera = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materiales/M_Color.M_Color"));

	auto Poner = [&](int32 Capa_, const FVector2D& EN)
	{
		FVector P;
		if (Suelo(EN, P))
		{
			Posiciones[Capa_].Add(P);
		}
	};
	int32 Luces = 0;
	for (const TSharedPtr<FJsonValue>& V : Raiz->GetArrayField(TEXT("pistas")))
	{
		const TSharedPtr<FJsonObject> Pista = V->AsObject();
		if (!Pista->GetBoolField(TEXT("iluminada")))
		{
			continue;
		}
		const TArray<TSharedPtr<FJsonValue>>& Puntas = Pista->GetArrayField(TEXT("puntas"));
		const float Ancho = (float)Pista->GetNumberField(TEXT("ancho_m"));
		for (int32 K = 0; K < 2; ++K)
		{
			const TSharedPtr<FJsonObject> Desde = Puntas[K]->AsObject(), Hacia = Puntas[1 - K]->AsObject();
			const FVector2D A(Desde->GetNumberField(TEXT("este")), Desde->GetNumberField(TEXT("norte")));
			const FVector2D B(Hacia->GetNumberField(TEXT("este")), Hacia->GetNumberField(TEXT("norte")));
			const float Largo = FVector2D::Distance(A, B);
			const FVector2D U = (B - A) / Largo;               // hacia donde se aterriza
			const FVector2D Izq(-U.Y, U.X);                    // a la izquierda del piloto
			const float Desplazado = (float)Desde->GetNumberField(TEXT("desplazado_m"));
			const FVector2D Umbral = A + U * Desplazado;
			// bordes (cada punta pone su mitad de la izquierda: entre las dos quedan los dos lados)
			for (float S = 0.f; S <= Largo + 0.1f; S += 60.f)
			{
				Poner(0, A + U * S + Izq * (Ancho * 0.5f + 1.5f));
			}
			// umbral verde a lo ancho y, 2 m antes del pavimento, el rojo del fin de la pista de enfrente
			for (float W = -Ancho * 0.5f; W <= Ancho * 0.5f + 0.1f; W += 3.f)
			{
				Poner(1, Umbral + Izq * W);
				Poner(2, A - U * 2.f + Izq * W);
			}
			// aproximacion: linea central cada 30 m hasta 420 m y una barra de 30 m a los 300 m
			for (float D = 30.f; D <= 420.f; D += 30.f)
			{
				Poner(3, A - U * D);
			}
			for (float W = -15.f; W <= 15.1f; W += 3.f)
			{
				Poner(3, A - U * 300.f + Izq * W);
			}
			// PAPI: 4 luces a la izquierda, a 300 m del umbral, la mas cercana a la pista a 3,5 grados
			const float Angulos[4] = { 3.5f, 3.17f, 2.83f, 2.5f };
			for (int32 I = 0; I < 4; ++I)
			{
				FVector P;
				if (Esfera == nullptr || Base == nullptr || !Suelo(Umbral + U * 300.f + Izq * (Ancho * 0.5f + 15.f + 9.f * I), P))
				{
					continue;
				}
				UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
				C->SetStaticMesh(Esfera);
				C->SetupAttachment(RootComponent);
				C->SetMobility(EComponentMobility::Movable);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				C->SetCastShadow(false);
				UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Base, this);
				D->SetVectorParameterValue(TEXT("Color"), FLinearColor::Black);
				C->SetMaterial(0, D);
				C->SetWorldLocation(P + FVector(0, 0, 60.f));
				C->RegisterComponent();
				ComponentesPapi.Add(C);
				Papis.Add({ C, D, Angulos[I] });
			}
		}
	}
	for (int32 I = 0; I < Capas.Num(); ++I)
	{
		TArray<FTransform> T;
		for (const FVector& P : Posiciones[I])
		{
			T.Add(FTransform(FQuat::Identity, P, FVector(MinimoM)));
		}
		Capas[I]->AddInstances(T, false, true);
		Luces += T.Num();
	}
	UE_LOG(LogTemp, Log, TEXT("DRONESIM-LUCES %s: %d luces de pista y %d de PAPI"), *Esc.Codigo, Luces, Papis.Num());
}

void ADSMLucesActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (Cam == nullptr)
	{
		return;
	}
	const FVector Ojo = Cam->GetCameraLocation();
	float Luz = 1.f;
	for (TActorIterator<ADSMCieloActor> It(GetWorld()); It; ++It)
	{
		Luz = It->Luz;
		break;
	}
	// brillo: con la exposicion de dia (EV ~13) hace falta mucho mas que de noche (EV ~2-4)
	const float BrilloPista = (1.f - FMath::SmoothStep(0.25f, 0.7f, Luz)) * 400.f;
	for (UMaterialInstanceDynamic* D : MaterialesPista)
	{
		D->SetScalarParameterValue(TEXT("Emisivo"), BrilloPista);
	}
	const float BrilloPapi = FMath::Lerp(400.f, 25000.f, Luz);
	for (FPapi& P : Papis)
	{
		const FVector L = P.Luz->GetComponentLocation();
		const float Horizontal = FVector2D(Ojo.X - L.X, Ojo.Y - L.Y).Size();
		const float Angulo = FMath::RadiansToDegrees(FMath::Atan2(Ojo.Z - L.Z, FMath::Max(Horizontal, 1.f)));
		P.Material->SetVectorParameterValue(TEXT("ColorEmisivo"), Angulo > P.AnguloGrados ? Blanco : Rojo);
		// de cerca, menos brillo y del tamano de la lampara real (~0,4 m): al tocar se veian como focos enormes
		const float DistM = (Ojo - L).Size() / 100.f;
		P.Material->SetScalarParameterValue(TEXT("Emisivo"), BrilloPapi * FMath::Clamp(DistM / 1500.f, 0.08f, 1.f));
		const float S = FMath::Max(0.4f, DistM * AnguloLuz * 1.2f);
		P.Luz->SetWorldScale3D(FVector(S));
	}
	// agrandar las luces de la pista con la distancia (cada 0,2 s; solo si estan encendidas)
	const double Ahora = FPlatformTime::Seconds();
	if (BrilloPista <= 0.f || Ahora - UltimoAjuste < 0.2)
	{
		return;
	}
	UltimoAjuste = Ahora;
	for (int32 I = 0; I < Capas.Num(); ++I)
	{
		TArray<FTransform> T;
		T.Reserve(Posiciones[I].Num());
		for (const FVector& P : Posiciones[I])
		{
			T.Add(FTransform(FQuat::Identity, P, FVector(FMath::Max(MinimoM, (Ojo - P).Size() / 100.f * AnguloLuz))));
		}
		Capas[I]->BatchUpdateInstancesTransforms(0, T, /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/true, /*bTeleport=*/true);
	}
}

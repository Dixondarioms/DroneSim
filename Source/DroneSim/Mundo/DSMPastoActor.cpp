#include "Mundo/DSMPastoActor.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Mundo/DSMZonaActor.h"

namespace
{
	constexpr double RadioM = 100.0;          // alrededor de la cámara
	constexpr double AlturaSembrarM = 350.0;  // sobre el suelo
	constexpr double MoverM = 60.0;           // se vuelve a sembrar al alejarse esto
	constexpr double PasoSueloM = 4.0;        // rejilla de rayos para la altura del suelo
}

ADSMPastoActor::ADSMPastoActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.5f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Raiz"));
}

void ADSMPastoActor::BeginPlay()
{
	Super::BeginPlay();
	if (FParse::Param(FCommandLine::Get(), TEXT("dssinpasto")))
	{
		SetActorTickEnabled(false);
		return;
	}
	// las máscaras: int32 ancho, int32 alto, float lado_m y la máscara (uint8, fila 0 al norte) comprimida con zlib
	double E, N, L;
	FString Ruta;
	for (int32 Z = 0; ADSMZonaActor::ZonaConDetalle(Z, E, N, L, Ruta); ++Z)
	{
		FString Nombre = FPaths::GetBaseFilename(Ruta);     // (/Game/Zonas/T_Zona_placera.T_Zona_placera -> T_Zona_placera)
		Nombre.RemoveFromStart(TEXT("T_Zona_"));
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *(FPaths::ProjectContentDir() / TEXT("Data/zonas/pasto") / (Nombre + TEXT(".bin")))) || Bytes.Num() < 12)
		{
			continue;
		}
		FMascara M;
		FMemory::Memcpy(&M.Ancho, Bytes.GetData(), 4);
		FMemory::Memcpy(&M.Alto, Bytes.GetData() + 4, 4);
		float LadoF = 0.f;
		FMemory::Memcpy(&LadoF, Bytes.GetData() + 8, 4);
		M.Datos.SetNumUninitialized(M.Ancho * M.Alto);
		if (!FCompression::UncompressMemory(NAME_Zlib, M.Datos.GetData(), M.Datos.Num(), Bytes.GetData() + 12, Bytes.Num() - 12))
		{
			UE_LOG(LogTemp, Warning, TEXT("DRONESIM-PASTO no se pudo descomprimir la máscara de %s"), *Nombre);
			continue;
		}
		M.EsteM = E;
		M.NorteM = N;
		M.LadoM = LadoF;
		M.Textura = Ruta;
		Mascaras.Add(MoveTemp(M));
	}
	UStaticMesh* Mata = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Venezuela/Biblioteca/BaseSucre/biblioteca/StaticMeshes/BS_Mata_pasto.BS_Mata_pasto"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Zonas/M_PastoZona.M_PastoZona"));
	if (Mascaras.Num() == 0 || Mata == nullptr || Base == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("DRONESIM-PASTO sin pasto (máscaras %d, malla %d, material %d)"), Mascaras.Num(), Mata != nullptr, Base != nullptr);
		SetActorTickEnabled(false);
		return;
	}
	Matas = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, TEXT("Matas"));
	Matas->SetStaticMesh(Mata);
	Matas->SetupAttachment(RootComponent);
	Matas->SetMobility(EComponentMobility::Movable);
	Matas->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Matas->SetCanEverAffectNavigation(false);
	Matas->SetCastShadow(false);
	Matas->bAffectDistanceFieldLighting = false;
	Matas->SetCullDistances(int32(RadioM * 80.0), int32(RadioM * 100.0));
	Material = UMaterialInstanceDynamic::Create(Base, this);
	Matas->SetMaterial(0, Material);
	Matas->RegisterComponent();
	UE_LOG(LogTemp, Log, TEXT("DRONESIM-PASTO %d máscaras de pasto"), Mascaras.Num());
}

void ADSMPastoActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (Cam == nullptr || Matas == nullptr)
	{
		return;
	}
	const FVector Ojo = Cam->GetCameraLocation();
	// la altura sobre el suelo: un rayo hacia abajo
	FHitResult Golpe;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DSMPastoAltura), false, this);
	const bool bSuelo = GetWorld()->LineTraceSingleByChannel(Golpe, Ojo, Ojo - FVector(0, 0, AlturaSembrarM * 100.0 + 50000.0), ECC_Visibility, Q);
	if (!bSuelo || (Ojo.Z - Golpe.ImpactPoint.Z) > AlturaSembrarM * 100.0)
	{
		return;
	}
	if (FVector::Dist2D(Ojo, Sembrado) > MoverM * 100.0)
	{
		Sembrar(Ojo);
	}
}

void ADSMPastoActor::Sembrar(const FVector& CentroCm)
{
	Sembrado = CentroCm;
	Matas->ClearInstances();
	// la zona donde está la cámara (metros: X este, Y sur)
	const double Este = CentroCm.X / 100.0, Norte = -CentroCm.Y / 100.0;
	int32 Zona = INDEX_NONE;
	for (int32 Z = 0; Z < Mascaras.Num(); ++Z)
	{
		if (FMath::Abs(Este - Mascaras[Z].EsteM) < Mascaras[Z].LadoM * 0.5 && FMath::Abs(Norte - Mascaras[Z].NorteM) < Mascaras[Z].LadoM * 0.5)
		{
			Zona = Z;
		}
	}
	if (Zona == INDEX_NONE)
	{
		return;
	}
	const FMascara& M = Mascaras[Zona];
	if (Zona != ZonaMaterial)
	{
		ZonaMaterial = Zona;
		if (UTexture2D* Foto = LoadObject<UTexture2D>(nullptr, *M.Textura))
		{
			Material->SetTextureParameterValue(TEXT("Foto"), Foto);
		}
		Material->SetVectorParameterValue(TEXT("Rect"), FLinearColor((float)(M.EsteM - M.LadoM * 0.5), (float)(M.NorteM + M.LadoM * 0.5), (float)(1.0 / M.LadoM), (float)(1.0 / M.LadoM)));
	}
	const double Tiempo0 = FPlatformTime::Seconds();
	// la altura del suelo en una rejilla de 4 m (un rayo por nodo), y entre nodos se interpola
	const int32 Nodos = FMath::CeilToInt32(RadioM * 2.0 / PasoSueloM) + 1;
	TArray<float> Suelo;
	Suelo.SetNumUninitialized(Nodos * Nodos);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DSMPasto), true, this);
	const double X0 = CentroCm.X - RadioM * 100.0, Y0 = CentroCm.Y - RadioM * 100.0;
	for (int32 J = 0; J < Nodos; ++J)
	{
		for (int32 I = 0; I < Nodos; ++I)
		{
			const FVector P(X0 + I * PasoSueloM * 100.0, Y0 + J * PasoSueloM * 100.0, 0.0);
			FHitResult H;
			Suelo[J * Nodos + I] = GetWorld()->LineTraceSingleByChannel(H, P + FVector(0, 0, 500000.0), P - FVector(0, 0, 500000.0), ECC_Visibility, Q)
				? (float)H.ImpactPoint.Z : TNumericLimits<float>::Lowest();
		}
	}
	const auto AlturaSuelo = [&](double X, double Y, float& Z) -> bool
	{
		const double Fx = (X - X0) / (PasoSueloM * 100.0), Fy = (Y - Y0) / (PasoSueloM * 100.0);
		const int32 I = FMath::Clamp((int32)Fx, 0, Nodos - 2), J = FMath::Clamp((int32)Fy, 0, Nodos - 2);
		const float A = Suelo[J * Nodos + I], B = Suelo[J * Nodos + I + 1], C = Suelo[(J + 1) * Nodos + I], D = Suelo[(J + 1) * Nodos + I + 1];
		if (FMath::Min(FMath::Min(A, B), FMath::Min(C, D)) == TNumericLimits<float>::Lowest())
		{
			return false;
		}
		const float U = (float)(Fx - I), V = (float)(Fy - J);
		Z = FMath::Lerp(FMath::Lerp(A, B, U), FMath::Lerp(C, D, U), V);
		return true;
	};
	// las matas: hasta ~12 por m2 donde la máscara está a tope (más ralas hacia el borde del círculo)
	TArray<FTransform> Nuevas;
	FRandomStream Azar(FMath::RoundToInt32(CentroCm.X * 0.01) * 7919 + FMath::RoundToInt32(CentroCm.Y * 0.01));
	const double MppM = M.LadoM / M.Ancho;
	const int32 Intentos = FMath::RoundToInt32(PI * RadioM * RadioM * 12.0);
	Nuevas.Reserve(Intentos / 3);
	for (int32 K = 0; K < Intentos; ++K)
	{
		const double R = RadioM * FMath::Sqrt(Azar.FRand()), Ang = Azar.FRand() * 2.0 * PI;
		const double X = CentroCm.X + FMath::Cos(Ang) * R * 100.0, Y = CentroCm.Y + FMath::Sin(Ang) * R * 100.0;
		const double Px = (X / 100.0 - (M.EsteM - M.LadoM * 0.5)) / MppM, Py = ((M.NorteM + M.LadoM * 0.5) - (-Y / 100.0)) / MppM;
		if (Px < 0 || Py < 0 || Px >= M.Ancho || Py >= M.Alto)
		{
			continue;
		}
		const float Densidad = M.Datos[(int32)Py * M.Ancho + (int32)Px] / 255.f;
		const float Borde = (float)FMath::Clamp((RadioM - R) / 25.0, 0.0, 1.0);
		if (Azar.FRand() > Densidad * Borde)
		{
			continue;
		}
		float Z;
		if (!AlturaSuelo(X, Y, Z))
		{
			continue;
		}
		const float K2 = Azar.FRandRange(2.2f, 3.6f);
		FTransform T;
		T.SetLocation(FVector(X, Y, Z - 2.0));
		T.SetRotation(FQuat(FVector::UpVector, Azar.FRand() * 2.f * PI));
		T.SetScale3D(FVector(K2, K2, K2 * Azar.FRandRange(0.8f, 1.3f)));
		Nuevas.Add(T);
	}
	Matas->AddInstances(Nuevas, false, /*bWorldSpace=*/true);
	UE_LOG(LogTemp, Log, TEXT("DRONESIM-PASTO %d matas sembradas en la zona %d (%.2f s)"), Nuevas.Num(), Zona, FPlatformTime::Seconds() - Tiempo0);
}

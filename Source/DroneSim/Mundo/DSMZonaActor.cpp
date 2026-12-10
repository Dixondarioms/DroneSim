#include "Mundo/DSMZonaActor.h"
#include "Engine/Engine.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Mundo/DSMMundo.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "Mundo/DSMCiudadActor.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"

namespace
{
	constexpr double PasoM = 12.0;         // entre muestras del relieve
	constexpr double SobreElSueloCm = 22.0;
	// zonas con detalle propio: dónde están (metros desde el origen del escenario) y cómo se llama su textura
	struct FZonaConDetalle
	{
		double EsteM, NorteM;
		const TCHAR* Textura;
		double LadoM;     // el lado del cuadrado: el mismo que LADOS de generar_zona_detalle.py
	};
	const FZonaConDetalle Zonas[] = {
		{ 10570.0, 690.0, TEXT("/Game/Zonas/T_Zona_placera.T_Zona_placera"), 6144.0 },
		{ 10050.0, -7540.0, TEXT("/Game/Zonas/T_Zona_bael.T_Zona_bael"), 6144.0 },
		{ 0.0, 0.0, TEXT("/Game/Zonas/T_Zona_sucre.T_Zona_sucre"), 3072.0 },     // (3 km desde el 04-12: con 2 km la punta oeste de la pista quedaba fuera y asomaba la losa oscura del modelo; el mismo lado que en LADOS)
	};
}

bool ADSMZonaActor::ZonaConDetalle(int32 I, double& EsteM, double& NorteM, double& LadoM, FString& Textura)
{
	if (I < 0 || I >= UE_ARRAY_COUNT(Zonas))
	{
		return false;
	}
	EsteM = Zonas[I].EsteM;
	NorteM = Zonas[I].NorteM;
	LadoM = Zonas[I].LadoM;
	Textura = Zonas[I].Textura;
	return true;
}

ADSMZonaActor::ADSMZonaActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.5f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Raiz"));
	Parche = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Parche"));
	Parche->SetupAttachment(RootComponent);
	Parche->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Parche->SetCastShadow(false);
	for (int32 I = 0; I < 2; ++I)
	{
		UStaticMeshComponent* Panel = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Panel%d"), I));
		Panel->SetupAttachment(RootComponent);
		Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Panel->SetMobility(EComponentMobility::Movable);
		Panel->SetCastShadow(false);
		Panel->SetVisibility(false);
		Paneles.Add(Panel);
	}
}

void ADSMZonaActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// (con el escenario ya cargado: los rayos necesitan el relieve)
	if (GetWorld()->GetTimeSeconds() < 1.0f)
	{
		return;
	}
	const FVector Centro = DSMMundo::ZonaCm();
	if (!Centro.Equals(CentroArmado, 1.0))
	{
		Armar(Centro);
	}
}

void ADSMZonaActor::Armar(const FVector& CentroCm)
{
	CentroArmado = CentroCm;
	// Lejos de la base las sombras virtuales del sol fallan sobre el relieve (una sola malla de 50 km): dejan
	// rectángulos y arcos negros en el suelo. A más de 5 km del origen se pasa a las sombras en cascada, que el
	// cielo ya deja preparadas (ADSMCieloActor); cerca de la base se vuelve a las virtuales.
	if (IConsoleVariable* Virtuales = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.Enable")))
	{
		// (con el visor siempre en cascada: las virtuales cuestan demasiado en estéreo)
		// (en DroneSim siempre en cascada: volando bajo, las virtuales dejaban manchas negras de borde recto al pie de los cerros)
		const int32 Quiere = 0;
		if (Virtuales->GetInt() != Quiere)
		{
			Virtuales->Set(Quiere, ECVF_SetByCode);
			UE_LOG(LogTemp, Log, TEXT("DRONESIM-ZONA sombras virtuales %s (zona a %.1f km del origen)"), Quiere ? TEXT("encendidas") : TEXT("apagadas"), CentroCm.Size2D() / 100000.0);
		}
	}
	Parche->ClearAllMeshSections();
	for (UStaticMeshComponent* Panel : Paneles)
	{
		Panel->SetVisibility(false);
	}
	const FZonaConDetalle* Zona = nullptr;
	for (const FZonaConDetalle& Z : Zonas)
	{
		if (FMath::Abs(CentroCm.X - Z.EsteM * 100.0) < 5000.0 && FMath::Abs(CentroCm.Y + Z.NorteM * 100.0) < 5000.0)
		{
			Zona = &Z;
		}
	}
	UTexture2D* Foto = Zona != nullptr ? LoadObject<UTexture2D>(nullptr, Zona->Textura, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Zonas/M_ZonaDetalle.M_ZonaDetalle"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Foto == nullptr || Base == nullptr)
	{
		return;     // zona sin detalle propio (la Base Sucre tiene su zona 3D)
	}

	// la rejilla, amoldada al relieve con un rayo por muestra
	const double LadoM = Zona->LadoM;
	const int32 N = FMath::RoundToInt32(LadoM / PasoM) + 1;
	const auto Suelo = [this](double X, double Y, double& Z) -> bool
	{
		FHitResult Golpe;
		FCollisionQueryParams Consulta(SCENE_QUERY_STAT(DSMZona), /*bTraceComplex=*/true, this);
		Consulta.bReturnFaceIndex = true;
		// solo el suelo: los edificios de las celdas de la Base Sucre (BS_Edif_*) y lo instanciado (árboles, props) se
		// saltan, que si no la foto se subía a sus techos como una carpa. También los postes, cables y luces de las
		// calles (BS_Calles_*): un rayo dio en el tendido eléctrico junto a los hangares y la foto subía 9 m en pico (02-12)
		for (int32 Intento = 0; Intento < 6; ++Intento)
		{
			if (!GetWorld()->LineTraceSingleByChannel(Golpe, FVector(X, Y, 500000.0), FVector(X, Y, -500000.0), ECC_Visibility, Consulta))
			{
				return false;
			}
			const UStaticMeshComponent* C = Cast<UStaticMeshComponent>(Golpe.GetComponent());
			bool bEncima = C != nullptr && (C->IsA<UInstancedStaticMeshComponent>()
				|| (C->GetStaticMesh() != nullptr && C->GetStaticMesh()->GetName().StartsWith(TEXT("BS_Edif"))));
			if (!bEncima && C != nullptr && Golpe.FaceIndex >= 0)
			{
				int32 Seccion = 0;
				const UMaterialInterface* M = C->GetMaterialFromCollisionFaceIndex(Golpe.FaceIndex, Seccion);
				const FString Nombre = M != nullptr ? M->GetName() : FString();
				bEncima = Nombre.Contains(TEXT("Poste")) || Nombre.Contains(TEXT("Cable")) || Nombre.Contains(TEXT("Luz"))
					|| Nombre.Contains(TEXT("Lente")) || Nombre.Contains(TEXT("PAPI"));
			}
			if (!bEncima)
			{
				Z = Golpe.ImpactPoint.Z;
				return true;
			}
			Consulta.AddIgnoredComponent(C);
		}
		return false;
	};
	TArray<FVector> Vertices;
	TArray<FVector> Normales;
	TArray<FVector2D> UV;
	TArray<FLinearColor> Colores;
	TArray<FProcMeshTangent> Tangentes;
	TArray<int32> Triangulos;
	Vertices.Reserve(N * N);
	double UltimaZ = 0.0;
	int32 Fallos = 0;
	for (int32 J = 0; J < N; ++J)
	{
		for (int32 I = 0; I < N; ++I)
		{
			// U crece hacia el este y V hacia el sur, como la imagen (norte arriba) y como los ejes del mundo
			const double U = (double)I / (N - 1), V = (double)J / (N - 1);
			const double X = CentroCm.X + (U - 0.5) * LadoM * 100.0, Y = CentroCm.Y + (V - 0.5) * LadoM * 100.0;
			double Z = UltimaZ;
			if (!Suelo(X, Y, Z))
			{
				++Fallos;
			}
			UltimaZ = Z;
			Vertices.Add(FVector(X, Y, Z + SobreElSueloCm));
			UV.Add(FVector2D(U, V));
			// se desvanece entre el 88 % y el 98 % del medio lado (por el lado más cercano al borde)
			const double Borde = FMath::Max(FMath::Abs(U - 0.5), FMath::Abs(V - 0.5)) * 2.0;
			Colores.Add(FLinearColor(1.f, 1.f, 1.f, 1.f - (float)FMath::SmoothStep(0.88, 0.98, Borde)));
		}
	}
	// Sobre el lago el parche no se dibuja (06-12): su agua, más oscura que la de la foto satelital de alrededor, cortaba
	// contra la lámina del lago en una línea en escalera. El vértice que cae en agua queda transparente y el fundido
	// hasta sus vecinos hace la orilla.
	{
		const ADSMCiudadActor* Ciudad = nullptr;
		for (TActorIterator<ADSMCiudadActor> It(GetWorld()); It; ++It)
		{
			Ciudad = *It;
			break;
		}
		int32 EnAgua = 0;
		for (int32 K = 0; Ciudad != nullptr && K < Vertices.Num(); ++K)
		{
			double Tope = 0.0;
			if (Ciudad->SuperficieEn(Vertices[K], Tope) == ADSMCiudadActor::ESuperficie::Agua)
			{
				Colores[K].A = 0.f;
				++EnAgua;
			}
		}
		UE_LOG(LogTemp, Log, TEXT("DRONESIM-ZONA %d de %d puntos del parche caen en agua y no se dibujan"), EnAgua, Vertices.Num());
	}
	// El relieve de abajo (terreno_svbs) es una malla con sus propias diagonales: entre dos muestras del parche, en sus
	// pliegues, quedaba hasta medio metro por encima de lo interpolado y asomaba en franjas rectas verde-amarillas (02-12).
	// Se mide también el medio de cada lado y el centro de cada cuadro, y donde el suelo queda por encima del parche se
	// suben esos vértices lo que falte (sin subir todo el parche, que en la llanura dejaría los pies hundidos en la foto).
	{
		const double Paso = LadoM * 100.0 / (N - 1);
		TArray<double> Subir;
		Subir.SetNumZeroed(N * N);
		const auto Medir = [&](double X, double Y, std::initializer_list<int32> Esquinas)
		{
			double Zs = 0.0;
			if (!Suelo(X, Y, Zs))
			{
				return;
			}
			double Plano = 0.0;
			for (const int32 K : Esquinas)
			{
				Plano += Vertices[K].Z - SobreElSueloCm;
			}
			const double Falta = FMath::Min(Zs - Plano / Esquinas.size(), 150.0);
			if (Falta > 0.0)
			{
				for (const int32 K : Esquinas)
				{
					Subir[K] = FMath::Max(Subir[K], Falta);
				}
			}
		};
		for (int32 J = 0; J < N; ++J)
		{
			for (int32 I = 0; I < N; ++I)
			{
				const int32 A = J * N + I;
				const double X = Vertices[A].X, Y = Vertices[A].Y;
				if (I + 1 < N)
				{
					Medir(X + Paso * 0.5, Y, { A, A + 1 });
				}
				if (J + 1 < N)
				{
					Medir(X, Y + Paso * 0.5, { A, A + N });
				}
				if (I + 1 < N && J + 1 < N)
				{
					Medir(X + Paso * 0.5, Y + Paso * 0.5, { A, A + 1, A + N, A + N + 1 });
				}
			}
		}
		for (int32 K = 0; K < N * N; ++K)
		{
			Vertices[K].Z += Subir[K];
		}
	}
	Normales.SetNum(N * N);
	for (int32 J = 0; J < N; ++J)
	{
		for (int32 I = 0; I < N; ++I)
		{
			const FVector& A = Vertices[J * N + FMath::Max(I - 1, 0)];
			const FVector& B = Vertices[J * N + FMath::Min(I + 1, N - 1)];
			const FVector& C = Vertices[FMath::Max(J - 1, 0) * N + I];
			const FVector& D = Vertices[FMath::Min(J + 1, N - 1) * N + I];
			FVector Normal = FVector::CrossProduct(B - A, D - C).GetSafeNormal();
			Normales[J * N + I] = Normal.Z < 0.0 ? -Normal : Normal;
			Tangentes.Add(FProcMeshTangent((B - A).GetSafeNormal(), false));
		}
	}
	for (int32 J = 0; J + 1 < N; ++J)
	{
		for (int32 I = 0; I + 1 < N; ++I)
		{
			const int32 A = J * N + I, B = A + 1, C = A + N, D = C + 1;
			// (de cara hacia arriba)
			Triangulos.Append({ A, C, B, B, C, D });
		}
	}
	Parche->CreateMeshSection_LinearColor(0, Vertices, Triangulos, Normales, UV, Colores, Tangentes, /*bCreateCollision=*/false);
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
	Material->SetTextureParameterValue(TEXT("Foto"), Foto);
	// (-dszonaverdor=<0..1>: cuánto se lleva el pasto seco de la foto hacia el verde del entorno; 0 = la foto tal cual)
	{
		float Verdor = 0.65f;
		FParse::Value(FCommandLine::Get(), TEXT("dszonaverdor="), Verdor);
		Material->SetScalarParameterValue(TEXT("Verdor"), Verdor);
	}
	Parche->SetMaterial(0, Material);
	// (diagnóstico: -dssinparche no dibuja la foto de la zona)
	Parche->SetVisibility(!FParse::Param(FCommandLine::Get(), TEXT("dssinparche")));

	// la T del blanco: dos paneles naranja de 10 x 2 m, el palo apuntando hacia de donde viene la pasada
	if (UStaticMesh* Cubo = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		double Z = UltimaZ;
		Suelo(CentroCm.X, CentroCm.Y, Z);
		UMaterialInterface* Liso = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		for (int32 I = 0; I < 2; ++I)
		{
			UStaticMeshComponent* Panel = Paneles[I];
			Panel->SetStaticMesh(Cubo);
			Panel->SetWorldScale3D(I == 0 ? FVector(10.0, 2.0, 0.04) : FVector(2.0, 10.0, 0.04));
			Panel->SetWorldLocation(FVector(CentroCm.X + (I == 0 ? 0.0 : 600.0), CentroCm.Y, Z + SobreElSueloCm + 14.0));
			if (Liso != nullptr)
			{
				UMaterialInstanceDynamic* Naranja = UMaterialInstanceDynamic::Create(Liso, this);
				Naranja->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.28f, 0.02f));
				Panel->SetMaterial(0, Naranja);
			}
			Panel->SetVisibility(false);     // (en DroneSim no hay blanco de salto: ahi va la plataforma del dron)
		}
	}
	UE_LOG(LogTemp, Log, TEXT("DRONESIM-ZONA detalle de %.0f m tendido en (%.0f, %.0f) m: %d x %d muestras, %d rayos sin suelo"),
		LadoM, CentroCm.X / 100.0, -CentroCm.Y / 100.0, N, N, Fallos);
}

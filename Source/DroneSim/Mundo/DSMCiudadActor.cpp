#include "Mundo/DSMCiudadActor.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Mundo/DSMEscenario.h"
#include "Mundo/DSMZonaActor.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	template <typename T>
	bool Leer(const FString& Ruta, TArray<T>& Salida)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Ruta))
		{
			return false;
		}
		Salida.SetNumUninitialized(Bytes.Num() / sizeof(T));
		FMemory::Memcpy(Salida.GetData(), Bytes.GetData(), Salida.Num() * sizeof(T));
		return true;
	}

	/** Cada fachada de ambientCG: cuantos metros cubre la textura y cuantas ventanas tiene (como en el Igla). */
	struct FFachadaCiudad
	{
		const TCHAR* Id;
		float TileM, Cols, Filas;
		bool bEmision;
	};
	const FFachadaCiudad FachadasCiudad[] = {
		{ TEXT("Facade001"), 28.f, 8.f, 8.f, false },
		{ TEXT("Facade006"), 26.f, 13.f, 7.f, false },
		{ TEXT("Facade018A"), 19.f, 5.f, 6.f, true },
		{ TEXT("Facade020B"), 19.f, 6.f, 6.f, true },
	};

	// Colores de fachada (los 8 tipos de preparar_lugar.py), si faltan los materiales de /Game/Ciudad.
	const FLinearColor Fachadas[8] = {
		FLinearColor(0.78f, 0.76f, 0.70f), FLinearColor(0.80f, 0.70f, 0.55f), FLinearColor(0.70f, 0.48f, 0.38f),
		FLinearColor(0.62f, 0.68f, 0.72f), FLinearColor(0.82f, 0.78f, 0.52f), FLinearColor(0.55f, 0.55f, 0.55f),
		FLinearColor(0.78f, 0.58f, 0.50f), FLinearColor(0.72f, 0.66f, 0.58f) };
}

ADSMCiudadActor::ADSMCiudadActor()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Raiz"));
}

UHierarchicalInstancedStaticMeshComponent* ADSMCiudadActor::Capa(const TCHAR* Nombre, UStaticMesh* Malla,
	const FLinearColor& Color, float Rugosidad, int32 HastaM, bool bSombra, UMaterialInterface* Material)
{
	UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, Nombre);
	C->SetStaticMesh(Malla);
	C->SetupAttachment(RootComponent);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCanEverAffectNavigation(false);
	C->bAffectDistanceFieldLighting = false;
	C->SetCastShadow(bSombra);
	C->SetCullDistances(HastaM * 90, HastaM * 100);
	// diagnostico: -aerosincapa=Calles,Techos oculta las capas cuyo nombre contiene alguno de esos textos
	FString Ocultas;
	if (FParse::Value(FCommandLine::Get(), TEXT("dssincapa="), Ocultas, false))
	{
		TArray<FString> Partes;
		Ocultas.ParseIntoArray(Partes, TEXT(","));
		for (const FString& P : Partes)
		{
			if (FString(Nombre).Contains(P))
			{
				C->SetVisibility(false);
			}
		}
	}
	if (Material != nullptr)
	{
		C->SetMaterial(0, Material);
	}
	else if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materiales/M_Color.M_Color")))
	{
		if (Color.A > 0.f)
		{
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Base, this);
			D->SetVectorParameterValue(TEXT("Color"), Color);
			D->SetScalarParameterValue(TEXT("Rugosidad"), Rugosidad);
			C->SetMaterial(0, D);
		}
	}
	C->RegisterComponent();
	Capas.Add(C);
	return C;
}

TArray<UMaterialInterface*> ADSMCiudadActor::MaterialesFachada()
{
	// Lo mismo que AIglaCiudadActor::Construir: si falta /Game/Ciudad (copiada del Igla) quedan los colores lisos.
	TArray<UMaterialInterface*> Out;
	UMaterialInterface* Fachada = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Ciudad/Materiales/M_Fachada.M_Fachada"));
	UMaterialInterface* Procedural = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Ciudad/Materiales/M_FachadaProcedural.M_FachadaProcedural"));
	if (Fachada == nullptr || Procedural == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("DRONESIM-CIUDAD faltan /Game/Ciudad/Materiales (copiar Content/Ciudad del Igla): edificios lisos"));
		return Out;
	}
	for (const FFachadaCiudad& F : FachadasCiudad)
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Fachada, this);
		const FString Base = FString::Printf(TEXT("/Game/Ciudad/Texturas/%s/%s_"), F.Id, F.Id);
		auto Textura = [&](const TCHAR* Parametro, const TCHAR* Mapa)
		{
			if (UTexture2D* T = LoadObject<UTexture2D>(nullptr, *(Base + Mapa)))
			{
				Mid->SetTextureParameterValue(Parametro, T);
			}
		};
		Textura(TEXT("Color"), TEXT("Color"));
		Textura(TEXT("Normal"), TEXT("NormalDX"));
		Textura(TEXT("Rugosidad"), TEXT("Roughness"));
		Textura(TEXT("Metal"), TEXT("Metalness"));
		if (F.bEmision)
		{
			Textura(TEXT("Emision"), TEXT("Emission"));
		}
		Mid->SetScalarParameterValue(TEXT("TileM"), F.TileM);
		Mid->SetScalarParameterValue(TEXT("Cols"), F.Cols);
		Mid->SetScalarParameterValue(TEXT("Filas"), F.Filas);
		Mid->SetScalarParameterValue(TEXT("UsarEmision"), F.bEmision ? 1.f : 0.f);
		Mid->SetScalarParameterValue(TEXT("UsarAzar"), F.bEmision ? 0.f : 1.f);
		Mid->SetScalarParameterValue(TEXT("BrilloNoche"), F.bEmision ? 0.45f : 0.35f);
		Mid->SetVectorParameterValue(TEXT("ColorLuz"), FLinearColor(1.f, 0.62f, 0.28f));
		Mid->SetScalarParameterValue(TEXT("Umbral"), 0.78f);
		MaterialesNoche.Add(Mid);
		Out.Add(Mid);
	}
	auto Variante = [&](const FLinearColor& A, const FLinearColor& B, const FLinearColor& Techo, float TileM, float Filas,
		float Brillo, float Umbral, float Paleta)
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Procedural, this);
		Mid->SetVectorParameterValue(TEXT("ParedA"), A);
		Mid->SetVectorParameterValue(TEXT("ParedB"), B);
		Mid->SetVectorParameterValue(TEXT("ColorTecho"), Techo);
		Mid->SetScalarParameterValue(TEXT("TileM"), TileM);
		Mid->SetScalarParameterValue(TEXT("Filas"), Filas);
		Mid->SetScalarParameterValue(TEXT("BrilloNoche"), Brillo);
		Mid->SetScalarParameterValue(TEXT("Umbral"), Umbral);
		Mid->SetScalarParameterValue(TEXT("Paleta"), Paleta);
		Mid->SetVectorParameterValue(TEXT("ColorLuz"), FLinearColor(1.f, 0.62f, 0.3f));
		MaterialesNoche.Add(Mid);
		Out.Add(Mid);
	};
	// 4 casas: cada una de un color de barrio (blanco, crema, salmon, azul claro...)
	Variante(FLinearColor(0.36f, 0.3f, 0.23f), FLinearColor(0.27f, 0.28f, 0.3f), FLinearColor(0.16f, 0.155f, 0.15f), 3.f, 1.f, 0.35f, 0.72f, 0.8f);
	// 5 ranchos: bloque de arcilla rojo y anaranjado, techos de zinc; de noche los cerros se llenan de luces
	Variante(FLinearColor(0.30f, 0.11f, 0.05f), FLinearColor(0.40f, 0.18f, 0.08f), FLinearColor(0.2f, 0.19f, 0.18f), 2.8f, 1.f, 0.4f, 0.55f, 0.f);
	// 6 galpones y hangares: chapa clara, sin ventanas ni luces
	Variante(FLinearColor(0.42f, 0.42f, 0.4f), FLinearColor(0.33f, 0.36f, 0.38f), FLinearColor(0.32f, 0.32f, 0.31f), 4.f, 0.001f, 0.f, 1.f, 0.f);
	// 7 residenciales: concreto pintado crema y beige, algunos de color
	Variante(FLinearColor(0.5f, 0.47f, 0.4f), FLinearColor(0.44f, 0.4f, 0.33f), FLinearColor(0.16f, 0.155f, 0.15f), 3.f, 1.f, 0.35f, 0.7f, 0.45f);
	// Techos con el color de la foto satelital en su punto (Pendiente/techos_satelite.py): vista desde arriba la ciudad
	// era toda del mismo gris oscuro (Dixon: "porque todo se ve negro?"). Capa 1 (~20 km, 5 m/px) donde llega; si no, la 0.
	{
		const FDSMEscenario& Esc = FDSMEscenario::DelMundo(GetWorld());
		FString Texto;
		TSharedPtr<FJsonObject> J;
		const TArray<TSharedPtr<FJsonValue>>* CapasSat = nullptr;
		// (el .json va en Content/Data: en Saved/Geo, que no se sube ni se copia, se perdió y la ciudad volvió al gris; 04-12)
		if ((FFileHelper::LoadFileToString(Texto, *(FPaths::ProjectContentDir() / TEXT("Data") / (TEXT("sat_") + Esc.Id + TEXT(".json"))))
				|| FFileHelper::LoadFileToString(Texto, *(FPaths::ProjectSavedDir() / TEXT("Geo") / (TEXT("sat_") + Esc.Id + TEXT(".json")))))
			&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Texto), J) && J.IsValid()
			&& J->TryGetArrayField(TEXT("capas"), CapasSat) && CapasSat->Num() >= 2)
		{
			auto Rect = [&](int32 I)
			{
				const TSharedPtr<FJsonObject> C = (*CapasSat)[I]->AsObject();
				const double E0 = C->GetNumberField(TEXT("este0")), N0 = C->GetNumberField(TEXT("norte0"));
				const double E1 = C->GetNumberField(TEXT("este1")), N1 = C->GetNumberField(TEXT("norte1"));
				return FLinearColor((float)E0, (float)N1, (float)(1.0 / (E1 - E0)), (float)(1.0 / (N1 - N0)));
			};
			auto Foto = [&](int32 I)
			{
				const FString N = FString::Printf(TEXT("T_Sat_%s_%d"), *Esc.Id, I);
				return LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Lugares/%s.%s"), *N, *N));
			};
			UTexture2D* Gruesa = Foto(0);
			UTexture2D* Fina = Foto(1);
			if (Gruesa != nullptr && Fina != nullptr)
			{
				for (UMaterialInterface* Mi : Out)
				{
					if (UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(Mi))
					{
						D->SetTextureParameterValue(TEXT("FotoGruesa"), Gruesa);
						D->SetTextureParameterValue(TEXT("FotoFina"), Fina);
						D->SetVectorParameterValue(TEXT("RectGruesa"), Rect(0));
						D->SetVectorParameterValue(TEXT("RectFina"), Rect(1));
						D->SetScalarParameterValue(TEXT("UsarFoto"), 1.f);
					}
				}
				UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIUDAD techos con la foto satelital de %s"), *Esc.Id);
			}
		}
	}
	return Out;
}

void ADSMCiudadActor::AgregarTechos(const FVector2D& Centro, float Cos, float Sin, const FVector2D& Medio, float TechoCm,
	float AltoM, int32 Fachada, FRandomStream& Azar, TArray<FTransform>& Cajas, TArray<FTransform>& Cilindros) const
{
	// AIglaCiudadActor::AgregarTechos: tanques de agua, casetas de escalera, aires y antenas en las azoteas.
	if (Fachada == 6 || Medio.X < 2.f || Medio.Y < 2.f)
	{
		return;
	}
	const float Angulo = FMath::Atan2(Sin, Cos);
	auto Poner = [&](TArray<FTransform>& Destino, float U, float V, float Ancho, float Fondo, float Alto, float Z0Cm)
	{
		const FVector2D P = Centro + FVector2D(U * Cos - V * Sin, U * Sin + V * Cos);
		FTransform T;
		T.SetLocation(FVector(P.X * 100.f, P.Y * 100.f, Z0Cm + Alto * 50.f));
		T.SetRotation(FQuat(FVector::UpVector, Angulo));
		T.SetScale3D(FVector(Ancho, Fondo, Alto));
		Destino.Add(T);
	};
	float U = 0.f, V = 0.f;
	auto Punto = [&](float Margen)
	{
		const float Lu = Medio.X - Margen, Lv = Medio.Y - Margen;
		if (Lu <= 0.f || Lv <= 0.f)
		{
			return false;
		}
		U = Azar.FRandRange(-Lu, Lu);
		V = Azar.FRandRange(-Lv, Lv);
		return true;
	};
	if (AltoM < 8.f)
	{
		if (Azar.FRand() < 0.45f && Punto(1.f))
		{
			Poner(Cilindros, U, V, 1.3f, 1.3f, 1.4f, TechoCm);
		}
		if (Azar.FRand() < 0.15f && Punto(1.6f))
		{
			Poner(Cajas, U, V, 2.4f, 2.4f, 2.2f, TechoCm);
		}
		return;
	}
	if (AltoM < 40.f)
	{
		if (Azar.FRand() < 0.85f && Punto(3.f))
		{
			Poner(Cajas, U, V, FMath::Min(4.5f, Medio.X * 0.6f), FMath::Min(6.5f, Medio.Y * 0.8f), Azar.FRandRange(2.6f, 3.4f), TechoCm);
		}
		for (int32 I = Azar.FRand() < 0.7f ? Azar.RandRange(1, 2) : 0; I > 0; --I)
		{
			if (Punto(1.8f))
			{
				Poner(Cilindros, U, V, 2.4f, 2.4f, 2.4f, TechoCm);
			}
		}
		for (int32 I = Azar.RandRange(0, 3); I > 0; --I)
		{
			if (Punto(1.f))
			{
				Poner(Cajas, U, V, 1.2f, 1.f, 0.9f, TechoCm);
			}
		}
		return;
	}
	const float K = Azar.FRandRange(0.45f, 0.65f);
	const float AltoSala = Azar.FRandRange(4.f, 7.f);
	Poner(Cajas, Azar.FRandRange(-0.1f, 0.1f) * Medio.X, Azar.FRandRange(-0.1f, 0.1f) * Medio.Y, Medio.X * 2.f * K, Medio.Y * 2.f * K, AltoSala, TechoCm);
	if (Azar.FRand() < 0.4f)
	{
		Poner(Cilindros, 0.f, 0.f, 0.35f, 0.35f, Azar.FRandRange(6.f, 15.f), TechoCm + AltoSala * 100.f);
	}
	for (int32 I = Azar.RandRange(2, 5); I > 0; --I)
	{
		if (Punto(1.5f))
		{
			Poner(Cajas, U, V, 1.6f, 1.4f, 1.2f, TechoCm);
		}
	}
}

void ADSMCiudadActor::Noche(float N)
{
	for (UMaterialInstanceDynamic* D : MaterialesNoche)
	{
		if (D != nullptr)
		{
			D->SetScalarParameterValue(TEXT("Noche"), N);
		}
	}
	// las calles con el alumbrado naranja; los edificios lisos (sin /Game/Ciudad), con sus ventanas de antes
	for (UHierarchicalInstancedStaticMeshComponent* C : Capas)
	{
		UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(C->GetMaterial(0));
		if (D == nullptr || MaterialesNoche.Contains(D))
		{
			continue;
		}
		const FString Nombre = C->GetName();
		if (Nombre.StartsWith(TEXT("Edificios")))
		{
			D->SetVectorParameterValue(TEXT("ColorEmisivo"), FLinearColor(1.f, 0.78f, 0.5f));
			D->SetScalarParameterValue(TEXT("Emisivo"), 0.35f * N);
		}
		else if (Nombre.StartsWith(TEXT("Calles")))
		{
			D->SetVectorParameterValue(TEXT("ColorEmisivo"), FLinearColor(1.f, 0.55f, 0.2f));
			D->SetScalarParameterValue(TEXT("Emisivo"), 0.9f * N);
		}
	}
	for (UHierarchicalInstancedStaticMeshComponent* C : Capas)
	{
		UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(C->GetMaterial(0));
		if (D == nullptr)
		{
			continue;
		}
		const FString Nombre = C->GetName();
		if (Nombre.StartsWith(TEXT("Edificios")))
		{
			D->SetVectorParameterValue(TEXT("ColorEmisivo"), FLinearColor(1.f, 0.78f, 0.5f));
			D->SetScalarParameterValue(TEXT("Emisivo"), 0.35f * N);
		}
		else if (Nombre.StartsWith(TEXT("Calles")))
		{
			D->SetVectorParameterValue(TEXT("ColorEmisivo"), FLinearColor(1.f, 0.55f, 0.2f));
			D->SetScalarParameterValue(TEXT("Emisivo"), 0.9f * N);
		}
	}
}

void ADSMCiudadActor::Registrar(ESuperficie Tipo, const UStaticMesh* Malla, const TArray<FTransform>& Instancias, bool bRedondo, float Encoger)
{
	if (Malla == nullptr)
	{
		return;
	}
	const FBoxSphereBounds Caja = Malla->GetBounds();
	Obstaculos.Reserve(Obstaculos.Num() + Instancias.Num());
	for (const FTransform& T : Instancias)
	{
		const FVector C = T.TransformPosition(Caja.Origin);
		const FVector M = Caja.BoxExtent * T.GetScale3D().GetAbs();
		const float Giro = FMath::DegreesToRadians((float)T.Rotator().Yaw);
		FObstaculo O;
		O.Centro = FVector2f((float)C.X, (float)C.Y);
		O.Eje = FVector2f(FMath::Cos(Giro), FMath::Sin(Giro));
		O.Medio = FVector2f((float)M.X, (float)M.Y) * Encoger;
		O.TopeCm = (float)(C.Z + M.Z);
		O.Tipo = Tipo;
		O.bRedondo = bRedondo;
		const int32 Indice = Obstaculos.Add(O);
		const float R = O.Medio.Size();
		for (int32 Iy = FMath::FloorToInt32((O.Centro.Y - R) / 6400.f); Iy <= FMath::FloorToInt32((O.Centro.Y + R) / 6400.f); ++Iy)
		{
			for (int32 Ix = FMath::FloorToInt32((O.Centro.X - R) / 6400.f); Ix <= FMath::FloorToInt32((O.Centro.X + R) / 6400.f); ++Ix)
			{
				ObstaculosPorCelda.FindOrAdd(FIntPoint(Ix, Iy)).Add(Indice);
			}
		}
	}
}

bool ADSMCiudadActor::AguaEn(float X, float Y) const
{
	if (AguaMascara.Num() > 0)
	{
		// (X, Y en metros del lugar; la máscara, en metros del mundo: el actor está puesto en menos el centro del lugar)
		const FVector Origen = GetActorLocation();
		const float Xm = X + (float)Origen.X / 100.f, Ym = Y + (float)Origen.Y / 100.f;
		const int32 Px = FMath::FloorToInt32((Xm - AguaMarco[0]) * AguaMarco[2]), Py = FMath::FloorToInt32((AguaMarco[1] + Ym) * AguaMarco[3]);
		if (Px >= 0 && Py >= 0 && Px < 4096 && Py < 4096 && (AguaMascara[Py * 512 + (Px >> 3)] >> (Px & 7) & 1) != 0)
		{
			return true;
		}
	}
	// (el agua plana del relieve: una muestra igual a sus ocho vecinas a 60 m)
	if (Muestras < 5)
	{
		return false;
	}
	const float Medio = (Muestras - 1) * 0.5f;
	const int32 I = FMath::RoundToInt32(X / PasoM + Medio), J = FMath::RoundToInt32(Y / PasoM + Medio);
	if (I < 2 || J < 2 || I > Muestras - 3 || J > Muestras - 3)
	{
		return false;
	}
	const int16 H0 = Relieve[J * Muestras + I];
	for (int32 Dj = -2; Dj <= 2; Dj += 2)
	{
		for (int32 Di = -2; Di <= 2; Di += 2)
		{
			if (Relieve[(J + Dj) * Muestras + I + Di] != H0)
			{
				return false;
			}
		}
	}
	return true;
}

ADSMCiudadActor::ESuperficie ADSMCiudadActor::SuperficieEn(const FVector& MundoCm, double& TopeCm) const
{
	const FTransform Marco = GetActorTransform();
	const FVector P = Marco.InverseTransformPosition(MundoCm);
	ESuperficie Mejor = ESuperficie::Suelo;
	float Tope = 0.f;
	if (const TArray<int32>* Lista = ObstaculosPorCelda.Find(FIntPoint(FMath::FloorToInt32(P.X / 6400.0), FMath::FloorToInt32(P.Y / 6400.0))))
	{
		for (const int32 K : *Lista)
		{
			const FObstaculo& O = Obstaculos[K];
			const FVector2f D = FVector2f((float)P.X, (float)P.Y) - O.Centro;
			const float U = FVector2f::DotProduct(D, O.Eje), V = D.Y * O.Eje.X - D.X * O.Eje.Y;
			const bool bDentro = O.bRedondo ? FMath::Square(U / FMath::Max(O.Medio.X, 1.f)) + FMath::Square(V / FMath::Max(O.Medio.Y, 1.f)) <= 1.f
				: FMath::Abs(U) <= O.Medio.X && FMath::Abs(V) <= O.Medio.Y;
			if (bDentro && (O.Tipo > Mejor || (O.Tipo == Mejor && O.TopeCm > Tope)))
			{
				Mejor = O.Tipo;
				Tope = O.TopeCm;
			}
		}
	}
	if (Mejor == ESuperficie::Suelo && AguaEn((float)P.X / 100.f, (float)P.Y / 100.f))
	{
		return ESuperficie::Agua;
	}
	TopeCm = Marco.TransformPosition(FVector(P.X, P.Y, Tope)).Z;
	return Mejor;
}

float ADSMCiudadActor::AlturaM(float X, float Y) const
{
	if (Muestras < 2)
	{
		return 0.f;
	}
	const float Medio = (Muestras - 1) * 0.5f;
	const float Fx = FMath::Clamp(X / PasoM + Medio, 0.f, Muestras - 1.001f);
	const float Fy = FMath::Clamp(Y / PasoM + Medio, 0.f, Muestras - 1.001f);
	const int32 I = (int32)Fx, J = (int32)Fy;
	const float U = Fx - I, V = Fy - J;
	auto H = [&](int32 Ii, int32 Jj) { return Relieve[Jj * Muestras + Ii] * 0.1f; };
	const float Z = FMath::Lerp(FMath::Lerp(H(I, J), H(I + 1, J), U), FMath::Lerp(H(I, J + 1), H(I + 1, J + 1), U), V);
	return Z + DzM;
}

void ADSMCiudadActor::BeginPlay()
{
	Super::BeginPlay();
	const FDSMEscenario& Esc = FDSMEscenario::DelMundo(GetWorld());
	const FString Carpeta = Esc.CarpetaLugar();
	FString Texto;
	TSharedPtr<FJsonObject> Meta;
	if (!FFileHelper::LoadFileToString(Texto, *(Carpeta / TEXT("lugar.json")))
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Texto), Meta) || !Meta.IsValid()
		|| !Leer(Carpeta / TEXT("relieve.bin"), Relieve))
	{
		UE_LOG(LogTemp, Warning, TEXT("DRONESIM-CIUDAD faltan los datos de %s"), *Carpeta);
		return;
	}
	Muestras = (int32)Meta->GetNumberField(TEXT("muestras"));
	PasoM = (float)Meta->GetNumberField(TEXT("paso_m"));
	const TSharedPtr<FJsonObject> Zona = Meta->GetObjectField(TEXT("zona3d"));
	const TArray<TSharedPtr<FJsonValue>>& Centro = Zona->GetArrayField(TEXT("centro"));
	const float Cx = (float)Centro[0]->AsNumber(), Cy = (float)Centro[1]->AsNumber();
	DzM = (float)(Meta->GetNumberField(TEXT("altura_puesto_m")) - Esc.Z0m);
	SetActorLocation(FVector(-Cx * 100.f, -Cy * 100.f, 0.f));     // ejes del lugar -> mundo (origen de la zona 3D)
	// OJO: las instancias van en ejes del lugar, o sea LOCALES (AddInstances(..., bWorldSpace=false)). Hasta el 22-11-2026
	// iban con bWorldSpace=true, Unreal anulaba este desplazamiento y toda la ciudad quedaba corrida (SVFM: 463 m al norte
	// y 59 al este) sobre un relieve calculado en el sitio correcto: edificios flotando en las crestas y hundidos en los
	// valles, y los techos de la foto satelital asomando entre los edificios 3D.
	const float Ext = Esc.ExtensionZonaM;
	auto EnBase0 = [&](float X, float Y) { return FMath::Abs(X - Cx) < Ext && FMath::Abs(Y - Cy) < Ext; };
	// Las huellas del modelo de la feria (el hangar del Grupo 19 y sus vecinos, ADSMPropsActor): los edificios de
	// OpenStreetMap, Microsoft y Google que caen ahí se quitan, que si no se montan encima con el techo de la foto y el
	// hangar se veía blanquecino, como fantasma (02-12)
	TArray<TArray<FVector2D>> Feria;
	{
		FString TextoF;
		TSharedPtr<FJsonObject> F;
		if (FFileHelper::LoadFileToString(TextoF, *(FPaths::ProjectContentDir() / TEXT("Data/zonas/basesucre/feria_g19.json")))
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(TextoF), F) && F.IsValid())
		{
			for (const TSharedPtr<FJsonValue>& H : F->GetArrayField(TEXT("huellas")))
			{
				TArray<FVector2D>& P = Feria.AddDefaulted_GetRef();
				for (const TSharedPtr<FJsonValue>& V : H->AsObject()->GetArrayField(TEXT("envolvente")))
				{
					const TArray<TSharedPtr<FJsonValue>>& EN = V->AsArray();
					P.Add(FVector2D(EN[0]->AsNumber(), EN[1]->AsNumber()));     // (este, norte del mundo)
				}
			}
		}
	}
	auto EnFeria = [&](float X, float Y)
	{
		const FVector2D Q(X - Cx, -(Y - Cy));     // (del lugar al mundo)
		for (const TArray<FVector2D>& P : Feria)
		{
			// (envolvente convexa, en cualquier sentido: dentro si todos los productos cruz tienen el mismo signo,
			// con 3 m de margen)
			int32 Pos = 0, Neg = 0;
			for (int32 I = 0; I < P.Num(); ++I)
			{
				const FVector2D A = P[I], E = P[(I + 1) % P.Num()] - A;
				const double Cruz = (E.X * (Q.Y - A.Y) - E.Y * (Q.X - A.X)) / FMath::Max(E.Size(), 1e-3);
				Pos += Cruz > -3.0;
				Neg += Cruz < 3.0;
			}
			if (P.Num() >= 3 && (Pos == P.Num() || Neg == P.Num()))
			{
				return true;
			}
		}
		return false;
	};
	auto EnBase = [&](float X, float Y) { return EnBase0(X, Y) || EnFeria(X, Y); };

	// Cubo y cilindro del motor (no Nanite). Hubo copias Nanite (Pendiente/cubos_nanite.py) para las sombras virtuales,
	// pero sin ellas (sombras en cascada) Nanite en las cascadas colgaba la GPU a ras de suelo (DEVICE_HUNG).
	UStaticMesh* Cubo = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cilindro = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Mango = LoadObject<UStaticMesh>(nullptr,
		TEXT("/Game/Venezuela/Biblioteca/BaseSucre/biblioteca/StaticMeshes/BS_Mango_0_sin.BS_Mango_0_sin"));

	// ---- edificios: la planta girada, desde 4 m bajo su esquina mas baja hasta su altura
	TArray<float> D;
	TArray<TArray<FTransform>> PorFachada;
	PorFachada.SetNum(8);
	TArray<FTransform> Redondos, DeTechos, DeTanques;
	FRandomStream AzarTechos(7741);
	int32 N = 0;
	// edificios.bin (OpenStreetMap, con lo de los techos) y relleno.bin (las huellas de Microsoft que OpenStreetMap no
	// tiene: Pendiente/relleno_edificios.py), este en capas aparte que se dejan de dibujar antes (son ~350 000)
	TArray<TArray<FTransform>> RellenoPorFachada;
	RellenoPorFachada.SetNum(8);
	TArray<FTransform> SinTechos;
	// Techos a dos aguas (Dixon, 08-12: los edificios de caja): casas, ranchos y galpones llevan encima una cuña
	// (/Game/Ciudad/Mallas/techo_dos_aguas, de Herramientas/generar_techos.py: 1 x 1 x 1 m, base en Z = 0, cumbrera a lo
	// largo de X) de teja o de lámina. Desde el aire la ciudad deja de ser un tablero de cajas planas. Uno por color.
	struct FTechoColor { FLinearColor Color; float Rugosidad; };
	static const FTechoColor ColoresTecho[] = {
		{ FLinearColor(0.33f, 0.12f, 0.07f), 0.85f },     // 0 teja criolla
		{ FLinearColor(0.23f, 0.11f, 0.08f), 0.9f },      // 1 teja vieja, oscurecida
		{ FLinearColor(0.42f, 0.43f, 0.44f), 0.5f },      // 2 lámina de zinc
		{ FLinearColor(0.30f, 0.21f, 0.15f), 0.75f },     // 3 zinc oxidado
		{ FLinearColor(0.60f, 0.60f, 0.58f), 0.55f },     // 4 lámina clara (galpones)
		{ FLinearColor(0.17f, 0.26f, 0.21f), 0.6f },      // 5 lámina verde
	};
	// Y en las azoteas planas de los edificios de dos pisos o más, un pretil: el murete del borde. El techo sigue
	// tomando el color de la foto satelital, pero con un canto claro y nítido en vez de una mancha hasta la arista.
	TArray<FTransform> Pretiles;
	TArray<TArray<FTransform>> DosAguas;
	DosAguas.SetNum(UE_ARRAY_COUNT(ColoresTecho));
	UStaticMesh* MallaTecho = FParse::Param(FCommandLine::Get(), TEXT("dssintechos")) ? nullptr
		: LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Ciudad/Mallas/techo_dos_aguas/techo_dos_aguas/StaticMeshes/techo_dos_aguas.techo_dos_aguas"));
	// Los edificios dentro de las zonas con foto de detalle (La Placera, la BAEL, la Base Sucre) van en capas aparte, con
	// el techo pintado con esa foto (0,75 m por píxel) en vez de la satelital gruesa: desde el aire cada techo es el
	// suyo, el mismo que se ve en el suelo alrededor. (Dixon, 01-12: "edificios en bael que se ven planos")
	struct FZonaFoto
	{
		double EsteM, NorteM, MedioM;
		UTexture2D* Foto;
	};
	TArray<FZonaFoto> ZonasFoto;
	{
		double E, Nn, L;
		FString Ruta;
		for (int32 Z = 0; ADSMZonaActor::ZonaConDetalle(Z, E, Nn, L, Ruta); ++Z)
		{
			if (UTexture2D* Foto = LoadObject<UTexture2D>(nullptr, *Ruta, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				ZonasFoto.Add({ E, Nn, L * 0.5 - 60.0, Foto });     // (sin el borde, donde la foto se desvanece)
			}
		}
	}
	TArray<TArray<FTransform>> EnZona;
	EnZona.SetNum(ZonasFoto.Num() * 8);
	const auto ZonaDe = [&](float X, float Y) -> int32
	{
		const double Este = X - Cx, Norte = -(Y - Cy);     // (del lugar al mundo: X este, Y sur)
		for (int32 Z = 0; Z < ZonasFoto.Num(); ++Z)
		{
			if (FMath::Abs(Este - ZonasFoto[Z].EsteM) < ZonasFoto[Z].MedioM && FMath::Abs(Norte - ZonasFoto[Z].NorteM) < ZonasFoto[Z].MedioM)
			{
				return Z;
			}
		}
		return INDEX_NONE;
	};
	// el suelo que de verdad se dibuja bajo cada edificio (un rayo al centro): en las crestas lejanas el terreno dibujado
	// queda mas bajo que relieve.bin y los edificios salian flotando sobre el horizonte (Dixon, video de SVFM)
	FCollisionQueryParams Rayo(SCENE_QUERY_STAT(AeroEdificio), /*bTraceComplex=*/true, this);
	int32 Ajustados = 0, SinSuelo = 0, Lejos = 0;
	// Solo contra la malla del relieve (/Game/Terreno/...): con un rayo contra todo el mundo habia que tope de 80 m
	// para no subir edificios a techos de galpones, y en las crestas lejanas (terreno dibujado >80 m bajo relieve.bin)
	// los edificios quedaban flotando sobre el cielo (Dixon, video de SVFM con SM6)
	TArray<UPrimitiveComponent*> Terrenos;
	FString Ocultas;
	TArray<FString> PartesOcultas;
	if (FParse::Value(FCommandLine::Get(), TEXT("dssincapa="), Ocultas, false))
	{
		Ocultas.ParseIntoArray(PartesOcultas, TEXT(","));
	}
	// Las celdas de la zona 3D (BS_*) se estiran en planta desde el origen (FDSMEscenario::EscalaPlanoZona): sin
	// eso los edificios de la Base Sucre caían a la mitad de su distancia, encima de las pistas y la grama (Dixon, 02-12)
	// (también en alto: con solo la planta estirada los hangares quedaban aplastados; el suelo de la base está casi en
	// el origen, así que doblar la cota apenas lo mueve)
	const float EscalaCeldas = Esc.EscalaPlanoZona;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (EscalaCeldas != 1.f && C && C->GetStaticMesh() && C->GetStaticMesh()->GetName().StartsWith(TEXT("BS_")))
		{
			It->SetMobility(EComponentMobility::Movable);
			It->SetActorScale3D(FVector(EscalaCeldas));
		}
		for (const FString& P : PartesOcultas)     // diagnostico: tambien las mallas del mapa (celdas de la zona 3D)
		{
			if (C && C->GetStaticMesh() && C->GetStaticMesh()->GetName().Contains(P))
			{
				C->SetVisibility(false);
			}
		}
		if (C && C->GetStaticMesh() && C->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Game/Terreno/")))
		{
			Terrenos.Add(C);
		}
	}
	// El suelo de las celdas de la zona 3D de La Carlota trae MI_M_Terreno sin textura (gris blanquecino: las "manchas
	// blancas" entre arboles y edificios alrededor de SVFM). Se le pone el material del relieve, que pega la foto
	// satelital por posicion en el mundo y asi empalma sin costura con lo de afuera.
	if (Terrenos.Num() > 0)
	{
		// (y el agua de las celdas, MI_M_Agua lisa, con el agua turbia con ondas de los rios: Pendiente/material_rio.py)
		UMaterialInterface* Rio = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materiales/M_Rio.M_Rio"));
		if (UMaterialInterface* Foto = Terrenos[0]->GetMaterial(0))
		{
			int32 Celdas = 0, Aguas = 0;
			for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
			{
				UStaticMeshComponent* C = It->GetStaticMeshComponent();
				if (C == nullptr || C->GetStaticMesh() == nullptr)
				{
					continue;
				}
				for (int32 S = 0; S < C->GetNumMaterials(); ++S)
				{
					const FString Nm = C->GetMaterial(S) ? C->GetMaterial(S)->GetName() : FString();
					if (Nm == TEXT("MI_M_Terreno") && C->GetStaticMesh()->GetName().StartsWith(TEXT("Terreno_")))
					{
						C->SetMaterial(S, Foto);
						++Celdas;
					}
					else if (Nm == TEXT("MI_M_Agua") && Rio != nullptr)
					{
						C->SetMaterial(S, Rio);
						// el bloque de agua de las celdas quedaba con la superficie por encima de la orilla (se le veian
						// los costados, como una pecera): el Guaire corre unos metros abajo, entre sus muros
						It->SetMobility(EComponentMobility::Movable);
						It->AddActorWorldOffset(FVector(0.f, 0.f, -300.f));
						++Aguas;
					}
				}
			}
			UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIUDAD suelo de %d celdas con la foto satelital, %d piezas de agua con M_Rio"), Celdas, Aguas);
		}
	}
	auto Trazar = [&](const FVector& Xy, FHitResult& Hit) -> bool
	{
		const FVector A = Xy + FVector(0, 0, 900000), B = Xy - FVector(0, 0, 900000);
		if (Terrenos.Num() == 0)
		{
			return GetWorld()->LineTraceSingleByChannel(Hit, A, B, ECC_WorldStatic, Rayo);
		}
		bool bAlgo = false;
		for (UPrimitiveComponent* C : Terrenos)
		{
			FHitResult H;
			if (C->LineTraceComponent(H, A, B, Rayo) && (!bAlgo || H.ImpactPoint.Z > Hit.ImpactPoint.Z))
			{
				Hit = H;
				bAlgo = true;
			}
		}
		return bAlgo;
	};
	const double T0 = FPlatformTime::Seconds();
	// (devuelve false si no hay suelo dibujado debajo: mas alla del borde del terreno el edificio quedaria en el aire)
	auto Corregir = [&](float X, float Y, float& Base) -> bool
	{
		const FVector Xy((X - Cx) * 100.f, (Y - Cy) * 100.f, 0.f);
		FHitResult Hit;
		if (Trazar(Xy, Hit))
		{
			const float Dz = Hit.ImpactPoint.Z / 100.f - AlturaM(X, Y);
			Lejos += FMath::Abs(Dz) >= 80.f;
			if (FMath::Abs(Dz) > 1.f && (Terrenos.Num() > 0 || FMath::Abs(Dz) < 80.f))
			{
				Base += Dz;
				++Ajustados;
			}
			return true;
		}
		++SinSuelo;
		return false;
	};
	// la altura del suelo dibujado (si no hay, la de relieve.bin): calles, arboles y bosque se apoyan ahi; con
	// relieve.bin quedaban tiras de calle y copas flotando sobre las crestas lejanas
	auto SueloM = [&](float X, float Y)
	{
		const FVector Xy((X - Cx) * 100.f, (Y - Cy) * 100.f, 0.f);
		FHitResult Hit;
		if (Trazar(Xy, Hit))
		{
			return (float)(Hit.ImpactPoint.Z / 100.f);
		}
		return AlturaM(X, Y);
	};
	auto Cargar = [&](const TCHAR* Archivo, TArray<TArray<FTransform>>& Destino, bool bTechos)
	{
	if (Leer(Carpeta / Archivo, D))
	{
		for (int32 I = 0; I + 6 < D.Num(); I += 7)
		{
			const float X = D[I], Y = D[I + 1], Mx = D[I + 2], My = D[I + 3], Alto = D[I + 5];
			if (EnBase(X, Y))
			{
				continue;
			}
			float Giro = FMath::UnwindRadians(D[I + 4]);
			const float S = FMath::Sin(Giro), Co = FMath::Cos(Giro);
			float Base = AlturaM(X, Y);
			for (int32 K = 0; K < 4; ++K)
			{
				const float U = (K & 1) ? Mx : -Mx, V = (K & 2) ? My : -My;
				Base = FMath::Min(Base, AlturaM(X + U * Co - V * S, Y + U * S + V * Co));
			}
			if (!Corregir(X, Y, Base))
			{
				continue;
			}
			const float Z0 = (Base - 4.f) * 100.f, Z1 = (Base + Alto) * 100.f;
			FTransform T;
			T.SetLocation(FVector(X * 100.f, Y * 100.f, (Z0 + Z1) * 0.5f));
			T.SetRotation(FQuat(FVector::UpVector, Giro));
			T.SetScale3D(FVector(Mx * 2.f, My * 2.f, (Z1 - Z0) / 100.f));
			const int32 F = FMath::RoundToInt(D[I + 6]);
			const int32 Zn = ZonaDe(X, Y);
			(F >= 10 ? Redondos : Zn != INDEX_NONE ? EnZona[Zn * 8 + FMath::Clamp(F, 0, 7)] : Destino[FMath::Clamp(F, 0, 7)]).Add(T);
			// ¿techo a dos aguas? Casas (4) y ranchos (5) pequeños y bajos, no todos; galpones (6) casi siempre. En las
			// zonas con foto fina no: ahí el techo de cada edificio es el de la foto, que es el de verdad.
			bool bDosAguas = false;
			if (MallaTecho != nullptr && F >= 4 && F <= 6 && Zn == INDEX_NONE)
			{
				const float Largo = FMath::Max(Mx, My) * 2.f, Corto = FMath::Min(Mx, My) * 2.f;
				// (el mismo edificio, siempre el mismo techo: sale de dónde está)
				const float R1 = FMath::Frac(FMath::Abs(FMath::Sin(X * 12.9898f + Y * 78.233f) * 43758.5453f));
				const float R2 = FMath::Frac(FMath::Abs(FMath::Sin(X * 39.3468f + Y * 11.135f) * 24634.6345f));
				int32 Color = INDEX_NONE;
				float AltoTecho = 0.f;
				if (F == 4 && Corto >= 3.f && Corto <= 16.f && Alto <= 8.f && R1 < 0.72f)
				{
					Color = R1 < 0.36f ? 0 : R1 < 0.56f ? 1 : 2;
					AltoTecho = FMath::Min(Corto * (Color == 2 ? 0.14f : FMath::Lerp(0.22f, 0.32f, R2)), 3.2f);
				}
				else if (F == 5 && Corto >= 2.5f && Corto <= 12.f && Alto <= 7.f && R1 < 0.55f)
				{
					Color = R1 < 0.32f ? 2 : 3;
					AltoTecho = FMath::Min(Corto * 0.11f, 1.2f);
				}
				else if (F == 6 && Corto >= 6.f && Corto <= 70.f)
				{
					Color = R1 < 0.45f ? 2 : R1 < 0.85f ? 4 : 5;
					AltoTecho = FMath::Clamp(Corto * 0.13f, 1.f, 6.f);
				}
				if (Color != INDEX_NONE)
				{
					bDosAguas = true;
					// la cumbrera, a lo largo del lado largo; un alero de un palmo por cada lado
					FTransform Tt;
					Tt.SetLocation(FVector(X * 100.f, Y * 100.f, Z1 - 4.f));
					Tt.SetRotation(FQuat(FVector::UpVector, Giro + (My > Mx ? UE_HALF_PI : 0.f)));
					Tt.SetScale3D(FVector(Largo + 0.35f, Corto + 0.5f, AltoTecho));
					DosAguas[Color].Add(Tt);
				}
			}
			if (MallaTecho != nullptr && F < 10 && !bDosAguas && Zn == INDEX_NONE && Alto >= 6.f && FMath::Min(Mx, My) >= 3.f)
			{
				const float Grueso = 0.3f, AltoPretil = 0.7f;
				for (int32 Lado = 0; Lado < 4; ++Lado)
				{
					const bool bEnX = Lado < 2;     // (dos a lo largo de X, en los bordes de Y; y dos a lo largo de Y)
					const float Signo = (Lado & 1) ? 1.f : -1.f;
					const float U = bEnX ? 0.f : Signo * (Mx - Grueso * 0.5f), V = bEnX ? Signo * (My - Grueso * 0.5f) : 0.f;
					FTransform Tp;
					Tp.SetLocation(FVector((X + U * Co - V * S) * 100.f, (Y + U * S + V * Co) * 100.f, Z1 + AltoPretil * 50.f - 2.f));
					Tp.SetRotation(FQuat(FVector::UpVector, Giro));
					Tp.SetScale3D(bEnX ? FVector(Mx * 2.f, Grueso, AltoPretil) : FVector(Grueso, My * 2.f, AltoPretil));
					Pretiles.Add(Tp);
				}
			}
			if (F < 10 && bTechos && !bDosAguas)
			{
				AgregarTechos(FVector2D(X, Y), Co, S, FVector2D(Mx, My), Z1, Alto, FMath::Clamp(F, 0, 7), AzarTechos, DeTechos, DeTanques);
			}
			++N;
		}
	}
	};
	Cargar(TEXT("edificios.bin"), PorFachada, true);
	ON_SCOPE_EXIT { UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIUDAD %d edificios bajados o subidos al suelo dibujado, %d sin suelo debajo (quitados), %d a mas de 80 m, %d mallas de relieve (%.1f s)"), Ajustados, SinSuelo, Lejos, Terrenos.Num(), FPlatformTime::Seconds() - T0); };
	const int32 DeOsm = N;
	if (!FParse::Param(FCommandLine::Get(), TEXT("dssinrelleno")))
	{
		Cargar(TEXT("relleno.bin"), RellenoPorFachada, false);
	}
	// google.bin (Herramientas/huellas_google.py): los de Google Open Buildings que faltan en las zonas con foto, entre
	// ellos los hangares y edificios de la BAEL, que OpenStreetMap y Microsoft dejan vacía
	Cargar(TEXT("google.bin"), RellenoPorFachada, false);
	const TArray<UMaterialInterface*> Mats = MaterialesFachada();
	for (int32 F = 0; F < 8; ++F)
	{
		// casas de 1-2 pisos: a mas de 9 km no se distinguen en la foto satelital del suelo
		Capa(*FString::Printf(TEXT("Edificios_relleno_%d"), F), Cubo, Fachadas[F], 0.9f, 9000, true, Mats.IsValidIndex(F) ? Mats[F] : nullptr)
			->AddInstances(RellenoPorFachada[F], false, /*bWorldSpace=*/false);
	}
	for (int32 F = 0; F < 8; ++F)
	{
		Capa(*FString::Printf(TEXT("Edificios_%d"), F), Cubo, Fachadas[F], 0.9f, 25000, true, Mats.IsValidIndex(F) ? Mats[F] : nullptr)
			->AddInstances(PorFachada[F], false, /*bWorldSpace=*/false);
	}
	for (int32 Z = 0; Z < ZonasFoto.Num(); ++Z)
	{
		for (int32 F = 0; F < 8; ++F)
		{
			if (EnZona[Z * 8 + F].Num() == 0)
			{
				continue;
			}
			UMaterialInterface* Material = nullptr;
			if (UMaterialInstanceDynamic* Original = Mats.IsValidIndex(F) ? Cast<UMaterialInstanceDynamic>(Mats[F]) : nullptr)
			{
				UMaterialInstanceDynamic* Mz = UMaterialInstanceDynamic::Create(Original->Parent, this);
				Mz->CopyParameterOverrides(Original);
				// (este0, norte1, 1/ancho, 1/alto) en metros del mundo: la foto de la zona, con su fila 0 al norte
				const FZonaFoto& Zf = ZonasFoto[Z];
				const double Lado = (Zf.MedioM + 60.0) * 2.0;
				const FLinearColor Rect((float)(Zf.EsteM - Lado * 0.5), (float)(Zf.NorteM + Lado * 0.5), (float)(1.0 / Lado), (float)(1.0 / Lado));
				Mz->SetTextureParameterValue(TEXT("FotoFina"), Zf.Foto);
				Mz->SetTextureParameterValue(TEXT("FotoGruesa"), Zf.Foto);
				Mz->SetVectorParameterValue(TEXT("RectFina"), Rect);
				Mz->SetVectorParameterValue(TEXT("RectGruesa"), Rect);
				Mz->SetScalarParameterValue(TEXT("UsarFoto"), 1.f);
				MaterialesNoche.Add(Mz);
				Material = Mz;
			}
			Capa(*FString::Printf(TEXT("Edificios_zona%d_%d"), Z, F), Cubo, Fachadas[F], 0.9f, 15000, true, Material)
				->AddInstances(EnZona[Z * 8 + F], false, /*bWorldSpace=*/false);
		}
	}
	Capa(TEXT("Edificios_redondos"), Cilindro, Fachadas[0], 0.9f, 25000, true, Mats.IsValidIndex(7) ? Mats[7] : nullptr)
		->AddInstances(Redondos, false, /*bWorldSpace=*/false);
	// azoteas: concreto gris y los tanques de plastico negro (desde 7 km no se distinguen del techo)
	for (int32 F = 0; F < 8; ++F)
	{
		Registrar(ESuperficie::Edificio, Cubo, RellenoPorFachada[F], false);
		Registrar(ESuperficie::Edificio, Cubo, PorFachada[F], false);
	}
	for (const TArray<FTransform>& Zf : EnZona)
	{
		Registrar(ESuperficie::Edificio, Cubo, Zf, false);
	}
	Registrar(ESuperficie::Edificio, Cilindro, Redondos, true);
	Capa(TEXT("Techos"), Cubo, FLinearColor(0.16f, 0.155f, 0.15f), 0.9f, 7000, true)->AddInstances(DeTechos, false, /*bWorldSpace=*/false);
	Capa(TEXT("Tanques"), Cilindro, FLinearColor(0.025f, 0.027f, 0.03f), 0.55f, 7000, true)->AddInstances(DeTanques, false, /*bWorldSpace=*/false);
	if (MallaTecho != nullptr)
	{
		int32 Cuantos = 0;
		for (int32 C = 0; C < DosAguas.Num(); ++C)
		{
			Cuantos += DosAguas[C].Num();
			if (DosAguas[C].Num() > 0)
			{
				Capa(*FString::Printf(TEXT("TechosDosAguas_%d"), C), MallaTecho, ColoresTecho[C].Color, ColoresTecho[C].Rugosidad, 9000, true)
					->AddInstances(DosAguas[C], false, /*bWorldSpace=*/false);
			}
		}
		Capa(TEXT("Pretiles"), Cubo, FLinearColor(0.46f, 0.45f, 0.42f), 0.85f, 2000, false)  /* (son 380 000: solo se dibujan a menos de 2 km) */->AddInstances(Pretiles, false, /*bWorldSpace=*/false);
		UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIUDAD %d techos a dos aguas y %d tramos de pretil"), Cuantos, Pretiles.Num());
	}

	// ---- calles, autopistas, pistas y rios: una losa por tramo, de la altura de una punta a la de la otra
	TArray<FTransform> Asfalto, Concreto, Agua, Taludes;
	TArray<float> ClaseAsfalto;
	if (Leer(Carpeta / TEXT("calles.bin"), D))
	{
		for (int32 I = 0; I + 5 < D.Num(); I += 6)
		{
			const FVector2f A(D[I], D[I + 1]), B(D[I + 2], D[I + 3]);
			if (EnBase((A.X + B.X) * 0.5f, (A.Y + B.Y) * 0.5f))
			{
				continue;
			}
			// En las zonas de salto con foto aérea (ADSMZonaActor: La Placera y la BAEL) las calles, pistas y
			// rodaduras ya se ven en la foto, y las losas del mapa abierto no coinciden con ella: se omiten ahí.
			// (metros del mundo: X este, Y sur; el cuadrado de la foto mide 2 km y se desvanece en el borde)
			{
				// (basta con que toque la zona una de las puntas o el medio: un tramo largo entra desde fuera)
				const auto EnFoto = [](float X, float Y)
				{
					return (FMath::Abs(X - 10570.f) < 2950.f && FMath::Abs(Y + 690.f) < 2950.f) || (FMath::Abs(X - 10050.f) < 2950.f && FMath::Abs(Y - 7540.f) < 2950.f);
				};
				// (y se mira cada 100 m a lo largo: una pista de tres kilómetros cruza la zona con las dos puntas fuera)
				bool bTocaFoto = EnFoto(A.X, A.Y) || EnFoto(B.X, B.Y);
				const int32 Pasos = FMath::Clamp(FMath::CeilToInt32(FVector2f::Distance(A, B) / 100.f), 1, 80);
				for (int32 K = 1; K < Pasos && !bTocaFoto; ++K)
				{
					const FVector2f Q = FMath::Lerp(A, B, (float)K / Pasos);
					bTocaFoto = EnFoto(Q.X, Q.Y);
				}
				if (bTocaFoto)
				{
					continue;
				}
			}
			const int32 Clase = FMath::RoundToInt(D[I + 5]);
			const float Za = SueloM(A.X, A.Y), Zb = SueloM(B.X, B.Y);
			const float Largo = FVector2f::Distance(A, B);
			// el relieve de la escena es de 60 m: la losa va un poco levantada para no quedar enterrada
			const float Arriba = Clase == 7 ? 0.4f : 1.0f;
			FTransform T;
			T.SetLocation(FVector((A.X + B.X) * 50.f, (A.Y + B.Y) * 50.f, ((Za + Zb) * 0.5f + Arriba - 0.25f) * 100.f));
			T.SetRotation(FRotator(FMath::RadiansToDegrees(FMath::Atan2(Zb - Za, FMath::Max(Largo, 0.01f))),
				FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X)), 0.f).Quaternion());
			T.SetScale3D(FVector(Largo + 1.f, D[I + 4], 0.5f));
			(Clase == 7 ? Agua : (Clase == 5 || Clase == 6) ? Concreto : Asfalto).Add(T);
			if (Clase < 5)
			{
				ClaseAsfalto.Add((float)Clase);
			}
			if (Clase == 7)
			{
				// orillas de concreto a los dos lados (el Guaire y las quebradas van canalizados): franjas de 3 m un poco
				// mas altas que el agua. (Inclinadas como taludes, las ~22 000 losas giradas dejaban una sombra enorme y
				// falsa sobre el aeropuerto en las sombras virtuales.)
				const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X));
				const FVector Lado = FRotator(0.f, Yaw, 0.f).RotateVector(FVector(0.f, 1.f, 0.f));
				for (const float S : { -1.f, 1.f })
				{
					FTransform Tl = T;
					Tl.SetLocation(T.GetLocation() + Lado * S * (D[I + 4] * 0.5f + 1.5f) * 100.f + FVector(0.f, 0.f, 60.f));
					Tl.SetScale3D(FVector(Largo + 1.f, 3.f, 0.5f));
					Taludes.Add(Tl);
				}
			}
		}
	}
	// El asfalto con rayas (Herramientas/material_via.py; Dixon, 05-12: "todo es gris oscuro y no se ve real"): cada
	// tramo le pasa al material su largo, su ancho y su clase. Si falta M_Via, el gris liso de antes.
	{
		UMaterialInstanceDynamic* Via = nullptr;
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materiales/M_Via.M_Via")))
		{
			Via = UMaterialInstanceDynamic::Create(Base, this);
		}
		UHierarchicalInstancedStaticMeshComponent* Calles = Capa(TEXT("Calles"), Cubo, FLinearColor(0.11f, 0.11f, 0.12f), 0.8f, 12000, false, Via);
		if (Via != nullptr)
		{
			Calles->SetNumCustomDataFloats(3);
		}
		Calles->AddInstances(Asfalto, false, /*bWorldSpace=*/false);
		Registrar(ESuperficie::Via, Cubo, Asfalto, false);
		if (Via != nullptr)
		{
			for (int32 I = 0; I < Asfalto.Num(); ++I)
			{
				const FVector E = Asfalto[I].GetScale3D();
				const float Datos[3] = { (float)E.X, (float)E.Y, ClaseAsfalto[I] };
				Calles->SetCustomData(I, MakeArrayView(Datos, 3), /*bMarkRenderStateDirty=*/false);
			}
			Calles->MarkRenderStateDirty();
		}
	}
	Capa(TEXT("Concreto"), Cubo, FLinearColor(0.45f, 0.45f, 0.43f), 0.8f, 15000, false)->AddInstances(Concreto, false, /*bWorldSpace=*/false);
	// agua turbia con ondas (Pendiente/material_rio.py); si falta, el color liso de antes
	Capa(TEXT("Rios"), Cubo, FLinearColor(0.08f, 0.14f, 0.16f), 0.15f, 15000, false,
		LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materiales/M_Rio.M_Rio")))->AddInstances(Agua, false, /*bWorldSpace=*/false);
	Capa(TEXT("Taludes"), Cubo, FLinearColor(0.36f, 0.35f, 0.32f), 0.9f, 15000, false)->AddInstances(Taludes, false, /*bWorldSpace=*/false);

	// ---- las bocas de los túneles (tuneles.bin, de Herramientas/quitar_tuneles.py: x, y, hacia dentro x e y, ancho).
	// Los tramos que van bajo tierra ya no están en calles.bin (la autopista subía por encima del cerro de La Cabrera:
	// Dixon, 05-12); en cada punta queda un marco de concreto con el hueco oscuro, para que la vía entre en algo.
	{
		TArray<float> DeTuneles;
		TArray<FTransform> Huecos, Marcos;
		if (Leer(Carpeta / TEXT("tuneles.bin"), DeTuneles))
		{
			for (int32 I = 0; I + 4 < DeTuneles.Num(); I += 5)
			{
				const FVector2f P(DeTuneles[I], DeTuneles[I + 1]), Dentro(DeTuneles[I + 2], DeTuneles[I + 3]);
				const float Suelo = SueloM(P.X, P.Y);
				const FQuat Giro = FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Dentro.Y, Dentro.X)), 0.f).Quaternion();
				const auto Pieza = [&](float Adentro, float Fondo, float Ancho, float Alto)
				{
					const FVector2f C = P + Dentro * Adentro;
					return FTransform(Giro, FVector(C.X * 100.f, C.Y * 100.f, (Suelo + Alto * 0.5f) * 100.f), FVector(Fondo, Ancho, Alto));
				};
				Huecos.Add(Pieza(1.0f, 5.f, 12.f, 6.5f));
				Marcos.Add(Pieza(3.0f, 5.f, 15.5f, 8.4f));
			}
		}
		Capa(TEXT("TunelHueco"), Cubo, FLinearColor(0.004f, 0.004f, 0.005f), 0.95f, 15000, false)->AddInstances(Huecos, false, /*bWorldSpace=*/false);
		Capa(TEXT("TunelMarco"), Cubo, FLinearColor(0.42f, 0.42f, 0.40f), 0.85f, 15000, false)->AddInstances(Marcos, false, /*bWorldSpace=*/false);
	}

	// Ningún árbol dentro del agua (Dixon, 01-12: "en basesucre vi arboles en el agua"): los ríos y quebradas de
	// calles.bin (clase 7), en una rejilla de 50 m; un árbol cuyo centro cae a menos de medio cauce + 3 m se omite.
	// (El bosque sale del dosel de la foto, y en los ríos con árboles en la orilla el dosel tapa el cauce.)
	struct FCauce
	{
		FVector2f A, B;
		float Medio;
	};
	TArray<FCauce> Cauces;
	TMap<FIntPoint, TArray<int32>> CaucesPorCelda;
	if (Leer(Carpeta / TEXT("calles.bin"), D))
	{
		for (int32 I = 0; I + 5 < D.Num(); I += 6)
		{
			if (FMath::RoundToInt(D[I + 5]) != 7)
			{
				continue;
			}
			const FCauce Cc{ FVector2f(D[I], D[I + 1]), FVector2f(D[I + 2], D[I + 3]), D[I + 4] * 0.5f + 3.f };
			const int32 K = Cauces.Add(Cc);
			const float X0 = FMath::Min(Cc.A.X, Cc.B.X) - Cc.Medio, X1 = FMath::Max(Cc.A.X, Cc.B.X) + Cc.Medio;
			const float Y0 = FMath::Min(Cc.A.Y, Cc.B.Y) - Cc.Medio, Y1 = FMath::Max(Cc.A.Y, Cc.B.Y) + Cc.Medio;
			for (int32 Ix = FMath::FloorToInt32(X0 / 50.f); Ix <= FMath::FloorToInt32(X1 / 50.f); ++Ix)
			{
				for (int32 Iy = FMath::FloorToInt32(Y0 / 50.f); Iy <= FMath::FloorToInt32(Y1 / 50.f); ++Iy)
				{
					CaucesPorCelda.FindOrAdd(FIntPoint(Ix, Iy)).Add(K);
				}
			}
		}
	}
	int32 EnElAgua = 0, EnAguaQuieta = 0;
	// Lagos y mar: en el relieve (Copernicus GLO-30) el agua es perfectamente plana. Una muestra cuya altura es idéntica
	// a la de sus ocho vecinas a 2 muestras (60 m) es agua quieta. Dixon (02-12): "eso es un lago y se ven árboles":
	// 435 000 de las 700 000 copas del bosque estaban sobre el Lago de Valencia (su agua verdosa parecía dosel en la foto).
	const auto AguaQuieta = [&](float X, float Y) -> bool
	{
		if (Muestras < 5)
		{
			return false;
		}
		const float Medio = (Muestras - 1) * 0.5f;
		const int32 I = FMath::RoundToInt32(X / PasoM + Medio), J = FMath::RoundToInt32(Y / PasoM + Medio);
		if (I < 2 || J < 2 || I > Muestras - 3 || J > Muestras - 3)
		{
			return false;
		}
		const int16 H0 = Relieve[J * Muestras + I];
		for (int32 Dj = -2; Dj <= 2; Dj += 2)
		{
			for (int32 Di = -2; Di <= 2; Di += 2)
			{
				if (Relieve[(J + Dj) * Muestras + I + Di] != H0)
				{
					return false;
				}
			}
		}
		return true;
	};
	// La orilla de hoy: el Lago de Valencia ha subido desde que se midió el relieve, y en la foto hay agua donde el
	// relieve aún tiene orilla con pendiente. Ahí AguaQuieta no llega y quedaba una franja de bosque dentro del lago
	// (Dixon, 04-12: "toda esa línea roja son árboles que están dentro del lago"). La máscara de agua de la foto
	// (Content/Data/agua_<id>.bin, un bit por píxel de 4096 x 4096, filas de norte a sur; su marco, en sat_<id>.json).
	TArray<uint8> MascaraAgua;
	double AguaE0 = 0.0, AguaN1 = 0.0, AguaPorE = 0.0, AguaPorN = 0.0;
	{
		const FDSMEscenario& EscAgua = FDSMEscenario::DelMundo(GetWorld());
		FString TextoAgua;
		TSharedPtr<FJsonObject> JAgua;
		const TSharedPtr<FJsonObject>* Marco = nullptr;
		if (FFileHelper::LoadFileToString(TextoAgua, *(FPaths::ProjectContentDir() / TEXT("Data") / (TEXT("sat_") + EscAgua.Id + TEXT(".json"))))
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(TextoAgua), JAgua) && JAgua.IsValid() && JAgua->TryGetObjectField(TEXT("agua"), Marco)
			&& FFileHelper::LoadFileToArray(MascaraAgua, *(FPaths::ProjectContentDir() / TEXT("Data") / (TEXT("agua_") + EscAgua.Id + TEXT(".bin"))))
			&& MascaraAgua.Num() == 4096 * 512)
		{
			AguaE0 = (*Marco)->GetNumberField(TEXT("este0"));
			AguaN1 = (*Marco)->GetNumberField(TEXT("norte1"));
			AguaPorE = 4096.0 / ((*Marco)->GetNumberField(TEXT("este1")) - AguaE0);
			AguaPorN = 4096.0 / (AguaN1 - (*Marco)->GetNumberField(TEXT("norte0")));
		}
		else
		{
			MascaraAgua.Reset();
		}
	}
	const auto AguaDeFoto = [&](float X, float Y) -> bool
	{
		if (MascaraAgua.Num() == 0)
		{
			return false;
		}
		// (X este, Y sur, en metros del LUGAR, como todo lo de aquí; la máscara está en metros del mundo, que es el
		// lugar menos su centro. Hasta el 06-12 se consultaba sin restar el centro: en Maracay, 389 m corrida.)
		const int32 Px = FMath::FloorToInt32((X - Cx - AguaE0) * AguaPorE), Py = FMath::FloorToInt32((AguaN1 + Y - Cy) * AguaPorN);
		return Px >= 0 && Py >= 0 && Px < 4096 && Py < 4096 && (MascaraAgua[Py * 512 + (Px >> 3)] >> (Px & 7) & 1) != 0;
	};
	// Y la orilla anegada: la franja de bora y monte bajo que rodea el lago está en la foto como verde, no como agua,
	// pero es lago. Terreno a menos de 3 m sobre el nivel del agua más cercana (a 240 m o menos) cuenta como agua.
	const auto AlturaRelieve = [&](float X, float Y, float& Hm) -> bool
	{
		if (Muestras < 5)
		{
			return false;
		}
		const float Medio = (Muestras - 1) * 0.5f;
		const int32 I = FMath::RoundToInt32(X / PasoM + Medio), J = FMath::RoundToInt32(Y / PasoM + Medio);
		if (I < 0 || J < 0 || I >= Muestras || J >= Muestras)
		{
			return false;
		}
		Hm = Relieve[J * Muestras + I] * 0.1f;
		return true;
	};
	const auto OrillaAnegada = [&](float X, float Y) -> bool
	{
		float Aqui = 0.f, Agua = 0.f;
		if (!AlturaRelieve(X, Y, Aqui))
		{
			return false;
		}
		for (int32 Anillo = 1; Anillo <= 4; ++Anillo)
		{
			for (int32 K = 0; K < 8; ++K)
			{
				const float Xa = X + FMath::Cos(K * 0.7854f) * Anillo * 60.f, Ya = Y + FMath::Sin(K * 0.7854f) * Anillo * 60.f;
				if ((AguaDeFoto(Xa, Ya) || AguaQuieta(Xa, Ya)) && AlturaRelieve(Xa, Ya, Agua))
				{
					return Aqui <= Agua + 3.f;
				}
			}
		}
		return false;
	};
	const auto SobreAgua = [&](float X, float Y) -> bool
	{
		if (AguaQuieta(X, Y) || AguaDeFoto(X, Y) || OrillaAnegada(X, Y))
		{
			++EnAguaQuieta;
			return true;
		}
		if (const TArray<int32>* Lista = CaucesPorCelda.Find(FIntPoint(FMath::FloorToInt32(X / 50.f), FMath::FloorToInt32(Y / 50.f))))
		{
			const FVector2f P(X, Y);
			for (const int32 K : *Lista)
			{
				const FCauce& Cc = Cauces[K];
				const FVector2f Ab = Cc.B - Cc.A;
				const float U = FMath::Clamp(FVector2f::DotProduct(P - Cc.A, Ab) / FMath::Max(Ab.SizeSquared(), 0.01f), 0.f, 1.f);
				if (FVector2f::Distance(P, Cc.A + Ab * U) < Cc.Medio)
				{
					++EnElAgua;
					return true;
				}
			}
		}
		return false;
	};

	// ---- el agua del lago dentro del hueco del relieve de la zona 3D. Ahí el suelo es el del modelo de la Base Sucre
	// (BS_Suelo_Areas, con la foto vieja sat_6km): de cuando el Lago de Valencia estaba más bajo, muestra monte donde
	// hoy hay agua, 5 m bajo el nivel del lago. Una lámina al nivel del agua quieta del relieve, con el material del
	// relieve cercano (M_Terreno_satelite, la misma foto que el lago de alrededor); donde la orilla está más alta queda
	// tapada por el suelo, como el agua de verdad. (Dixon, 02-12: "eso es un lago y se ven árboles")
	if (UMaterialInterface* MatRelieve = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materiales/M_Terreno_satelite.M_Terreno_satelite"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		// El suelo del modelo de la Base Sucre (36 losas BS_Suelo_Areas de 600 m, con la foto vieja sat_6km, pálida) con
		// el material del relieve de alrededor: sus fotos van por posición en el mundo, así que casan sin tocar las UV.
		// Antes el cuadro de 3,6 km de la base se veía descolorido contra el cerro de La Cabrera, con una raya en el
		// borde (Dixon, 05-12: "corrije lo del cerro"). -dssuelobaseviejo lo deja como estaba.
		if (!FParse::Param(FCommandLine::Get(), TEXT("dssuelobaseviejo")))
		{
			int32 Losas = 0;
			for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
			{
				UStaticMeshComponent* Smc = It->GetStaticMeshComponent();
				if (Smc != nullptr && Smc->GetStaticMesh() != nullptr && Smc->GetStaticMesh()->GetName().StartsWith(TEXT("BS_Suelo_Areas")))
				{
					for (int32 K = 0; K < Smc->GetNumMaterials(); ++K)
					{
						Smc->SetMaterial(K, MatRelieve);
					}
					++Losas;
				}
			}
			UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIUDAD suelo de la base con la foto del relieve: %d losas"), Losas);
		}
		TArray<FVector> Vs;
		TArray<int32> Ts;
		TArray<FVector> Ns;
		TArray<FVector2D> Uvs;
		// (las UV del relieve cercano: su caja de 50 040 m en el mundo)
		const auto Uv = [&](float X, float Y)
		{
			const double Wx = X - Cx, Wy = Y - Cy;     // (lugar -> mundo, en m)
			return FVector2D((Wx + 25408.955) / 50040.0, (Wy + 24922.185) / 50040.0);
		};
		const int32 Lado = FMath::CeilToInt32(Ext / PasoM);
		// ---- el ribete del hueco: en el borde del cuadro de la base el relieve baja en rampa y asomaba, como una raya
		// negra de kilómetros, el canto de las losas del modelo (Dixon, 05-12: "corrije lo del cerro"). Una franja con
		// la misma foto, del relieve de afuera (25 m más allá del borde) al suelo de la base (5 y 40 m adentro), lo tapa.
		if (!FParse::Param(FCommandLine::Get(), TEXT("dssinribete")))
		{
			TArray<FVector> Rv, Rn;
			TArray<int32> Rt;
			TArray<FVector2D> Ru;
			const float Filas[3] = { 25.f, -5.f, -40.f };
			const float Sube[3] = { 0.35f, 0.6f, 0.3f };
			const int32 PorLado = FMath::Max(4, FMath::CeilToInt32(2.f * Ext / 30.f));
			const int32 Total = PorLado * 4;
			int32 RibeteSinSuelo = 0;
			for (int32 K = 0; K < Total; ++K)
			{
				// (el contorno del cuadrado, en sentido horario visto desde arriba; T de -1 a 1 a lo largo de cada lado)
				const int32 L = K / PorLado;
				const float T = ((K % PorLado) / (float)PorLado) * 2.f - 1.f;
				const FVector2f Dir = L == 0 ? FVector2f(T, -1.f) : L == 1 ? FVector2f(1.f, T) : L == 2 ? FVector2f(-T, 1.f) : FVector2f(-1.f, -T);
				for (int32 F = 0; F < 3; ++F)
				{
					const float R = Ext + Filas[F];
					const float Xa = Cx + Dir.X * R, Ya = Cy + Dir.Y * R;
					const FVector Mundo((Xa - Cx) * 100.0, (Ya - Cy) * 100.0, 0.0);
					FHitResult Golpe;
					double Z = (AlturaM(Xa, Ya)) * 100.0;
					if (GetWorld()->LineTraceSingleByChannel(Golpe, Mundo + FVector(0, 0, 500000.0), Mundo - FVector(0, 0, 500000.0), ECC_Visibility))
					{
						Z = Golpe.ImpactPoint.Z;
					}
					else
					{
						++RibeteSinSuelo;
					}
					Rv.Add(FVector(Mundo.X, Mundo.Y, Z + Sube[F] * 100.0));
					Rn.Add(FVector::UpVector);
					Ru.Add(Uv(Xa, Ya));
				}
			}
			for (int32 K = 0; K < Total; ++K)
			{
				const int32 A = K * 3, B = ((K + 1) % Total) * 3;
				for (int32 F = 0; F < 2; ++F)
				{
					// (por las dos caras: según el lado, el orden de los vértices cambia de sentido)
					Rt.Append({ A + F, B + F, A + F + 1, B + F, B + F + 1, A + F + 1, A + F, A + F + 1, B + F, B + F, A + F + 1, B + F + 1 });
				}
			}
			UProceduralMeshComponent* Ribete = NewObject<UProceduralMeshComponent>(this, TEXT("RibeteBase"));
			Ribete->SetupAttachment(RootComponent);
			Ribete->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Ribete->SetCastShadow(false);
			Ribete->RegisterComponent();
			Ribete->SetWorldTransform(FTransform::Identity);
			Ribete->CreateMeshSection(0, Rv, Rt, Rn, Ru, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
			Ribete->SetMaterial(0, MatRelieve);
			UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIUDAD ribete del cuadro de la base: %d puntos (%d sin suelo debajo)"), Rv.Num(), RibeteSinSuelo);
		}
		// el nivel: el del lago dibujado justo afuera del hueco (un rayo al relieve cercano); con el de relieve.bin la
		// lámina quedaba unos metros más baja y se veía el escalón en el borde del hueco
		double NivelCm = TNumericLimits<double>::Lowest();
		for (int32 K = 0; K < 64 && NivelCm == TNumericLimits<double>::Lowest(); ++K)
		{
			const float A = K * 2.f * PI / 64.f;
			// (en el contorno de un cuadrado 150 m más grande que el hueco, que también es cuadrado)
			const float R = (Ext + 150.f) / FMath::Max(FMath::Abs(FMath::Cos(A)), FMath::Abs(FMath::Sin(A)));
			const float Xa = Cx + FMath::Cos(A) * R, Ya = Cy + FMath::Sin(A) * R;
			FHitResult Golpe;
			const FVector Mundo((Xa - Cx) * 100.0, (Ya - Cy) * 100.0, 0.0);
			if (AguaQuieta(Xa, Ya) && GetWorld()->LineTraceSingleByChannel(Golpe, Mundo + FVector(0, 0, 500000.0), Mundo - FVector(0, 0, 500000.0), ECC_Visibility))
			{
				NivelCm = Golpe.ImpactPoint.Z + 15.0;
			}
		}
		// (3 cuadros más allá del hueco: el relieve cercano baja en rampa hasta 8 m bajo el agua en sus primeros 30 m
		// hacia adentro y se veía como un bordillo verde oscuro; la lámina, con la misma foto, lo tapa)
		for (int32 J = -Lado - 3; J < Lado + 3; ++J)
		{
			for (int32 I = -Lado - 3; I < Lado + 3; ++I)
			{
				const float X0 = Cx + I * PasoM, Y0 = Cy + J * PasoM;
				const float Xc = X0 + PasoM * 0.5f, Yc = Y0 + PasoM * 0.5f;
				// (también donde la foto dice agua: junto a la orilla el relieve ya no es plano, AguaQuieta fallaba y la
				// lámina terminaba en escalera, con el agua oscura de la base asomando por fuera. Dixon, 06-12, la 6.)
				if (!AguaQuieta(Xc, Yc) && !AguaQuieta(X0, Y0) && !AguaQuieta(X0 + PasoM, Y0 + PasoM)
					&& !AguaDeFoto(Xc, Yc) && !AguaDeFoto(X0, Y0) && !AguaDeFoto(X0 + PasoM, Y0) && !AguaDeFoto(X0, Y0 + PasoM) && !AguaDeFoto(X0 + PasoM, Y0 + PasoM))
				{
					continue;
				}
				const float Z = NivelCm != TNumericLimits<double>::Lowest() ? (float)NivelCm : (AlturaM(Xc, Yc) + 0.15f) * 100.f;
				const int32 B = Vs.Num();
				for (const FVector2f& E : { FVector2f(0, 0), FVector2f(1, 0), FVector2f(1, 1), FVector2f(0, 1) })
				{
					const float X = X0 + E.X * PasoM, Y = Y0 + E.Y * PasoM;
					// Junto a la orilla el suelo del modelo de la base queda hasta unos metros por encima del nivel del
					// lago (el modelo es de cuando el lago estaba más bajo) y asomaba sobre la lámina como una franja
					// azul oscura con el borde en escalera. Donde la foto dice agua, la lámina sube lo justo para
					// taparlo (hasta 9 m; más arriba ya es tierra de verdad y la máscara se equivoca).
					float ZPunto = Z;
					if (AguaDeFoto(X, Y))
					{
						FHitResult Fondo;
						const FVector Mundo((X - Cx) * 100.0, (Y - Cy) * 100.0, 0.0);
						if (GetWorld()->LineTraceSingleByChannel(Fondo, Mundo + FVector(0, 0, 500000.0), Mundo - FVector(0, 0, 500000.0), ECC_Visibility)
							&& Fondo.ImpactPoint.Z + 20.0 > Z && Fondo.ImpactPoint.Z < Z + 900.0)
						{
							ZPunto = (float)Fondo.ImpactPoint.Z + 20.f;
						}
					}
					Vs.Add(FVector(X * 100.f, Y * 100.f, ZPunto));
					Ns.Add(FVector::UpVector);
					Uvs.Add(Uv(X, Y));
				}
				Ts.Append({ B, B + 2, B + 1, B, B + 3, B + 2 });
			}
		}
		if (Ts.Num() > 0)
		{
			UProceduralMeshComponent* Lago = NewObject<UProceduralMeshComponent>(this, TEXT("LagoEnLaZona"));
			Lago->SetupAttachment(RootComponent);
			Lago->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Lago->SetCastShadow(false);
			Lago->RegisterComponent();
			Lago->CreateMeshSection(0, Vs, Ts, Ns, Uvs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
			Lago->SetMaterial(0, MatRelieve);
			UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIUDAD agua del lago en la zona 3D: %d cuadros de %.0f m, a %.1f m (relieve.bin: %.1f m)"), Ts.Num() / 6, PasoM, Vs[0].Z / 100.0, AlturaM(Vs[0].X / 100.f, Vs[0].Y / 100.f));
		}
	}

	// ---- árboles de verdad (Herramientas/preparar_arboles.py e importar_arboles.py: escaneos de Poly Haven con Nanite):
	// 0 samán (island_tree_01 estirado a lo ancho), 1 árbol grande (island_tree_01), 2 jacarandá. Dixon (02-12): "busca
	// arboles que no se vean como una mota de algodon". Si faltan, quedan el mango y las copas de antes.
	UStaticMesh* Reales[3] = { nullptr, nullptr, nullptr };
	{
		// (el samán es island_tree_01 estirado a lo ancho: tree_small_02, con 1,9 millones de hojas diminutas, se quedaba
		// pelado con Nanite desde el aire, solo las ramas)
		const TCHAR* Ids[3] = { TEXT("island_tree_01"), TEXT("island_tree_01"), TEXT("jacaranda_tree") };
		FString Solo;     // (diagnóstico: -dsarbolsolo=<id> pone ese modelo en los tres tipos)
		const bool bSolo = FParse::Value(FCommandLine::Get(), TEXT("dsarbolsolo="), Solo);
		for (int32 V = 0; V < 3; ++V)
		{
			const TCHAR* Id = bSolo ? *Solo : Ids[V];
			// (donde los deja el importador de glTF: /Game/Arboles/Reales/<id>/<id>_1k/StaticMeshes/<id>_1k)
			Reales[V] = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Arboles/Reales/%s/%s_1k/StaticMeshes/%s_1k.%s_1k"), Id, Id, Id, Id), nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
	}
	const bool bReales = Reales[0] != nullptr && Reales[1] != nullptr && Reales[2] != nullptr
		&& !FParse::Param(FCommandLine::Get(), TEXT("dssinarbolesreales"));
	TArray<FTransform> PorReal[3];
	// Los del bosque (bosque.bin), fuera de las zonas con foto: cerca de la cámara, un árbol de verdad en vez de la copa
	// de racimo (Dixon, 05-12: "Porque todavía hay árboles que parecen algodón? Ya usa los buenos"). Son cientos de
	// miles, así que solo se dibujan hasta BosqueRealM; más lejos sigue la copa, que M_Copa encoge a un punto de cerca
	// (parámetro Cerca, Herramientas/material_copa_cerca.py). -dsbosquereal=<m> cambia la distancia (0 = como antes).
	TArray<FTransform> BosqueReal[2];
	int32 BosqueRealM = 1200;     // (450 en el de paracaidismo; un dron vuela bajo y los ve de lado)
	FParse::Value(FCommandLine::Get(), TEXT("dsbosquereal="), BosqueRealM);
	// (un árbol de alto x ancho de copa, en el suelo dibujado)
	static int32 MaxPorTipo = MAX_int32;     // (diagnóstico: -dsarbolesmax=<n> por tipo)
	FParse::Value(FCommandLine::Get(), TEXT("dsarbolesmax="), MaxPorTipo);
	const auto Plantar = [&](int32 V, float X, float Y, float Alto, float Ancho, FRandomStream& Az)
	{
		if (PorReal[V].Num() >= MaxPorTipo)
		{
			return;
		}
		const FVector Caja = Reales[V]->GetBounds().BoxExtent * 2.0 / 100.0;
		const float Kz = Alto / FMath::Max((float)Caja.Z, 1.f);
		const float Kxy = Ancho / FMath::Max((float)FMath::Max(Caja.X, Caja.Y), 1.f);
		FTransform T;
		T.SetLocation(FVector(X * 100.f, Y * 100.f, (SueloM(X, Y) - 0.4f) * 100.f));
		T.SetRotation(FQuat(FVector::UpVector, Az.FRandRange(0.f, 2.f * PI)));
		T.SetScale3D(FVector(Kxy, Kxy * Az.FRandRange(0.9f, 1.1f), Kz));
		PorReal[V].Add(T);
	};
	int32 DeFoto = 0;
	if (bReales && Leer(Carpeta / TEXT("arboles_zonas.bin"), D))
	{
		// los de las fotos de las zonas (Herramientas/arboles_de_foto.py): x, y, alto, ancho de copa, tipo
		FRandomStream AzarFoto(907);
		for (int32 I = 0; I + 4 < D.Num(); I += 5)
		{
			if (SobreAgua(D[I], D[I + 1]))
			{
				continue;
			}
			Plantar(FMath::Clamp(FMath::RoundToInt(D[I + 4]), 0, 2), D[I], D[I + 1], D[I + 2] * AzarFoto.FRandRange(0.9f, 1.1f), D[I + 3], AzarFoto);
			++DeFoto;
		}
	}

	// ---- arboles sueltos de OpenStreetMap (x, y, alto): el mango de la Base Sucre escalado a su altura (con los árboles
	// de verdad, uno grande o un jacarandá; dentro de las zonas con foto ya están los de la foto)
	TArray<FTransform> Arboles;
	FRandomStream Azar(2211);
	if (Mango != nullptr && Leer(Carpeta / TEXT("arboles.bin"), D))
	{
		const float AltoMango = FMath::Max(Mango->GetBounds().BoxExtent.Z * 2.f / 100.f, 1.f);
		for (int32 I = 0; I + 2 < D.Num(); I += 3)
		{
			if (EnBase(D[I], D[I + 1]) || SobreAgua(D[I], D[I + 1]))
			{
				continue;
			}
			if (bReales)
			{
				if (ZonaDe(D[I], D[I + 1]) == INDEX_NONE)
				{
					const float Alto = FMath::Clamp(D[I + 2], 5.f, 20.f) * Azar.FRandRange(0.85f, 1.15f);
					Plantar(Alto > 10.f ? 1 : 2, D[I], D[I + 1], Alto, Alto * Azar.FRandRange(0.8f, 1.1f), Azar);
				}
				continue;
			}
			const float K = D[I + 2] / AltoMango * Azar.FRandRange(0.85f, 1.15f);
			FTransform T;
			T.SetLocation(FVector(D[I] * 100.f, D[I + 1] * 100.f, (SueloM(D[I], D[I + 1]) - 0.3f) * 100.f));
			T.SetRotation(FQuat(FVector::UpVector, Azar.FRandRange(0.f, 2.f * PI)));
			T.SetScale3D(FVector(K));
			Arboles.Add(T);
		}
	}
	if (Mango != nullptr)
	{
		UHierarchicalInstancedStaticMeshComponent* C = Capa(TEXT("Arboles"), Mango, FLinearColor(0, 0, 0, 0), 0.f, 6000, true);
		C->AddInstances(Arboles, false, /*bWorldSpace=*/false);
	}

	// ---- bosques: donde la foto del simulador muestra dosel (Pendiente/bosques.py: x, y, alto, ancho de la copa).
	// Copas de racimo (Pendiente/copa_arbol.py e importar_copas.py: 3 formas, Nanite, M_Copa con un verde por arbol,
	// oclusion abajo y la mascara de hojas de la Base Sucre). Con el mango de la Base Sucre (hojas recortadas y
	// sombras) 700 000 arboles bajaban la cabina de 59 a 18 fps; las copas son opacas y sin sombra propia.
	// -aerosinbosque los quita (si faltan las copas en /Game/Arboles tampoco hay bosque).
	TArray<FTransform> Bosque;
	UStaticMesh* Copas[3];
	bool bCopas = !FParse::Param(FCommandLine::Get(), TEXT("dssinbosque"));
	for (int32 V = 0; V < 3; ++V)
	{
		Copas[V] = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Arboles/copa_%d/StaticMeshes/copa_%d.copa_%d"), V, V, V));
		bCopas = bCopas && Copas[V] != nullptr;
	}
	if (bCopas && Leer(Carpeta / TEXT("bosque.bin"), D))
	{
		TArray<FTransform> PorCopa[3];
		for (int32 I = 0; I + 3 < D.Num(); I += 4)
		{
			// (dentro de las zonas con foto, los árboles de verdad de la foto ocupan su lugar)
			if (SobreAgua(D[I], D[I + 1]) || (bReales && DeFoto > 0 && ZonaDe(D[I], D[I + 1]) != INDEX_NONE))
			{
				continue;
			}
			const float Alto = D[I + 2];
			const float Ancho = Alto * 0.75f * D[I + 3] * Azar.FRandRange(0.8f, 1.2f);     // diametro (m)
			FTransform T;
			// la copa de 0,3 a 1 del alto: el tronco no se ve desde el aire
			T.SetLocation(FVector(D[I] * 100.f, D[I + 1] * 100.f, (SueloM(D[I], D[I + 1]) + Alto * 0.65f) * 100.f));
			T.SetRotation(FQuat(FVector::UpVector, Azar.FRandRange(0.f, 2.f * PI)));
			T.SetScale3D(FVector(Ancho, Ancho * Azar.FRandRange(0.8f, 1.f), Alto * 0.7f));
			PorCopa[Azar.RandRange(0, 2)].Add(T);
			if (bReales && BosqueRealM > 0)
			{
				const int32 V = Alto > 6.f ? 1 : 2;     // (casi todos el grande: el jacarandá, de lejos y desde arriba, se quedaba en ramas peladas)
				const FVector Caja = Reales[V]->GetBounds().BoxExtent * 2.0 / 100.0;
				const float Kxy = Ancho / FMath::Max((float)FMath::Max(Caja.X, Caja.Y), 1.f);
				FTransform Tr;
				Tr.SetLocation(FVector(D[I] * 100.f, D[I + 1] * 100.f, (SueloM(D[I], D[I + 1]) - 0.4f) * 100.f));
				Tr.SetRotation(T.GetRotation());
				Tr.SetScale3D(FVector(Kxy * 1.6f, Kxy * 1.6f, Alto / FMath::Max((float)Caja.Z, 1.f)));     // (x 1,6 a lo ancho: a su medida se veían flacos desde arriba; Dixon, 05-12: "Engorda")
				BosqueReal[V - 1].Add(Tr);
			}
			Bosque.Add(T);
		}
		for (int32 V = 0; V < 3; ++V)
		{
			UHierarchicalInstancedStaticMeshComponent* C = Capa(*FString::Printf(TEXT("Bosque_%d"), V), Copas[V], FLinearColor(0, 0, 0, 0), 0.f, 6000, false);
			if (bReales && BosqueRealM > 0)
			{
				// (la copa se encoge un poco antes de donde el árbol de verdad empieza a desvanecerse)
				UMaterialInstanceDynamic* Mc = UMaterialInstanceDynamic::Create(Copas[V]->GetMaterial(0), this);
				Mc->SetScalarParameterValue(TEXT("Cerca"), BosqueRealM * 88.f);
				C->SetMaterial(0, Mc);
				C->WorldPositionOffsetDisableDistance = BosqueRealM * 100 + 5000;
			}
			C->AddInstances(PorCopa[V], false, /*bWorldSpace=*/false);
			Registrar(ESuperficie::Arbol, Copas[V], PorCopa[V], true, 0.85f);
		}
		for (int32 V = 0; V < 2 && bReales && BosqueRealM > 0; ++V)
		{
			Capa(V == 0 ? TEXT("BosqueReal_grandes") : TEXT("BosqueReal_medianos"), Reales[V + 1], FLinearColor(0, 0, 0, 0), 0.f, BosqueRealM, false)
				->AddInstances(BosqueReal[V], false, /*bWorldSpace=*/false);
		}
		UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIUDAD bosque con arboles de verdad hasta %d m: %d grandes y %d medianos"), BosqueRealM, BosqueReal[0].Num(), BosqueReal[1].Num());
		Arboles.Append(Bosque);     // (para el conteo del rotulo)
	}
	if (bReales)
	{
		// con sombra (sin ella flotaban sobre la foto). Hasta 800 m de la cámara: con 5 km la BAEL iba a 21 cuadros por
		// segundo (150 000 árboles Nanite con hojas recortadas), con 1,5 km a 48, con 800 m a 75 y sin árboles a 112
		// (RTX 5060, 1600 x 900, 02-12). Más allá la foto ya muestra las copas como manchas.
		const TCHAR* Nombres[3] = { TEXT("Arboles_saman"), TEXT("Arboles_grandes"), TEXT("Arboles_medianos") };
		// (pruebas de rendimiento: -dsarbolesdist=<m> hasta dónde se dibujan, -dsarbolessinsombra)
		int32 HastaM = 1500;     // (800 en el de paracaidismo)
		FParse::Value(FCommandLine::Get(), TEXT("dsarbolesdist="), HastaM);
		const bool bSombra = !FParse::Param(FCommandLine::Get(), TEXT("dsarbolessinsombra"));
		for (int32 V = 0; V < 3; ++V)
		{
			// (los samanes se ven desde más lejos; los medianos, que son la mayoría, solo cerca)
			static const float PorTipo[3] = { 1.12f, 0.75f, 0.45f };
			Capa(Nombres[V], Reales[V], FLinearColor(0, 0, 0, 0), 0.f, FMath::RoundToInt32(HastaM * PorTipo[V]), bSombra)->AddInstances(PorReal[V], false, /*bWorldSpace=*/false);
			Arboles.Append(PorReal[V]);
			Registrar(ESuperficie::Arbol, Reales[V], PorReal[V], true, 0.8f);
		}
		UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIUDAD arboles de verdad: %d samanes, %d grandes, %d medianos (%d de las fotos de las zonas)"),
			PorReal[0].Num(), PorReal[1].Num(), PorReal[2].Num(), DeFoto);
	}
	UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIUDAD %d edificios (%d de OpenStreetMap, %d de Microsoft), %d cosas en los techos, %d tramos de calle, %d de concreto, %d de rio, %d arboles"),
		N, DeOsm, N - DeOsm, DeTechos.Num() + DeTanques.Num(), Asfalto.Num(), Concreto.Num(), Agua.Num(), Arboles.Num());
	AguaMascara = MascaraAgua;
	AguaMarco[0] = AguaE0;
	AguaMarco[1] = AguaN1;
	AguaMarco[2] = AguaPorE;
	AguaMarco[3] = AguaPorN;
	UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIUDAD %d huellas para saber sobre que se cae, en %d celdas"), Obstaculos.Num(), ObstaculosPorCelda.Num());
	{
		// (diagnóstico: -dssuperficieprueba=<este>,<norte> cuenta qué hay en 2 x 2 km alrededor de ese punto, cada 10 m)
		FString Donde;
		TArray<FString> P;
		if (FParse::Value(FCommandLine::Get(), TEXT("dssuperficieprueba="), Donde, false) && Donde.ParseIntoArray(P, TEXT(",")) == 2)
		{
			int32 Cuenta[5] = { 0, 0, 0, 0, 0 };
			double Techo = 0.0;
			for (int32 J = -100; J < 100; ++J)
			{
				for (int32 I = -100; I < 100; ++I)
				{
					double Tope = 0.0;
					const ESuperficie Su = SuperficieEn(FVector((FCString::Atod(*P[0]) + I * 10.0) * 100.0, (-FCString::Atod(*P[1]) + J * 10.0) * 100.0, 0.0), Tope);
					++Cuenta[(int32)Su];
					Techo = Su == ESuperficie::Edificio ? FMath::Max(Techo, Tope) : Techo;
				}
			}
			UE_LOG(LogTemp, Log, TEXT("DRONESIM-SUPERFICIE en %s: suelo %d, via %d, arbol %d, edificio %d, agua %d (de 40000); techo mas alto a %.0f m"),
				*Donde, Cuenta[0], Cuenta[1], Cuenta[2], Cuenta[3], Cuenta[4], Techo / 100.0);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIUDAD %d arboles omitidos por caer en un rio (%d tramos de cauce) y %d en lagos o mar"), EnElAgua, Cauces.Num(), EnAguaQuieta);
}

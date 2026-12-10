#include "Mundo/DSMPropsActor.h"
#include "Components/PointLightComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Mundo/DSMEscenario.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

void ADSMPropsActor::PonerLosas(const FDSMEscenario& Esc)
{
	// Asfalto que falta en la zona 3D (escenarios.json "losas"): tramos de 25 m apoyados en el suelo modelado, para
	// que sigan la pendiente. El suelo se busca contra los triangulos de las celdas, como ADSMVistaPawn::SueloCm.
	UStaticMesh* Cubo = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Esc.Losas.Num() == 0 || Cubo == nullptr)
	{
		return;
	}
	UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, TEXT("Losas"));
	C->SetStaticMesh(Cubo);
	C->SetupAttachment(RootComponent);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	// asfalto con textura alineada al mundo (Pendiente/material_losa.py); si no esta, gris liso
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materiales/M_Color.M_Color"));
	if (UMaterialInterface* Asfalto = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materiales/M_LosaAsfalto.M_LosaAsfalto")))
	{
		C->SetMaterial(0, Asfalto);
	}
	else if (Base != nullptr)
	{
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Base, this);
		D->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.13f, 0.13f, 0.135f));
		D->SetScalarParameterValue(TEXT("Rugosidad"), 0.85f);
		C->SetMaterial(0, D);
	}
	C->RegisterComponent();
	// marcas blancas del umbral desplazado: linea central de trazos y flechas hacia la pista
	UHierarchicalInstancedStaticMeshComponent* Marcas = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, TEXT("MarcasLosas"));
	Marcas->SetStaticMesh(Cubo);
	Marcas->SetupAttachment(RootComponent);
	Marcas->SetMobility(EComponentMobility::Movable);
	Marcas->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Marcas->SetCastShadow(false);
	if (Base != nullptr)
	{
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Base, this);
		D->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.75f, 0.75f, 0.73f));
		D->SetScalarParameterValue(TEXT("Rugosidad"), 0.8f);
		Marcas->SetMaterial(0, D);
	}
	Marcas->RegisterComponent();
	FCollisionQueryParams P(SCENE_QUERY_STAT(AeroLosa), /*bTraceComplex=*/true, this);
	auto Suelo = [&](const FVector2D& EN, float& Z)
	{
		const FVector Xy(EN.X * 100.0, -EN.Y * 100.0, 0.0);
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Xy + FVector(0, 0, 50000), Xy - FVector(0, 0, 50000), ECC_Visibility, P))
		{
			Z = Hit.ImpactPoint.Z;
			return true;
		}
		return false;
	};
	// diagnostico (-aerodiagpista): que hay bajo el eje de cada pista cada 10 m (para ajustar las losas)
	if (FParse::Param(FCommandLine::Get(), TEXT("dsdiagpista")))
	{
		for (const TPair<FVector2D, FVector2D>& Pi : Esc.Pistas)
		{
			const float Lp = FVector2D::Distance(Pi.Key, Pi.Value);
			for (float D = 0.f; D <= Lp; D += 10.f)
			{
				const FVector2D EN = Pi.Key + (Pi.Value - Pi.Key) * (D / Lp);
				const FVector Xy(EN.X * 100.0, -EN.Y * 100.0, 0.0);
				FHitResult Hit;
				if (GetWorld()->LineTraceSingleByChannel(Hit, Xy + FVector(0, 0, 50000), Xy - FVector(0, 0, 50000), ECC_Visibility, P))
				{
					UE_LOG(LogTemp, Log, TEXT("DRONESIM-DIAGPISTA %.0f m  z %.1f  %s / %s"), D, Hit.ImpactPoint.Z,
						Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("-"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("-"));
				}
			}
		}
	}
	// una marca: rectangulo blanco de Largo x Ancho (m) centrado en EN, girado Grados (del este, antihorario), 1 cm sobre
	// el asfalto (que queda 6 cm sobre el suelo; la marca va de +9 a +11)
	auto Marca = [&](const FVector2D& EN, float Grados, float Largo, float Ancho)
	{
		float Z = 0.f;
		if (!Suelo(EN, Z))
		{
			return;
		}
		FTransform T;
		T.SetLocation(FVector(EN.X * 100.0, -EN.Y * 100.0, Z + 10.f));     // (a +7 quedaba al ras y casi no se veia)
		T.SetRotation(FRotator(0.f, -Grados, 0.f).Quaternion());
		T.SetScale3D(FVector(Largo, Ancho, 0.02f));
		Marcas->AddInstance(T, /*bWorldSpace=*/true);
	};
	// umbrales desplazados de las puntas de pista (Content/Data/pistas_<id>.json): (este, norte) de la punta y metros
	TArray<TPair<FVector2D, float>> Desplazados;
	{
		FString Texto;
		TSharedPtr<FJsonObject> J;
		const TArray<TSharedPtr<FJsonValue>>* Pistas = nullptr;
		if (FFileHelper::LoadFileToString(Texto, *(FPaths::ProjectContentDir() / FString::Printf(TEXT("Data/pistas_%s.json"), *Esc.Id)))
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Texto), J) && J.IsValid() && J->TryGetArrayField(TEXT("pistas"), Pistas))
		{
			for (const TSharedPtr<FJsonValue>& Pv : *Pistas)
			{
				const TArray<TSharedPtr<FJsonValue>>* Puntas = nullptr;
				if (Pv->AsObject()->TryGetArrayField(TEXT("puntas"), Puntas))
				{
					for (const TSharedPtr<FJsonValue>& Pu : *Puntas)
					{
						const TSharedPtr<FJsonObject> O = Pu->AsObject();
						Desplazados.Add({ FVector2D(O->GetNumberField(TEXT("este")), O->GetNumberField(TEXT("norte"))),
							(float)O->GetNumberField(TEXT("desplazado_m")) });
					}
				}
			}
		}
	}
	int32 N = 0;
	for (const FDSMEscenario::FLosa& L : Esc.Losas)
	{
		// hacia donde esta la pista: del extremo que coincide con una punta de la pista del simulador al otro
		bool bAfueraA = false;
		for (const TPair<FVector2D, FVector2D>& Pi : Esc.Pistas)
		{
			bAfueraA |= FVector2D::Distance(L.A, Pi.Key) < 30.f || FVector2D::Distance(L.A, Pi.Value) < 30.f;
		}
		const FVector2D Afuera = bAfueraA ? L.A : L.B, Adentro = bAfueraA ? L.B : L.A;
		const float Lm = FVector2D::Distance(Afuera, Adentro);
		const FVector2D U = (Adentro - Afuera) / FMath::Max(Lm, 0.01f);
		const float Grados = FMath::RadiansToDegrees(FMath::Atan2(U.Y, U.X));
		// umbral desplazado de esa punta (pistas_<id>.json, OurAirports): en SVFM la 11 lo tiene a 190 m, igual que la
		// foto satelital, y la pista 3D de la zona empieza recien a 360 m (con su umbral pintado ahi, mal puesto)
		float Desplazado = 0.f;
		for (const TPair<FVector2D, float>& Pd : Desplazados)
		{
			if (FVector2D::Distance(Pd.Key, Afuera) < 30.f)
			{
				Desplazado = Pd.Value;
			}
		}
		const FVector2D Lat(-U.Y, U.X);
		// flechas en el tramo desplazado (un trazo de 30 m con su punta en V)
		for (float D = 25.f; D + 30.f < FMath::Min(Desplazado, Lm) - 10.f; D += 50.f)
		{
			Marca(Afuera + U * (D + 15.f), Grados, 30.f, 0.9f);
			const FVector2D Punta = Afuera + U * (D + 30.f);
			for (const float Lado : { -1.f, 1.f })
			{
				const float G = Grados + 180.f + Lado * 35.f;
				const FVector2D Dg(FMath::Cos(FMath::DegreesToRadians(G)), FMath::Sin(FMath::DegreesToRadians(G)));
				Marca(Punta + Dg * 4.f, G, 8.f, 0.9f);
			}
		}
		float Desde = 0.f;
		if (Desplazado > 0.f && Desplazado < Lm)
		{
			// linea del umbral desplazado (blanca, de lado a lado) y el piano: 6 + 6 barras de 30 x 1,8 m
			Marca(Afuera + U * Desplazado, Grados + 90.f, L.AnchoM - 2.f, 1.f);
			for (int32 K = 0; K < 6; ++K)
			{
				for (const float Lado : { -1.f, 1.f })
				{
					Marca(Afuera + U * (Desplazado + 21.f) + Lat * Lado * (3.f + K * 3.f), Grados, 30.f, 1.8f);
				}
			}
			Desde = Desplazado + 45.f;
		}
		// linea central de trazos (30 m cada 50 m) en lo que queda de la losa
		for (float D = Desde; D + 30.f < Lm - 5.f; D += 50.f)
		{
			Marca(Afuera + U * (D + 15.f), Grados, 30.f, 0.9f);
		}
		const float Largo = FVector2D::Distance(L.A, L.B);
		const int32 Tramos = FMath::Max(1, FMath::CeilToInt(Largo / 25.f));
		const FVector2D Dir = (L.B - L.A) / FMath::Max(Largo, 0.01f);
		for (int32 K = 0; K < Tramos; ++K)
		{
			const FVector2D A = L.A + Dir * (Largo * K / Tramos), B = L.A + Dir * (Largo * (K + 1) / Tramos);
			float Za = 0.f, Zb = 0.f;
			if (!Suelo(A, Za) || !Suelo(B, Zb))
			{
				continue;
			}
			const float Lt = FVector2D::Distance(A, B) * 100.f;
			FTransform T;
			// 6 cm sobre el suelo: tapa la grama sin que se note el escalon desde la cabina
			T.SetLocation(FVector((A.X + B.X) * 50.0, -(A.Y + B.Y) * 50.0, (Za + Zb) * 0.5f + 6.f - 25.f));
			T.SetRotation(FRotator(FMath::RadiansToDegrees(FMath::Atan2(Zb - Za, Lt)),
				FMath::RadiansToDegrees(FMath::Atan2(-(B.Y - A.Y), B.X - A.X)), 0.f).Quaternion());
			T.SetScale3D(FVector(Lt / 100.f + 0.5f, L.AnchoM, 0.5f));
			C->AddInstance(T, /*bWorldSpace=*/true);
			++N;
		}
	}
	Componentes.Add(C);
	Componentes.Add(Marcas);
	UE_LOG(LogTemp, Log, TEXT("DRONESIM-PROPS %d tramos de asfalto anadido (%d losas, %d marcas)"), N, Esc.Losas.Num(), Marcas->GetInstanceCount());
}

ADSMPropsActor::ADSMPropsActor()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Raiz"));
}

void ADSMPropsActor::BeginPlay()
{
	Super::BeginPlay();
	const FDSMEscenario& Esc = FDSMEscenario::DelMundo(GetWorld());
	const FString Carpeta = Esc.CarpetaZona();
	FString Texto;
	TArray<uint8> Bytes;
	TSharedPtr<FJsonObject> Meta;
	if (!FFileHelper::LoadFileToString(Texto, *(Carpeta / TEXT("props.json"))) || !FFileHelper::LoadFileToArray(Bytes, *(Carpeta / TEXT("props.bin")))
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Texto), Meta) || !Meta.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("DRONESIM-PROPS faltan %s/props.json y props.bin"), *Carpeta);
		return;
	}
	const TArray<TSharedPtr<FJsonValue>>& Tipos = Meta->GetArrayField(TEXT("tipos"));
	constexpr int32 PorCopia = 13;
	const int32 Cantidad = Bytes.Num() / (PorCopia * sizeof(float));
	const float* Datos = reinterpret_cast<const float*>(Bytes.GetData());
	TArray<TArray<FTransform>> PorTipo;
	PorTipo.SetNum(Tipos.Num());
	TArray<bool> EsPasto;
	for (const TSharedPtr<FJsonValue>& Tv : Tipos)
	{
		EsPasto.Add(Tv->AsObject()->GetStringField(TEXT("tipo")).StartsWith(TEXT("Mata_pasto")));
	}
	for (int32 I = 0; I < Cantidad; ++I)
	{
		const float* R = Datos + I * PorCopia;
		const int32 Tipo = FMath::RoundToInt(R[0]);
		if (PorTipo.IsValidIndex(Tipo))
		{
			const FMatrix M(FPlane(R[1], R[2], R[3], 0.f), FPlane(R[4], R[5], R[6], 0.f), FPlane(R[7], R[8], R[9], 0.f),
				FPlane(R[10], R[11], R[12], 1.f));
			FTransform T(M);
			// como las celdas (FDSMEscenario::EscalaPlanoZona): el .blend quedó a la mitad, árboles y piezas de
			// edificios incluidos. Las matas de pasto solo cambian de sitio (al doble quedaban como arbustos).
			const float K = Esc.EscalaPlanoZona;
			T.SetLocation(T.GetLocation() * K);
			if (!EsPasto[Tipo])
			{
				T.SetScale3D(T.GetScale3D() * K);
			}
			PorTipo[Tipo].Add(T);
		}
	}
	int32 Puestos = 0;
	for (int32 T = 0; T < Tipos.Num(); ++T)
	{
		const TSharedPtr<FJsonObject> Info = Tipos[T]->AsObject();
		const FString Malla = Info->GetStringField(TEXT("malla"));
		// Los mangos del .blend son bolas de hojas (las "motas de algodón" de Dixon, 02-12): con los árboles de verdad
		// (ADSMCiudadActor, sacados de la foto de la zona) se dejan fuera
		static const bool bReales = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Arboles/Reales/island_tree_01/island_tree_01_1k/StaticMeshes/island_tree_01_1k.island_tree_01_1k"), nullptr, LOAD_NoWarn | LOAD_Quiet) != nullptr;
		if (bReales && Malla.StartsWith(TEXT("BS_Mango")) && !FParse::Param(FCommandLine::Get(), TEXT("dssinarbolesreales")))
		{
			continue;
		}
		UStaticMesh* Asset = LoadObject<UStaticMesh>(nullptr,
			*FString::Printf(TEXT("%s/%s.%s"), *Esc.Objetos, *Malla, *Malla));
		if (Asset == nullptr || PorTipo[T].Num() == 0)
		{
			if (Asset == nullptr)
			{
				UE_LOG(LogTemp, Warning, TEXT("DRONESIM-PROPS falta la malla %s"), *Malla);
			}
			continue;
		}
		UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("Props_%s"), *Malla));
		C->SetStaticMesh(Asset);
		C->SetupAttachment(RootComponent);
		C->SetMobility(EComponentMobility::Movable);     // creado en el juego: como en el Igla
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->bAffectDistanceFieldLighting = false;
		C->SetCastShadow(Info->GetBoolField(TEXT("sombra")));
		// Desde el aire se ven de lejos: el doble del alcance que usaba el Igla (puesto en tierra)
		const int32 HastaCm = FMath::RoundToInt(Info->GetNumberField(TEXT("alcance_m")) * 200.0);
		C->SetCullDistances(FMath::RoundToInt(HastaCm * 0.9f), HastaCm);
		FString Ocultas;     // diagnostico: -aerosincapa=texto1,texto2 tambien oculta props por nombre de malla
		if (FParse::Value(FCommandLine::Get(), TEXT("dssincapa="), Ocultas, false))
		{
			TArray<FString> Partes;
			Ocultas.ParseIntoArray(Partes, TEXT(","));
			for (const FString& P : Partes)
			{
				if (Malla.Contains(P))
				{
					C->SetVisibility(false);
				}
			}
		}
		C->RegisterComponent();
		C->AddInstances(PorTipo[T], false, true);
		Componentes.Add(C);
		Puestos += PorTipo[T].Num();
	}
	UE_LOG(LogTemp, Log, TEXT("DRONESIM-PROPS %d objetos de %d tipos"), Puestos, Componentes.Num());
	// ---- aviones de la escuela dentro de los hangares (Pendiente/hangares_escuela.py -> escuela.json): el modelo de
	// fuera de cada uno (/Game/Modelos/<id>/SM_<id>) apoyado en el piso del hangar (el rayo baja atravesando el techo
	// hasta el piso de la capa "Aviacion" de las celdas), con su centro a alto_cg_m del suelo (aviones.json)
	{
		FString TextoE, TextoA;
		TSharedPtr<FJsonObject> JE, JA;
		const TArray<TSharedPtr<FJsonValue>>* Lista = nullptr;
		if (FFileHelper::LoadFileToString(TextoE, *(Carpeta / TEXT("escuela.json")))
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(TextoE), JE) && JE.IsValid()
			&& JE->TryGetArrayField(TEXT("aviones"), Lista)
			&& FFileHelper::LoadFileToString(TextoA, *(FPaths::ProjectContentDir() / TEXT("Data/aviones.json")))
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(TextoA), JA) && JA.IsValid())
		{
			const TSharedPtr<FJsonObject> Aviones = JA->GetObjectField(TEXT("aviones"));
			TMap<FString, UHierarchicalInstancedStaticMeshComponent*> PorModelo;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(AeroHangar), /*bTraceComplex=*/true, this);
			float LuzHangarCd = 7000.f;      // (-aeroluzhangar=<cd> para afinar)
			FParse::Value(FCommandLine::Get(), TEXT("dsluzhangar="), LuzHangarCd);
			int32 N = 0;
			for (const TSharedPtr<FJsonValue>& V : *Lista)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				const FString Id = O->GetStringField(TEXT("modelo"));
				UHierarchicalInstancedStaticMeshComponent** Hc = PorModelo.Find(Id);
				if (Hc == nullptr)
				{
					UStaticMesh* Sm = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Modelos/%s/SM_%s.SM_%s"), *Id, *Id, *Id));
					UHierarchicalInstancedStaticMeshComponent* C = nullptr;
					if (Sm != nullptr)
					{
						C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("Escuela_%s"), *Id));
						C->SetStaticMesh(Sm);
						C->SetupAttachment(RootComponent);
						C->SetMobility(EComponentMobility::Movable);
						C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
						C->SetCanEverAffectNavigation(false);
						C->SetCullDistances(270000, 300000);
						C->RegisterComponent();
						Componentes.Add(C);
					}
					Hc = &PorModelo.Add(Id, C);
				}
				if (*Hc == nullptr)
				{
					continue;
				}
				const FVector Xy(O->GetNumberField(TEXT("x")) * 100.0, O->GetNumberField(TEXT("y")) * 100.0, 0.0);
				// bajar de golpe en golpe (techo, piso...) hasta el piso del hangar o lo ultimo que haya
				FVector Desde = Xy + FVector(0, 0, 200000);
				float Z = 0.f;
				bool bHay = false;
				for (int32 Paso = 0; Paso < 4; ++Paso)
				{
					FHitResult H;
					// (hasta 50 m bajo el origen: mas abajo esta el plano del mar, a -844 m en SVFM)
					if (!GetWorld()->LineTraceSingleByChannel(H, Desde, Xy - FVector(0, 0, 5000), ECC_Visibility, Q))
					{
						break;
					}
					Z = H.ImpactPoint.Z;
					bHay = true;
					const UStaticMeshComponent* Smc = Cast<UStaticMeshComponent>(H.GetComponent());
					if (Smc && Smc->GetStaticMesh() && Smc->GetStaticMesh()->GetName().StartsWith(TEXT("Aviacion")))
					{
						break;
					}
					Desde = H.ImpactPoint - FVector(0, 0, 20);
				}
				if (!bHay)
				{
					continue;
				}
				const TSharedPtr<FJsonObject>* Av = nullptr;
				const float Cg = Aviones->TryGetObjectField(Id, Av) ? (float)(*Av)->GetNumberField(TEXT("alto_cg_m")) : 1.1f;
				FTransform T;
				T.SetLocation(FVector(Xy.X, Xy.Y, Z + Cg * 100.f));
				T.SetRotation(FRotator(0.f, (float)O->GetNumberField(TEXT("rumbo")), 0.f).Quaternion());
				(*Hc)->AddInstance(T, /*bWorldSpace=*/true);
				// luz del hangar encima del avion (sin ella el interior quedaba negro y el avion era una silueta)
				UPointLightComponent* Luz = NewObject<UPointLightComponent>(this);
				Luz->SetupAttachment(RootComponent);
				Luz->SetMobility(EComponentMobility::Movable);
				// 4 m hacia el fondo del hangar (la nariz mira a la puerta) para que no alumbre la grama de afuera
				const FVector Atras = -FRotator(0.f, (float)O->GetNumberField(TEXT("rumbo")), 0.f).Vector() * 400.f;
				Luz->SetWorldLocation(FVector(Xy.X, Xy.Y, Z + 650.f) + Atras);
				Luz->SetIntensityUnits(ELightUnits::Candelas);
				Luz->SetIntensity(LuzHangarCd);
				Luz->SetAttenuationRadius(1000.f);
				Luz->SetSourceRadius(150.f);
				Luz->SetCastShadows(false);
				Luz->SetLightColor(FLinearColor(1.f, 0.96f, 0.9f));
				Luz->RegisterComponent();
				++N;
			}
			UE_LOG(LogTemp, Log, TEXT("DRONESIM-PROPS %d aviones de la escuela en los hangares"), N);
		}
	}
	PonerLosas(Esc);
	// ---- el hangar del Grupo 19 y sus vecinos, del render de la feria (Herramientas/exportar_feria_g19.py e
	// importar_feria_g19.py): Dixon (02-12), "de esa zona hay un render en la pc donde se ve mejor". Su origen en el
	// mundo está en feria_g19.json (origen_mundo: este, norte); los de las celdas que reemplaza se quitan con
	// Herramientas/recortar_celdas_g19.py.
	{
		FString TextoF;
		TSharedPtr<FJsonObject> JF;
		const TArray<TSharedPtr<FJsonValue>>* Origen = nullptr;
		UStaticMesh* Feria = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Venezuela/FeriaG19/feria_g19/StaticMeshes/feria_g19.feria_g19"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Feria != nullptr && !FParse::Param(FCommandLine::Get(), TEXT("dssinferia"))
			&& FFileHelper::LoadFileToString(TextoF, *(Carpeta / TEXT("feria_g19.json")))
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(TextoF), JF) && JF.IsValid()
			&& JF->TryGetArrayField(TEXT("origen_mundo"), Origen) && Origen->Num() >= 2)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, TEXT("FeriaG19"));
			C->SetStaticMesh(Feria);
			C->SetupAttachment(RootComponent);
			C->SetMobility(EComponentMobility::Movable);
			C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			C->SetCollisionResponseToAllChannels(ECR_Block);
			// (pero no para los rayos que buscan el suelo, ADSMZonaActor y el pasto: con ellos el parche de la foto
			// se subía a los techos y envolvía el hangar en "carpas" con la foto del suelo estirada)
			C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
			C->bAffectDistanceFieldLighting = false;
			// (la malla: X este, Y sur, metros x 100, con el suelo de la feria en 0; el suelo de la base está ahí a ~0)
			C->SetWorldLocation(FVector((*Origen)[0]->AsNumber() * 100.0, -(*Origen)[1]->AsNumber() * 100.0, 5.0));
			C->RegisterComponent();
			FeriaG19 = C;
			UE_LOG(LogTemp, Log, TEXT("DRONESIM-PROPS hangar del G19 y vecinos de la feria en (%.1f, %.1f) m"), (*Origen)[0]->AsNumber(), (*Origen)[1]->AsNumber());
		}
	}
}

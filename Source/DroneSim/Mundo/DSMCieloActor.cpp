#include "Mundo/DSMCieloActor.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "Components/HeterogeneousVolumeComponent.h"
#include "SparseVolumeTexture/SparseVolumeTexture.h"
#include "Mundo/DSMEscenario.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Mundo/DSMCiudadActor.h"
#include "Engine/SkyLight.h"
#include "Engine/Texture.h"
#include "EngineUtils.h"
#include "UObject/UObjectIterator.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/Parse.h"

namespace
{
	// Calima: altura característica de la capa y su luz a pleno día (en las unidades de la escena, entre el brillo
	// del terreno soleado y el del cielo junto al horizonte).
	constexpr float AlturaCalimaM = 1500.f;
	const FLinearColor ColorCalima(1.8f, 2.2f, 2.7f);

	// Nubes del plugin Volumetrics de Epic: el material, el parámetro por donde recibe el reparto de nubes y la
	// textura con el reparto (la genera e importa Herramientas/generar_nubes_cumulos.py).
	const TCHAR* const RutaNubesPlugin = TEXT("/Volumetrics/Content/Sky/Materials/M_VolumetricCloud_03_MultipleProfiles.M_VolumetricCloud_03_MultipleProfiles");
	const TCHAR* const RutaNubesSimples = TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst");
	const TCHAR* const RutaRepartoNubes = TEXT("/Game/Cielo/T_NubesCumulos.T_NubesCumulos");
	const FName ParametroReparto(TEXT("CloudLayout"));
}

ADSMCieloActor::ADSMCieloActor()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Raiz"));
	// Los cirros (la parte de "imágenes" del cielo que pidió Dixon): una esfera de 40 km de radio centrada en la cámara
	Cirros = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cirros"));
	Cirros->SetupAttachment(RootComponent);
	Cirros->SetUsingAbsoluteLocation(true);
	Cirros->SetUsingAbsoluteScale(true);
	Cirros->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Cirros->SetCastShadow(false);
	Cirros->SetMobility(EComponentMobility::Movable);
	Cirros->bNeverDistanceCull = true;
	Cirros->SetTranslucentSortPriority(-100);     // (detrás de todo lo translúcido)
}

void ADSMCieloActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Cirros->GetStaticMesh() == nullptr)
	{
		Cirros->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Cielo/M_Cirros.M_Cirros"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			MaterialCirros = UMaterialInstanceDynamic::Create(Base, this);
			Cirros->SetMaterial(0, MaterialCirros);
		}
		Cirros->SetWorldScale3D(FVector(80000.0));     // (la esfera del motor mide 50 cm de radio: 40 km)
	}
	if (APlayerCameraManager* Camara = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		Cirros->SetWorldLocation(Camara->GetCameraLocation());
	}
	static float Escala = 0.55f;     // (con 1 el cirro grande de la foto tapaba medio cielo, gris)
	static const bool bLeida = FParse::Value(FCommandLine::Get(), TEXT("dscirros="), Escala);
	if (MaterialCirros != nullptr)
	{
		// de día, blancos y brillantes como el cielo; al amanecer y al atardecer, apagados; de noche, nada
		MaterialCirros->SetScalarParameterValue(TEXT("Opacidad"), CantidadCirros * Escala * FMath::Clamp(Luz * 1.4f, 0.f, 1.f));
		MaterialCirros->SetScalarParameterValue(TEXT("Brillo"), FMath::Lerp(0.4f, 3.6f, Luz * Luz));
	}
	Cirros->SetVisibility(MaterialCirros != nullptr && CantidadCirros * Escala > 0.01f && Luz > 0.02f);

	// Las nubes de cerca: N copias de la nube de Disney alrededor de la cámara, de 0,9 a 2,2 km de ancho, giradas,
	// con la base en la de la capa. Con el cielo despejado o cubierto no se ponen (el manto ya es la capa entera).
	// (-dsnubescerca=<cuántas>; 0 las quita)
	static int32 Cuantas = 34;
	static const bool bLeidaCuantas = FParse::Value(FCommandLine::Get(), TEXT("dsnubescerca="), Cuantas);
	const int32 Quiero = CoberturaNubes > 0.03 && CoberturaNubes < 0.85 ? FMath::RoundToInt32(Cuantas * FMath::Clamp(CoberturaNubes / 0.4, 0.5, 1.8)) : 0;
	APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (Cam != nullptr && (Quiero != NubesCerca.Num() || FVector::Dist2D(Cam->GetCameraLocation(), CentroNubesCerca) > 900000.0))
	{
		USparseVolumeTexture* Textura = LoadObject<USparseVolumeTexture>(nullptr, TEXT("/Game/Cielo/NubeDisney/SVT_NubeDisney.SVT_NubeDisney"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, FParse::Param(FCommandLine::Get(), TEXT("dsnubematprueba")) ? TEXT("/Game/Cielo/NubeDisney/M_NubePrueba.M_NubePrueba") : TEXT("/Game/Cielo/NubeDisney/M_NubeDisney.M_NubeDisney"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Textura != nullptr && Material != nullptr)
		{
			while (NubesCerca.Num() > Quiero)
			{
				NubesCerca.Pop()->DestroyComponent();
			}
			while (NubesCerca.Num() < Quiero)
			{
				UHeterogeneousVolumeComponent* N = NewObject<UHeterogeneousVolumeComponent>(this);
				N->SetupAttachment(RootComponent);
				N->SetUsingAbsoluteLocation(true);
				N->SetUsingAbsoluteRotation(true);
				N->SetUsingAbsoluteScale(true);
				N->SetMaterial(0, Material);
				N->bPivotAtCentroid = true;     // (el centro de la caja en el origen: se coloca y se gira desde el centro)
				N->bIssueBlockingRequests = true;     // (que la textura esté entera desde el primer cuadro)
				N->SetVolumeResolution(Textura->GetVolumeResolution());
				N->RegisterComponent();
				NubesCerca.Add(N);
			}
			CentroNubesCerca = Cam->GetCameraLocation();
			const double Z0 = FDSMEscenario::DelMundo(GetWorld()).Z0m;
			const FIntVector Res = Textura->GetVolumeResolution();
			const double LadoMayor = FMath::Max3((double)Res.X, (double)Res.Z, 1.0);
			FRandomStream Azar(1234);
			for (int32 I = 0; I < NubesCerca.Num(); ++I)
			{
				// (la primera, casi en la vertical de la cámara: la que se atraviesa)
				const double Distancia = I == 0 ? 600.0 : 1500.0 + 13500.0 * FMath::Sqrt(Azar.FRand());     // (hasta 15 km, repartidas por área)
				const double Rumbo = Azar.FRandRange(0.0, 2.0 * PI);
				const double Ancho = Azar.FRandRange(900.0, 2200.0) * 100.0;
				const double EscalaNube = Ancho / LadoMayor;
				// la caja local del volumen va de -Res/2 a +Res/2: el centro sube medio alto sobre la base
				// (el .vdb tiene la Y hacia arriba: se gira 90 grados para que la Y del volumen sea la vertical)
				const double MedioAlto = Res.Y * EscalaNube * 0.5;
				const FVector Donde(CentroNubesCerca.X + FMath::Cos(Rumbo) * Distancia * 100.0, CentroNubesCerca.Y + FMath::Sin(Rumbo) * Distancia * 100.0,
					(BaseNubesM - Z0) * 100.0 + MedioAlto);
				NubesCerca[I]->SetWorldLocationAndRotation(Donde, FRotator(0.0, Azar.FRandRange(0.0, 360.0), -90.0));
				// (cada copia estirada y achatada a su manera, para que no se note que es la misma nube)
				NubesCerca[I]->SetWorldScale3D(FVector(EscalaNube * Azar.FRandRange(0.8, 1.3), EscalaNube * Azar.FRandRange(0.65, 1.0), EscalaNube * Azar.FRandRange(0.8, 1.3)));
			}
			UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIELO %d nubes de cerca (Disney) alrededor de la camara, base %.0f m, resolucion %d x %d x %d"),
				NubesCerca.Num(), BaseNubesM, Res.X, Res.Y, Res.Z);
		}
	}
	// la nube de paso: la primera de las de cerca, centrada donde la pide el saltador (la escala sin estirar, para que
	// el ancho sea el pedido; su alto sale de la forma de la nube, unos 0,55 del ancho)
	if (bNubeDePaso && NubesCerca.Num() > 0)
	{
		const USparseVolumeTexture* Textura = LoadObject<USparseVolumeTexture>(nullptr, TEXT("/Game/Cielo/NubeDisney/SVT_NubeDisney.SVT_NubeDisney"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Textura != nullptr)
		{
			const FIntVector Res = Textura->GetVolumeResolution();
			const double EscalaNube = AnchoNubeDePasoM * 100.0 / FMath::Max3((double)Res.X, (double)Res.Z, 1.0);
			NubesCerca[0]->SetWorldLocationAndRotation(CentroNubeDePaso, FRotator(0.0, 35.0, -90.0));
			NubesCerca[0]->SetWorldScale3D(FVector(EscalaNube));
		}
	}
	// (-dsnubeprueba: la primera, siempre 1,5 km delante de la cámara y a su altura, para ver si se dibuja)
	if (Cam != nullptr && NubesCerca.Num() > 0 && FParse::Param(FCommandLine::Get(), TEXT("dsnubeprueba")))
	{
		NubesCerca[0]->SetWorldLocation(Cam->GetCameraLocation() + Cam->GetCameraRotation().Vector() * 150000.0);
	}
}

void ADSMCieloActor::PonerNubeDePaso(bool bPoner, const FVector& Centro, double AnchoM)
{
	if (bNubeDePaso && !bPoner)
	{
		CentroNubesCerca = FVector(1.0e12);     // (se vuelven a repartir todas, también la primera)
	}
	bNubeDePaso = bPoner;
	CentroNubeDePaso = Centro;
	AnchoNubeDePasoM = AnchoM;
}

void ADSMCieloActor::BeginPlay()
{
	Super::BeginPlay();
	// Los volúmenes heterogéneos (las nubes de Disney) por defecto solo se dibujan hasta 300 m de la cámara: así no
	// salía ninguna. Hasta 25 km, y su sombra sobre sí mismos hasta 3 km.
	const auto Poner = [](const TCHAR* Nombre, float Valor)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Nombre))
		{
			V->Set(Valor, ECVF_SetByCode);
		}
	};
	Poner(TEXT("r.HeterogeneousVolumes.MaxTraceDistance"), 2500000.f);
	Poner(TEXT("r.HeterogeneousVolumes.MaxShadowTraceDistance"), 300000.f);
	// (la luz que rebota del cielo y del suelo; sin ella, la cara en sombra de las nubes salía negra)
	float Indirecta = 0.f;     // (con la indirecta de Unreal las nubes salían blanco quemado, sin relieve; la luz del cielo la pone el material)
	FParse::Value(FCommandLine::Get(), TEXT("dsnubesindirecta="), Indirecta);
	Poner(TEXT("r.HeterogeneousVolumes.IndirectLighting"), Indirecta);
	Poner(TEXT("r.HeterogeneousVolumes.IndirectLighting.Mode"), 2.f);
	FParse::Value(FCommandLine::Get(), TEXT("dshora="), HoraPrueba);
	if (HoraPrueba >= 0.0)
	{
		FDSMTiempo T;
		T.Hora = HoraPrueba;
		Aplicar(T);
	}
}

double ADSMCieloActor::HoraDeAltura(double AlturaDeg, bool bManana)
{
	// (las mismas cuentas del sol de Aplicar, despejando el ángulo horario)
	const double Lat = FMath::DegreesToRadians(10.25);
	const double Dec = FMath::DegreesToRadians(-23.44 * FMath::Cos(2.0 * PI / 365.0 * (FDateTime::Now().GetDayOfYear() + 10)));
	const double CosH = (FMath::Sin(FMath::DegreesToRadians(AlturaDeg)) - FMath::Sin(Lat) * FMath::Sin(Dec)) / (FMath::Cos(Lat) * FMath::Cos(Dec));
	const double H = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(CosH, -1.0, 1.0))) / 15.0;
	return bManana ? 12.5 - H : 12.5 + H;
}

void ADSMCieloActor::Aplicar(const FDSMTiempo& T)
{
	const double Hora = HoraPrueba >= 0.0 ? HoraPrueba : T.Hora;
	if (Hora < 0.0)
	{
		return;     // el simulador todavia no mando el tiempo (version anterior del datagrama)
	}
	UWorld* W = GetWorld();

	// ---- sol: posicion real en Maracay (10,25 N, 67,65 O; hora local UTC-4, mediodia solar ~12:30) para la fecha
	if (FMath::Abs(Hora - UltimaHora) > 0.005)
	{
		UltimaHora = Hora;
		const double Lat = FMath::DegreesToRadians(10.25);
		const int32 Dia = FDateTime::Now().GetDayOfYear();
		const double Dec = FMath::DegreesToRadians(-23.44 * FMath::Cos(2.0 * PI / 365.0 * (Dia + 10)));
		const double H = FMath::DegreesToRadians((Hora - 12.5) * 15.0);
		const double SinE = FMath::Sin(Lat) * FMath::Sin(Dec) + FMath::Cos(Lat) * FMath::Cos(Dec) * FMath::Cos(H);
		const double E = FMath::Asin(FMath::Clamp(SinE, -1.0, 1.0));
		const double Az = FMath::Atan2(FMath::Sin(H), FMath::Cos(H) * FMath::Sin(Lat) - FMath::Tan(Dec) * FMath::Cos(Lat)) + PI;
		// hacia el sol en (este, norte, arriba) -> mundo (X este, -Y norte, Z arriba)
		const FVector HaciaSol(FMath::Sin(Az) * FMath::Cos(E), -FMath::Cos(Az) * FMath::Cos(E), FMath::Sin(E));
		// Luz: 1 de dia, 0 de noche (sol mas de 6 grados bajo el horizonte), con el crepusculo entre medio
		Luz = FMath::Clamp((float)(FMath::RadiansToDegrees(E) + 6.0) / 21.f, 0.f, 1.f);
		const bool bNoche = Luz <= 0.f;
		for (TActorIterator<ADirectionalLight> It(W); It; ++It)
		{
			UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent());
			if (L == nullptr)
			{
				continue;
			}
			if (!bNoche)
			{
				It->SetActorRotation((-HaciaSol).Rotation());
				L->SetAtmosphereSunLight(true);
				L->SetLightingChannels(true, true, false);     // canal 1: piezas de cabina que no deben recibir las luces de relleno (brujula)
				// por si se apagan las sombras virtuales (DefaultEngine.ini): cascadas de la cabina a 4 km (con VSM no se usan)
				if (UDirectionalLightComponent* Dl = Cast<UDirectionalLightComponent>(L))
				{
					float SombraM = 4000.f;     // (prueba de rendimiento: -dssombradist=<m>)
					FParse::Value(FCommandLine::Get(), TEXT("dssombradist="), SombraM);
					Dl->SetDynamicShadowDistanceMovableLight(SombraM * 100.f);
					Dl->SetDynamicShadowCascades(4);
					Dl->SetCascadeDistributionExponent(3.f);
				}
				L->SetLightColor(FLinearColor::White);
				// al amanecer y al atardecer sube de a poco
				// (con el sol bajo la atmósfera ya lo enrojece y lo atenúa: si además se le baja mucho la fuerza,
				// el amanecer y el atardecer salían casi de noche. Se sostiene en un 45 % mientras esté sobre el horizonte.)
				const float Fuerza = FMath::Clamp((float)FMath::Sin(E) * 4.f + 0.15f, 0.02f, 1.f);
				L->SetIntensity(10.f * (E > 0.0 ? FMath::Max(Fuerza, 0.45f) : Fuerza));
			}
			else
			{
				// de noche la misma luz hace de luna: alta al sureste, azulada y muy tenue, y sin iluminar la
				// atmosfera (si no, el cielo se veria de dia)
				It->SetActorRotation(FRotator(-50.f, -45.f + 180.f, 0.f));
				L->SetAtmosphereSunLight(false);
				L->SetLightColor(FLinearColor(0.55f, 0.65f, 1.f));
				L->SetIntensity(0.12f);
			}
		}
		// exposicion automatica: de dia acotada a valores de dia; de noche el ojo se adapta
		for (TActorIterator<APostProcessVolume> It(W); It; ++It)
		{
			// (al cuadrado: con el sol bajo el ojo ya se abre bastante; lineal, el atardecer quedaba subexpuesto)
			It->Settings.AutoExposureMinBrightness = FMath::Lerp(0.7f, 8.f, Luz * Luz);
			It->Settings.AutoExposureMaxBrightness = FMath::Lerp(3.f, 14.f, Luz * Luz);
			// El color del día: como en la foto de referencia de Dixon (27-11, un salto en tándem con cámara de casco):
			// azul intenso y limpio, y el suelo con color, no apagado. Un poco más de saturación y de exposición.
			// (-dssaturacion= y -dsexposicion= para afinar)
			static float Saturacion = 1.3f, Exposicion = 1.6f;
			static const bool bLeidas = FParse::Value(FCommandLine::Get(), TEXT("dssaturacion="), Saturacion)
				| FParse::Value(FCommandLine::Get(), TEXT("dsexposicion="), Exposicion);
			It->Settings.bOverride_ColorSaturation = true;
			It->Settings.ColorSaturation = FVector4(1.0, 1.0, 1.0, FMath::Lerp(1.0f, Saturacion, Luz));
			It->Settings.bOverride_AutoExposureBias = true;
			It->Settings.AutoExposureBias = Exposicion * Luz;
		}
		NocheCiudad = 1.f - FMath::Clamp(Luz * 2.f, 0.f, 1.f);
		for (TActorIterator<ASkyLight> It(W); It; ++It)
		{
			float Cielo = 1.f;      // (para afinar: -aerocielo=<multiplicador de la luz del cielo de dia>)
			FParse::Value(FCommandLine::Get(), TEXT("dscielo="), Cielo);
			It->GetLightComponent()->SetIntensity(E > FMath::DegreesToRadians(-6.0) ? Cielo : 0.25f);
			// la mitad de abajo del cielo es el suelo iluminado (tierra, concreto, techos), no negro: sin esto las caras
			// a contraluz de los edificios salian negras (Dixon, aproximacion a SVFM mirando hacia el sol). Color de
			// suelo seco en las unidades del cielo capturado (afinado mirando al sol en SVFM); -aerosuelo=<multiplicador>.
			float Suelo = 1.f;
			FParse::Value(FCommandLine::Get(), TEXT("dssuelo="), Suelo);
			It->GetLightComponent()->bLowerHemisphereIsBlack = true;
			It->GetLightComponent()->SetLowerHemisphereColor(FLinearColor(2.4f, 2.1f, 1.65f) * Suelo * Luz);
		}
		// (DSMcaidismo) La calima dispersa la luz del día: es clara. Sin color propio la niebla solo toma el azul
		// medio del cielo y oscurece lo lejano en vez de aclararlo. (-dscalima=<multiplicador> para afinar)
		float Calima = 1.f;
		FParse::Value(FCommandLine::Get(), TEXT("dscalima="), Calima);
		for (TActorIterator<AExponentialHeightFog> It(W); It; ++It)
		{
			It->GetComponent()->SetFogInscatteringColor(ColorCalima * (Calima * Luz));
		}
		UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIELO hora %.2f: sol a %.1f grados de altura, rumbo %.0f"), Hora,
			FMath::RadiansToDegrees(E), FMath::RadiansToDegrees(Az));
	}

	// ---- la ciudad enciende sus luces al oscurecer (aparte: la ciudad puede aparecer despues que el cielo)
	if (NocheCiudad != NocheAplicada)
	{
		for (TActorIterator<ADSMCiudadActor> It(W); It; ++It)
		{
			It->Noche(NocheCiudad);
			NocheAplicada = NocheCiudad;
		}
	}

	// ---- nubes: cobertura y capa (base y tope en pies sobre el mar; el suelo del mundo esta a 432,9 m)
	if (FMath::Abs(T.Nubes - UltimasNubes) > 0.01 || FMath::Abs(T.BaseFt - UltimaBase) > 50.0)
	{
		UltimasNubes = T.Nubes;
		BaseNubesM = T.BaseFt * 0.3048;
		CoberturaNubes = T.Nubes;
		CentroNubesCerca = FVector(1.0e12);     // (se vuelven a repartir con la capa nueva)
		// (cirros finos casi siempre; menos con el cielo despejado del todo y bajo un manto que los tapa)
		CantidadCirros = T.Nubes < 0.03 ? 0.35f : T.Nubes >= 0.85 ? 0.3f : 0.75f;
		UltimaBase = T.BaseFt;
		// La sombra de las nubes en el suelo: de fábrica cubre 150 km con un mapa pequeño, y con nubes sueltas salía
		// en bloques negros de bordes rectos. Se limita a 24 km alrededor del que mira, con el mapa al doble, y se
		// rebaja: una nube suelta atenúa el sol, no lo apaga. (-dssombranubes=<0..1> para afinar)
		float SombraNubes = 0.45f;
		FParse::Value(FCommandLine::Get(), TEXT("dssombranubes="), SombraNubes);
		for (TActorIterator<ADirectionalLight> It(W); It; ++It)
		{
			if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
			{
				L->bCastCloudShadows = SombraNubes > 0.f;
				L->CloudShadowStrength = SombraNubes;
				L->CloudShadowOnSurfaceStrength = SombraNubes;
				L->CloudShadowExtent = 24.f;
				// Las muestras por rayo de ese mapa iban al doble y eran, ellas solas, casi la mitad del tiempo de cada
				// cuadro (de unos 115 fps a unos 65, con estas nubes y con las simples). La capa es delgada: con la mitad
				// de las de fábrica la sombra en el suelo sale igual.
				// (para afinar: -dssombranubesres=<escala del mapa> y -dssombranubesmuestras=<escala de muestras>)
				float ResSombra = 2.f, MuestrasSombraSuelo = 0.5f;
				FParse::Value(FCommandLine::Get(), TEXT("dssombranubesres="), ResSombra);
				FParse::Value(FCommandLine::Get(), TEXT("dssombranubesmuestras="), MuestrasSombraSuelo);
				L->CloudShadowMapResolutionScale = ResSombra;
				L->CloudShadowRaySampleCountScale = MuestrasSombraSuelo;
				L->MarkRenderStateDirty();
			}
		}
		for (TActorIterator<AVolumetricCloud> It(W); It; ++It)
		{
			UVolumetricCloudComponent* N = It->FindComponentByClass<UVolumetricCloudComponent>();
			if (N == nullptr)
			{
				continue;
			}
			// Con nubes sueltas (dispersas o muchas) la capa volumétrica de Epic se apaga y quedan solo las de Disney,
			// que se ven reales; despejado no tiene nubes y el mar de nubes sigue siendo la capa (Dixon, 01-12).
			// (-dsnubesviejas=1 la deja encendida)
			{
				int32 Viejas = 1;     // (sin ellas el cielo quedaba vacío y se notaba que las de Disney son la misma nube repetida)
				FParse::Value(FCommandLine::Get(), TEXT("dsnubesviejas="), Viejas);
				const bool bSoloDisney = Viejas == 0 && T.Nubes > 0.03 && T.Nubes < 0.85;
				It->SetActorHiddenInGame(bSoloDisney);
				N->SetVisibility(!bSoloDisney);
			}
			if (MaterialNubes == nullptr)
			{
				// Cúmulos con volumen: el material de nubes del plugin Volumetrics de Epic (viene con el motor). Sus
				// materiales sacan el reparto de las nubes de un "render target" que solo se pinta con la herramienta de
				// Epic dentro del editor: en el juego está en negro y no salía ni una nube. Este lo recibe por un
				// parámetro, y ahí va /Game/Cielo/T_NubesCumulos. Si falta el plugin o la textura, las nubes simples del
				// motor. (-dsnubesmaterial=<ruta> para probar otro material; =simples para las simples)
				FString RutaNubes = RutaNubesPlugin;
				FParse::Value(FCommandLine::Get(), TEXT("dsnubesmaterial="), RutaNubes);
				UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, *RutaNubes, nullptr, LOAD_NoWarn | LOAD_Quiet);
				UTexture* Reparto = nullptr;
				UTexture* DeFabrica = nullptr;
				if (Base != nullptr && Base->GetTextureParameterValue(FHashedMaterialParameterInfo(ParametroReparto), DeFabrica))
				{
					Reparto = LoadObject<UTexture>(nullptr, RutaRepartoNubes, nullptr, LOAD_NoWarn | LOAD_Quiet);
					if (Reparto == nullptr)
					{
						Base = nullptr;     // sin reparto no se vería nada
					}
				}
				UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIELO nubes: %s"), Base != nullptr ? *RutaNubes : TEXT("las simples del motor"));
				if (Base == nullptr)
				{
					Base = LoadObject<UMaterialInterface>(nullptr, RutaNubesSimples);
				}
				if (Base != nullptr)
				{
					MaterialNubes = UMaterialInstanceDynamic::Create(Base, this);
					if (Reparto != nullptr)
					{
						MaterialNubes->SetTextureParameterValue(ParametroReparto, Reparto);
					}
					N->SetMaterial(MaterialNubes);
				}
			}
			const float Cob = FMath::Clamp((float)T.Nubes, 0.f, 1.f);
			// blancas hasta que el cielo se cierra
			const FLinearColor ColorNubes = FMath::Lerp(FLinearColor::White, FLinearColor(0.55f, 0.57f, 0.6f), FMath::Clamp(Cob * 2.2f - 1.3f, 0.f, 1.f));
			UTexture* RepartoPuesto = nullptr;
			if (MaterialNubes != nullptr && MaterialNubes->GetTextureParameterValue(FHashedMaterialParameterInfo(ParametroReparto), RepartoPuesto))
			{
				// ---- material del plugin Volumetrics. El rojo del reparto vale 0 fuera de la nube y sube hasta 1 en el
				// centro de las mayores; el material le resta "Mask Bias" y con lo que queda busca en una tabla de
				// perfiles la forma de la nube en vertical (base plana, cima más alta cuanto más adentro). Así que la
				// cobertura se gobierna con "Mask Bias": alto = solo quedan los centros de las nubes grandes; cero o
				// negativo = las nubes se juntan y aparece el manto del canal verde, que cierra el cielo.
				const float Claves[5] = { 0.9f, 0.5f, 0.3f, 0.f, -0.6f };     // "Mask Bias" con cobertura 0, 0,25, 0,5, 0,75 y 1
				const float Tramo = Cob * 4.f;
				const int32 I = FMath::Clamp(FMath::FloorToInt32(Tramo), 0, 3);
				MaterialNubes->SetScalarParameterValue(TEXT("Mask Bias"), FMath::Lerp(Claves[I], Claves[I + 1], Tramo - I));
				// lo que mide en el mundo el reparto, que se repite (km). Con 48 km los cúmulos miden de 1 a 3 km.
				// (-dsnubesescala=<km> para afinar: menor = nubes más pequeñas y juntas)
				float EscalaNubes = 48.f;
				FParse::Value(FCommandLine::Get(), TEXT("dsnubesescala="), EscalaNubes);
				MaterialNubes->SetScalarParameterValue(TEXT("SkyTextureScaleKm"), EscalaNubes);
				// el ruido en 3D que les da el relieve de coliflor: lo que miden sus dos escalas (km) y cuánto muerden.
				// De fábrica son 8 y 12 km, para una capa de 10 km de espesor: con la nuestra, de menos de 1 km, salían
				// malvaviscos lisos. El relieve fino lo da la segunda, a 1 km. (Cada escala fina cuesta: muestrear la
				// textura de ruido a saltos grandes es lento, y se nota sobre todo en el mapa de sombras de las nubes.)
				MaterialNubes->SetScalarParameterValue(TEXT("scale"), 8.f);
				MaterialNubes->SetScalarParameterValue(TEXT("scale2"), 1.f);
				MaterialNubes->SetScalarParameterValue(TEXT("Detail"), 0.2f);
				MaterialNubes->SetScalarParameterValue(TEXT("Detail2"), 0.14f);
				MaterialNubes->SetScalarParameterValue(TEXT("Volume Mip"), 1.f);
				// el borde de la nube en la tabla de perfiles (0,5 de fábrica): algo menos = nubes más gordas
				MaterialNubes->SetScalarParameterValue(TEXT("Distance Field Center"), 0.47f);
				// densidad: alta, para que el borde sea nítido (con 12 eran jirones grises). Sin cobertura, ni una nube.
				MaterialNubes->SetScalarParameterValue(TEXT("Cloud Density"), Cob < 0.03f ? 0.f : 350.f);
				// Cómo reparte la luz la nube. De fábrica los dos lóbulos van hacia delante (0,5 y 0,8): la nube solo
				// brilla mirando hacia el sol y, vista desde arriba con el sol a la espalda (la caída libre), salía gris
				// oscuro. Con un lóbulo hacia atrás y más luz rebotada por dentro salen blancas desde cualquier lado.
				MaterialNubes->SetScalarParameterValue(TEXT("Phase A"), 0.6f);
				MaterialNubes->SetScalarParameterValue(TEXT("Phase B"), -0.35f);
				MaterialNubes->SetScalarParameterValue(TEXT("Phasey Phasey"), 0.45f);     // (así se llama: la mezcla de los dos lóbulos)
				MaterialNubes->SetScalarParameterValue(TEXT("MS C"), 0.8f);
				MaterialNubes->SetScalarParameterValue(TEXT("MS Occ"), 0.15f);
				MaterialNubes->SetVectorParameterValue(TEXT("Albedo"), ColorNubes * FMath::Lerp(1.f, 0.6f, FMath::Clamp((float)T.Lluvia, 0.f, 1.f)));
				// ---- el mar de nubes. Con la cobertura alta el reparto de los cúmulos queda casi uniforme y solo se veía
				// el ruido fino del material, repetido cada kilómetro (una cuadrícula). Desde 0,85 se cambia a un reparto
				// propio de estratocúmulos (Herramientas/generar_nubes_manto.py: borbotones apretados de tamaños muy
				// distintos, bancos y calles), con el ruido del material más flojo y a escalas que no casan entre sí.
				{
					const bool bManto = Cob >= 0.85f;
					static const TCHAR* RutaManto = TEXT("/Game/Cielo/T_NubesManto.T_NubesManto");
					UTexture* Quiere = LoadObject<UTexture>(nullptr, bManto ? RutaManto : RutaRepartoNubes, nullptr, LOAD_NoWarn | LOAD_Quiet);
					if (Quiere != nullptr)
					{
						MaterialNubes->SetTextureParameterValue(ParametroReparto, Quiere);
					}
					if (bManto && Quiere != nullptr)
					{
						MaterialNubes->SetScalarParameterValue(TEXT("SkyTextureScaleKm"), 64.f);
						MaterialNubes->SetScalarParameterValue(TEXT("Mask Bias"), FMath::Lerp(0.16f, 0.04f, (Cob - 0.85f) / 0.15f));
						MaterialNubes->SetScalarParameterValue(TEXT("scale"), 5.3f);
						MaterialNubes->SetScalarParameterValue(TEXT("scale2"), 1.7f);
						MaterialNubes->SetScalarParameterValue(TEXT("Detail"), 0.12f);
						MaterialNubes->SetScalarParameterValue(TEXT("Detail2"), 0.07f);
						// (blanco: lo que oscurece un mar de nubes son sus propias sombras, no la tela gris)
						MaterialNubes->SetVectorParameterValue(TEXT("Albedo"), FLinearColor::White * FMath::Lerp(1.f, 0.6f, FMath::Clamp((float)T.Lluvia, 0.f, 1.f)));
					}
				}
				// para afinar sin compilar: -dsnubesparam=Mask_Bias=0.3,scale=4 (el guion bajo vale por el espacio)
				FString Ajustes;
				FParse::Value(FCommandLine::Get(), TEXT("dsnubesparam="), Ajustes, false);
				TArray<FString> Pares;
				Ajustes.ParseIntoArray(Pares, TEXT(","));
				for (const FString& Par : Pares)
				{
					FString Nombre, Valor;
					if (Par.Split(TEXT("="), &Nombre, &Valor))
					{
						MaterialNubes->SetScalarParameterValue(FName(*Nombre.Replace(TEXT("_"), TEXT(" "))), FCString::Atof(*Valor));
					}
				}
			}
			else if (MaterialNubes != nullptr)
			{
				// ---- nubes simples del motor
				// la cobertura del material es un desplazamiento (-0,2 por defecto): de 0..1 a -0,7..+0,5, como el Igla
				MaterialNubes->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), FMath::Lerp(-0.7f, 0.5f, Cob));
				MaterialNubes->SetScalarParameterValue(TEXT("StormClouds"), FMath::Clamp((float)T.Lluvia, 0.f, 1.f));
				MaterialNubes->SetVectorParameterValue(TEXT("Cloud_AlbedoColor"), ColorNubes);
				// (-dsnubesescala=<tamaño de las nubes> para afinar: menor = nubes más pequeñas y sueltas)
				float EscalaNubes = Cob < 0.9f ? 30.f : 200.f;     // (110 daba un velo parejo; 30, nubes sueltas con claros)
				FParse::Value(FCommandLine::Get(), TEXT("dsnubesescala="), EscalaNubes);
				MaterialNubes->SetScalarParameterValue(TEXT("Layout_CloudGlobalScale"), EscalaNubes);
			}
			// (para afinar el coste: -dsnubesmuestras=<escala de las muestras por rayo> y -dsnubesmuestrassombra=)
			float Muestras = 1.f;
			if (FParse::Value(FCommandLine::Get(), TEXT("dsnubesmuestras="), Muestras))
			{
				N->SetViewSampleCountScale(Muestras);
			}
			if (FParse::Value(FCommandLine::Get(), TEXT("dsnubesmuestrassombra="), Muestras))
			{
				N->SetShadowViewSampleCountScale(Muestras);
			}
			const float BaseKm = FMath::Max(0.1f, ((float)T.BaseFt * 0.3048f - 432.9f) / 1000.f);
			const float AltoKm = FMath::Max(0.3f, (float)(T.TopeFt - T.BaseFt) * 0.3048f / 1000.f);
			N->SetLayerBottomAltitude(BaseKm);
			N->SetLayerHeight(AltoKm);
		}
	}

	// ---- bruma segun la visibilidad (Koschmieder: extincion 3,9 / V por metro; Unreal: FogDensity = por metro x 10,
	// a la mitad porque la niebla de altura se acumula)
	if (FMath::Abs(T.VisibilidadM - UltimaVis) > 100.0)
	{
		UltimaVis = T.VisibilidadM;
		const float Densidad = FMath::Clamp(3.912f / FMath::Max((float)T.VisibilidadM, 200.f) * 10.f * 0.5f, 0.0004f, 0.2f);
		for (TActorIterator<AExponentialHeightFog> It(W); It; ++It)
		{
			It->GetComponent()->SetFogDensity(Densidad);
			// (DSMcaidismo) Calima, no neblina de pista: la de fábrica (caída 0,2) se reduce a la mitad cada 35 m y
			// crece igual de rápido hacia abajo, así que sobre el mar, los llanos y el relieve lejano (que baja con la
			// curvatura) era opaca y, vista desde la altura de salto, lo dejaba todo azul oscuro. Con 1,5 km de altura
			// característica la densidad apenas cambia en esos desniveles y arriba se va aclarando, como la real.
			It->GetComponent()->SetFogHeightFalloff(1000.f / (AlturaCalimaM * 100.f));
		}
		// La perspectiva aerea del cielo (SkyAtmosphere) por defecto es la de un dia brumoso: a 10 km los cerros
		// iluminados salian del color del cielo y solo se veian los edificios oscuros, como flotando (Dixon, SVFM).
		// Se acorta segun la visibilidad: 15 km o menos = la de Unreal, dia despejado de 50 km = 0,3.
		// (-aerobruma=<escala> la fija para afinar)
		float Escala = FMath::Clamp(15000.f / FMath::Max((float)T.VisibilidadM, 200.f), 0.15f, 1.f);
		FParse::Value(FCommandLine::Get(), TEXT("dsbruma="), Escala);
		for (TObjectIterator<USkyAtmosphereComponent> It; It; ++It)
		{
			if (It->GetWorld() == W)
			{
				It->SetAerialPespectiveViewDistanceScale(Escala);
				// la bruma de Mie (aerosoles) por defecto es de dia brumoso y, mirando hacia el sol, pinta los cerros
				// lejanos del color del cielo mientras los edificios a contraluz quedan oscuros: "flotaban". Dia
				// despejado: 0,3 de la de Unreal (0,003996 por km); 15 km o menos: la de Unreal.
				It->SetMieScatteringScale(0.003996f * Escala);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("DRONESIM-CIELO visibilidad %.0f m: niebla %.5f, perspectiva aerea %.2f"), T.VisibilidadM, Densidad, Escala);
	}
}

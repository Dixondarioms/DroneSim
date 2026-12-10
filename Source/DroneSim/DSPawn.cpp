#include "DSPawn.h"

#include "DSCampo.h"
#include "DSCasa.h"
#include "Mundo/DSMCieloActor.h"
#include "Mundo/DSMCiudadActor.h"
#include "Mundo/DSMLucesActor.h"
#include "Mundo/DSMMundo.h"
#include "Mundo/DSMPastoActor.h"
#include "Mundo/DSMPropsActor.h"
#include "Mundo/DSMZonaActor.h"
#include "DSDron.h"

#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

ADSPawn::ADSPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	Camara = CreateDefaultSubobject<UCameraComponent>(TEXT("Camara"));
	RootComponent = Camara;
	Camara->SetFieldOfView(78.f);
	AutoPossessPlayer = EAutoReceiveInput::Player0;
}

void ADSPawn::BeginPlay()
{
	Super::BeginPlay();
	// Escenario: la Base Sucre si su contenido esta en el proyecto (o el que pida -escenario=campo|svbs; despues, el
	// que se elija en el menu con Tab). Cada escenario es un mapa: si el abierto no es el suyo, se abre y se empieza alli.
	const bool bHaySvbs = FPackageName::DoesPackageExist(DSCasa::MapaSvbs());
	if (DSCasa::Escenario().IsEmpty())
	{
		DSCasa::Escenario() = bHaySvbs ? TEXT("svbs") : TEXT("campo");
		FParse::Value(FCommandLine::Get(), TEXT("escenario="), DSCasa::Escenario());
	}
	if (!bHaySvbs)
	{
		DSCasa::Escenario() = TEXT("campo");
	}
	bReal = DSCasa::Escenario() == TEXT("svbs");
	const bool bEnSvbs = GetWorld()->GetMapName().Contains(TEXT("SVBS"));
	if (bReal != bEnSvbs)
	{
		bCambiando = true;
		UGameplayStatics::OpenLevel(this, bReal ? FName(DSCasa::MapaSvbs()) : FName(TEXT("/Engine/Maps/Entry")));
		return;
	}
	DSCasa::T() = FTransform::Identity;
	// sombras del sol: virtuales en el campo de entrenamiento, en cascada en los escenarios reales (ver ADSMZonaActor)
	if (IConsoleVariable* Virtuales = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.Enable")))
	{
		Virtuales->Set(bReal ? 0 : 1, ECVF_SetByCode);
	}
	if (bReal)
	{
		PrepararEscenarioReal();
	}
	Campo = GetWorld()->SpawnActor<ADSCampo>();
	SituarCasa(false);
	Dron = GetWorld()->SpawnActor<ADSDron>();
	Enlace.Abrir();
	CargarLista();
	// para pruebas y videos: -dron=<clave o parte del nombre>, -sinmenu, -vista=operador|fuera, -distancia=<m>
	FString Pedido;
	int32 Inicial = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("dron="), Pedido))
	{
		for (int32 I = 0; I < Drones.Num(); ++I)
		{
			if (Drones[I].Clave == Pedido || Drones[I].Nombre.Contains(Pedido))
			{
				Inicial = I;
				break;
			}
		}
	}
	Elegir(Inicial);
	bMenu = !FParse::Param(FCommandLine::Get(), TEXT("sinmenu")) && !bVolarAlAbrir;
	if (bVolarAlAbrir)
	{
		OrdenPendiente = TEXT("reiniciar");
	}
	Elegir(FMath::Max(Inicial, ElegidoAlAbrir));
	FString V;
	if (FParse::Value(FCommandLine::Get(), TEXT("vista="), V))
	{
		Vista = V == TEXT("operador") ? 1 : V == TEXT("fuera") ? 2 : 0;
	}
	FParse::Value(FCommandLine::Get(), TEXT("distancia="), DistanciaM);
	bCatalogo = FParse::Param(FCommandLine::Get(), TEXT("catalogo"));
	if (bCatalogo)
	{
		bMenu = true;
		Elegir(0);
		TCatalogo = FPlatformTime::Seconds() + 12.0;     // (tiempo para que arranque todo antes del primero)
	}
	if (!FParse::Param(FCommandLine::Get(), TEXT("sinmodelo")))
	{
		ArrancarModelo();
	}
	SetActorLocation(DSCasa::T().TransformPosition(FVector(-400.f, 150.f, 180.f)));
}

void ADSPawn::EndPlay(const EEndPlayReason::Type Motivo)
{
	Enlace.Cerrar();
	if (Modelo.IsValid())
	{
		FPlatformProcess::TerminateProc(Modelo, true);
		FPlatformProcess::CloseProc(Modelo);
	}
	Super::EndPlay(Motivo);
}

void ADSPawn::PrepararEscenarioReal()
{
	UWorld* W = GetWorld();
	W->SpawnActor<ADSMPropsActor>();      // arboles, palmas, losas y aviones en los hangares de la base
	W->SpawnActor<ADSMLucesActor>();      // luces de pista
	if (!FParse::Param(FCommandLine::Get(), TEXT("sinciudad")))
	{
		Ciudad = W->SpawnActor<ADSMCiudadActor>();     // Maracay alrededor (OpenStreetMap) y los bosques
	}
	W->SpawnActor<ADSMZonaActor>();       // la foto de detalle del suelo de la base
	W->SpawnActor<ADSMPastoActor>();      // pasto alrededor de la camara
	Cielo = W->SpawnActor<ADSMCieloActor>();
}

void ADSPawn::SituarCasa(bool bPista)
{
	bEnPista = bPista;
	RumboPista = 0.0;
	DSCasa::T() = FTransform::Identity;
	if (bReal)
	{
		// Multirrotores: la plataforma, en -casa=<este>,<norte> (m desde el centro de la base). Ala fija: 150 m dentro
		// de la pista principal de la Base Sucre desde su cabecera oeste, mirando a lo largo (rumbo 105).
		// (este, norte) en m: el eje de la pista medido sobre la foto del suelo en una captura cenital
		const FVector2D Cabecera(-1334.9, 305.0), Fin(691.3, -207.0);
		FVector2D Donde(CASA_ESTE_M, CASA_NORTE_M);
		FString Texto, Este, Norte;
		if (bPista)
		{
			const FVector2D Eje = (Fin - Cabecera).GetSafeNormal();
			Donde = Cabecera + Eje * 150.0;
			RumboPista = FMath::RadiansToDegrees(FMath::Atan2(Eje.X, Eje.Y));
		}
		else if (FParse::Value(FCommandLine::Get(), TEXT("casa="), Texto, false) && Texto.Split(TEXT(","), &Este, &Norte))
		{
			Donde = FVector2D(FCString::Atod(*Este), FCString::Atod(*Norte));
		}
		FVector Suelo(Donde.X * 100.0, -Donde.Y * 100.0, 0.0);
		FHitResult Toque;
		FCollisionQueryParams Q(TEXT("DSCasa"), /*bTraceComplex=*/true);
		Q.AddIgnoredActor(this);
		Q.AddIgnoredActor(Dron);
		Q.AddIgnoredActor(Campo);
		if (GetWorld()->LineTraceSingleByChannel(Toque, Suelo + FVector(0, 0, 200000.0), Suelo - FVector(0, 0, 200000.0), ECC_Visibility, Q))
		{
			Suelo.Z = Toque.ImpactPoint.Z;
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("DRONESIM casa: el rayo no encontro el terreno en %.0f E, %.0f N"), Donde.X, Donde.Y);
		}
		// (un palmo mas arriba: la foto de detalle del suelo va 22 cm sobre el relieve)
		Suelo.Z += 26.0;
		DSCasa::T() = FTransform(FRotator(0.f, -90.f, 0.f), Suelo);
		DSMMundo::ZonaCm() = FVector::ZeroVector;
		UE_LOG(LogTemp, Log, TEXT("DRONESIM casa en %.0f m E, %.0f m N, suelo a %.1f m, %s"), Donde.X, Donde.Y, Suelo.Z / 100.0,
			bPista ? TEXT("en la pista") : TEXT("en la plataforma"));
	}
	if (Campo != nullptr)
	{
		Campo->Situar(bReal, bPista);
	}
}

double ADSPawn::SueloBajo(const FVector& MundoCm) const
{
	// La altura de lo que hay bajo ese punto, en metros sobre la casa: el relieve (un rayo hacia abajo) o, si es mas
	// alto, el techo del edificio o la copa del arbol de la ciudad (son instancias sin colision: lo dice ADSMCiudadActor
	// con los mismos datos con que los dibuja). El modelo de vuelo la usa como suelo: el dron se posa ahi o choca.
	if (!bReal)
	{
		return 0.0;
	}
	const FVector Casa = DSCasa::T().GetLocation();
	if (!bEnPista && FVector::DistSquared2D(MundoCm, Casa) < FMath::Square(120.0))
	{
		return 0.0;     // la plataforma
	}
	FCollisionQueryParams Q(TEXT("DSSuelo"), /*bTraceComplex=*/true);
	Q.AddIgnoredActor(this);
	Q.AddIgnoredActor(Dron);
	Q.AddIgnoredActor(Campo);
	FHitResult Toque;
	double Z = Casa.Z;
	// (desde un metro sobre el dron; si ya esta metido en una ladera el rayo sale de dentro y no toca: entonces desde lo alto)
	if (GetWorld()->LineTraceSingleByChannel(Toque, MundoCm + FVector(0, 0, 100.0), MundoCm - FVector(0, 0, 500000.0), ECC_Visibility, Q)
		|| GetWorld()->LineTraceSingleByChannel(Toque, MundoCm + FVector(0, 0, 500000.0), MundoCm - FVector(0, 0, 500000.0), ECC_Visibility, Q))
	{
		Z = Toque.ImpactPoint.Z + 22.0;     // (la foto de detalle del suelo va 22 cm sobre el relieve)
	}
	if (Ciudad != nullptr)
	{
		double Tope = 0.0;
		const ADSMCiudadActor::ESuperficie Que = Ciudad->SuperficieEn(MundoCm, Tope);
		// un edificio es macizo de arriba abajo; de un arbol solo la copa (por debajo, entre los troncos, se pasa)
		const bool bEdificio = Que == ADSMCiudadActor::ESuperficie::Edificio;
		const bool bCopa = Que == ADSMCiudadActor::ESuperficie::Arbol && MundoCm.Z > Z + (Tope - Z) * 0.4;
		if ((bEdificio || bCopa) && Tope > Z)
		{
			Z = Tope;
		}
	}
	return (Z - Casa.Z - ALTO_PLATAFORMA) / 100.0;
}

void ADSPawn::CambiarEscenario()
{
	if (!FPackageName::DoesPackageExist(DSCasa::MapaSvbs()))
	{
		return;
	}
	DSCasa::Escenario() = bReal ? TEXT("campo") : TEXT("svbs");
	ElegidoAlAbrir = Elegido;
	bCambiando = true;
	UGameplayStatics::OpenLevel(this, bReal ? FName(TEXT("/Engine/Maps/Entry")) : FName(DSCasa::MapaSvbs()));
}

void ADSPawn::ArrancarModelo()
{
	// el modelo de vuelo es un programa de Python aparte: se arranca con el simulador y se cierra con el
	const FString Raiz = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	FString Python = Raiz / TEXT(".venv/Scripts/python.exe");
	if (!FPaths::FileExists(Python))
	{
		Python = TEXT("python.exe");
	}
	const FString Guion = Raiz / TEXT("simulador/dronesim.py");
	Modelo = FPlatformProcess::CreateProc(*Python, *FString::Printf(TEXT("\"%s\" 86400"), *Guion), false, true, true, nullptr, 0, *Raiz, nullptr);
	UE_LOG(LogTemp, Log, TEXT("DRONESIM modelo de vuelo: %s %s"), *Python, Modelo.IsValid() ? TEXT("arrancado") : TEXT("NO ARRANCO"));
}

void ADSPawn::CargarLista()
{
	Drones.Reset();
	FDSDronInfo Basico;
	Basico.Clave = TEXT("basico");
	Basico.Nombre = TEXT("Dron de entrenamiento");
	Basico.Categoria = TEXT("Entrenamiento");
	Basico.Autor = TEXT("DroneSim");
	Drones.Add(Basico);
	FString Texto;
	TSharedPtr<FJsonValue> Raiz;
	if (!FFileHelper::LoadFileToString(Texto, *(FPaths::ProjectDir() / TEXT("Datos/drones.json")))
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Texto), Raiz) || !Raiz.IsValid() || Raiz->Type != EJson::Array)
	{
		UE_LOG(LogTemp, Warning, TEXT("DRONESIM no se pudo leer Datos/drones.json: solo el dron basico"));
		return;
	}
	int32 SinMalla = 0;
	for (const TSharedPtr<FJsonValue>& V : Raiz->AsArray())
	{
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (!V.IsValid() || !V->TryGetObject(O))
		{
			continue;
		}
		FDSDronInfo D;
		(*O)->TryGetStringField(TEXT("clave"), D.Clave);
		(*O)->TryGetStringField(TEXT("nombre"), D.Nombre);
		(*O)->TryGetStringField(TEXT("categoria"), D.Categoria);
		(*O)->TryGetStringField(TEXT("autor"), D.Autor);
		(*O)->TryGetStringField(TEXT("licencia"), D.Licencia);
		(*O)->TryGetStringField(TEXT("malla"), D.Malla);
		(*O)->TryGetStringField(TEXT("tipo"), D.Tipo);
		(*O)->TryGetStringField(TEXT("lanzamiento"), D.Lanzamiento);
		double L = 0.5, A = 0.5, H = 0.2;
		(*O)->TryGetNumberField(TEXT("largo_m"), L);
		(*O)->TryGetNumberField(TEXT("ancho_m"), A);
		(*O)->TryGetNumberField(TEXT("alto_m"), H);
		D.MedidasM = FVector(L, A, H);
		// solo los que ya estan importados a Unreal (herramientas/importar_drones.py)
		if (D.Malla.IsEmpty() || !FPackageName::DoesPackageExist(D.Malla))
		{
			++SinMalla;
			continue;
		}
		Drones.Add(D);
	}
	// por categoria (el basico primero), en el orden en que vienen
	Drones.StableSort([](const FDSDronInfo& A, const FDSDronInfo& B)
	{
		return (A.Clave == TEXT("basico") ? FString() : A.Categoria) < (B.Clave == TEXT("basico") ? FString() : B.Categoria);
	});
	UE_LOG(LogTemp, Log, TEXT("DRONESIM lista: %d drones (%d sin importar)"), Drones.Num(), SinMalla);
}

void ADSPawn::Elegir(int32 Indice)
{
	if (Drones.Num() == 0 || Dron == nullptr)
	{
		return;
	}
	Elegido = (Indice % Drones.Num() + Drones.Num()) % Drones.Num();
	const FDSDronInfo& D = Drones[Elegido];
	if ((D.Tipo != TEXT("multirrotor")) != bEnPista)
	{
		SituarCasa(D.Tipo != TEXT("multirrotor"));
	}
	UStaticMesh* Malla = nullptr;
	if (!D.Malla.IsEmpty())
	{
		const FString Nombre = FPackageName::GetShortName(D.Malla);
		Malla = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), *D.Malla, *Nombre));
	}
	Dron->Poner(Malla, D.MedidasM);
	// la camara exterior, a una distancia acorde con el tamano del dron
	DistanciaM = FMath::Clamp((float)D.MedidasM.GetMax() * (bEnPista ? 3.2f : 5.f), 1.6f, 140.f);
}

void ADSPawn::TeclasMenu(const APlayerController* Pc)
{
	if (Pc->WasInputKeyJustPressed(EKeys::Down) || Pc->WasInputKeyJustPressed(EKeys::S) || Pc->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Down))
	{
		Elegir(Elegido + 1);
	}
	if (Pc->WasInputKeyJustPressed(EKeys::Up) || Pc->WasInputKeyJustPressed(EKeys::W) || Pc->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Up))
	{
		Elegir(Elegido - 1);
	}
	// derecha e izquierda: salta a la categoria siguiente o a la anterior
	const bool bDer = Pc->WasInputKeyJustPressed(EKeys::Right) || Pc->WasInputKeyJustPressed(EKeys::PageDown) || Pc->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Right);
	const bool bIzq = Pc->WasInputKeyJustPressed(EKeys::Left) || Pc->WasInputKeyJustPressed(EKeys::PageUp) || Pc->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Left);
	if ((bDer || bIzq) && Drones.Num() > 0)
	{
		const FString Cat = Drones[Elegido].Categoria;
		int32 I = Elegido;
		for (int32 K = 0; K < Drones.Num(); ++K)
		{
			I = (I + (bDer ? 1 : -1) + Drones.Num()) % Drones.Num();
			if (Drones[I].Categoria != Cat)
			{
				break;
			}
		}
		// (hacia atras: al primero de esa categoria)
		while (bIzq && I > 0 && Drones[I - 1].Categoria == Drones[I].Categoria)
		{
			--I;
		}
		Elegir(I);
	}
	if (Pc->WasInputKeyJustPressed(EKeys::Tab) || Pc->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Top))
	{
		CambiarEscenario();
		return;
	}
	if (Pc->WasInputKeyJustPressed(EKeys::Enter) || Pc->WasInputKeyJustPressed(EKeys::SpaceBar) || Pc->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom))
	{
		bMenu = false;
		Vista = 0;
		MiradaYaw = MiradaPitch = 0.f;
		OrdenPendiente = TEXT("reiniciar");
		OrdenesAntes = 0xffffffffu;     // (la tecla que cerro el menu no cuenta como orden)
	}
}

void ADSPawn::EnviarPalancas(const APlayerController* Pc)
{
	// Teclado: W/S subir y bajar, A/D girar, flechas avanzar/retroceder y a los lados, R/F camara; T despegar,
	// L aterrizar, H volver a casa, M mision, G modo GPS/ATTI. Control de consola (modo 2): palanca izquierda subir/bajar
	// y girar, derecha avanzar y a los lados, gatillos camara; A despegar, B aterrizar, Y casa, X mision, RB modo.
	float Gases = 0.f, Guinada = 0.f, Cabeceo = 0.f, Alabeo = 0.f, CamaraEje = 0.f;
	FString Orden = OrdenPendiente;
	OrdenPendiente.Reset();
	if (!bMenu)
	{
		auto Tecla = [Pc](const FKey& Mas, const FKey& Menos)
		{
			return (Pc->IsInputKeyDown(Mas) ? 1.f : 0.f) - (Pc->IsInputKeyDown(Menos) ? 1.f : 0.f);
		};
		auto Eje = [Pc](const FKey& K)
		{
			const float V = Pc->GetInputAnalogKeyState(K);
			return FMath::Abs(V) < 0.12f ? 0.f : V;
		};
		Gases = FMath::Clamp(Tecla(EKeys::W, EKeys::S) + Eje(EKeys::Gamepad_LeftY), -1.f, 1.f);
		Guinada = FMath::Clamp(Tecla(EKeys::D, EKeys::A) + Eje(EKeys::Gamepad_LeftX), -1.f, 1.f);
		Cabeceo = FMath::Clamp(Tecla(EKeys::Up, EKeys::Down) + Eje(EKeys::Gamepad_RightY), -1.f, 1.f);
		Alabeo = FMath::Clamp(Tecla(EKeys::Right, EKeys::Left) + Eje(EKeys::Gamepad_RightX), -1.f, 1.f);
		CamaraEje = FMath::Clamp(Tecla(EKeys::R, EKeys::F) + Pc->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis)
			- Pc->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis), -1.f, 1.f);
		const TCHAR* Nombres[5] = { TEXT("despegar"), TEXT("aterrizar"), TEXT("casa"), TEXT("mision"), TEXT("modo") };
		const bool Pulsadas[5] = {
			Pc->IsInputKeyDown(EKeys::T) || Pc->IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom),
			Pc->IsInputKeyDown(EKeys::L) || Pc->IsInputKeyDown(EKeys::Gamepad_FaceButton_Right),
			Pc->IsInputKeyDown(EKeys::H) || Pc->IsInputKeyDown(EKeys::Gamepad_FaceButton_Top),
			Pc->IsInputKeyDown(EKeys::M) || Pc->IsInputKeyDown(EKeys::Gamepad_FaceButton_Left),
			Pc->IsInputKeyDown(EKeys::G) || Pc->IsInputKeyDown(EKeys::Gamepad_RightShoulder) };
		uint32 Mascara = 0;
		for (int32 I = 0; I < 5; ++I)
		{
			if (Pulsadas[I])
			{
				Mascara |= 1u << I;
				if ((OrdenesAntes & (1u << I)) == 0 && Orden.IsEmpty())
				{
					Orden = Nombres[I];     // solo al pulsar, no mientras se mantiene
				}
			}
		}
		OrdenesAntes = Mascara;
	}
	// -pruebaavance=<s>: sin teclado, despega a esos segundos y 8 s despues avanza a fondo (para probar el relieve)
	static float PruebaS = -1.f;
	static const bool bPrueba = FParse::Value(FCommandLine::Get(), TEXT("pruebaavance="), PruebaS);
	if (bPrueba && !bMenu)
	{
		const float T = GetWorld()->GetTimeSeconds();
		static bool bDespego = false;
		if (T > PruebaS && !bDespego)
		{
			bDespego = true;
			Orden = TEXT("despegar");
		}
		Cabeceo = T > PruebaS + 8.f && !bEnPista ? 1.f : 0.f;
		static float Ultimo = 0.f;
		if (T - Ultimo > 2.f && T > PruebaS)
		{
			Ultimo = T;
			UE_LOG(LogTemp, Log, TEXT("DRONESIM-PRUEBA t %.0f modo %s casa %.0f m alto %.1f m suelo %.1f m"), T, *Actual.Modo, Actual.CasaM, Actual.AltoM, SueloM);
		}
	}
	const double Ahora = FPlatformTime::Seconds();
	if (Orden.IsEmpty() && Ahora - UltimoEnvio < 1.0 / 30.0)
	{
		return;
	}
	UltimoEnvio = Ahora;
	const FString Nombre = Drones.IsValidIndex(Elegido) ? Drones[Elegido].Nombre.Replace(TEXT("\""), TEXT("")).Replace(TEXT("\\"), TEXT("")) : FString();
	Enlace.Enviar(FString::Printf(TEXT("{\"gases\":%.3f,\"guinada\":%.3f,\"cabeceo\":%.3f,\"alabeo\":%.3f,\"camara\":%.3f,\"orden\":\"%s\",\"menu\":%s,\"dron\":\"%s\",\"suelo\":%.2f,\"suelo2\":%.2f,\"tipo\":\"%s\",\"env\":%.2f,\"pista\":%.1f,\"lanz\":\"%s\",\"largo\":%.2f}"),
		Gases, Guinada, Cabeceo, Alabeo, CamaraEje, *Orden, bMenu ? TEXT("true") : TEXT("false"), *Nombre, SueloM, SueloAdelanteM,
		Drones.IsValidIndex(Elegido) ? *Drones[Elegido].Tipo : TEXT("multirrotor"),
		Drones.IsValidIndex(Elegido) ? (bEnPista ? Drones[Elegido].MedidasM.Y : FMath::Max(Drones[Elegido].MedidasM.X, Drones[Elegido].MedidasM.Y)) : 0.5,
		RumboPista, Drones.IsValidIndex(Elegido) ? *Drones[Elegido].Lanzamiento : TEXT(""),
		Drones.IsValidIndex(Elegido) ? Drones[Elegido].MedidasM.X : 0.0));
}

void ADSPawn::Colocar(const FDSMuestra& M, float Dt)
{
	// (M.Pos ya viene en el mundo: Tick la pasa por la casa; los giros se pasan aqui)
	const FTransform& Casa = DSCasa::T();
	const float GiroCasa = Casa.Rotator().Yaw;
	const FVector Pos = M.Pos + FVector(0.f, 0.f, ALTO_PLATAFORMA);
	const FQuat Q = FRotator(M.Cabeceo, M.Rumbo + GiroCasa, M.Alabeo).Quaternion();
	const FQuat Nivel = FRotator(0.f, M.Rumbo + GiroCasa, 0.f).Quaternion();
	const FVector Centro = Pos + FVector(0.f, 0.f, Dron->Medidas.Z * 0.5f);
	Dron->Actualizar(Pos, Q, M, Dt);
	Dron->Ocultar(!bMenu && Vista == 0);
	if (bMenu)
	{
		// eleccion de dron: la camara gira despacio alrededor del dron posado en la plataforma
		GiroMenu = bCatalogo ? 215.f : GiroMenu + 14.f * Dt;
		const float D = FMath::Clamp((float)Dron->Medidas.GetMax() * (bEnPista ? 1.5f : 2.3f), 45.f, 9000.f);
		const FVector Cam = Centro - FRotator(-16.f, GiroMenu + GiroCasa, 0.f).Vector() * D;
		// (el dron queda a la derecha de la imagen: a la izquierda va la lista)
		FRotator Hacia = (Centro - Cam).Rotation();
		Hacia.Yaw -= 14.f;
		SetActorLocationAndRotation(Cam, Hacia);
		Camara->SetFieldOfView(60.f);
		return;
	}
	Camara->SetFieldOfView(Vista == 1 ? 55.f : 78.f);
	// -camaralibre=<este>,<norte>,<alto>,<rumbo>,<cabeceo>: camara fija para revisar el escenario (m del mundo, alto sobre la casa)
	static FString Libre;
	static const bool bLibre = FParse::Value(FCommandLine::Get(), TEXT("camaralibre="), Libre, false);
	TArray<FString> V;
	if (bLibre && Libre.ParseIntoArray(V, TEXT(",")) == 5)
	{
		SetActorLocationAndRotation(FVector(FCString::Atod(*V[0]) * 100.0, -FCString::Atod(*V[1]) * 100.0, Casa.GetLocation().Z + FCString::Atod(*V[2]) * 100.0),
			FRotator(FCString::Atof(*V[4]), FCString::Atof(*V[3]) - 90.f, 0.f));
		return;
	}
	if (Vista == 0)
	{
		// la camara del dron: nivelada (no se inclina con el dron) y con el cabeceo del estabilizador
		SetActorLocationAndRotation(Pos + Q.RotateVector(Dron->Lente), Nivel * FRotator((float)M.Gimbal + MiradaPitch, MiradaYaw, 0.f).Quaternion());
	}
	else if (Vista == 1)
	{
		// el operador: de pie 4 m detras de la casa, siguiendo al dron con la mirada (como se vuela de verdad)
		const FVector Ojo = Casa.TransformPosition(FVector(-400.f, 0.f, 170.f));
		FRotator Hacia = (Centro - Ojo).Rotation();
		Hacia.Pitch = FMath::Clamp(Hacia.Pitch + MiradaPitch, -85.f, 85.f);
		Hacia.Yaw += MiradaYaw;
		SetActorLocationAndRotation(Ojo, Hacia);
	}
	else
	{
		// exterior: detras y un poco arriba, siguiendo el rumbo
		const FRotator Orbita(-18.f + MiradaPitch, M.Rumbo + GiroCasa + MiradaYaw, 0.f);
		FVector Cam = Centro - Orbita.Vector() * DistanciaM * 100.f;
		Cam.Z = FMath::Max(Cam.Z, Casa.GetLocation().Z + 30.f);
		SetActorLocationAndRotation(Cam, (Centro - Cam).Rotation());
	}
}

void ADSPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bCambiando)
	{
		return;     // se esta abriendo el mapa del otro escenario
	}
	const APlayerController* Pc = Cast<APlayerController>(GetController());
	Enlace.Leer();
	if (Pc != nullptr)
	{
		if (bMenu)
		{
			TeclasMenu(Pc);
		}
		else
		{
			if (Pc->WasInputKeyJustPressed(EKeys::C) || Pc->WasInputKeyJustPressed(EKeys::Gamepad_LeftShoulder))
			{
				Vista = (Vista + 1) % 3;
				MiradaYaw = MiradaPitch = 0.f;
			}
			if (Pc->WasInputKeyJustPressed(EKeys::Escape) || Pc->WasInputKeyJustPressed(EKeys::Gamepad_Special_Right))
			{
				bMenu = true;
				OrdenPendiente = TEXT("reiniciar");
			}
			// mirar alrededor con el boton derecho del raton; la rueda acerca y aleja la camara exterior
			if (Pc->IsInputKeyDown(EKeys::RightMouseButton))
			{
				float Dx = 0.f, Dy = 0.f;
				Pc->GetInputMouseDelta(Dx, Dy);
				MiradaYaw = FMath::Fmod(MiradaYaw + Dx * 2.f, 360.f);
				MiradaPitch = FMath::Clamp(MiradaPitch + Dy * 2.f, -80.f, 80.f);
			}
			if (Pc->WasInputKeyJustPressed(EKeys::MiddleMouseButton))
			{
				MiradaYaw = MiradaPitch = 0.f;
			}
			if (Pc->WasInputKeyJustPressed(EKeys::MouseScrollUp))
			{
				DistanciaM = FMath::Max(1.2f, DistanciaM * 0.85f);
			}
			if (Pc->WasInputKeyJustPressed(EKeys::MouseScrollDown))
			{
				DistanciaM = FMath::Min(600.f, DistanciaM / 0.85f);
			}
		}
		EnviarPalancas(Pc);
	}
	if (bCatalogo)
	{
		// cada dron: 2 s para que carguen sus texturas, captura, y al siguiente
		const double Ahora = FPlatformTime::Seconds();
		if (!bCapturado && Ahora > TCatalogo + 2.0)
		{
			bCapturado = true;
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Screenshots/cat_%02d.png"), Elegido), true, false);
		}
		else if (bCapturado && Ahora > TCatalogo + 2.6)
		{
			if (Elegido + 1 >= Drones.Num())
			{
				FGenericPlatformMisc::RequestExit(false);
				bCatalogo = false;
			}
			else
			{
				Elegir(Elegido + 1);
				TCatalogo = Ahora;
				bCapturado = false;
			}
		}
	}
	// -video=<s> -videodura=<s>: guarda los cuadros de ese tramo en Saved/Screenshots/video (el nombre lleva los
	// milisegundos desde el inicio, para montarlos despues a su ritmo real) y cierra al terminar
	static float VideoS = -1.f, VideoDura = 10.f;
	static const bool bVideo = FParse::Value(FCommandLine::Get(), TEXT("video="), VideoS);
	if (bVideo)
	{
		static const bool bDura = FParse::Value(FCommandLine::Get(), TEXT("videodura="), VideoDura);
		const float Tv = GetWorld()->GetTimeSeconds();
		if (Tv >= VideoS && Tv <= VideoS + VideoDura && !FScreenshotRequest::IsScreenshotRequested())
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Screenshots/video/v_%06d.png"),
				FMath::RoundToInt((Tv - VideoS) * 1000.f)), true, false);
		}
		else if (Tv > VideoS + VideoDura + 1.f)
		{
			FGenericPlatformMisc::RequestExit(false);
		}
	}
	// -fps: cuadros por segundo al registro cada 5 s (para medir sin mirar la pantalla)
	static const bool bFps = FParse::Param(FCommandLine::Get(), TEXT("fps"));
	if (bFps)
	{
		static double Desde = FPlatformTime::Seconds();
		static int32 Cuadros = 0;
		++Cuadros;
		if (FPlatformTime::Seconds() - Desde > 5.0)
		{
			UE_LOG(LogTemp, Log, TEXT("DRONESIM-FPS %.0f"), Cuadros / (FPlatformTime::Seconds() - Desde));
			Desde = FPlatformTime::Seconds();
			Cuadros = 0;
		}
	}
	FDSMuestra M;
	bHayDatos = Enlace.Muestrear(FPlatformTime::Seconds() - 0.08, M);
	if (!bHayDatos)
	{
		M = FDSMuestra();     // sin modelo de vuelo: el dron posado en casa (la eleccion de dron funciona igual)
	}
	// del marco del modelo de vuelo (la casa en el origen) al mundo
	M.Pos = DSCasa::T().TransformPosition(M.Pos);
	for (FDSMarca& Mc : M.Marcas)
	{
		Mc.Pos = DSCasa::T().TransformPosition(Mc.Pos);
	}
	Actual = M;
	SueloM = SueloBajo(M.Pos + FVector(0.f, 0.f, ALTO_PLATAFORMA));
	SueloAdelanteM = SueloM;
	if (bEnPista && Dron != nullptr && M.VelAire > 5.0)
	{
		// ala fija: tambien lo que viene (a 5, 10 y 15 s de vuelo), para que el piloto automatico suba a tiempo
		const FVector Avance = Dron->GetActorForwardVector().GetSafeNormal2D() * M.VelAire * 100.0;
		for (int32 K = 1; K <= 3; ++K)
		{
			SueloAdelanteM = FMath::Max(SueloAdelanteM, SueloBajo(M.Pos + Avance * (5.0 * K) + FVector(0.f, 0.f, ALTO_PLATAFORMA)));
		}
	}
	if (Cielo != nullptr)
	{
		FDSMTiempo Tm;
		Tm.Hora = M.Hora;
		Tm.Nubes = FMath::Clamp(M.Nubes, 0.0, 1.0);
		Tm.BaseFt = 4500.0;
		Tm.TopeFt = 6300.0;
		Tm.VisibilidadM = 60000.0;
		Cielo->Aplicar(Tm);
	}
	if (Dron != nullptr)
	{
		Colocar(M, DeltaSeconds);
	}
	PonerRampa(M);
	PonerCohete(M, DeltaSeconds);
	PonerCarro(M, DeltaSeconds);
	if (Campo != nullptr)
	{
		Campo->PonerCielo(M.Hora, M.Nubes);
		bool bObjetivo = false;
		FVector Obj = FVector::ZeroVector;
		for (const FDSMarca& Mc : M.Marcas)
		{
			if (Mc.Tipo == 3)
			{
				bObjetivo = true;
				Obj = Mc.Pos;
			}
		}
		Campo->PonerObjetivo(bObjetivo && !bMenu, Obj);
	}
}

void ADSPawn::PonerRampa(const FDSMuestra& M)
{
	// Dos rieles inclinados sobre cuatro patas, en el punto de salida y mirando a lo largo de la pista. El modelo de
	// vuelo da la inclinacion, el largo y el alto del pie; el ancho sale de la envergadura del dron. Se queda en
	// tierra cuando el dron sale.
	const bool bHay = bEnPista && M.RampaLargoM > 0.1 && Drones.IsValidIndex(Elegido);
	if (!bHay)
	{
		if (Rampa != nullptr)
		{
			Rampa->SetActorHiddenInGame(true);
		}
		return;
	}
	const float Ancho = FMath::Clamp((float)Drones[Elegido].MedidasM.Y * 0.16f, 0.14f, 0.9f);
	const FVector4 Medidas(M.RampaAngulo, M.RampaLargoM, M.RampaAltoM, Ancho);
	const FVector Casa = DSCasa::T().GetLocation();
	if (Rampa == nullptr)
	{
		Rampa = GetWorld()->SpawnActor<AActor>();
		USceneComponent* Raiz = NewObject<USceneComponent>(Rampa, TEXT("Raiz"));
		Rampa->SetRootComponent(Raiz);
		Raiz->RegisterComponent();
		UStaticMesh* Cubo = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		UMaterialInstanceDynamic* Pintura = Base != nullptr ? UMaterialInstanceDynamic::Create(Base, Rampa) : nullptr;
		if (Pintura != nullptr)
		{
			Pintura->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.16f, 0.17f, 0.11f));
		}
		for (int32 I = 0; I < 8; ++I)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Rampa);
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Cubo);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			if (Pintura != nullptr)
			{
				C->SetMaterial(0, Pintura);
			}
			C->SetupAttachment(Raiz);
			C->RegisterComponent();
			PiezasRampa.Add(C);
		}
		RampaPuesta = FVector4(0, 0, 0, 0);
	}
	Rampa->SetActorHiddenInGame(false);
	if ((Medidas == RampaPuesta && Casa.Equals(RampaEn, 1.0)) || PiezasRampa.Num() < 8)
	{
		return;
	}
	RampaPuesta = Medidas;
	RampaEn = Casa;
	// (el marco de la casa mira al norte; la rampa, a lo largo de la pista)
	Rampa->SetActorTransform(FTransform(FRotator(0.f, (float)RumboPista, 0.f)) * DSCasa::T());
	const float A = FMath::DegreesToRadians((float)M.RampaAngulo);
	const float L = (float)M.RampaLargoM * 100.f, H = (float)M.RampaAltoM * 100.f, W = Ancho * 100.f;
	const float Co = FMath::Cos(A), Se = FMath::Sin(A);
	// (el riel empieza un poco detras del dron y pasa 6 cm por debajo de su panza)
	const float S0 = -0.25f * L, S1 = L;
	const float Grosor = FMath::Clamp(W * 0.22f, 5.f, 14.f);
	auto Punto = [&](float S, float Lado) { return FVector(S * Co, Lado, H - Grosor * 0.5f - 6.f + S * Se); };
	for (int32 K = 0; K < 2; ++K)
	{
		const float Lado = K == 0 ? -W : W;
		// riel
		PiezasRampa[K]->SetRelativeLocationAndRotation(Punto((S0 + S1) * 0.5f, Lado), FRotator(FMath::RadiansToDegrees(A), 0.f, 0.f));
		PiezasRampa[K]->SetRelativeScale3D(FVector((S1 - S0) / 100.f, Grosor / 100.f, Grosor / 100.f));
		// patas: delante (alta) y detras (baja)
		for (int32 P = 0; P < 2; ++P)
		{
			const FVector Arriba = Punto(P == 0 ? 0.85f * S1 : 0.8f * S0, Lado);
			UStaticMeshComponent* Pata = PiezasRampa[2 + K * 2 + P];
			Pata->SetRelativeLocationAndRotation(FVector(Arriba.X, Arriba.Y, Arriba.Z * 0.5f), FRotator::ZeroRotator);
			Pata->SetRelativeScale3D(FVector(Grosor / 100.f, Grosor / 100.f, FMath::Max(Arriba.Z, 2.f) / 100.f));
		}
	}
	// dos travesanos que unen los rieles
	for (int32 P = 0; P < 2; ++P)
	{
		const FVector Centro = Punto(P == 0 ? 0.85f * S1 : 0.8f * S0, 0.f);
		PiezasRampa[6 + P]->SetRelativeLocationAndRotation(Centro, FRotator::ZeroRotator);
		PiezasRampa[6 + P]->SetRelativeScale3D(FVector(Grosor / 100.f, 2.f * W / 100.f, Grosor / 100.f));
	}
}

void ADSPawn::PonerCohete(const FDSMuestra& M, float Dt)
{
	// El cohete de arranque: una llama (con su luz) en la cola del dron mientras esta encendido, bocanadas de humo
	// que se quedan atras, crecen y se deshacen, y el cohete vacio que cae al desprenderse. Todo con esferas y un
	// cilindro de /Engine/BasicShapes y el material /Game/Efectos/M_Humo (herramientas/efectos/material_humo.py).
	static const int32 BOCANADAS = 280;
	static const float VIDA_S = 11.f;
	// (se arma en cuanto se elige un dron con cohete, no al encenderlo: asi el material ya esta compilado)
	const bool bConCohete = bEnPista && Drones.IsValidIndex(Elegido) && Drones[Elegido].Lanzamiento == TEXT("cohete");
	if (Dron == nullptr || (!M.bCohete && !bConCohete && Efectos == nullptr))
	{
		return;
	}
	if (Efectos == nullptr)
	{
		Efectos = GetWorld()->SpawnActor<AActor>();
		USceneComponent* Raiz = NewObject<USceneComponent>(Efectos, TEXT("Raiz"));
		Efectos->SetRootComponent(Raiz);
		Raiz->RegisterComponent();
		UStaticMesh* Esfera = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UStaticMesh* Cilindro = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Efectos/M_Humo.M_Humo"));
		auto Pieza = [&](UStaticMesh* Malla, UMaterialInterface* Mat) {
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Efectos);
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Malla);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			if (Mat != nullptr)
			{
				C->SetMaterial(0, Mat);
			}
			C->SetupAttachment(Raiz);
			C->RegisterComponent();
			C->SetVisibility(false);
			return C;
		};
		UMaterialInstanceDynamic* Fuego = Base != nullptr ? UMaterialInstanceDynamic::Create(Base, Efectos) : nullptr;
		if (Fuego != nullptr)
		{
			Fuego->SetVectorParameterValue(TEXT("Color"), FLinearColor(40.f, 14.f, 2.5f));
			Fuego->SetScalarParameterValue(TEXT("Opacidad"), 1.6f);
			Fuego->SetScalarParameterValue(TEXT("Sombra"), 1.f);
			Fuego->SetScalarParameterValue(TEXT("Bulto"), 0.25f);
			Fuego->SetScalarParameterValue(TEXT("Frecuencia"), 2.2f);
		}
		Llama = Pieza(Esfera, Fuego);
		CoheteSuelto = Pieza(Cilindro, nullptr);
		LuzLlama = NewObject<UPointLightComponent>(Efectos);
		LuzLlama->SetMobility(EComponentMobility::Movable);
		LuzLlama->SetLightColor(FLinearColor(1.f, 0.55f, 0.2f));
		LuzLlama->SetAttenuationRadius(4000.f);
		LuzLlama->SetCastShadows(false);
		LuzLlama->SetupAttachment(Raiz);
		LuzLlama->RegisterComponent();
		LuzLlama->SetVisibility(false);
		for (int32 I = 0; I < BOCANADAS; ++I)
		{
			UMaterialInstanceDynamic* Mid = Base != nullptr ? UMaterialInstanceDynamic::Create(Base, Efectos) : nullptr;
			Humo.Add(Pieza(Esfera, Mid));
			HumoMat.Add(Mid);
			HumoEdad.Add(-1.f);
			HumoVel.Add(FVector::ZeroVector);
			HumoTam.Add(1.f);
			HumoVida.Add(VIDA_S);
			HumoGiro.Add(FRotator::ZeroRotator);
		}
		// una llama y una bocanada diminutas a la vista, para que el motor compile ya su material
		Llama->SetWorldScale3D(FVector(0.002f));
		Llama->SetWorldLocation(Dron->GetActorLocation());
		Llama->SetVisibility(true);
		Humo[0]->SetWorldScale3D(FVector(0.002f));
		Humo[0]->SetWorldLocation(Dron->GetActorLocation());
		Humo[0]->SetVisibility(true);
		bLlamaDePrueba = true;
	}
	// el tamano de todo va con el del dron (1 = un dron de 3,5 m de largo)
	const float K = Drones.IsValidIndex(Elegido) ? FMath::Clamp((float)Drones[Elegido].MedidasM.X / 3.5f, 0.35f, 2.5f) : 1.f;
	const FVector Adelante = Dron->GetActorForwardVector();
	const FVector Tobera = Dron->GetActorLocation() - Adelante * (Dron->Medidas.X * 0.5f) + Dron->GetActorUpVector() * (Dron->Medidas.Z * 0.2f);
	if (M.bCohete)
	{
		const float Tiembla = FMath::FRandRange(0.8f, 1.25f);
		bLlamaDePrueba = false;
		Llama->SetVisibility(true);
		Llama->SetWorldLocationAndRotation(Tobera - Adelante * (95.f * K * Tiembla), Dron->GetActorRotation());
		Llama->SetWorldScale3D(FVector(2.3f * K * Tiembla, 0.42f * K, 0.42f * K));
		LuzLlama->SetVisibility(true);
		LuzLlama->SetWorldLocation(Tobera - Adelante * (60.f * K));
		LuzLlama->SetIntensity(90000.f * K * Tiembla);
		// humo: varias bocanadas por cuadro, repartidas entre donde estaba la tobera y donde esta
		const FVector Desde = bCoheteAntes ? ToberaAntes : Tobera;
		const int32 N = FMath::Clamp(FMath::CeilToInt(FVector::Dist(Desde, Tobera) / (28.f * K)), 3, 22);
		for (int32 I = 0; I < N; ++I)
		{
			const int32 J = HumoSiguiente;
			HumoSiguiente = (HumoSiguiente + 1) % Humo.Num();
			HumoEdad[J] = 0.f;
			// cada bocanada es distinta: tamano, duracion, giro y dibujo del ruido
			HumoTam[J] = FMath::FRandRange(0.65f, 1.45f);
			HumoVida[J] = VIDA_S * FMath::FRandRange(0.6f, 1.f);
			HumoGiro[J] = FRotator(FMath::FRandRange(-25.f, 25.f), FMath::FRandRange(-25.f, 25.f), FMath::FRandRange(-25.f, 25.f));
			HumoVel[J] = -Adelante * FMath::FRandRange(500.f, 1500.f) + FMath::VRand() * 260.f;
			Humo[J]->SetWorldLocationAndRotation(FMath::Lerp(Desde, Tobera, (I + FMath::FRand()) / N) + FMath::VRand() * 22.f * K, FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0.f));
			Humo[J]->SetVisibility(true);
			if (HumoMat[J] != nullptr)
			{
				HumoMat[J]->SetVectorParameterValue(TEXT("Semilla"), FLinearColor(FMath::FRandRange(0.f, 40.f), FMath::FRandRange(0.f, 40.f), FMath::FRandRange(0.f, 40.f)));
				HumoMat[J]->SetScalarParameterValue(TEXT("Frecuencia"), FMath::FRandRange(1.0f, 1.7f));
			}
		}
	}
	else
	{
		if (bLlamaDePrueba)
		{
			Llama->SetWorldLocation(Dron->GetActorLocation());
		}
		else
		{
			Llama->SetVisibility(false);
		}
		LuzLlama->SetVisibility(false);
		if (bCoheteAntes && Dt > 1e-4f)
		{
			// se apago: el cohete vacio se suelta y cae con la velocidad que llevaba
			CoheteCayendoS = 0.f;
			CoheteVel = (Tobera - ToberaAntes) / Dt * 0.9f;
			CoheteSuelto->SetWorldLocationAndRotation(Tobera - Dron->GetActorUpVector() * 12.f * K, Dron->GetActorRotation() + FRotator(90.f, 0.f, 0.f));
			CoheteSuelto->SetWorldScale3D(FVector(0.16f * K, 0.16f * K, 0.75f * K));
			CoheteSuelto->SetVisibility(true);
		}
	}
	bCoheteAntes = M.bCohete;
	ToberaAntes = Tobera;
	if (CoheteCayendoS >= 0.f)
	{
		CoheteCayendoS += Dt;
		CoheteVel += FVector(0.f, 0.f, -981.f) * Dt;
		CoheteVel *= FMath::Exp(-0.25f * Dt);
		FVector P = CoheteSuelto->GetComponentLocation() + CoheteVel * Dt;
		const float Piso = DSCasa::T().GetLocation().Z + 10.f;
		if (P.Z <= Piso)
		{
			// queda tirado en el suelo
			P.Z = Piso;
			CoheteVel = FVector::ZeroVector;
			CoheteCayendoS = -1.f;
			CoheteSuelto->SetWorldRotation(FRotator(90.f, CoheteSuelto->GetComponentRotation().Yaw, 0.f));
		}
		else
		{
			CoheteSuelto->AddWorldRotation(FRotator(140.f * Dt, 0.f, 0.f));
		}
		CoheteSuelto->SetWorldLocation(P);
	}
	const float PisoHumo = DSCasa::T().GetLocation().Z;
	for (int32 J = 0; J < Humo.Num(); ++J)
	{
		if (HumoEdad[J] < 0.f)
		{
			continue;
		}
		HumoEdad[J] += Dt;
		const float F = HumoEdad[J] / HumoVida[J];
		if (F >= 1.f)
		{
			HumoEdad[J] = -1.f;
			Humo[J]->SetVisibility(false);
			continue;
		}
		// el chorro se frena enseguida; despues la bocanada sube despacio, se la lleva la brisa, crece y se aclara
		HumoVel[J] *= FMath::Exp(-2.4f * Dt);
		const float Radio = (0.35f + 1.55f * FMath::Sqrt(HumoEdad[J])) * HumoTam[J] * K * 50.f;
		FVector P = Humo[J]->GetComponentLocation() + (HumoVel[J] + FVector(35.f, 20.f, 30.f + 25.f * HumoTam[J])) * Dt;
		if (P.Z < PisoHumo + Radio * 0.45f)
		{
			// el chorro pega contra el suelo: no lo atraviesa, se abre hacia los lados
			P.Z = PisoHumo + Radio * 0.45f;
			HumoVel[J].Z = FMath::Max(HumoVel[J].Z, 0.f);
		}
		Humo[J]->SetWorldLocation(P);
		Humo[J]->AddWorldRotation(HumoGiro[J] * Dt);
		Humo[J]->SetWorldScale3D(FVector(Radio / 50.f));
		if (HumoMat[J] != nullptr)
		{
			// recien salida va encendida por la llama; luego blanco sucio, mas gris cuanto mas vieja
			const float Calor = FMath::Clamp(1.f - HumoEdad[J] / 0.22f, 0.f, 1.f);
			const float Gris = FMath::Lerp(0.95f, 0.72f, F);
			HumoMat[J]->SetVectorParameterValue(TEXT("Color"), FLinearColor(Gris + 7.f * Calor, Gris * 0.99f + 2.6f * Calor, Gris * 0.97f + 0.4f * Calor));
			// (aparece en un instante y se va deshaciendo; el ruido del material la deja en jirones)
			HumoMat[J]->SetScalarParameterValue(TEXT("Opacidad"), 0.85f * FMath::Min(1.f, HumoEdad[J] / 0.08f) * FMath::Pow(1.f - F, 1.3f));
		}
	}
}

void ADSPawn::PonerCarro(const FDSMuestra& M, float Dt)
{
	// Un bastidor con tres ruedas (dos atras, una delante) a la medida del dron. Mientras el dron va encima, el
	// carro lo sigue; cuando despega, sigue rodando solo y se frena.
	const bool bHay = bEnPista && M.CarroAltoM > 0.05 && Drones.IsValidIndex(Elegido) && Dron != nullptr;
	if (!bHay)
	{
		if (Carro != nullptr)
		{
			Carro->SetActorHiddenInGame(true);
		}
		return;
	}
	const FVector Med = Drones[Elegido].MedidasM * 100.0;
	const float Alto = (float)M.CarroAltoM * 100.f;
	const float Largo = (float)Med.X * 0.42f, Via = FMath::Clamp((float)Med.Y * 0.22f, 50.f, 260.f);
	const float Rueda = FMath::Clamp(Alto * 0.42f, 18.f, 60.f);
	if (Carro == nullptr)
	{
		Carro = GetWorld()->SpawnActor<AActor>();
		USceneComponent* Raiz = NewObject<USceneComponent>(Carro, TEXT("Raiz"));
		Carro->SetRootComponent(Raiz);
		Raiz->RegisterComponent();
		UStaticMesh* Cubo = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		UStaticMesh* Cilindro = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		UMaterialInstanceDynamic* Naranja = Base != nullptr ? UMaterialInstanceDynamic::Create(Base, Carro) : nullptr;
		UMaterialInstanceDynamic* Goma = Base != nullptr ? UMaterialInstanceDynamic::Create(Base, Carro) : nullptr;
		if (Naranja != nullptr && Goma != nullptr)
		{
			Naranja->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.75f, 0.24f, 0.03f));
			Goma->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.02f, 0.02f, 0.02f));
		}
		// 0-2: largueros y travesano; 3-5: patas; 6-8: ruedas; 9-10: cunas donde apoya el dron
		for (int32 I = 0; I < 11; ++I)
		{
			const bool bRueda = I >= 6 && I <= 8;
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Carro);
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(bRueda ? Cilindro : Cubo);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			if (Naranja != nullptr)
			{
				C->SetMaterial(0, bRueda ? Goma : Naranja);
			}
			C->SetupAttachment(Raiz);
			C->RegisterComponent();
			PiezasCarro.Add(C);
		}
		CarroPuesto = FVector2D::ZeroVector;
	}
	Carro->SetActorHiddenInGame(false);
	if (PiezasCarro.Num() < 11)
	{
		return;
	}
	if (!CarroPuesto.Equals(FVector2D(Largo, Alto), 0.5))
	{
		CarroPuesto = FVector2D(Largo, Alto);
		const float Viga = FMath::Clamp(Alto * 0.09f, 5.f, 14.f);
		const float ZBast = Rueda + Viga;                    // el bastidor, justo encima de las ruedas
		const float X0 = -Largo * 0.5f, X1 = Largo * 0.5f;
		for (int32 K = 0; K < 2; ++K)
		{
			const float Y = (K == 0 ? -1.f : 1.f) * Via * 0.5f;
			PiezasCarro[K]->SetRelativeLocation(FVector(0.f, Y, ZBast));
			PiezasCarro[K]->SetRelativeScale3D(FVector(Largo / 100.f, Viga / 100.f, Viga / 100.f));
			// rueda trasera y su pata
			PiezasCarro[6 + K]->SetRelativeLocationAndRotation(FVector(X0 * 0.8f, Y, Rueda * 0.5f), FRotator(0.f, 0.f, 90.f));
			PiezasCarro[6 + K]->SetRelativeScale3D(FVector(Rueda / 100.f, Rueda / 100.f, Rueda * 0.35f / 100.f));
			PiezasCarro[3 + K]->SetRelativeLocation(FVector(X0 * 0.8f, Y, (ZBast + Rueda * 0.5f) * 0.5f));
			PiezasCarro[3 + K]->SetRelativeScale3D(FVector(Viga / 100.f, Viga / 100.f, (ZBast - Rueda * 0.5f) / 100.f));
			// cuna: del bastidor a la panza
			const float XC = K == 0 ? X0 * 0.55f : X1 * 0.55f;
			PiezasCarro[9 + K]->SetRelativeLocation(FVector(XC, 0.f, (ZBast + Alto) * 0.5f));
			PiezasCarro[9 + K]->SetRelativeScale3D(FVector(Viga / 100.f, Via / 100.f, FMath::Max(Alto - ZBast, 2.f) / 100.f));
		}
		PiezasCarro[2]->SetRelativeLocation(FVector(X1 * 0.9f, 0.f, ZBast));
		PiezasCarro[2]->SetRelativeScale3D(FVector(Viga / 100.f, Via / 100.f, Viga / 100.f));
		// rueda de morro y su pata
		PiezasCarro[8]->SetRelativeLocationAndRotation(FVector(X1 * 0.9f, 0.f, Rueda * 0.5f), FRotator(0.f, 0.f, 90.f));
		PiezasCarro[8]->SetRelativeScale3D(FVector(Rueda / 100.f, Rueda / 100.f, Rueda * 0.35f / 100.f));
		PiezasCarro[5]->SetRelativeLocation(FVector(X1 * 0.9f, 0.f, (ZBast + Rueda * 0.5f) * 0.5f));
		PiezasCarro[5]->SetRelativeScale3D(FVector(Viga / 100.f, Viga / 100.f, (ZBast - Rueda * 0.5f) / 100.f));
	}
	if (M.bEnCarro)
	{
		// bajo el dron, sobre el suelo
		const FVector P = Dron->GetActorLocation() - FVector(0.f, 0.f, Alto);
		if (Dt > 1e-4f && !CarroAntes.IsZero())
		{
			CarroVel = (P - CarroAntes) / Dt;
			CarroVel.Z = 0.f;
		}
		CarroAntes = P;
		Carro->SetActorLocationAndRotation(P, FRotator(0.f, Dron->GetActorRotation().Yaw, 0.f));
	}
	else if (!CarroVel.IsNearlyZero(5.0))
	{
		// suelto: sigue rodando y frena (4 m/s2)
		const double V = CarroVel.Size();
		CarroVel *= FMath::Max(0.0, V - 400.0 * Dt) / V;
		Carro->AddActorWorldOffset(CarroVel * Dt);
		CarroAntes = FVector::ZeroVector;
	}
}

#include "DSGameMode.h"

#include "DSCasa.h"
#include "DSPawn.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"

ADSGameMode::ADSGameMode()
{
	DefaultPawnClass = ADSPawn::StaticClass();
	HUDClass = ADSHud::StaticClass();
}

void ADSGameMode::BeginPlay()
{
	Super::BeginPlay();
	float Segundos = 0.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("captura="), Segundos))
	{
		GetWorldTimerManager().SetTimer(Temporizador, this, &ADSGameMode::Capturar, FMath::Max(Segundos, 0.5f), false);
	}
}

void ADSGameMode::Capturar()
{
	FString Nombre = TEXT("dronesim");
	FParse::Value(FCommandLine::Get(), TEXT("capturanombre="), Nombre);
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots") / (Nombre + TEXT(".png")), /*bShowUI=*/true, /*bAddFilenameSuffix=*/false);
	GetWorldTimerManager().SetTimer(Temporizador, this, &ADSGameMode::Salir, 1.5f, false);
}

void ADSGameMode::Salir()
{
	FGenericPlatformMisc::RequestExit(false);
}

namespace
{
	const FLinearColor Blanco(1.f, 1.f, 1.f, 0.95f), Verde(0.35f, 1.f, 0.5f, 0.95f), Ambar(1.f, 0.75f, 0.15f, 0.95f), Rojo(1.f, 0.2f, 0.15f, 0.95f);
	const FLinearColor Tenue(1.f, 1.f, 1.f, 0.6f);

	/** Dibujo en unidades de una pantalla de 1080 de alto (K las pasa a pixeles). */
	struct FLienzo
	{
		UCanvas* Canvas;
		UFont* Fuente;
		float K, AnchoRef;

		/** Alinea: 0 izquierda, 1 centro, 2 derecha. */
		void Texto(const FString& T, float X, float Y, float Escala, const FLinearColor& C, int32 Alinea = 0) const
		{
			float W = 0.f, H = 0.f;
			Canvas->StrLen(Fuente, T, W, H);
			const float E = Escala * K * 1.2f;
			const float X0 = X * K - (Alinea == 1 ? W * E * 0.5f : Alinea == 2 ? W * E : 0.f);
			Canvas->SetDrawColor(FColor(0, 0, 0, 170));
			Canvas->DrawText(Fuente, T, X0 + 1.5f * K, Y * K + 1.5f * K, E, E);
			Canvas->SetDrawColor(C.ToFColor(true));
			Canvas->DrawText(Fuente, T, X0, Y * K, E, E);
		}
		float AnchoTexto(const FString& T, float Escala) const
		{
			float W = 0.f, H = 0.f;
			Canvas->StrLen(Fuente, T, W, H);
			return W * Escala * 1.2f;
		}
		void Caja(float X, float Y, float W, float H, const FLinearColor& C) const
		{
			Canvas->SetDrawColor(C.ToFColor(true));
			Canvas->DrawTile(Canvas->DefaultTexture, X * K, Y * K, W * K, H * K, 0, 0, 1, 1);
		}
		void Linea(float X1, float Y1, float X2, float Y2, const FLinearColor& C, float Grosor = 2.f) const
		{
			Canvas->K2_DrawLine(FVector2D(X1 * K, Y1 * K), FVector2D(X2 * K, Y2 * K), Grosor * K, C);
		}
		/** Un tramo entre dos puntos del mundo (si los dos estan delante de la camara). */
		void Tramo(const FVector& A, const FVector& B, const FLinearColor& C, float Grosor) const
		{
			const FVector Pa = Canvas->Project(A), Pb = Canvas->Project(B);
			if (Pa.Z > 0.f && Pb.Z > 0.f)
			{
				Canvas->K2_DrawLine(FVector2D(Pa.X, Pa.Y), FVector2D(Pb.X, Pb.Y), Grosor * K, C);
			}
		}
		void Aro(const FVector& Centro, const FVector& U, const FVector& V, float Radio, const FLinearColor& C, float Grosor) const
		{
			const int32 N = 28;
			FVector Antes = Centro + U * Radio;
			for (int32 I = 1; I <= N; ++I)
			{
				const float A = 2.f * PI * I / N;
				const FVector P = Centro + (U * FMath::Cos(A) + V * FMath::Sin(A)) * Radio;
				Tramo(Antes, P, C, Grosor);
				Antes = P;
			}
		}
	};

	/** Eleccion de dron: la lista por categorias a la izquierda y la ficha del elegido abajo a la derecha. */
	void DibujarMenu(const FLienzo& L, const ADSPawn& P)
	{
		const float AltoFila = 34.f, X0 = 48.f, AnchoLista = 640.f;
		L.Caja(0.f, 0.f, AnchoLista + 60.f, 1080.f, FLinearColor(0.f, 0.f, 0.f, 0.62f));
		L.Texto(TEXT("DRONESIM"), X0, 34.f, 2.6f, Blanco);
		L.Texto(TEXT("ELIGE TU DRON"), X0, 96.f, 1.2f, Ambar);
		// filas: un titulo por categoria y debajo sus drones; se desplaza para que el elegido quede a la vista
		struct FFila { int32 Indice; FString Texto; };
		TArray<FFila> Filas;
		int32 FilaElegida = 0;
		FString Cat;
		for (int32 I = 0; I < P.Drones.Num(); ++I)
		{
			if (P.Drones[I].Categoria != Cat)
			{
				Cat = P.Drones[I].Categoria;
				Filas.Add({ -1, Cat.ToUpper() });
			}
			if (I == P.Elegido)
			{
				FilaElegida = Filas.Num();
			}
			Filas.Add({ I, P.Drones[I].Nombre });
		}
		const int32 Visibles = 23;
		const int32 Primera = FMath::Clamp(FilaElegida - Visibles / 2, 0, FMath::Max(0, Filas.Num() - Visibles));
		for (int32 F = Primera; F < Filas.Num() && F < Primera + Visibles; ++F)
		{
			const float Y = 150.f + (F - Primera) * AltoFila;
			if (Filas[F].Indice < 0)
			{
				L.Texto(Filas[F].Texto.Left(52), X0, Y + 8.f, 0.85f, FLinearColor(0.35f, 0.75f, 1.f, 0.95f));
				continue;
			}
			const bool bEl = Filas[F].Indice == P.Elegido;
			if (bEl)
			{
				L.Caja(X0 - 12.f, Y - 2.f, AnchoLista, AltoFila - 2.f, FLinearColor(1.f, 0.75f, 0.15f, 0.22f));
				L.Caja(X0 - 12.f, Y - 2.f, 5.f, AltoFila - 2.f, Ambar);
			}
			L.Texto(Filas[F].Texto.Left(46), X0 + 14.f, Y + 2.f, 1.15f, bEl ? Blanco : FLinearColor(1.f, 1.f, 1.f, 0.72f));
		}
		if (Primera + Visibles < Filas.Num())
		{
			L.Texto(TEXT("..."), X0 + 14.f, 150.f + Visibles * AltoFila, 1.15f, Tenue);
		}
		L.Texto(FString::Printf(TEXT("%d de %d"), P.Elegido + 1, P.Drones.Num()), AnchoLista + 30.f, 100.f, 1.0f, Tenue, 2);
		L.Texto(TEXT("ARRIBA / ABAJO  elegir      IZQUIERDA / DERECHA  categoria      ENTER  volar"), X0, 1030.f, 0.9f, Tenue);
		// escenario (Tab lo cambia, si el contenido de la base esta en el proyecto)
		L.Texto(TEXT("ESCENARIO"), X0, 980.f, 0.85f, FLinearColor(0.35f, 0.75f, 1.f, 0.95f));
		L.Texto(P.bReal ? TEXT("Base Aerea Mariscal Sucre, Maracay") : TEXT("Campo de entrenamiento"), X0 + 130.f, 974.f, 1.15f, Blanco);
		L.Texto(TEXT("TAB  cambiar"), AnchoLista + 30.f, 980.f, 0.9f, Tenue, 2);
		// ficha
		if (P.Drones.IsValidIndex(P.Elegido))
		{
			const FDSDronInfo& D = P.Drones[P.Elegido];
			const float Xr = L.AnchoRef - 48.f;
			L.Texto(D.Nombre.Left(60), Xr, 880.f, 2.0f, Blanco, 2);
			L.Texto(FString::Printf(TEXT("%.0f x %.0f x %.0f cm"), D.MedidasM.X * 100.0, D.MedidasM.Y * 100.0, D.MedidasM.Z * 100.0), Xr, 938.f, 1.2f, Ambar, 2);
			if (!D.Licencia.IsEmpty())
			{
				L.Texto(FString::Printf(TEXT("Modelo 3D: %s  (%s)"), *D.Autor, *D.Licencia), Xr, 976.f, 1.0f, Tenue, 2);
			}
		}
		if (!P.bHayDatos)
		{
			L.Texto(TEXT("ESPERANDO AL MODELO DE VUELO..."), L.AnchoRef - 48.f, 40.f, 1.0f, Ambar, 2);
		}
	}

	/** La pantalla del operador en vuelo. */
	void DibujarVuelo(const FLienzo& L, const ADSPawn& P)
	{
		const FDSMuestra& M = P.Actual;
		const bool bCamara = P.Vista == 0;
		const float AnchoRef = L.AnchoRef, Cx = AnchoRef * 0.5f;
		const FVector Ex(1.f, 0.f, 0.f), Ey(0.f, 1.f, 0.f), Ez(0.f, 0.f, 1.f);
		// marcas del ejercicio, en alambre sobre la imagen (se ve a traves de ellas)
		for (const FDSMarca& Mm : M.Marcas)
		{
			const bool bGris = Mm.Tipo == 1 || Mm.Tipo == 4;
			const FLinearColor C = bGris ? FLinearColor(0.8f, 0.8f, 0.8f, 0.45f) : Mm.Tipo == 3 ? FLinearColor(1.f, 0.15f, 0.1f, 0.95f) : FLinearColor(1.f, 0.75f, 0.1f, 0.95f);
			const float G = bGris ? 1.5f : 2.5f;
			const FVector Pos = Mm.Pos + Ez * ADSPawn::ALTO_PLATAFORMA;
			if (Mm.Tipo == 2 || Mm.Tipo == 4)
			{
				const FVector S = Pos + Ez * 4.f;
				L.Aro(S, Ex, Ey, Mm.RadioCm, C, G);
				L.Tramo(S - Ex * 30.f, S + Ex * 30.f, C, G);
				L.Tramo(S - Ey * 30.f, S + Ey * 30.f, C, G);
			}
			else
			{
				L.Aro(Pos, Ex, Ey, Mm.RadioCm, C, G);
				L.Aro(Pos, Ex, Ez, Mm.RadioCm, C, G);
				L.Aro(Pos, Ey, Ez, Mm.RadioCm, C, G);
				if (!bGris && Mm.Tipo != 3 && Pos.Z > Mm.RadioCm)
				{
					// una linea hasta el suelo: ayuda a ver a que distancia esta
					L.Tramo(Pos - Ez * Mm.RadioCm, FVector(Pos.X, Pos.Y, DSCasa::T().GetLocation().Z), FLinearColor(1.f, 0.75f, 0.1f, 0.4f), 1.2f);
				}
			}
		}
		if (M.CasaM > 25.0)
		{
			const FVector Pc = L.Canvas->Project(DSCasa::T().TransformPosition(FVector(0.f, 0.f, 150.f)));
			if (Pc.Z > 0.f && Pc.X > 0.f && Pc.X < L.Canvas->SizeX && Pc.Y > 80.f * L.K && Pc.Y < L.Canvas->SizeY - 100.f * L.K)
			{
				const float X = Pc.X / L.K, Y = Pc.Y / L.K;
				L.Linea(X - 10.f, Y - 14.f, X, Y, Verde, 2.5f);
				L.Linea(X + 10.f, Y - 14.f, X, Y, Verde, 2.5f);
				L.Linea(X - 10.f, Y - 14.f, X + 10.f, Y - 14.f, Verde, 2.5f);
				L.Texto(TEXT("CASA"), X, Y - 42.f, 1.0f, Verde, 1);
			}
		}
		// franjas oscuras arriba y abajo para que se lea sobre cualquier fondo
		L.Caja(0.f, 0.f, AnchoRef, 74.f, FLinearColor(0.f, 0.f, 0.f, 0.38f));
		L.Caja(0.f, 1080.f - 96.f, AnchoRef, 96.f, FLinearColor(0.f, 0.f, 0.f, 0.38f));
		// arriba a la izquierda: modo de vuelo y punto de paso
		const bool bAccidente = M.Modo == TEXT("ACCIDENTE");
		L.Texto(M.Modo.IsEmpty() ? TEXT("SIN DATOS") : *M.Modo, 36.f, 18.f, 1.9f, bAccidente || M.Modo.IsEmpty() ? Rojo : M.Modo.Contains(TEXT("ATTI")) ? Ambar : Verde);
		if (M.Modo == TEXT("MISION") && M.WpTotal > 0)
		{
			L.Texto(FString::Printf(TEXT("PUNTO %d/%d   %.0f m"), M.Wp, M.WpTotal, M.WpM), 300.f, 24.f, 1.45f, Blanco);
		}
		const bool bParpadea = FMath::Fmod(FPlatformTime::Seconds(), 1.0) < 0.6;
		// ejercicio en curso: nombre, lo que hay que hacer ahora y, al terminar, el resultado
		if (!M.Ej.IsEmpty())
		{
			L.Texto(M.Ej, 36.f, 88.f, 1.15f, Blanco);
		}
		if (M.Fin != 0)
		{
			L.Caja(Cx - 430.f, 300.f, 860.f, 120.f, FLinearColor(0.f, 0.f, 0.f, 0.6f));
			L.Texto(M.Linea, Cx, 318.f, 2.6f, M.Fin == 1 ? Verde : Rojo, 1);
			L.Texto(TEXT("EL INSTRUCTOR ELIGE EL SIGUIENTE EJERCICIO"), Cx, 384.f, 1.0f, Tenue, 1);
		}
		else if (!M.Linea.IsEmpty())
		{
			L.Texto(M.Linea, Cx, 132.f, 1.5f, Ambar, 1);
		}
		// avisos (bateria, senal, GPS, viento, motor): en rojo y parpadeando
		if (!M.Aviso.IsEmpty())
		{
			const float An = L.AnchoTexto(M.Aviso, 1.7f) + 60.f;
			L.Caja(Cx - An * 0.5f, 186.f, An, 52.f, FLinearColor(0.55f, 0.f, 0.f, bParpadea ? 0.8f : 0.45f));
			L.Texto(M.Aviso, Cx, 194.f, 1.7f, Blanco, 1);
		}
		if (M.bCongelado)
		{
			L.Caja(Cx - 330.f, 470.f, 660.f, 60.f, FLinearColor(0.f, 0.f, 0.f, 0.6f));
			L.Texto(TEXT("CONGELADO POR EL INSTRUCTOR"), Cx, 482.f, 1.6f, Ambar, 1);
		}
		// arriba en el centro: cinta de rumbo (10 grados cada 60 unidades); 0 es "adelante" desde la casa
		const double Rumbo = FMath::Fmod(M.Rumbo + 720.0, 360.0);
		for (int32 G = -40; G <= 40; ++G)
		{
			const int32 Marca = FMath::RoundToInt((float)Rumbo) + G;
			if (Marca % 5 != 0)
			{
				continue;
			}
			const float X = Cx + (float)(Marca - Rumbo) * 6.f;
			const int32 N = ((Marca % 360) + 360) % 360;
			const bool bGrande = N % 30 == 0;
			L.Linea(X, bGrande ? 40.f : 50.f, X, 62.f, Blanco, bGrande ? 2.f : 1.2f);
			if (bGrande)
			{
				const TCHAR* Cardinal = N == 0 ? TEXT("N") : N == 90 ? TEXT("E") : N == 180 ? TEXT("S") : N == 270 ? TEXT("O") : nullptr;
				L.Texto(Cardinal != nullptr ? FString(Cardinal) : FString::Printf(TEXT("%d"), N), X, 12.f, 1.15f, Cardinal != nullptr ? Ambar : Blanco, 1);
			}
		}
		L.Linea(Cx, 62.f, Cx - 9.f, 76.f, Ambar, 2.5f);
		L.Linea(Cx, 62.f, Cx + 9.f, 76.f, Ambar, 2.5f);
		L.Texto(FString::Printf(TEXT("%03.0f°"), Rumbo), Cx, 80.f, 1.6f, Blanco, 1);
		// arriba a la derecha: senal del mando, tiempo, satelites y bateria
		const int32 Seg = (int32)M.TVuelo;
		if (bParpadea && bCamara)
		{
			L.Caja(AnchoRef - 600.f, 27.f, 18.f, 18.f, Rojo);
		}
		L.Texto(FString::Printf(TEXT("RC %.0f"), M.Senal), AnchoRef - 710.f, 22.f, 1.45f, M.Senal < 30.0 ? Rojo : Blanco);
		L.Texto(FString::Printf(TEXT("%s %02d:%02d"), bCamara ? TEXT("REC") : TEXT("T"), Seg / 60, Seg % 60), AnchoRef - 572.f, 22.f, 1.45f, Blanco);
		L.Texto(FString::Printf(TEXT("SAT %d"), M.Sats), AnchoRef - 360.f, 22.f, 1.45f, M.Sats < 6 ? Rojo : Blanco);
		const float Bat = FMath::Clamp((float)M.Bateria, 0.f, 100.f);
		const FLinearColor ColorBat = Bat > 30.f ? Verde : Bat > 15.f ? Ambar : Rojo;
		L.Caja(AnchoRef - 232.f, 22.f, 74.f, 30.f, FLinearColor(1.f, 1.f, 1.f, 0.9f));
		L.Caja(AnchoRef - 229.f, 25.f, 68.f, 24.f, FLinearColor(0.f, 0.f, 0.f, 0.85f));
		L.Caja(AnchoRef - 227.f, 27.f, 64.f * Bat / 100.f, 20.f, ColorBat);
		L.Caja(AnchoRef - 158.f, 30.f, 6.f, 14.f, FLinearColor(1.f, 1.f, 1.f, 0.9f));
		L.Texto(FString::Printf(TEXT("%.0f %%"), Bat), AnchoRef - 36.f, 20.f, 1.6f, ColorBat, 2);
		// que teclas sirven ahora
		const bool bAla = !M.Tipo.IsEmpty() && M.Tipo != TEXT("multirrotor");
		if (bAla)
		{
			if (M.Modo == TEXT("ARMADO") || M.Modo == TEXT("EN TIERRA"))
			{
				L.Texto(TEXT("T  DESPEGAR        M  MISION AUTOMATICA        C  VISTA        ESC  CAMBIAR DE DRON"), Cx, 880.f, 1.3f, Ambar, 1);
			}
			else if (M.Modo == TEXT("MANUAL"))
			{
				L.Texto(TEXT("FLECHAS  ALABEO Y MORRO      W / S  VELOCIDAD      G  ESPERA EN CIRCULO      H  REGRESO      L  ATERRIZAR      M  MISION"), Cx, 940.f, 1.0f, Tenue, 1);
			}
			else if (M.Modo != TEXT("ACCIDENTE"))
			{
				L.Texto(TEXT("VUELO AUTOMATICO: AL MOVER LAS FLECHAS TOMAS EL MANDO"), Cx, 940.f, 1.0f, Tenue, 1);
			}
		}
		else if (M.Modo == TEXT("ARMADO") || M.Modo == TEXT("EN TIERRA"))
		{
			L.Texto(TEXT("T  DESPEGAR        M  MISION AUTOMATICA        C  VISTA        ESC  CAMBIAR DE DRON"), Cx, 880.f, 1.3f, Ambar, 1);
		}
		else if (M.Modo.StartsWith(TEXT("MANUAL")))
		{
			L.Texto(TEXT("H  VOLVER A CASA      L  ATERRIZAR      M  MISION      G  GPS / ATTI      C  VISTA"), Cx, 940.f, 1.1f, Tenue, 1);
		}
		if (!bCamara)
		{
			L.Texto(P.Vista == 1 ? TEXT("VISTA DEL OPERADOR") : TEXT("VISTA EXTERIOR"), AnchoRef - 36.f, 88.f, 1.0f, Tenue, 2);
		}
		else
		{
			// reticula de la camara (cuatro esquinas y una cruz pequena)
			const float Cy = 540.f, R = 70.f, Lr = 22.f;
			for (int32 Sx = -1; Sx <= 1; Sx += 2)
			{
				for (int32 Sy = -1; Sy <= 1; Sy += 2)
				{
					L.Linea(Cx + Sx * R, Cy + Sy * R, Cx + Sx * (R - Lr), Cy + Sy * R, Blanco);
					L.Linea(Cx + Sx * R, Cy + Sy * R, Cx + Sx * R, Cy + Sy * (R - Lr), Blanco);
				}
			}
			L.Linea(Cx - 9.f, Cy, Cx + 9.f, Cy, Blanco, 1.5f);
			L.Linea(Cx, Cy - 9.f, Cx, Cy + 9.f, Blanco, 1.5f);
		}
		// abajo: distancia a casa y altura; velocidades; el dron y la camara
		L.Texto(TEXT("D"), 40.f, 1080.f - 78.f, 1.3f, Ambar);
		L.Texto(FString::Printf(TEXT("%.0f m"), M.CasaM), 76.f, 1080.f - 86.f, 2.1f, Blanco);
		L.Texto(TEXT("H"), 300.f, 1080.f - 78.f, 1.3f, Ambar);
		L.Texto(FString::Printf(TEXT("%.1f m"), M.AltoM), 336.f, 1080.f - 86.f, 2.1f, Blanco);
		if (bAla)
		{
			// ala fija: la velocidad respecto al aire, y la que pide el operador
			L.Texto(TEXT("VEL"), Cx - 270.f, 1080.f - 78.f, 1.3f, Ambar);
			L.Texto(FString::Printf(TEXT("%.0f km/h"), M.VelAire * 3.6), Cx - 200.f, 1080.f - 86.f, 2.1f, Blanco);
		}
		else
		{
			L.Texto(TEXT("VH"), Cx - 250.f, 1080.f - 78.f, 1.3f, Ambar);
			L.Texto(FString::Printf(TEXT("%.1f m/s"), M.VelMs), Cx - 200.f, 1080.f - 86.f, 2.1f, Blanco);
		}
		L.Texto(TEXT("VV"), Cx + 40.f, 1080.f - 78.f, 1.3f, Ambar);
		L.Texto(FString::Printf(TEXT("%+.1f m/s"), M.VzMs), Cx + 90.f, 1080.f - 86.f, 2.1f, Blanco);
		if (P.Drones.IsValidIndex(P.Elegido))
		{
			L.Texto(P.Drones[P.Elegido].Nombre.Left(34), AnchoRef - 36.f, 1080.f - 88.f, 1.3f, Blanco, 2);
		}
		L.Texto(FString::Printf(TEXT("CAM %.0f°"), M.Gimbal), AnchoRef - 36.f, 1080.f - 50.f, 1.3f, Blanco, 2);
	}
}

void ADSHud::DrawHUD()
{
	Super::DrawHUD();
	const ADSPawn* P = Cast<ADSPawn>(GetOwningPawn());
	UFont* Fuente = GEngine ? GEngine->GetLargeFont() : nullptr;
	if (Canvas == nullptr || P == nullptr || Fuente == nullptr || FParse::Param(FCommandLine::Get(), TEXT("sinpantalla")))
	{
		return;
	}
	const FLienzo L{ Canvas, Fuente, Canvas->SizeY / 1080.f, Canvas->SizeX / (Canvas->SizeY / 1080.f) };
	if (P->bMenu)
	{
		DibujarMenu(L, *P);
	}
	else
	{
		DibujarVuelo(L, *P);
	}
}

#include "Mundo/DSMEscenario.h"

#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	TSharedPtr<FJsonObject> LeerJson(const FString& Ruta)
	{
		FString Texto;
		TSharedPtr<FJsonObject> Obj;
		if (!FFileHelper::LoadFileToString(Texto, *Ruta) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Texto), Obj))
		{
			return nullptr;
		}
		return Obj;
	}

	// metros por grado (las mismas que ADSMVistaPawn::AMundo)
	double MetrosLat(double Lat)
	{
		const double R = FMath::DegreesToRadians(Lat);
		return 111132.92 - 559.82 * FMath::Cos(2 * R) + 1.175 * FMath::Cos(4 * R);
	}

	double MetrosLon(double Lat)
	{
		const double R = FMath::DegreesToRadians(Lat);
		return 111412.84 * FMath::Cos(R) - 93.5 * FMath::Cos(3 * R);
	}

	TArray<FDSMEscenario> Cargar()
	{
		TArray<FDSMEscenario> Out;
		const TSharedPtr<FJsonObject> Raiz = LeerJson(FPaths::ProjectContentDir() / TEXT("Data/escenarios.json"));
		if (Raiz.IsValid())
		{
			for (const TSharedPtr<FJsonValue>& V : Raiz->GetArrayField(TEXT("escenarios")))
			{
				const TSharedPtr<FJsonObject> E = V->AsObject();
				FDSMEscenario S;
				S.Id = E->GetStringField(TEXT("id"));
				S.Codigo = E->GetStringField(TEXT("codigo"));
				S.Nombre = E->GetStringField(TEXT("nombre"));
				S.Mapa = E->GetStringField(TEXT("mapa"));
				S.Lugar = E->GetStringField(TEXT("lugar"));
				S.Zona = E->GetStringField(TEXT("zona"));
				S.Objetos = E->GetStringField(TEXT("objetos"));
				const TArray<TSharedPtr<FJsonValue>>* Pistas = nullptr;
				if (E->TryGetArrayField(TEXT("pistas"), Pistas))
				{
					for (const TSharedPtr<FJsonValue>& P : *Pistas)
					{
						const TArray<TSharedPtr<FJsonValue>>& C = P->AsArray();
						if (C.Num() == 4)
						{
							S.Pistas.Add({ FVector2D(C[0]->AsNumber(), C[1]->AsNumber()), FVector2D(C[2]->AsNumber(), C[3]->AsNumber()) });
						}
					}
				}
				const TArray<TSharedPtr<FJsonValue>>* Losas = nullptr;
				if (E->TryGetArrayField(TEXT("losas"), Losas))
				{
					for (const TSharedPtr<FJsonValue>& P : *Losas)
					{
						const TArray<TSharedPtr<FJsonValue>>& C = P->AsArray();
						if (C.Num() == 5)
						{
							FDSMEscenario::FLosa Lo;
							Lo.A = FVector2D(C[0]->AsNumber(), C[1]->AsNumber());
							Lo.B = FVector2D(C[2]->AsNumber(), C[3]->AsNumber());
							Lo.AnchoM = (float)C[4]->AsNumber();
							S.Losas.Add(Lo);
						}
					}
				}
				const TSharedPtr<FJsonObject> L = LeerJson(S.CarpetaLugar() / TEXT("lugar.json"));
				if (!L.IsValid())
				{
					UE_LOG(LogTemp, Warning, TEXT("DRONESIM-ESCENARIO %s: falta %s/lugar.json"), *S.Id, *S.CarpetaLugar());
					continue;
				}
				const TSharedPtr<FJsonObject> Z = L->GetObjectField(TEXT("zona3d"));
				const TArray<TSharedPtr<FJsonValue>>& Centro = Z->GetArrayField(TEXT("centro"));
				S.CentroZona = FVector2D(Centro[0]->AsNumber(), Centro[1]->AsNumber());
				double EscalaPlano = 1.0;
				Z->TryGetNumberField(TEXT("escala_plano"), EscalaPlano);
				FParse::Value(FCommandLine::Get(), TEXT("dsceldasescala="), EscalaPlano);     // (para probar)
				S.EscalaPlanoZona = (float)EscalaPlano;
				S.ExtensionZonaM = (float)(Z->GetNumberField(TEXT("extension_m")) * EscalaPlano);
				S.AlturaLugarM = L->GetNumberField(TEXT("altura_puesto_m"));
				S.Z0m = S.AlturaLugarM + Z->GetNumberField(TEXT("dz_m"));
				const double LatL = L->GetNumberField(TEXT("lat")), LonL = L->GetNumberField(TEXT("lon"));
				// centro en ejes del lugar: X este, Y sur
				S.Lat0 = LatL - S.CentroZona.Y / MetrosLat(LatL);
				S.Lon0 = LonL + S.CentroZona.X / MetrosLon(LatL);
				UE_LOG(LogTemp, Log, TEXT("DRONESIM-ESCENARIO %s (%s): origen %.6f, %.6f a %.1f m"), *S.Codigo, *S.Mapa, S.Lat0, S.Lon0, S.Z0m);
				Out.Add(S);
			}
		}
		if (Out.Num() == 0)
		{
			// sin datos: el SVBS de siempre, para que la vista arranque igual
			FDSMEscenario S;
			S.Id = TEXT("svbs");
			S.Codigo = TEXT("SVBS");
			S.Mapa = TEXT("/Game/Mapas/SVBS");
			S.Lugar = TEXT("maracay_sucre");
			S.Zona = TEXT("basesucre");
			S.Objetos = TEXT("/Game/Venezuela/Biblioteca/BaseSucre/biblioteca/StaticMeshes");
			S.Lat0 = 10.249978;
			S.Lon0 = -67.649422;
			S.Z0m = 432.9;
			Out.Add(S);
		}
		return Out;
	}
}

FString FDSMEscenario::CarpetaLugar() const
{
	return FPaths::ProjectContentDir() / TEXT("Data/lugares") / Lugar;
}

FString FDSMEscenario::CarpetaZona() const
{
	return FPaths::ProjectContentDir() / TEXT("Data/zonas") / Zona;
}

const TArray<FDSMEscenario>& FDSMEscenario::Todos()
{
	static const TArray<FDSMEscenario> Lista = Cargar();
	return Lista;
}

const FDSMEscenario& FDSMEscenario::DelMundo(const UWorld* Mundo)
{
	const TArray<FDSMEscenario>& L = Todos();
	if (Mundo != nullptr)
	{
		// UWorld::GetMapName da "SVFM" (o "UEDPIE_0_SVFM" jugando en el editor)
		const FString Nombre = Mundo->GetMapName();
		for (const FDSMEscenario& S : L)
		{
			if (Nombre.EndsWith(FPaths::GetBaseFilename(S.Mapa)))
			{
				return S;
			}
		}
	}
	return L[0];
}

double FDSMEscenario::DistanciaKm(double Lat1, double Lon1, double Lat2, double Lon2)
{
	const double Lat = (Lat1 + Lat2) * 0.5;
	return FMath::Sqrt(FMath::Square((Lat2 - Lat1) * MetrosLat(Lat)) + FMath::Square((Lon2 - Lon1) * MetrosLon(Lat))) / 1000.0;
}

const FDSMEscenario* FDSMEscenario::MasCercano(double Lat, double Lon, double& DistKm)
{
	const FDSMEscenario* Mejor = nullptr;
	DistKm = TNumericLimits<double>::Max();
	for (const FDSMEscenario& S : Todos())
	{
		const double D = DistanciaKm(Lat, Lon, S.Lat0, S.Lon0);
		if (D < DistKm)
		{
			DistKm = D;
			Mejor = &S;
		}
	}
	return Mejor;
}

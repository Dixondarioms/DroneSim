#include "DSEnlace.h"

#include "Common/UdpSocketBuilder.h"
#include "Dom/JsonObject.h"
#include "IPAddress.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

bool FDSEnlace::Abrir()
{
	Cerrar();
	Socket = FUdpSocketBuilder(TEXT("DroneSimEstado")).AsNonBlocking().AsReusable().BoundToPort(PUERTO_ESTADO).WithReceiveBufferSize(1 << 20).Build();
	SocketEnvio = FUdpSocketBuilder(TEXT("DroneSimPalancas")).AsNonBlocking().Build();
	UE_LOG(LogTemp, Log, TEXT("DRONESIM-UDP %s en el puerto %d"), Socket ? TEXT("escuchando") : TEXT("NO se pudo abrir"), PUERTO_ESTADO);
	return Socket != nullptr;
}

void FDSEnlace::Cerrar()
{
	for (FSocket** S : { &Socket, &SocketEnvio })
	{
		if (*S != nullptr)
		{
			(*S)->Close();
			ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(*S);
			*S = nullptr;
		}
	}
}

void FDSEnlace::Enviar(const FString& Json)
{
	if (SocketEnvio == nullptr)
	{
		return;
	}
	const FTCHARToUTF8 Utf8(*Json);
	TSharedRef<FInternetAddr> Dir = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr();
	bool bOk = false;
	Dir->SetIp(TEXT("127.0.0.1"), bOk);
	Dir->SetPort(PUERTO_PALANCAS);
	int32 Enviados = 0;
	SocketEnvio->SendTo(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length(), Enviados, *Dir);
}

static double Numero(const TSharedPtr<FJsonObject>& O, const TCHAR* Campo, double Defecto = 0.0)
{
	double V = Defecto;
	O->TryGetNumberField(Campo, V);
	return V;
}

bool FDSEnlace::Interpretar(const FString& Json, FDSMuestra& M)
{
	TSharedPtr<FJsonObject> O;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), O) || !O.IsValid())
	{
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
	if (!O->TryGetArrayField(TEXT("pos"), L) || L->Num() < 3)
	{
		return false;
	}
	// del simulador: metros (adelante, derecha, altura)
	M.Pos = FVector((*L)[0]->AsNumber(), (*L)[1]->AsNumber(), (*L)[2]->AsNumber()) * 100.0;
	M.T = Numero(O, TEXT("t"));
	M.Rumbo = Numero(O, TEXT("rumbo"));
	M.Cabeceo = Numero(O, TEXT("cabeceo"));
	M.Alabeo = Numero(O, TEXT("alabeo"));
	O->TryGetBoolField(TEXT("en_tierra"), M.bEnTierra);
	if (O->TryGetArrayField(TEXT("rpm"), L))
	{
		for (int32 I = 0; I < 4 && I < L->Num(); ++I)
		{
			M.Rpm[I] = (*L)[I]->AsNumber();
		}
	}
	M.Bateria = Numero(O, TEXT("bateria"), 100.0);
	M.CasaM = Numero(O, TEXT("casa_m"));
	M.AltoM = Numero(O, TEXT("alto_m"));
	M.VelMs = Numero(O, TEXT("vel_ms"));
	M.VzMs = Numero(O, TEXT("vz_ms"));
	M.Gimbal = Numero(O, TEXT("gimbal"));
	M.WpM = Numero(O, TEXT("wp_m"));
	M.TVuelo = Numero(O, TEXT("t_vuelo"));
	M.Senal = Numero(O, TEXT("senal"), 100.0);
	M.Wp = (int32)Numero(O, TEXT("wp"));
	M.WpTotal = (int32)Numero(O, TEXT("wp_total"));
	M.Sats = (int32)Numero(O, TEXT("sats"));
	M.Fin = (int32)Numero(O, TEXT("fin"));
	M.Hora = Numero(O, TEXT("hora"), 10.0);
	M.Nubes = Numero(O, TEXT("nubes"), 0.2);
	O->TryGetBoolField(TEXT("congelado"), M.bCongelado);
	O->TryGetStringField(TEXT("modo"), M.Modo);
	O->TryGetStringField(TEXT("tipo"), M.Tipo);
	M.VelAire = Numero(O, TEXT("vel_aire"), 0.0);
	M.VObj = Numero(O, TEXT("v_obj"), 0.0);
	O->TryGetBoolField(TEXT("cohete"), M.bCohete);
	O->TryGetBoolField(TEXT("en_carro"), M.bEnCarro);
	M.CarroAltoM = Numero(O, TEXT("carro"), 0.0);
	const TArray<TSharedPtr<FJsonValue>>* Rampa = nullptr;
	if (O->TryGetArrayField(TEXT("rampa"), Rampa) && Rampa->Num() >= 3)
	{
		M.RampaAngulo = (*Rampa)[0]->AsNumber();
		M.RampaLargoM = (*Rampa)[1]->AsNumber();
		M.RampaAltoM = (*Rampa)[2]->AsNumber();
	}
	O->TryGetStringField(TEXT("aviso"), M.Aviso);
	O->TryGetStringField(TEXT("ej"), M.Ej);
	O->TryGetStringField(TEXT("linea"), M.Linea);
	if (O->TryGetArrayField(TEXT("marcas"), L))
	{
		for (const TSharedPtr<FJsonValue>& V : *L)
		{
			const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
			if (V.IsValid() && V->TryGetArray(P) && P->Num() >= 5 && M.Marcas.Num() < 8)
			{
				FDSMarca Mc;
				Mc.Pos = FVector((*P)[0]->AsNumber(), (*P)[1]->AsNumber(), (*P)[2]->AsNumber()) * 100.0;
				Mc.RadioCm = (float)(*P)[3]->AsNumber() * 100.f;
				Mc.Tipo = (int32)(*P)[4]->AsNumber();
				M.Marcas.Add(Mc);
			}
		}
	}
	return true;
}

int32 FDSEnlace::Leer()
{
	if (Socket == nullptr)
	{
		return 0;
	}
	int32 Nuevas = 0;
	uint32 Pendiente = 0;
	TArray<uint8> Datos;
	while (Socket->HasPendingData(Pendiente) && Pendiente > 0)
	{
		Datos.SetNumUninitialized(FMath::Min<uint32>(Pendiente, 65507u) + 1);
		int32 Leidos = 0;
		if (!Socket->Recv(Datos.GetData(), Datos.Num() - 1, Leidos) || Leidos <= 0)
		{
			break;
		}
		Datos[Leidos] = 0;
		FDSMuestra M;
		if (Interpretar(FString(UTF8_TO_TCHAR(reinterpret_cast<const ANSICHAR*>(Datos.GetData()))), M))
		{
			M.Llegada = FPlatformTime::Seconds();
			// si el vuelo vuelve a empezar (t retrocede) no se interpola con lo anterior
			if (Muestras.Num() > 0 && M.T + 0.5 < Muestras.Last().T)
			{
				Muestras.Reset();
			}
			Muestras.Add(M);
			++Total;
			++Nuevas;
			while (Muestras.Num() > 2 && Muestras[0].Llegada < M.Llegada - 2.0)
			{
				Muestras.RemoveAt(0);
			}
		}
	}
	return Nuevas;
}

bool FDSEnlace::Muestrear(double Instante, FDSMuestra& Salida) const
{
	if (Muestras.Num() == 0)
	{
		return false;
	}
	if (Muestras.Num() == 1 || Instante <= Muestras[0].Llegada)
	{
		Salida = Muestras[0].Llegada >= Instante ? Muestras[0] : Muestras.Last();
		return true;
	}
	int32 I = Muestras.Num() - 2;
	for (int32 K = 0; K < Muestras.Num() - 1; ++K)
	{
		if (Muestras[K + 1].Llegada >= Instante)
		{
			I = K;
			break;
		}
	}
	const FDSMuestra& A = Muestras[I];
	const FDSMuestra& B = Muestras[I + 1];
	// mas alla de la ultima muestra se extrapola como mucho un paso (si se corta el envio, el dron se queda quieto)
	const double F = FMath::Clamp((Instante - A.Llegada) / FMath::Max(B.Llegada - A.Llegada, 1e-3), 0.0, 2.0);
	Salida = B;
	Salida.Pos = FMath::Lerp(A.Pos, B.Pos, F);
	Salida.Rumbo = A.Rumbo + FMath::UnwindDegrees(B.Rumbo - A.Rumbo) * F;
	Salida.Cabeceo = A.Cabeceo + FMath::UnwindDegrees(B.Cabeceo - A.Cabeceo) * F;
	Salida.Alabeo = A.Alabeo + FMath::UnwindDegrees(B.Alabeo - A.Alabeo) * F;
	Salida.Gimbal = FMath::Lerp(A.Gimbal, B.Gimbal, F);
	return true;
}

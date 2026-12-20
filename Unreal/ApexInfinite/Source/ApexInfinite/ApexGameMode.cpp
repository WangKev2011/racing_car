#include "ApexGameMode.h"
#include "ApexCar.h"
#include "ApexHUD.h"
#include "ApexPlayerController.h"
#include "ApexRoad.h"
#include "ApexAmbientScenery.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"

AApexGameMode::AApexGameMode()
{
    DefaultPawnClass = AApexCar::StaticClass();
    PlayerControllerClass = AApexPlayerController::StaticClass();
    HUDClass = AApexHUD::StaticClass();
}

void AApexGameMode::InitGame(const FString& MapName, const FString& Options, FString& Error)
{
    Super::InitGame(MapName, Options, Error);
    GetWorld()->SpawnActor<AApexRoad>();
    GetWorld()->SpawnActor<AApexAmbientScenery>();
    GetWorld()->SpawnActor<APlayerStart>(FVector(0,0,100), FRotator::ZeroRotator);
}

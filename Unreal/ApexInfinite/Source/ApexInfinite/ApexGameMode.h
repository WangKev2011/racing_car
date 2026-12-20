#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ApexGameMode.generated.h"

UCLASS()
class APEXINFINITE_API AApexGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AApexGameMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& Error) override;
};

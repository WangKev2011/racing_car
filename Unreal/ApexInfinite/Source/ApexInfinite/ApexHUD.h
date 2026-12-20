#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ApexHUD.generated.h"

class AApexCar;
class AApexPlayerController;

UCLASS()
class APEXINFINITE_API AApexHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;

private:
    void DrawRightGauge(const AApexCar* Car, const AApexPlayerController* PC, float Scale);
    void DrawRouteMinimap(const AApexCar* Car, float Scale);
    void DrawOdometer(const AApexCar* Car, float Scale);
};

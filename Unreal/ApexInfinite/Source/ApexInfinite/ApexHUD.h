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
    virtual void NotifyHitBoxClick(FName BoxName) override;

private:
    void DrawPanel(float X, float Y, float W, float H, float Scale);
    void DrawCorner(float X, float Y, float DX, float DY, float Scale);
    void DrawRightGauge(const AApexCar* Car, const AApexPlayerController* PC, float Scale);
    void DrawPilotSwitch(const AApexCar* Car, float Scale);
    void DrawRouteMinimap(const AApexCar* Car, float Scale);
    void DrawWindshield(const AApexCar* Car);
    void DrawOdometer(const AApexCar* Car, float Scale);
};

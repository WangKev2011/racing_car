#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "ApexPlayerController.generated.h"

class AApexCar;
class ACameraActor;
class SApexMenuOverlay;
class SWidget;

UENUM()
enum class EApexPlayState : uint8
{
    Garage,
    Driving,
    Paused,
};

UENUM()
enum class EApexMenuModal : uint8
{
    None,
    Help,
    Settings,
};

struct FApexPaintSwatch
{
    FText Name;
    FLinearColor LinearColor;
    FLinearColor DisplayColor;
};

struct FApexCarInfo
{
    FText Brand;
    FText Model;
    FText SpecLine;
    FText Tagline;
    TArray<FApexPaintSwatch> Paints;
};

UCLASS()
class APEXINFINITE_API AApexPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    AApexPlayerController();

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void OnPossess(APawn* InPawn) override;
    virtual void SetupInputComponent() override;
    virtual void PlayerTick(float DeltaTime) override;

    EApexPlayState GetPlayState() const { return PlayState; }
    EApexMenuModal GetActiveModal() const { return ActiveModal; }
    bool IsAudioMuted() const { return bMuted; }
    int32 GetQualityLevel() const { return QualityLevel; }
    int32 GetSelectedCarIndex() const;
    int32 GetSelectedPaintIndex(int32 CarIndex) const;
    int32 GetCurrentCameraIndex() const;
    int32 GetCurrentSeasonIndex() const;
    bool IsSmartDriveEnabled() const;
    AApexCar* GetActiveCar() const;

    const TArray<FApexCarInfo>& GetCatalog() const { return Catalog; }
    const FApexCarInfo& GetActiveCarInfo() const;

    void EnterGarage(bool bBlendCamera);
    void StartDriving();
    void PauseDriving();
    void ResumeDriving();
    void ReturnToGarage();
    void HandlePauseOrBack();

    void SelectCar(int32 CarIndex);
    void SelectPaint(int32 PaintIndex);
    void SetCameraView(int32 CameraIndex);
    void SetSeason(int32 SeasonIndex);
    void SetSmartDrive(bool bEnabled);
    void SetQualityLevel(int32 Level);
    void SetSunShadows(bool bEnable);
    void SetRayReflections(bool bEnable);
    bool CanRayTrace() const;
    void ApplyKeyBindings();
    void ApplyMasterVolume();
    void ToggleMute();
    void SetActiveModal(EApexMenuModal Modal);
    void QuitGame();

private:
    FDynamicForceFeedbackHandle DriftRumble=0;
    void UpdateDriftRumble(float Strength);
    void BuildCatalog();
    void EnsureOverlayCreated();
    void EnsureShowcaseCamera();
    void ApplyReflectionQuality();
    void InitializeGarageIfReady();
    void UpdateShowcaseCamera(float DeltaTime, bool bSnap);
    void ApplyUIInputMode();
    void ApplyDrivingInputMode();

    TArray<FApexCarInfo> Catalog;
    EApexPlayState PlayState = EApexPlayState::Garage;
    EApexMenuModal ActiveModal = EApexMenuModal::None;
    int32 SelectedCarIndex = 0;
    int32 SelectedPaintIndex[3] = { 0, 0, 0 };
    bool bCustomPaintApplied[3] = { false, false, false };
    int32 QualityLevel = 2;
    bool bMuted = false;
    bool bGarageInitialized = false;
    double ShowcaseTime = 0.0;

    UPROPERTY()
    TObjectPtr<ACameraActor> ShowcaseCamera;

    TSharedPtr<SApexMenuOverlay> MenuOverlay;
    TSharedPtr<SWidget> ViewportContainer;
};

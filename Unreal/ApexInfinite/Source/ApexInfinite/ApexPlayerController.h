#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "ApexTuning.h"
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
    Workshop,
    PreDrive,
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
    int32 GetQualityLevel() const { return bCustomQuality ? -1 : QualityLevel; }
    int32 GetSelectedCarIndex() const;
    int32 GetSelectedPaintIndex(int32 CarIndex) const;
    int32 GetCurrentCameraIndex() const;
    int32 GetCurrentRegionIndex() const;
    static double DisplayStationCm(double StationCm);
    static double RegionEntryCm(int32 Region);
    bool IsSmartDriveEnabled() const;
    AApexCar* GetActiveCar() const;

    const TArray<FApexCarInfo>& GetCatalog() const { return Catalog; }
    const FApexCarInfo& GetActiveCarInfo() const;

    void EnterGarage(bool bBlendCamera);
    void DragShowcase(double Turns, double Lift);
    void ResetShowcase();
    double GetShowcaseYaw() const { return ShowcaseYaw; }
    void RequestDrive();
    void ConfirmDrive();
    void OpenWorkshop();
    void CloseTuneEditor();
    bool IsTunePromptOpen() const;
    void ResolveTunePrompt(int32 Choice);
    const FApexTuneProfile& TuneDraft() const;
    FLinearColor TunePaint() const;
    float TuneFinish() const;
    void SetTuneValue(EApexTuneParam Param, float Value);
    void SetTunePaint(FLinearColor Color);
    void SetTuneFinish(float Value);
    void AddTuneStroke(const FApexStroke& Stroke);
    void ClearTuneStrokes();
    void UndoTuneStroke();
    void RestoreFactoryTune();
    int32 TuneSlot() const;
    bool TuneSlotFilled(int32 Slot) const;
    void PickTuneSlot(int32 Slot);
    bool SaveTuneSlot();
    const FString& TuneMessage() const { return TuneStatus; }
    void StartDriving();
    void PauseDriving();
    void ResumeDriving();
    void ReturnToGarage();
    void HandlePauseOrBack();

    void SelectCar(int32 CarIndex);
    void SelectPaint(int32 PaintIndex);
    // Showroom preview overrides used by photo/vehicle capture; default gameplay ignores them.
    void SetShowcasePoseOverride(bool bEnable, const FVector& LocalOffset = FVector::ZeroVector,
        const FVector& LocalTarget = FVector::ZeroVector, float Fov = 38.f);
    void SetVehiclePreview(bool bEnable);
    bool IsVehiclePreview() const { return bVehiclePreview; }
    void SetCameraView(int32 CameraIndex);
    void SelectRegion(int32 Region);
    void SetSmartDrive(bool bEnabled);
    void SetQualityLevel(int32 Level);
    void SetSunShadows(bool bEnable);
    /** 0 = screen space, 1 = hardware reflections, 2 = reflections + diffuse GI + sun shadows. */
    int32 GetRayTracingMode() const;
    void SetRayTracingMode(int32 Mode);
    bool CanRayTrace() const;
    bool CanTraceSunShadows() const;
    /** Re-reads UApexPreferences::Lighting and pushes every lighting / water / atmosphere setting to the world (no disk write). */
    void ApplyLightingSettings();
    /** Persists the current Lighting struct to GameUserSettings.ini. */
    void SaveLightingSettings();
    /** Resets every Lighting field to its default, re-applies and saves. */
    void ResetLightingDefaults();
    void ApplyKeyBindings();
    void ApplyMasterVolume();
    void ToggleMute();
    void SetActiveModal(EApexMenuModal Modal);
    void QuitGame();

private:
    FDynamicForceFeedbackHandle DriftRumble=0;
    void UpdateDriftRumble(float Strength);
    void BuildCatalog();
    struct FCarTunes
    {
        FApexTuneProfile Session;
        TOptional<FApexTuneProfile> Slots[ApexTune::SlotCount];
        int32 Slot = 0;
    };
    FCarTunes CarTunes[ApexTune::CarCount];
    FApexTuneProfile Preview;
    enum class ETunePrompt : uint8 { None, Exit, SwitchSlot };
    ETunePrompt TunePrompt = ETunePrompt::None;
    int32 PreviousSlot = 0, PendingSlot = INDEX_NONE;
    bool bPreviewDirty = false;
    FString TuneStatus;
    void LoadCarTunes();
    void BeginTuneEditor(EApexMenuModal Modal);
    bool IsTuneEditor() const;
    bool CanEditTune() const;
    FApexTuneProfile& EditableTune();
    void ApplyCurrentTune();
    void MarkTuneChanged();
    void PreviewSlot(int32 Slot);
    void FinishTuneEditor();
    void EnsureOverlayCreated();
    void EnsureShowcaseCamera();
    void ApplyLightingQuality();
    void InitializeGarageIfReady();
    void UpdateShowcaseCamera(float DeltaTime, bool bSnap);
    void ApplyUIInputMode();
    void ApplyDrivingInputMode();

    TArray<FApexCarInfo> Catalog;
    EApexPlayState PlayState = EApexPlayState::Garage;
    EApexMenuModal ActiveModal = EApexMenuModal::None;
    int32 SelectedCarIndex = 0;
    int32 QualityLevel = 2;
    bool bCustomQuality = false;
    bool bMuted = false;
    bool bGarageInitialized = false;
    double ShowcaseTime = 0.0;
    double ShowcaseYaw = 34., ShowcaseHeight = 148., ShowcaseBlend = 0.;
    bool bManualShowcase = false;
    bool bRegionPreview = false;
    bool bShowcaseOverride = false;
    bool bVehiclePreview = false;
    FVector ShowcaseOverrideOffset = FVector::ZeroVector;
    FVector ShowcaseOverrideTarget = FVector::ZeroVector;
    float ShowcaseOverrideFov = 38.f;

    UPROPERTY()
    TObjectPtr<ACameraActor> ShowcaseCamera;

    TSharedPtr<SApexMenuOverlay> MenuOverlay;
    TSharedPtr<SWidget> ViewportContainer;
};

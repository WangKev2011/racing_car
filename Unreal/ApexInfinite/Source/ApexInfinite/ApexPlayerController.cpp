#include "ApexPlayerController.h"
#include "ApexRegions.h"
#include "ApexPreferences.h"
#include "ApexRoad.h"
#include "EngineUtils.h"
#include "ApexCar.h"
#include "ApexGarageUI.h"
#include "AudioDevice.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "RenderUtils.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "Scalability.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/SWeakWidget.h"

namespace
{
FApexPaintSwatch MakeSwatch(const TCHAR* Name, uint8 R, uint8 G, uint8 B)
{
    const FLinearColor Paint = FLinearColor::FromSRGBColor(FColor(R, G, B));
    return { FText::FromString(Name), Paint, Paint };
}
}

AApexPlayerController::AApexPlayerController()
{
    bAutoManageActiveCameraTarget = false;
    bShowMouseCursor = true;
    bEnableClickEvents = true;
    bEnableMouseOverEvents = true;
    BuildCatalog();
}

void AApexPlayerController::BuildCatalog()
{
    Catalog = {
        { FText::FromString(TEXT("Bugatti")), FText::FromString(TEXT("Divo")), {
            MakeSwatch(TEXT("法国赛车蓝"), 0x1B, 0x3F, 0x8B),
            MakeSwatch(TEXT("钛银"), 0x9A, 0xA3, 0xAD),
            MakeSwatch(TEXT("碳黑"), 0x10, 0x12, 0x16),
            MakeSwatch(TEXT("赛道红"), 0xB0, 0x10, 0x1A),
            MakeSwatch(TEXT("香槟金"), 0xB8, 0x9B, 0x6A),
            MakeSwatch(TEXT("珍珠白"), 0xE8, 0xEA, 0xEC),
        } },
        { FText::FromString(TEXT("Lamborghini")), FText::FromString(TEXT("V12 Vision Gran Turismo")), {
            MakeSwatch(TEXT("流光金"), 0xC8, 0xA4, 0x5A),
            MakeSwatch(TEXT("午夜紫"), 0x3A, 0x21, 0x54),
            MakeSwatch(TEXT("珍珠白"), 0xEC, 0xEE, 0xF0),
            MakeSwatch(TEXT("曜石黑"), 0x11, 0x13, 0x17),
            MakeSwatch(TEXT("赛道红"), 0xB3, 0x12, 0x1D),
            MakeSwatch(TEXT("冰川银"), 0xB6, 0xBE, 0xC7),
        } },
        { FText::FromString(TEXT("Mercedes-AMG")), FText::FromString(TEXT("GT3")), {
            MakeSwatch(TEXT("银箭银"), 0xC7, 0xC9, 0xCC),
            MakeSwatch(TEXT("赛车红"), 0xB5, 0x14, 0x1F),
            MakeSwatch(TEXT("哑光黑"), 0x12, 0x14, 0x16),
            MakeSwatch(TEXT("AMG 黄"), 0xE6, 0xB8, 0x00),
            MakeSwatch(TEXT("宝蓝"), 0x1D, 0x4F, 0xB8),
            MakeSwatch(TEXT("绿松石"), 0x00, 0xA0, 0xA8),
        } },
        { FText::FromString(TEXT("Porsche")), FText::FromString(TEXT("911 Carrera 4S")), {
            MakeSwatch(TEXT("卫红"), 0xB0, 0x12, 0x1A),
            MakeSwatch(TEXT("竞速黄"), 0xE8, 0xC2, 0x1A),
            MakeSwatch(TEXT("冰莓蓝"), 0x3B, 0x6E, 0x9C),
            MakeSwatch(TEXT("曜石黑"), 0x11, 0x12, 0x14),
            MakeSwatch(TEXT("卡拉拉白"), 0xEC, 0xEC, 0xEA),
            MakeSwatch(TEXT("龙胆蓝"), 0x1E, 0x3F, 0x7A),
        } },
        { FText::FromString(TEXT("Lamborghini")), FText::FromString(TEXT("Aventador Roadster")), {
            MakeSwatch(TEXT("珍珠橙"), 0xF4, 0x66, 0x10),
            MakeSwatch(TEXT("荧光绿"), 0x85, 0xDF, 0x26),
            MakeSwatch(TEXT("冰川白"), 0xEE, 0xF2, 0xF6),
            MakeSwatch(TEXT("海湾蓝"), 0x16, 0x77, 0xA0),
            MakeSwatch(TEXT("金属灰"), 0x63, 0x6A, 0x71),
            MakeSwatch(TEXT("曜石黑"), 0x12, 0x13, 0x16),
        } },
        { FText::FromString(TEXT("McLaren")), FText::FromString(TEXT("600LT")), {
            MakeSwatch(TEXT("木瓜橙"), 0xFF, 0x87, 0x00),
            MakeSwatch(TEXT("迈阿密蓝"), 0x00, 0x92, 0xBD),
            MakeSwatch(TEXT("赛道黄"), 0xF4, 0xD5, 0x1D),
            MakeSwatch(TEXT("钛银"), 0xB6, 0xBC, 0xC3),
            MakeSwatch(TEXT("熔岩红"), 0xBF, 0x21, 0x1B),
            MakeSwatch(TEXT("碳黑"), 0x14, 0x16, 0x1A),
        } },
        { FText::FromString(TEXT("Ferrari")), FText::FromString(TEXT("LaFerrari")), {
            MakeSwatch(TEXT("赛车红"), 0xDA, 0x12, 0x19),
            MakeSwatch(TEXT("摩德纳黄"), 0xF7, 0xC3, 0x00),
            MakeSwatch(TEXT("珍珠白"), 0xF1, 0xEE, 0xE8),
            MakeSwatch(TEXT("深海蓝"), 0x12, 0x2B, 0x58),
            MakeSwatch(TEXT("石墨灰"), 0x55, 0x59, 0x60),
            MakeSwatch(TEXT("曜石黑"), 0x11, 0x12, 0x14),
        } },
        { FText::FromString(TEXT("Pagani")), FText::FromString(TEXT("Utopia")), {
            MakeSwatch(TEXT("香槟银"), 0xC8, 0xC0, 0xAF),
            MakeSwatch(TEXT("勃艮第红"), 0x76, 0x18, 0x27),
            MakeSwatch(TEXT("午夜蓝"), 0x1D, 0x31, 0x4D),
            MakeSwatch(TEXT("松石绿"), 0x1E, 0x5E, 0x56),
            MakeSwatch(TEXT("象牙白"), 0xF1, 0xE9, 0xD7),
            MakeSwatch(TEXT("碳黑"), 0x17, 0x18, 0x1C),
        } },
    };
    check(Catalog.Num() == ApexTune::CarCount);
}

void AApexPlayerController::BeginPlay()
{
    Super::BeginPlay();

    if (IsLocalController())
    {
        const FConfigFile* Config=GConfig->FindConfigFile(GGameUserSettingsIni);

        // Apply the same groups and render scale as a manual selection, without
        // ApplySettings (which also writes resolution, audio and other user settings).
        auto Levels=Scalability::GetQualityLevels();
        if(!GIsEditor && (!Config || !Config->DoesSectionExist(TEXT("ScalabilityGroups"))))
        {
            Levels.SetFromSingleQualityLevel(2);
            Scalability::SetQualityLevels(Levels);
        }
        const int32 CurrentLevel=Levels.GetSingleQualityLevel();
        bCustomQuality=CurrentLevel<1 || CurrentLevel>3;
        QualityLevel=bCustomQuality ? FMath::Clamp(Levels.ReflectionQuality,1,3) : CurrentLevel;
        EnsureOverlayCreated();
        bMuted=GetDefault<UApexPreferences>()->bMuted;
        ApplyMasterVolume();
        ApplyKeyBindings();
        InitializeGarageIfReady();
        ApplyLightingQuality();
    }
}

void AApexPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    UpdateDriftRumble(0.f);
    if (ViewportContainer.IsValid() && GEngine && GEngine->GameViewport)
    {
        GEngine->GameViewport->RemoveViewportWidgetContent(ViewportContainer.ToSharedRef());
    }
    ViewportContainer.Reset();
    MenuOverlay.Reset();

    if(IsLocalController())
    {
        GetMutableDefault<UApexPreferences>()->SaveConfig();
        if(GetWorld() && GetWorld()->GetAudioDevice()) GetWorld()->GetAudioDevice()->SetTransientPrimaryVolume(1.f);
    }

    Super::EndPlay(EndPlayReason);
}

void AApexPlayerController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);

    if (IsLocalController())
    {
        EnsureOverlayCreated();
        InitializeGarageIfReady();
    }
}

void AApexPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    ApplyKeyBindings();
    if (!InputComponent) return;

    FInputActionBinding& PauseBinding = InputComponent->BindAction(TEXT("PauseMenu"), IE_Pressed, this, &AApexPlayerController::HandlePauseOrBack);
    PauseBinding.bExecuteWhenPaused = true;
    InputComponent->BindAction(TEXT("ScenicView"), IE_Pressed, this, &AApexPlayerController::ToggleScenicView);

    FInputActionBinding& MuteBinding = InputComponent->BindAction(TEXT("ToggleMute"), IE_Pressed, this, &AApexPlayerController::ToggleMute);
    MuteBinding.bExecuteWhenPaused = true;
}

void AApexPlayerController::PlayerTick(float DeltaTime)
{
    Super::PlayerTick(DeltaTime);

    if (!IsLocalController()) return;

    if (!bGarageInitialized)
    {
        InitializeGarageIfReady();
    }

    if (PlayState == EApexPlayState::Garage)
    {
        UpdateShowcaseCamera(DeltaTime, false);
    }
    else if (PlayState == EApexPlayState::Driving)
    {
        if (const AApexCar* Car = GetActiveCar())
        {
            // AutoDrive is bound on the pawn. Only switch capture when its state
            // changes, so clicks and camera keys keep reaching the viewport.
            // Show the controls again whenever the driver hands over or takes back control.
            if (bScenicView && bScenicWasAssisted != Car->IsAssisted()) bScenicView = false;
            if (bShowMouseCursor != (Car->IsAssisted() && !bScenicView)) ApplyDrivingInputMode();
            UpdateDriftRumble(.40f * Car->DriftFeedback());
        }
    }
}

void AApexPlayerController::UpdateDriftRumble(float Strength)
{
    if(Strength<.01f && !DriftRumble) return;
    const auto Action=Strength<.01f?EDynamicForceFeedbackAction::Stop:
        (DriftRumble?EDynamicForceFeedbackAction::Update:EDynamicForceFeedbackAction::Start);
    DriftRumble=PlayDynamicForceFeedback(Strength,-1.f,true,false,true,true,Action,DriftRumble);
}

AApexCar* AApexPlayerController::GetActiveCar() const
{
    return Cast<AApexCar>(GetPawn());
}

int32 AApexPlayerController::GetSelectedCarIndex() const
{
    if (const AApexCar* Car = GetActiveCar())
    {
        return FMath::Clamp(Car->CurrentCarIndex(), 0, Catalog.Num() - 1);
    }
    return FMath::Clamp(SelectedCarIndex, 0, Catalog.Num() - 1);
}

int32 AApexPlayerController::GetSelectedPaintIndex(int32 CarIndex) const
{
    const int32 Index = FMath::Clamp(CarIndex, 0, Catalog.Num() - 1);
    const auto& Profile = CarTunes[Index].Session;
    if (!Profile.bCustomPaint) return 0;
    return Catalog[Index].Paints.IndexOfByPredicate([&](const FApexPaintSwatch& Swatch)
    {
        return Swatch.LinearColor.Equals(Profile.Paint, 0.0001f);
    });
}

int32 AApexPlayerController::GetCurrentCameraIndex() const
{
    if (const AApexCar* Car = GetActiveCar())
    {
        return FMath::Clamp(Car->CurrentCameraIndex(), 0, 3);
    }
    return 0;
}

double AApexPlayerController::DisplayStationCm(double StationCm)
{
    // Reprojection may put a stationary car a fraction of a centimetre behind
    // its marker. Count completed 10 m ticks, wrapping at 0.00 instead of 9.00.
    const double Local = ApexPath::NormalizeStation(StationCm + 1.);
    return FMath::FloorToDouble(Local / 1000.) * 1000.;
}

int32 AApexPlayerController::GetCurrentRegionIndex() const
{
    const AApexCar* Car = GetActiveCar();
    return Car ? ApexRegions::Index(DisplayStationCm(Car->RoadStation())) : 0;
}

bool AApexPlayerController::IsSmartDriveEnabled() const
{
    if (const AApexCar* Car = GetActiveCar())
    {
        return Car->IsAssisted();
    }
    return false;
}

const FApexCarInfo& AApexPlayerController::GetActiveCarInfo() const
{
    return Catalog[GetSelectedCarIndex()];
}

void AApexPlayerController::EnsureOverlayCreated()
{
    if (MenuOverlay.IsValid() || !GEngine || !GEngine->GameViewport) return;

    MenuOverlay = SNew(SApexMenuOverlay).Controller(this);
    ViewportContainer = SNew(SWeakWidget).PossiblyNullContent(MenuOverlay.ToSharedRef());
    GEngine->GameViewport->AddViewportWidgetContent(ViewportContainer.ToSharedRef(), 20);
}

void AApexPlayerController::EnsureShowcaseCamera()
{
    if (ShowcaseCamera && IsValid(ShowcaseCamera)) return;

    UWorld* World = GetWorld();
    if (!World) return;

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ShowcaseCamera = World->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
    if (ShowcaseCamera && ShowcaseCamera->GetCameraComponent())
    {
        ShowcaseCamera->GetCameraComponent()->bConstrainAspectRatio = false;
        ShowcaseCamera->GetCameraComponent()->SetFieldOfView(38.f);
        ApplyLightingQuality();
    }
}

void AApexPlayerController::InitializeGarageIfReady()
{
    if (bGarageInitialized) return;
    AApexCar* Car = GetActiveCar();
    if (!Car) return;

    LoadCarTunes();
    bGarageInitialized = true;
    SelectedCarIndex = FMath::Clamp(Car->CurrentCarIndex(), 0, Catalog.Num() - 1);
    EnterGarage(false);
}

void AApexPlayerController::EnterGarage(bool bBlendCamera)
{
    UpdateDriftRumble(0.f);
    ActiveModal = EApexMenuModal::None;
    PlayState = EApexPlayState::Garage;
    bScenicView = false;
    ResetShowcase();
    SetPause(false);

    if (AApexCar* Car = GetActiveCar())
    {
        SelectedCarIndex = FMath::Clamp(Car->CurrentCarIndex(), 0, Catalog.Num() - 1);
        Car->SetDrivingEnabled(false);
        Car->ResetToRoad();
        Car->DisableInput(this);
        Car->ApplyTuning(CarTunes[SelectedCarIndex].Session);
    }

    EnsureShowcaseCamera();
    UpdateShowcaseCamera(0.f, true);
    if (ShowcaseCamera)
    {
        if (bBlendCamera)
        {
            SetViewTargetWithBlend(ShowcaseCamera, 0.45f, VTBlend_Cubic);
        }
        else
        {
            SetViewTarget(ShowcaseCamera);
        }
    }

    EnsureOverlayCreated();
    ApplyUIInputMode();
}

void AApexPlayerController::StartDriving()
{
    AApexCar* Car = GetActiveCar();
    if (!Car) return;

    ActiveModal = EApexMenuModal::None;
    PlayState = EApexPlayState::Driving;
    SetPause(false);

    Car->SetDrivingEnabled(true);
    Car->EnableInput(this);
    SetViewTargetWithBlend(Car, 0.50f, VTBlend_Cubic);
    ApplyDrivingInputMode();
}

void AApexPlayerController::PauseDriving()
{
    UpdateDriftRumble(0.f);
    if (PlayState != EApexPlayState::Driving) return;

    ActiveModal = EApexMenuModal::None;
    PlayState = EApexPlayState::Paused;
    SetPause(true);
    ApplyUIInputMode();
}

void AApexPlayerController::ResumeDriving()
{
    if (PlayState != EApexPlayState::Paused) return;

    ActiveModal = EApexMenuModal::None;
    PlayState = EApexPlayState::Driving;
    SetPause(false);
    if (AApexCar* Car = GetActiveCar())
    {
        Car->EnableInput(this);
    }
    ApplyDrivingInputMode();
}

void AApexPlayerController::ReturnToGarage()
{
    // Unpause and return to garage within the exact same world, keeping active vehicle & paint.
    EnterGarage(true);
}

void AApexPlayerController::HandlePauseOrBack()
{
    if (IsTunePromptOpen()) { ResolveTunePrompt(2); return; }
    if (IsTuneEditor()) { CloseTuneEditor(); return; }
    if (ActiveModal != EApexMenuModal::None)
    {
        SetActiveModal(EApexMenuModal::None);
        return;
    }

    if (PlayState == EApexPlayState::Driving)
    {
        PauseDriving();
    }
    else if (PlayState == EApexPlayState::Paused)
    {
        ResumeDriving();
    }
}

void AApexPlayerController::SelectCar(int32 CarIndex)
{
    if (IsTuneEditor()) return;
    const int32 Clamped = ((CarIndex % Catalog.Num()) + Catalog.Num()) % Catalog.Num();
    SelectedCarIndex = Clamped;

    if (AApexCar* Car = GetActiveCar())
    {
        Car->SelectCar(Clamped);
        Car->ApplyTuning(CarTunes[Clamped].Session);
    }
}

void AApexPlayerController::SelectPaint(int32 PaintIndex)
{
    const int32 CarIdx = GetSelectedCarIndex();
    if (!Catalog.IsValidIndex(CarIdx)) return;
    if (!Catalog[CarIdx].Paints.IsValidIndex(PaintIndex)) return;

    if (IsTuneEditor()) return;
    auto& Profile = CarTunes[CarIdx].Session;
    Profile.bCustomPaint = true;
    Profile.Paint = Catalog[CarIdx].Paints[PaintIndex].LinearColor;

    if (AApexCar* Car = GetActiveCar())
    {
        Car->SetPaintColor(Catalog[CarIdx].Paints[PaintIndex].LinearColor);
    }
}

void AApexPlayerController::SetShowcasePoseOverride(bool bEnable, const FVector& LocalOffset,
    const FVector& LocalTarget, float Fov)
{
    bShowcaseOverride = bEnable;
    ShowcaseOverrideOffset = LocalOffset;
    ShowcaseOverrideTarget = LocalTarget;
    ShowcaseOverrideFov = FMath::Clamp(Fov, 10.f, 120.f);
    if (ShowcaseCamera && ShowcaseCamera->GetCameraComponent())
    {
        ShowcaseCamera->GetCameraComponent()->SetFieldOfView(bShowcaseOverride ? ShowcaseOverrideFov : 38.f);
    }
    if (bShowcaseOverride) UpdateShowcaseCamera(0.f, true);
}

void AApexPlayerController::SetVehiclePreview(bool bEnable)
{
    bVehiclePreview = bEnable;
    if (ViewportContainer.IsValid())
    {
        ViewportContainer->SetVisibility(bEnable ? EVisibility::Collapsed : EVisibility::Visible);
    }
    if (bShowcaseOverride && ShowcaseCamera && ShowcaseCamera->GetCameraComponent())
    {
        ShowcaseCamera->GetCameraComponent()->SetFieldOfView(bShowcaseOverride ? ShowcaseOverrideFov : 38.f);
    }
    if (PlayState == EApexPlayState::Garage) bShowMouseCursor = !bEnable;
}

void AApexPlayerController::SetCameraView(int32 CameraIndex)
{
    if (AApexCar* Car = GetActiveCar())
    {
        Car->SetCameraView(FMath::Clamp(CameraIndex, 0, 3));
    }
}

double AApexPlayerController::RegionEntryCm(int32 Region)
{
    // Start inside each landscape, clear of the transition between biomes.
    static constexpr double Entry[] = {0., 285000., 524000., 698000.};
    static_assert(UE_ARRAY_COUNT(Entry) == ApexRegions::Count);
    return Region >= 0 && Region < ApexRegions::Count ? Entry[Region] : 0.;
}

void AApexPlayerController::SelectRegion(int32 Region)
{
    if (Region >= 0 && Region < ApexRegions::Count) SelectStation(RegionEntryCm(Region));
}

bool AApexPlayerController::HasFavorite() const
{
    const double Station = GetDefault<UApexPreferences>()->FavoriteStationCm;
    return Station >= 0. && Station < ApexPath::CycleLengthCm;
}

bool AApexPlayerController::IsAtFavorite() const
{
    const AApexCar* Car = GetActiveCar();
    if (!Car || !HasFavorite()) return false;
    const double Delta = FMath::Abs(ApexPath::NormalizeStation(Car->RoadStation()) - GetDefault<UApexPreferences>()->FavoriteStationCm);
    return FMath::Min(Delta, ApexPath::CycleLengthCm - Delta) < 1.;
}

void AApexPlayerController::SaveFavorite()
{
    const AApexCar* Car = GetActiveCar();
    if (!Car || PlayState != EApexPlayState::Paused || ActiveModal != EApexMenuModal::None) return;
    auto* Prefs = GetMutableDefault<UApexPreferences>();
    Prefs->FavoriteStationCm = ApexPath::NormalizeStation(Car->RoadStation());
    Prefs->SaveConfig();
}

void AApexPlayerController::ClearFavorite()
{
    if (ActiveModal != EApexMenuModal::None || PlayState == EApexPlayState::Driving) return;
    auto* Prefs = GetMutableDefault<UApexPreferences>();
    Prefs->FavoriteStationCm = -1.;
    Prefs->SaveConfig();
}

void AApexPlayerController::VisitFavorite()
{
    if (HasFavorite()) SelectStation(GetDefault<UApexPreferences>()->FavoriteStationCm);
}

void AApexPlayerController::SelectStation(double StationCm)
{
    if (ActiveModal != EApexMenuModal::None ||
        (PlayState != EApexPlayState::Garage && PlayState != EApexPlayState::Paused)) return;
    AApexCar* Car = GetActiveCar();
    if (!Car) return;

    Car->ResetAtStation(StationCm);
    // Do not reproject the old landscape across a multi-kilometre teleport.
    if (PlayerCameraManager) PlayerCameraManager->SetGameCameraCutThisFrame();
    if (PlayState == EApexPlayState::Paused) ResumeDriving();
    else
    {
        // After an explicit route choice, look down the road past the car.
        bRegionPreview=true;
        bManualShowcase=true;
        ShowcaseYaw=172.;
        ShowcaseHeight=105.;
        ShowcaseBlend=1.;
        UpdateShowcaseCamera(0.f, true);
    }
}

void AApexPlayerController::SetSmartDrive(bool bEnabled)
{
    if (AApexCar* Car = GetActiveCar())
    {
        Car->SetAssisted(bEnabled);
    }
}

void AApexPlayerController::SetQualityLevel(int32 Level)
{
    bCustomQuality=false;
    QualityLevel = FMath::Clamp(Level, 1, 3);
    if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
    {
        Settings->SetOverallScalabilityLevel(QualityLevel);
        Settings->ApplySettings(false);
    }
    ApplyLightingQuality();
}

void AApexPlayerController::ApplyLightingQuality()
{
    auto* Car=GetActiveCar();
    const auto* Prefs=GetDefault<UApexPreferences>();
    const int32 Mode=GetRayTracingMode();
    const bool bTrace=Mode>0, bGlobal=Mode==2;
    const bool bEpic=QualityLevel==3;
    const bool bRaySun=bGlobal && CanTraceSunShadows();
    // Scalability presets can veto a camera's explicit Lumen request. Never toggle the
    // project hardware backend here (doing so recreates every component's render state).
    auto Set=[](const TCHAR* Name, int32 Value)
    {
        if(auto* Var=IConsoleManager::Get().FindConsoleVariable(Name); Var && Var->GetInt()!=Value)
            Var->Set(Value,ECVF_SetByGameOverride);
    };
    Set(TEXT("r.Lumen.Reflections.Allow"), bTrace);
    Set(TEXT("r.Lumen.DiffuseIndirect.Allow"), bGlobal);
    Set(TEXT("r.Lumen.HardwareRayTracing.HitLighting.Allowed"), bTrace);
    // At 16 samples the spring HDR sun bleeds into neighbouring probe directions
    // and washes out the asphalt. Keep the finer angular resolution for full GI.
    Set(TEXT("r.Lumen.ScreenProbeGather.RadianceCache.ProbeResolution"), bGlobal || bEpic ? 32 : 16);
    Set(TEXT("r.VolumetricFog"), QualityLevel>=2);
    // VSM resolves the wheel and tree silhouettes that the broad cascades miss.
    // Avoid coarse pages for the non-Nanite foliage. Unsupported RHIs use the cascades.
    Set(TEXT("r.Shadow.Virtual.NonNanite.IncludeInCoarsePages"), 0);
    Set(TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional"), bEpic ? -1 : 0);
    Set(TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving"), bEpic ? -1 : 0);
    Set(TEXT("r.Shadow.Virtual.Enable"), QualityLevel>=2 && !bRaySun);
    for(TActorIterator<AApexRoad> It(GetWorld());It;++It)
        It->ConfigureLighting(QualityLevel,Prefs->bSunShadows,bRaySun);
    for(auto* Camera : {Car ? Car->FindComponentByClass<UCameraComponent>() : nullptr,
                        ShowcaseCamera ? ShowcaseCamera->GetCameraComponent() : nullptr})
    {
        if(!Camera) continue;
        auto& Post=Camera->PostProcessSettings;
        Post.bOverride_ReflectionMethod=true;
        Post.ReflectionMethod=bTrace ? EReflectionMethod::Lumen : EReflectionMethod::ScreenSpace;
        Post.bOverride_DynamicGlobalIlluminationMethod=true;
        Post.DynamicGlobalIlluminationMethod=bGlobal ? EDynamicGlobalIlluminationMethod::Lumen : EDynamicGlobalIlluminationMethod::None;
        // Road tiles are procedural meshes without Lumen surface cards. Shade reflection
        // hits at the actual intersection so a road seen in clear coat isn't a black void.
        Post.bOverride_LumenRayLightingMode=true;
        Post.LumenRayLightingMode=ELumenRayLightingModeOverride::HitLightingForReflections;
        Post.bOverride_LumenReflectionQuality=true;
        Post.LumenReflectionQuality=bEpic ? 1.f : .5f;
        Post.bOverride_LumenMaxRoughnessToTraceReflections=true;
        Post.LumenMaxRoughnessToTraceReflections=bEpic ? .34f : .27f;
        Post.bOverride_LumenSceneViewDistance=true;
        Post.LumenSceneViewDistance=bEpic ? 16000.f : 10000.f;
        Post.bOverride_LumenMaxTraceDistance=true;
        Post.LumenMaxTraceDistance=bEpic ? 12000.f : 7500.f;
        Post.bOverride_LumenFinalGatherQuality=true;
        Post.LumenFinalGatherQuality=bEpic ? 1.f : .6f;
        Post.bOverride_LumenSkylightLeaking=true;
        Post.LumenSkylightLeaking=.18f;
        Post.bOverride_LumenFullSkylightLeakingDistance=true;
        Post.LumenFullSkylightLeakingDistance=160.f;
        Post.bOverride_LumenDiffuseColorBoost=true;
        Post.LumenDiffuseColorBoost=1.32f;
        Post.bOverride_ScreenSpaceReflectionIntensity=true;
        Post.ScreenSpaceReflectionIntensity=78.f;
        Post.bOverride_ScreenSpaceReflectionQuality=true;
        Post.ScreenSpaceReflectionQuality=QualityLevel>=2 ? 70.f : 40.f;
        Post.bOverride_ScreenSpaceReflectionMaxRoughness=true;
        Post.ScreenSpaceReflectionMaxRoughness=.43f;
    }
    UE_LOG(LogTemp,Display,TEXT("ApexLighting: preset=%d mode=%d sun=%d raySun=%d cameras=%d"),
        QualityLevel,Mode,Prefs->bSunShadows,bRaySun && Prefs->bSunShadows,int32(Car!=nullptr)+int32(ShowcaseCamera!=nullptr));
}

bool AApexPlayerController::CanRayTrace() const
{
    static const auto* Hardware=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.HardwareRayTracing"));
    return IsRayTracingEnabled() && DoesPlatformSupportLumenGI(GMaxRHIShaderPlatform)
        && CanUseRayTracingShaders(GMaxRHIShaderPlatform) && Hardware && Hardware->GetInt()!=0;
}

bool AApexPlayerController::CanTraceSunShadows() const
{
    static const auto* Support=IConsoleManager::Get().FindConsoleVariable(TEXT("r.RayTracing.Shadows.Supported"));
    return CanRayTrace() && Support && Support->GetInt()!=0;
}

int32 AApexPlayerController::GetRayTracingMode() const
{
    const auto* Prefs=GetDefault<UApexPreferences>();
    if(!CanRayTrace() || !Prefs->bRayReflections) return 0;
    return Prefs->bRayLighting ? 2 : 1;
}

static void SaveLightingPreferences(UApexPreferences* Prefs)
{
    // A preferences-only file without a UE version can be discarded at startup.
    // Write the engine settings on the first explicit edit, never just by loading.
    int32 Version=0;
    if(!GConfig->GetInt(TEXT("/Script/Engine.GameUserSettings"),TEXT("Version"),Version,GGameUserSettingsIni))
        if (UGameUserSettings* Settings=GEngine ? GEngine->GetGameUserSettings() : nullptr)
            Settings->SaveSettings();
    Prefs->SaveConfig();
}

void AApexPlayerController::SetRayTracingMode(int32 Mode)
{
    if(!CanRayTrace()) return;
    auto* Prefs=GetMutableDefault<UApexPreferences>();
    Prefs->bRayReflections=Mode>0;
    Prefs->bRayLighting=Mode>=2;
    ApplyLightingQuality();
    SaveLightingPreferences(Prefs);
}

void AApexPlayerController::SetSunShadows(bool bEnable)
{
    auto* Prefs=GetMutableDefault<UApexPreferences>();
    Prefs->bSunShadows=bEnable;
    ApplyLightingQuality();
    SaveLightingPreferences(Prefs);
}

void AApexPlayerController::ApplyKeyBindings()
{
    GetDefault<UApexPreferences>()->ApplyKeys(PlayerInput);
}

void AApexPlayerController::ToggleMute()
{
    bMuted = !bMuted;
    auto* Prefs=GetMutableDefault<UApexPreferences>();
    Prefs->bMuted=bMuted;
    Prefs->SaveConfig();
    ApplyMasterVolume();
}

void AApexPlayerController::SetActiveModal(EApexMenuModal Modal)
{
    if (IsTuneEditor()) return;
    if(ActiveModal==EApexMenuModal::Settings) GetMutableDefault<UApexPreferences>()->SaveConfig();
    ActiveModal = (ActiveModal == Modal) ? EApexMenuModal::None : Modal;
}

void AApexPlayerController::QuitGame()
{
    SetPause(false);
    UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

void AApexPlayerController::ResetShowcase()
{
    bRegionPreview=false;
    bManualShowcase=false;
    ShowcaseBlend=0.;
}

void AApexPlayerController::DragShowcase(double Turns, double Lift)
{
    if (PlayState!=EApexPlayState::Garage || ActiveModal!=EApexMenuModal::None ||
        IsTunePromptOpen() || bShowcaseOverride) return;
    bRegionPreview=false;
    bManualShowcase=true;
    ShowcaseYaw=FMath::UnwindDegrees(ShowcaseYaw+360.*Turns);
    ShowcaseHeight=FMath::Clamp(ShowcaseHeight+Lift*440.,75.,365.);
    UpdateShowcaseCamera(0.f,false);
}

void AApexPlayerController::UpdateShowcaseCamera(float DeltaTime, bool bSnap)
{
    AApexCar* Car = GetActiveCar();
    if (!Car || !ShowcaseCamera) return;

    if (!bSnap)
    {
        ShowcaseTime += FMath::Clamp(double(DeltaTime), 0.0, 0.1);
    }

    const FVector CarLoc = Car->GetActorLocation();
    const FRotator LevelYaw(0.0, Car->GetActorRotation().Yaw, 0.0);
    const FQuat Basis = LevelYaw.Quaternion();

    // Front-right 3/4 automotive hero angle with subtle breathing orbit.
    const bool bWorkshop = ActiveModal == EApexMenuModal::Workshop;
    const bool bVista = bRegionPreview && !bWorkshop && !bShowcaseOverride;
    const float Fov = bShowcaseOverride ? ShowcaseOverrideFov : bVista ? 62.f : 38.f;
    if (UCameraComponent* View=ShowcaseCamera->GetCameraComponent(); View && View->FieldOfView!=Fov)
        View->SetFieldOfView(Fov);
    if (!bManualShowcase)
    {
        ShowcaseYaw=34.+FMath::Sin(ShowcaseTime*.20)*14.;
        ShowcaseHeight=148.+FMath::Sin(ShowcaseTime*.16)*10.;
    }
    ShowcaseBlend=FMath::FInterpTo(ShowcaseBlend,bManualShowcase?1.:0.,double(DeltaTime),13.);
    const double Inspect=bWorkshop?0.:ShowcaseBlend;
    const double OrbitRad=FMath::DegreesToRadians(bWorkshop?31.:ShowcaseYaw);
    // Keep the full rear wing and both bumpers in frame during a broadside pass.
    const double Side=FMath::Abs(FMath::Sin(OrbitRad));
    const double Radius=bWorkshop?950.:bVista?600.:720.+Inspect*(65.+130.*Side);
    const double Height=bWorkshop?310.:ShowcaseHeight;

    const FVector LocalCam = bShowcaseOverride
        ? ShowcaseOverrideOffset
        : FVector(Radius * FMath::Cos(OrbitRad), Radius * FMath::Sin(OrbitRad), Height);
    const FVector LocalTarget = bShowcaseOverride ? ShowcaseOverrideTarget :
        bVista ? FVector(0.,0.,115.) : FMath::Lerp(FVector(18.,-32.,52.),FVector(0.,0.,62.),Inspect);

    const FVector WorldCam = CarLoc + Basis.RotateVector(LocalCam);
    FVector WorldTarget = CarLoc + Basis.RotateVector(LocalTarget);
    if (bWorkshop)
    {
        // Keep the hood in view beside the right-hand paint controls.
        WorldTarget += (WorldTarget - WorldCam).Rotation().Quaternion().GetRightVector() * 82.0;
    }
    const FRotator LookRot = (WorldTarget - WorldCam).Rotation();

    ShowcaseCamera->SetActorLocationAndRotation(WorldCam, LookRot);
}

void AApexPlayerController::ApplyUIInputMode()
{
    FInputModeGameAndUI Mode;
    Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    Mode.SetHideCursorDuringCapture(false);
    if (MenuOverlay.IsValid())
    {
        Mode.SetWidgetToFocus(MenuOverlay);
    }
    SetInputMode(Mode);
    bShowMouseCursor = true;
    bEnableClickEvents = true;
    bEnableMouseOverEvents = true;
}

void AApexPlayerController::ToggleScenicView()
{
    if (PlayState != EApexPlayState::Driving) return;
    bScenicView = !bScenicView;
    bScenicWasAssisted = IsSmartDriveEnabled();
    if (bScenicWasAssisted) ApplyDrivingInputMode();
}

void AApexPlayerController::ApplyDrivingInputMode()
{
    const bool bPilot = IsSmartDriveEnabled() && !bScenicView;
    if (bPilot)
    {
        FInputModeGameAndUI Mode;
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockInFullscreen);
        Mode.SetHideCursorDuringCapture(false);
        SetInputMode(Mode);
    }
    else
    {
        SetInputMode(FInputModeGameOnly());
    }
    bShowMouseCursor = bPilot;
    bEnableClickEvents = bPilot;
    bEnableMouseOverEvents = false;
    if (FSlateApplication::IsInitialized())
    {
        FSlateApplication::Get().SetAllUserFocusToGameViewport();
    }
}

void AApexPlayerController::ApplyMasterVolume()
{
    if (UWorld* World = GetWorld())
    {
        if (FAudioDeviceHandle AudioDevice = World->GetAudioDevice())
        {
            AudioDevice->SetTransientPrimaryVolume(bMuted ? 0.f : GetDefault<UApexPreferences>()->Mix.Master);
        }
    }
}

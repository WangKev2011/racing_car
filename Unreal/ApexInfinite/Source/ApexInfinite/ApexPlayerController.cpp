#include "ApexPlayerController.h"
#include "ApexSeasons.h"
#include "ApexPreferences.h"
#include "ApexRoad.h"
#include "EngineUtils.h"
#include "ApexCar.h"
#include "ApexGarageUI.h"
#include "AudioDevice.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "RenderUtils.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/SWeakWidget.h"

namespace
{
FApexPaintSwatch MakeSwatch(const TCHAR* Name, uint8 R, uint8 G, uint8 B)
{
    const FColor Srgb(R, G, B, 255);
    return { FText::FromString(Name), FLinearColor::FromSRGBColor(Srgb), FLinearColor::FromSRGBColor(Srgb) };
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
    Catalog.Reset();

    {
        FApexCarInfo Info;
        Info.Brand = FText::FromString(TEXT("LAMBORGHINI"));
        Info.Model = FText::FromString(TEXT("AVENTADOR SVJ"));
        Info.SpecLine = FText::GetEmpty();
        Info.Tagline = FText::GetEmpty();
        Info.Paints = {
            MakeSwatch(TEXT("\u66FC\u63D0\u65AF\u7EFF"), 0x64, 0xC8, 0x1E),       // Verde Mantis (default SVJ paint)
            MakeSwatch(TEXT("\u963F\u5170\u897F\u5965\u6A59"), 0xFF, 0x6A, 0x12), // Arancio Atlas
            MakeSwatch(TEXT("\u70AB\u91D1\u8272"), 0xD8, 0xA8, 0x38),             // Oro Elios
            MakeSwatch(TEXT("\u5929\u7A7A\u84DD"), 0x00, 0x99, 0xDC),             // Blu Cepheus
            MakeSwatch(TEXT("\u706B\u661F\u7EA2"), 0xC9, 0x15, 0x1C),             // Rosso Mars
            MakeSwatch(TEXT("\u6697\u591C\u9ED1"), 0x1B, 0x1F, 0x26),             // Nero Nemesis
        };
        Catalog.Add(MoveTemp(Info));
    }

    {
        FApexCarInfo Info;
        Info.Brand = FText::FromString(TEXT("PAGANI"));
        Info.Model = FText::FromString(TEXT("HUAYRA R"));
        Info.SpecLine = FText::GetEmpty();
        Info.Tagline = FText::GetEmpty();
        Info.Paints = {
            MakeSwatch(TEXT("\u84DD\u78B3\u9ED1"), 0x20, 0x2E, 0x40),
            MakeSwatch(TEXT("\u6CD5\u5170\u897F\u84DD"), 0x1C, 0x4F, 0xD8),
            MakeSwatch(TEXT("\u7535\u5149\u7D2B"), 0x6A, 0x2B, 0xD8),
            MakeSwatch(TEXT("\u8D5B\u9053\u7EA2"), 0xC9, 0x0F, 0x24),
            MakeSwatch(TEXT("\u9999\u69DF\u91D1"), 0xC8, 0xAA, 0x72),
        };
        Catalog.Add(MoveTemp(Info));
    }

    {
        FApexCarInfo Info;
        Info.Brand = FText::FromString(TEXT("BUGATTI"));
        Info.Model = FText::FromString(TEXT("VEYRON 16.4"));
        Info.SpecLine = FText::GetEmpty();
        Info.Tagline = FText::GetEmpty();
        Info.Paints = {
            MakeSwatch(TEXT("\u6CD5\u56FD\u84DD"), 0x00, 0x6A, 0xD7),
            MakeSwatch(TEXT("\u6DB2\u6001\u94F6"), 0xB9, 0xC1, 0xC9),
            MakeSwatch(TEXT("\u7194\u5CA9\u7EA2"), 0xB3, 0x10, 0x1A),
            MakeSwatch(TEXT("\u65ED\u65E5\u9EC4"), 0xF0, 0xB4, 0x00),
            MakeSwatch(TEXT("\u6697\u591C\u9ED1"), 0x18, 0x1B, 0x22),
        };
        Catalog.Add(MoveTemp(Info));
    }
}

void AApexPlayerController::BeginPlay()
{
    Super::BeginPlay();

    if (const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
    {
        const int32 CurrentLevel = Settings->GetOverallScalabilityLevel();
        QualityLevel = (CurrentLevel >= 1 && CurrentLevel <= 3) ? CurrentLevel : 2;
    }

    if (IsLocalController())
    {
        EnsureOverlayCreated();
        bMuted=GetDefault<UApexPreferences>()->bMuted;
        ApplyMasterVolume();
        ApplyKeyBindings();
        InitializeGarageIfReady();
        ApplyReflectionQuality();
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

    FInputActionBinding& MuteBinding = InputComponent->BindAction(TEXT("ToggleMute"), IE_Pressed, this, &AApexPlayerController::ToggleMute);
    MuteBinding.bExecuteWhenPaused = true;
}

void AApexPlayerController::PlayerTick(float DeltaTime)
{
    Super::PlayerTick(DeltaTime);

    if (!IsLocalController()) return;

    if (!bGarageInitialized && GetActiveCar())
    {
        InitializeGarageIfReady();
    }

    if (PlayState == EApexPlayState::Garage)
    {
        UpdateShowcaseCamera(DeltaTime, false);
    }
    if(PlayState==EApexPlayState::Driving && GetActiveCar())
        UpdateDriftRumble(.40f*GetActiveCar()->DriftFeedback());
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
    const int32 Clamped = FMath::Clamp(CarIndex, 0, 2);
    return SelectedPaintIndex[Clamped];
}

int32 AApexPlayerController::GetCurrentCameraIndex() const
{
    if (const AApexCar* Car = GetActiveCar())
    {
        return FMath::Clamp(Car->CurrentCameraIndex(), 0, 3);
    }
    return 0;
}

int32 AApexPlayerController::GetCurrentSeasonIndex() const
{
    if (const AApexCar* Car = GetActiveCar())
    {
        return ApexSeasons::Clamp(Car->CurrentSeason());
    }
    return 0;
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
        ApplyReflectionQuality();
    }
}

void AApexPlayerController::InitializeGarageIfReady()
{
    if (bGarageInitialized) return;
    AApexCar* Car = GetActiveCar();
    if (!Car) return;

    bGarageInitialized = true;
    SelectedCarIndex = FMath::Clamp(Car->CurrentCarIndex(), 0, Catalog.Num() - 1);
    EnterGarage(false);
}

void AApexPlayerController::EnterGarage(bool bBlendCamera)
{
    UpdateDriftRumble(0.f);
    ActiveModal = EApexMenuModal::None;
    PlayState = EApexPlayState::Garage;
    SetPause(false);

    if (AApexCar* Car = GetActiveCar())
    {
        SelectedCarIndex = FMath::Clamp(Car->CurrentCarIndex(), 0, Catalog.Num() - 1);
        Car->SetDrivingEnabled(false);
        Car->ResetToRoad();
        Car->DisableInput(this);
        if (bCustomPaintApplied[SelectedCarIndex])
        {
            const int32 PaintIdx = SelectedPaintIndex[SelectedCarIndex];
            if (Catalog[SelectedCarIndex].Paints.IsValidIndex(PaintIdx))
            {
                Car->SetPaintColor(Catalog[SelectedCarIndex].Paints[PaintIdx].LinearColor);
            }
        }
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
    const int32 Clamped = ((CarIndex % Catalog.Num()) + Catalog.Num()) % Catalog.Num();
    SelectedCarIndex = Clamped;

    if (AApexCar* Car = GetActiveCar())
    {
        Car->SelectCar(Clamped);
        if (bCustomPaintApplied[Clamped])
        {
            const int32 PaintIdx = SelectedPaintIndex[Clamped];
            if (Catalog[Clamped].Paints.IsValidIndex(PaintIdx))
            {
                Car->SetPaintColor(Catalog[Clamped].Paints[PaintIdx].LinearColor);
            }
        }
    }
}

void AApexPlayerController::SelectPaint(int32 PaintIndex)
{
    const int32 CarIdx = GetSelectedCarIndex();
    if (!Catalog.IsValidIndex(CarIdx)) return;
    if (!Catalog[CarIdx].Paints.IsValidIndex(PaintIndex)) return;

    SelectedPaintIndex[CarIdx] = PaintIndex;
    bCustomPaintApplied[CarIdx] = true;

    if (AApexCar* Car = GetActiveCar())
    {
        Car->SetPaintColor(Catalog[CarIdx].Paints[PaintIndex].LinearColor);
    }
}

void AApexPlayerController::SetCameraView(int32 CameraIndex)
{
    if (AApexCar* Car = GetActiveCar())
    {
        Car->SetCameraView(FMath::Clamp(CameraIndex, 0, 3));
    }
}

void AApexPlayerController::SetSeason(int32 SeasonIndex)
{
    if (AApexCar* Car = GetActiveCar())
    {
        Car->SetSeason(ApexSeasons::Clamp(SeasonIndex));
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
    QualityLevel = FMath::Clamp(Level, 1, 3);
    if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
    {
        Settings->SetOverallScalabilityLevel(QualityLevel);
        Settings->ApplySettings(false);
    }
    ApplyReflectionQuality();
}

void AApexPlayerController::ApplyReflectionQuality()
{
    auto* Car=GetActiveCar();
    const auto* Prefs=GetDefault<UApexPreferences>();
    const bool bTrace=CanRayTrace() && Prefs->bRayReflections;
    // The quality preset can change this cvar. The player's explicit switch takes priority.
    if(auto* Allow=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.Reflections.Allow")))
        Allow->Set(bTrace?1:0,ECVF_SetByGameOverride);
    for(TActorIterator<AApexRoad> It(GetWorld());It;++It) It->SetSunShadows(Prefs->bSunShadows);
    for(auto* Camera : {Car ? Car->FindComponentByClass<UCameraComponent>() : nullptr,
                        ShowcaseCamera ? ShowcaseCamera->GetCameraComponent() : nullptr})
    {
        if(!Camera) continue;
        auto& Post=Camera->PostProcessSettings;
        Post.bOverride_ReflectionMethod=true;
        Post.ReflectionMethod=bTrace ? EReflectionMethod::Lumen : EReflectionMethod::None;
        Post.bOverride_LumenReflectionQuality=true;
        Post.LumenReflectionQuality=.5f;
    }
}

bool AApexPlayerController::CanRayTrace() const { return IsRayTracingEnabled(); }

void AApexPlayerController::SetRayReflections(bool bEnable)
{
    auto* Prefs=GetMutableDefault<UApexPreferences>();
    Prefs->bRayReflections=bEnable && CanRayTrace();
    ApplyReflectionQuality();
    Prefs->SaveConfig();
}

void AApexPlayerController::SetSunShadows(bool bEnable)
{
    auto* Prefs=GetMutableDefault<UApexPreferences>();
    Prefs->bSunShadows=bEnable;
    ApplyReflectionQuality();
    Prefs->SaveConfig();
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
    if(ActiveModal==EApexMenuModal::Settings) GetMutableDefault<UApexPreferences>()->SaveConfig();
    ActiveModal = (ActiveModal == Modal) ? EApexMenuModal::None : Modal;
}

void AApexPlayerController::QuitGame()
{
    SetPause(false);
    UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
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
    const double OrbitRad = FMath::DegreesToRadians(34.0 + FMath::Sin(ShowcaseTime * 0.20) * 14.0);
    const double Radius = 720.0;
    const double Height = 148.0 + FMath::Sin(ShowcaseTime * 0.16) * 10.0;

    const FVector LocalCam(Radius * FMath::Cos(OrbitRad), Radius * FMath::Sin(OrbitRad), Height);
    const FVector LocalTarget(18.0, -32.0, 52.0);

    const FVector WorldCam = CarLoc + Basis.RotateVector(LocalCam);
    const FVector WorldTarget = CarLoc + Basis.RotateVector(LocalTarget);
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

void AApexPlayerController::ApplyDrivingInputMode()
{
    FInputModeGameOnly Mode;
    SetInputMode(Mode);
    bShowMouseCursor = false;
    bEnableClickEvents = false;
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

#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Components/StaticMeshComponent.h"
#include "ApexTuning.h"
#include "ApexDriftRating.h"
#include "ApexCar.generated.h"

class UCameraComponent;
class UCanvasRenderTarget2D;
class UCanvas;
class UFont;
class UProceduralMeshComponent;
class USpringArmComponent;
class AApexRoad;
class UApexMotorSound;
class UApexTireTrail;
class UApexLiveryComponent;
class UMaterialInstanceDynamic;

UCLASS(Config=Game)
class APEXINFINITE_API AApexCar : public APawn
{
    GENERATED_BODY()
    friend class FApexDriveTest;
    friend class FApexSportPilotTest;
    friend class FApexSportFleetTest;
    friend class FApexSkidpadTest;
    friend class FApexHandlingTuneTest;
    friend class FApexNewCarsDriveTest;
    friend class FApexNewCarsGarageTest;
    friend class FApexNewCarsVisualTest;
    friend class FApexNewCarsPersistenceTest;
public:
    AApexCar();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    double SpeedKmh() const { return Speed*.036; }
    float RPM() const;
    float RedlineRPM() const;
    int32 Gear() const;
    FString GearLabel() const;
    FString ModelName() const;
    bool IsFallback() const { return bFallback; }
    bool IsAssisted() const { return bAssist; }
    bool IsSportPilot() const { return bAssist && bSportPilot; }
    void ToggleSportPilot();
    bool PilotLabelWorldPosition(FVector& OutPoint) const;
    float WheelRadius() const { return RearWheelRadius; }
    bool HasWheel(int32 Index) const { return Index >= 0 && Index < 4 && Rig.Wheels[Index] != nullptr; }
    double FrontAxleX() const { return FrontContact.X; }
    double RearAxleX() const { return RearContact.X; }
    double FrontHalfTrack() const { return FrontContact.Y; }
    double RearHalfTrack() const { return RearContact.Y; }
    int32 CurrentSeason() const;
    int32 CurrentCarIndex() const { return CarIndex; }
    const FTransform& BodyTransform() const { return Body->GetComponentTransform(); }
    int32 CurrentCameraIndex() const { return CameraIndex; }
    void SelectCar(int32 Index);
    void ApplyTuning(const FApexTuneProfile& Profile);
    void SetHandlingTuning(const FApexTuneProfile& Profile);
    void SetPaintColor(const FLinearColor& Color);
    void SetPaintFinish(float Finish);
    void SetCameraView(int32 Index);
    void SetAssisted(bool bEnable);
    void SetDrivingEnabled(bool bEnabled);
    void ResetToRoad();
    void ResetAtStation(double Station);
    double TrackHalfWidthCm() const;
    double RoadStation() const { return StationCm; }
    double TotalKm() const { return TotalDistanceCm*0.00001; }
    bool IsHighSpeedActive() const { return bHighSpeed; }
    float DriftFeedback() const { return FMath::Min(1.,FMath::Abs(DriftAngle)/32.)*RearSlip; }
    UFont* DriverFont() const { return InstrumentFont.Get(); }
    static constexpr double ScoreThreshold=.70;
    double DriftSeconds() const { return bAssist ? 0. : Attempt.Seconds; }
    double DriftDegrees() const { return FMath::Abs(DriftAngle); }
    int32 PendingDriftPoints() const
    {
        return DriftSeconds()+1.e-6>=ScoreThreshold && SpeedKmh()>=12. ? FMath::RoundToInt(100.*Attempt.Seconds) : 0;
    }
    int32 DriftScore() const { return SessionDriftScore; }
    int32 DriftAward() const { return AwardNotice>0 ? LastAward : 0; }
    static constexpr double RatingLifetime = 2.8;
    FApexDriftRating LiveDriftRating() const;
    FApexDriftRating LastDriftRating() const { return LastRating; }
    int32 BestDriftRating() const { return SessionBest; }
    double RatingTimeLeft() const { return AwardNotice; }
    bool IsNewDriftBest() const { return bNewBest; }
private:
    enum class ESlide { Grip, Sliding, Recovering };
    ESlide Slide=ESlide::Grip;
    double SlideSide=0,AwardNotice=0;
    FApexDriftAttempt Attempt;
    FApexDriftRating LastRating;
    int32 SessionBest = INDEX_NONE;
    bool bNewBest = false;
    void FinishDrift(bool bImpact);
    double DirectionGap=0,SlideHeld=0,ChaseYaw=0,ChaseYawVelocity=0;
    double SlideEntryKmh=0,BendAssistRate=0,SweepLoad=0;
    double SweepTurnRate=0., SweepBodyRate=0., ExitRemaining=0., ExitSlip=0.;
    bool bExitReleased=false, bUnwindInBend=false;
    bool bHandbrakeSpent=false;
    int32 SessionDriftScore=0,LastAward=0;
    float Stick=0,BaseFov=86;
    void UpdateSlide(double H,double Direction);
    void ClearSlide();
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ContactShadow;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CabinDash;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CabinWheel;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> InstrumentPanel;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> RearPlate;
    UPROPERTY() TObjectPtr<UCanvasRenderTarget2D> InstrumentTexture;
    UPROPERTY(Transient) TObjectPtr<UFont> InstrumentFont;
    UPROPERTY() TObjectPtr<UCanvasRenderTarget2D> PlateTexture;
    float InstrumentElapsed=0.f;
    void SetupCockpit(const FVector& Eye);
    void AnimateCockpit(float Dt);
    UFUNCTION() void DrawCluster(UCanvas* Surface,int32 W,int32 H);
    UFUNCTION() void DrawPlate(UCanvas* Surface,int32 W,int32 H);
    UPROPERTY() TObjectPtr<USpringArmComponent> Arm;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<AApexRoad> Road;
    UPROPERTY() TObjectPtr<UApexMotorSound> Motor;
    UPROPERTY() TObjectPtr<UApexTireTrail> TireTrail;
    UPROPERTY() TObjectPtr<UApexLiveryComponent> Livery;
    UPROPERTY() TMap<FName,TObjectPtr<UStaticMeshComponent>> MovingParts;
    // Non-owning views into MovingParts, rebuilt whenever the rig changes.
    struct FAnimatedRig
    {
        UStaticMeshComponent* Wheels[4]{};
        UStaticMeshComponent* FrontCalipers[2]{};
        UStaticMeshComponent* Flames[4]{};
        UStaticMeshComponent* Column=nullptr;
        UStaticMeshComponent* Needle=nullptr;
        UStaticMeshComponent* Wing=nullptr;
    } Rig;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> PaintMaterials;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> SecondaryPaintMaterials;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> TailMaterials;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> StopMaterials;
    TOptional<FLinearColor> PaintChoice[ApexTune::CarCount];
    double Spin=0, RearSpin=0, RearLock=0, YawVelocity=0, WingLift=0;
    float FrontWheelRadius=35.f, RearWheelRadius=35.f;
    FVector FactoryColumnPosition=FVector::ZeroVector;
    float EffectiveBrake=0.f, LastLampBrake=-1.f;
    float Flash=0, EffectiveGas=0, EffectsTime=0;
    bool bHighSpeed=false, bDrivingEnabled=true, bOnShoulder=false;
    int32 LastGear=1;
    UPROPERTY(Config) FRotator ImportedMeshRotation=FRotator::ZeroRotator;
    UPROPERTY(Config) FVector ImportedMeshOffset=FVector::ZeroVector;

    double Speed=0;
    // Axle center X and half track width in pawn coordinates (cm).
    FVector2D FrontContact{136.,88.}, RearContact{-136.,86.};
    bool bReversing=false, bPilotBrakeHeld=false;
    double TravelYaw=0;
    FVector Velocity=FVector::ZeroVector;
    double StationCm=0, RearSlip=0, TotalDistanceCm=0.;
    TArray<TPair<FVector,FVector>> NearbyRails;
    void ResolveRailContacts(const FVector& Previous,FVector& Position,double PreviousYaw,double BodyYaw);
    double Steering=0, ReleasedSteeringTarget=0;
    bool bLastSteerFromStick=false;
    double TorqueScale=1., BrakeDeceleration=1650., SteeringResponse=1., RetainedSteering=.86;
    double DriftAngle=0, BodySlipTarget=0;
    int32 CarIndex=0;
    int32 CameraIndex=0;
    float Throttle=0, Brake=0, Left=0, Right=0, Handbrake=0, Boost=0;
    bool bAssist=false, bFallback=false;
    bool bSportPilot=false, bReturningToCruise=false;
    double RacingLineBlend=0., PilotSlipRate=0.;
    static constexpr double HandoffDuration=.80;
    double HandoffSlip=0., HandoffTime=0.;
    void StepSportPilot(double H,double TopKmh);

    void ApplyCar();
    float RpmForGear(int32 CurrentGear) const;
    void UpdateCamera();
    void Step(double Delta);
    void StepReverse(double H,bool bWantsForward);
    void MoveOnGround(double H,double PreviousYaw,double BodyYaw);
    void CycleView();
    void CycleCar();
    void Animate(float Dt);
    void UpdateBrakeLights();
    void ToggleAssist();
    void SetThrottle(float V) { Throttle=V; }
    void SetBrake(float V);
    void SetLeft(float V) { Left=V; }
    void SetRight(float V) { Right=V; }
    // Gamepad_LeftX already has a scaled dead zone in DefaultInput.ini.
    void SetStick(float V) { Stick=FMath::Clamp(V,-1.f,1.f); }
    void SetHandbrake(float V);
    void SetBoost(float V) { Boost=V; }
};

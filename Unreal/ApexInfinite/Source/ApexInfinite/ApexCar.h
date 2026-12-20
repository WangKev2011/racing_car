#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "ApexCar.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class AApexRoad;
class UApexMotorSound;
class UApexTireTrail;
class UMaterialInstanceDynamic;

UCLASS(Config=Game)
class APEXINFINITE_API AApexCar : public APawn
{
    GENERATED_BODY()
    friend class FApexDriveTest;
public:
    AApexCar();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    double SpeedKmh() const { return Speed*.036; }
    float RPM() const;
    int32 Gear() const;
    FString GearLabel() const;
    FString ModelName() const;
    bool IsFallback() const { return bFallback; }
    bool IsAssisted() const { return bAssist; }
    int32 CurrentSeason() const;
    int32 CurrentCarIndex() const { return CarIndex; }
    int32 CurrentCameraIndex() const { return CameraIndex; }
    void SelectCar(int32 Index);
    void SetPaintColor(const FLinearColor& Color);
    void SetCameraView(int32 Index);
    void SetSeason(int32 Index);
    void SetAssisted(bool bEnable);
    void SetDrivingEnabled(bool bEnabled);
    void ResetToRoad();
    void ResetAtStation(double Station);
    double RoadStation() const { return StationCm; }
    double TotalKm() const { return TotalDistanceCm*0.00001; }
    bool IsHighSpeedActive() const { return bHighSpeed; }
    float DriftFeedback() const { return FMath::Min(1.,FMath::Abs(DriftAngle)/32.)*RearSlip; }
    int32 DriftScore() const { return SessionDriftScore; }
    int32 DriftAward() const { return AwardNotice>0 ? LastAward : 0; }
private:
    enum class ESlide { Grip, Sliding, Recovering };
    ESlide Slide=ESlide::Grip;
    double SlideSide=0,SlideTime=0,AwardNotice=0;
    double DirectionGap=0,SlideHeld=0,ChaseYaw=0,ChaseYawVelocity=0;
    double SlideEntryKmh=0,BendAssistRate=0;
    bool bHandbrakeSpent=false;
    int32 SessionDriftScore=0,LastAward=0;
    float Stick=0,BaseFov=86;
    void UpdateSlide(double H,double Direction);
    void ClearSlide();
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY() TObjectPtr<USpringArmComponent> Arm;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<AApexRoad> Road;
    UPROPERTY() TObjectPtr<UApexMotorSound> Motor;
    UPROPERTY() TObjectPtr<UApexTireTrail> TireTrail;
    UPROPERTY() TMap<FName,TObjectPtr<UStaticMeshComponent>> MovingParts;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> PaintMaterials;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> BrakeMaterials;
    TOptional<FLinearColor> PaintChoice[3];
    double Spin=0, RearSpin=0, RearLock=0, YawVelocity=0, WingLift=0;
    float Flash=0, EffectiveGas=0, EffectsTime=0;
    bool bHighSpeed=false, bDrivingEnabled=true, bOnShoulder=false;
    int32 LastGear=1;
    UPROPERTY(Config) FRotator ImportedMeshRotation=FRotator::ZeroRotator;
    UPROPERTY(Config) FVector ImportedMeshOffset=FVector::ZeroVector;

    double Speed=0;
    // Axle center X and half track width in pawn coordinates (cm).
    FVector2D FrontContact{136.,88.}, RearContact{-136.,86.};
    bool bReversing=false;
    double TravelYaw=0;
    FVector Velocity=FVector::ZeroVector;
    double StationCm=0, RearSlip=0, TotalDistanceCm=0.;
    TArray<TPair<FVector,FVector>> NearbyRails;
    void ResolveRailContacts(const FVector& Previous,FVector& Position,double PreviousYaw,double BodyYaw);
    double Steering=0, ReleasedSteeringTarget=0;
    double DriftAngle=0, BodySlipTarget=0;
    int32 CarIndex=0;
    int32 CameraIndex=0;
    float Throttle=0, Brake=0, Left=0, Right=0, Handbrake=0, Boost=0;
    bool bAssist=false, bFallback=false;

    void ApplyCar();
    void UpdateCamera();
    void Step(double Delta);
    void StepReverse(double H,bool bWantsForward);
    void MoveOnGround(double H,double PreviousYaw,double BodyYaw);
    void CycleView();
    void CycleCar();
    void PreviousSeason();
    void FollowingSeason();
    void Animate(float Dt);
    void ToggleAssist();
    void SetThrottle(float V) { Throttle=V; }
    void SetBrake(float V) { Brake=V; }
    void SetLeft(float V) { Left=V; }
    void SetRight(float V) { Right=V; }
    void SetStick(float V) { Stick=FMath::Abs(V)>.12f ? V : 0.f; }
    void SetHandbrake(float V);
    void SetBoost(float V) { Boost=V; }
};

#include "ApexCar.h"
#include "ApexVehicleMesh.h"
#include "ApexLiveryComponent.h"
#include "ApexPlayerController.h"
#include "ApexTuning.h"
#include "ApexRoad.h"
#include "ApexStructureCollision.h"
#include "ApexRegions.h"
#include "ApexMotorSound.h"
#include "ApexTireTrail.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/CameraComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/SpringArmComponent.h"

namespace
{
// Garage order follows ApexTune::CarKey so the shop and saved profiles share IDs.
const TCHAR* Names[] = {TEXT("Bugatti Divo"),TEXT("Lamborghini V12 Vision Gran Turismo"),
    TEXT("Mercedes-AMG GT3"),TEXT("Porsche 911 Carrera 4S"),
    TEXT("Lamborghini Aventador Roadster"),TEXT("McLaren 600LT"),
    TEXT("Ferrari LaFerrari"),TEXT("Pagani Utopia")};
// Per-car handling presets built only from existing Step() parameters: top speed,
// collision length and the factory tuning multipliers applied in SetHandlingTuning.
// Car 0 keeps the previous baseline multipliers so Drive/Skidpad numbers stay comparable.
const double TopSpeed[] = {380.,315.,300.,306.,350.,328.,350.,350.};
const double LengthCm[] = {464.1,480.0,480.1,449.1,478.,460.4,470.2,467.};
const double WheelRadiusCm[] = {35.,34.,34.,34.,33.,32.,33.,36.};
const double IdleRpm[] = {900.,1000.,1000.,900.,900.,950.,1000.,850.};
const double LimitRpm[] = {7500.,9000.,8000.,7800.,8500.,8500.,9250.,7000.};
const int32 Cylinders[] = {16,12,8,6,12,8,12,12};
struct FCarHandlingBase { double Torque, Brake, Steering; };
const FCarHandlingBase HandlingBase[] = {
    {1.,1.,1.}, {0.94,1.02,1.00}, {1.00,1.06,1.06}, {0.98,1.04,1.03},
    {1.02,1.02,1.00}, {1.00,1.06,1.06}, {1.06,1.05,1.04}, {1.03,1.03,1.01}
};
// Rear wing hinge pivots (UE cm) and aero animation amounts per car.
const double WingPivot[ApexTune::CarCount][3] = {};
const double WingLiftCm[ApexTune::CarCount] = {};
const double WingAngle[ApexTune::CarCount] = {};
// Tilt of each steering column in car-local space.
const double ColumnSlope[] = {.32,0.,0.,0.,.29,.28,.30,.291};
struct FCameraSetup { FVector Mount; FRotator Angle; float Arm, Fov; };
// Chase, cockpit, hood and exterior tracking mounts in pawn space (cm).
const FCameraSetup CameraSetups[][4] = {
    {
        {FVector(-24,0,106),FRotator(-7,0,0),680.f,86.f},
        {FVector(-8,-39,102),FRotator(-5,0,0),0.f,84.f},
        {FVector(105,0,96),FRotator(-4,0,0),0.f,77.f},
        {FVector(0,0,80),FRotator(-10,38,0),1020.f,71.f},
    },
    {
        {FVector(-24,0,98),FRotator(-7,0,0),680.f,86.f},
        // Clear the central canopy rail on the exterior-only V12.
        {FVector(36,0,122),FRotator(-10,0,0),0.f,84.f},
        // The V12 glass extends down the nose. Keep the optical centre
        // above its crown and the two front arches at the frame edges.
        {FVector(65,0,101),FRotator(-6,0,0),0.f,82.f},
        {FVector(0,0,70),FRotator(-10,38,0),1020.f,71.f},
    },
    {
        {FVector(-24,0,104),FRotator(-7,0,0),680.f,86.f},
        {FVector(-53,-40.25,97),FRotator(-9,0,0),0.f,88.f},
        {FVector(95,0,96),FRotator(-4,0,0),0.f,77.f},
        {FVector(0,0,80),FRotator(-10,38,0),1020.f,71.f},
    },
    {
        {FVector(-22,0,98),FRotator(-7,0,0),680.f,86.f},
        {FVector(48,-33,128),FRotator(-10,0,0),0.f,84.f},
        {FVector(95,0,92),FRotator(-4,0,0),0.f,77.f},
        {FVector(0,0,75),FRotator(-10,38,0),1020.f,71.f},
    },
    {
        {FVector(-24,0,102),FRotator(-7,0,0),690.f,86.f},
        {FVector(-11.6,-37.6,96.6),FRotator(-9,0,0),0.f,84.f},
        {FVector(102,0,94),FRotator(-4,0,0),0.f,77.f},
        {FVector(0,0,76),FRotator(-10,38,0),1020.f,71.f},
    },
    {
        {FVector(-24,0,102),FRotator(-7,0,0),680.f,86.f},
        {FVector(-8.5,-32.04,100),FRotator(-10,0,0),0.f,86.f},
        {FVector(102,0,96),FRotator(-4,0,0),0.f,77.f},
        {FVector(0,0,78),FRotator(-10,38,0),1020.f,71.f},
    },
    {
        {FVector(-24,0,100),FRotator(-7,0,0),680.f,86.f},
        {FVector(-16.7,-32.34,93.5),FRotator(-9,0,0),0.f,84.f},
        {FVector(103,0,92),FRotator(-4,0,0),0.f,77.f},
        {FVector(0,0,76),FRotator(-10,38,0),1020.f,71.f},
    },
    {
        {FVector(-24,0,104),FRotator(-7,0,0),690.f,86.f},
        {FVector(-3.5,-33.4,96.2),FRotator(-9,0,0),0.f,86.f},
        {FVector(103,0,95),FRotator(-4,0,0),0.f,77.f},
        {FVector(0,0,78),FRotator(-10,38,0),1020.f,71.f},
    },
};
static_assert(UE_ARRAY_COUNT(ColumnSlope)==ApexTune::CarCount &&
    UE_ARRAY_COUNT(Names)==ApexTune::CarCount && UE_ARRAY_COUNT(TopSpeed)==ApexTune::CarCount &&
    UE_ARRAY_COUNT(LengthCm)==ApexTune::CarCount && UE_ARRAY_COUNT(WheelRadiusCm)==ApexTune::CarCount && UE_ARRAY_COUNT(IdleRpm)==ApexTune::CarCount &&
    UE_ARRAY_COUNT(LimitRpm)==ApexTune::CarCount && UE_ARRAY_COUNT(Cylinders)==ApexTune::CarCount && UE_ARRAY_COUNT(HandlingBase)==ApexTune::CarCount &&
    UE_ARRAY_COUNT(WingPivot)==ApexTune::CarCount && UE_ARRAY_COUNT(WingLiftCm)==ApexTune::CarCount && UE_ARRAY_COUNT(WingAngle)==ApexTune::CarCount &&
    UE_ARRAY_COUNT(CameraSetups)==ApexTune::CarCount, "Apex vehicle tables must cover every garage slot");
struct FPart { FName Name; FVector Pivot; };
const TArray<FPart> PartsByCar[]={
#include "ApexPartOffsets.inl"
};
static_assert(UE_ARRAY_COUNT(PartsByCar)==ApexTune::CarCount);

void SetFactoryFinish(UMaterialInstanceDynamic& Paint)
{
    Paint.SetScalarParameterValue(TEXT("RoughnessFactor"),.24f);
    Paint.SetScalarParameterValue(TEXT("ClearCoatRoughnessFactor"),.045f);
    Paint.SetScalarParameterValue(TEXT("Finish"),0.f);
}

void SetFactoryPaint(UMaterialInstanceDynamic& Paint, int32 CarIndex)
{
    SetFactoryFinish(Paint);
    // The original four have authored base colours and liveries. The new four
    // share the garage's first swatch for first use and factory resets.
    if(CarIndex>=4)
    {
        const auto& Catalog=GetDefault<AApexPlayerController>()->GetCatalog();
        Paint.SetVectorParameterValue(TEXT("BaseColorFactor"),Catalog[CarIndex].Paints[0].LinearColor);
    }
}
}

AApexCar::AApexCar()
{
    PrimaryActorTick.bCanEverTick=true;
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("GroundPivot"));
    Body=CreateDefaultSubobject<UApexVehicleMesh>(TEXT("Body"));
    Body->SetupAttachment(RootComponent);
    CabinDash=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CabinDash"));
    CabinWheel=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CabinWheel"));
    InstrumentPanel=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("InstrumentPanel"));
    RearPlate=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("RearPlate"));
    for(UMeshComponent* Part : TArray<UMeshComponent*>{CabinDash,CabinWheel,InstrumentPanel,RearPlate})
    {
        Part->SetupAttachment(RootComponent);
        Part->SetVisibility(false);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCastShadow(false);
        Part->SetVisibleInRayTracing(false);
    }
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ContactShadow=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ContactShadow"));
    ContactShadow->SetupAttachment(RootComponent);
    ContactShadow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ContactShadow->SetCastShadow(false);
    ContactShadow->SetVisibleInRayTracing(false);
    ContactShadow->SetReceivesDecals(false);
    ContactShadow->SetGenerateOverlapEvents(false);
    ContactShadow->SetCanEverAffectNavigation(false);
    ContactShadow->SetVisibility(false);
    Arm=CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));
    Arm->SetupAttachment(RootComponent);
    Arm->AddTickPrerequisiteActor(this);
    Arm->bDoCollisionTest=false;
    Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("DriverCamera"));
    Camera->SetupAttachment(Arm,USpringArmComponent::SocketName);
    Motor=CreateDefaultSubobject<UApexMotorSound>(TEXT("PowertrainSound"));
    Motor->SetupAttachment(RootComponent);
    Motor->bAutoActivate=false;
    TireTrail=CreateDefaultSubobject<UApexTireTrail>(TEXT("TireMist"));
    TireTrail->SetupAttachment(RootComponent);
    Livery=CreateDefaultSubobject<UApexLiveryComponent>(TEXT("Livery"));
}

void AApexCar::BeginPlay()
{
    Super::BeginPlay();
    for(TActorIterator<AApexRoad> It(GetWorld());It;++It) { Road=*It; break; }
    ApplyCar();
    // Possession can restore the session before the body mesh is ready for its livery.
    if(const auto* Driver=Cast<AApexPlayerController>(GetController())) ApplyTuning(Driver->TuneDraft());
    ResetToRoad();
    if(bDrivingEnabled) Motor->Start();
}

void AApexCar::SetupPlayerInputComponent(UInputComponent* I)
{
    Super::SetupPlayerInputComponent(I);
    I->BindAxis("Throttle",this,&AApexCar::SetThrottle);
    I->BindAxis("Brake",this,&AApexCar::SetBrake);
    I->BindAxis("SteerLeft",this,&AApexCar::SetLeft);
    I->BindAxis("SteerRight",this,&AApexCar::SetRight);
    I->BindAxis("SteerStick",this,&AApexCar::SetStick);
    I->BindAxis("Handbrake",this,&AApexCar::SetHandbrake);
    I->BindAxis("Boost",this,&AApexCar::SetBoost);
    I->BindAction("Camera",IE_Pressed,this,&AApexCar::CycleView);
    I->BindAction("NextCar",IE_Pressed,this,&AApexCar::CycleCar);
    I->BindAction("AutoDrive",IE_Pressed,this,&AApexCar::ToggleAssist);
    I->BindAction("PilotMode",IE_Pressed,this,&AApexCar::ToggleSportPilot);
    I->BindAction("ResetCar",IE_Pressed,this,&AApexCar::ResetToRoad);
}

void AApexCar::ApplyCar()
{
    const FString Id=ApexTune::CarKey(CarIndex);
    Rig={};
    for(auto& Part:MovingParts) Part.Value->DestroyComponent();
    MovingParts.Empty();
    PaintMaterials.Reset();
    SecondaryPaintMaterials.Reset();
    TailMaterials.Reset();
    StopMaterials.Reset();
    Body->EmptyOverrideMaterials();
    const FString Path=FString::Printf(TEXT("/Game/Cars/%s/SM_%s.SM_%s"),*Id,*Id,*Id);
    UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
    bFallback=!Mesh;
    FrontContact=FVector2D(120.,80.);
    RearContact=FVector2D(-120.,80.);
    FrontWheelRadius=RearWheelRadius=WheelRadiusCm[CarIndex];
    LastLampBrake=-1.f;
    if(!Mesh)
    {
        UE_LOG(LogTemp,Warning,TEXT("Apex: missing vehicle asset %s"),*Path);
        Mesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    }
    if(bFallback) Body->SetStaticMesh(Mesh);
    if(!Mesh) return;
    if(bFallback)
    {
        Body->SetRelativeTransform(FTransform(FRotator::ZeroRotator,FVector(0,0,50),FVector(4.,1.85,1.)));
        ContactShadow->SetVisibility(false);
        return;
    }
    // The combined SM_<id> mesh includes wheels touching ground y=0, so its bounds
    // define the correct scale and ground pivot for the body-only close-view shell.
    const FBox Box=Mesh->GetBoundingBox().TransformBy(FTransform(ImportedMeshRotation).ToMatrixWithScale());
    const double Scale=LengthCm[CarIndex]/FMath::Max(1.,Box.GetSize().X);
    const FVector Pivot(Box.GetCenter().X,Box.GetCenter().Y,Box.Min.Z);
    Body->SetRelativeTransform(FTransform(ImportedMeshRotation,ImportedMeshOffset-Pivot*Scale,FVector(Scale)));
    const FString RigDir=FString::Printf(TEXT("/Game/Cars/Rig/%s/"),*Id);
    const FString ShellPath=FString::Printf(TEXT("/Game/Cars/Blender/SM_%s_shell.SM_%s_shell"),*Id,*Id);
    auto* Shell=LoadObject<UStaticMesh>(nullptr,*ShellPath);
    if(!Shell) Shell=LoadObject<UStaticMesh>(nullptr,*(RigDir+TEXT("Body.Body")));
    Body->SetStaticMesh(Shell ? Shell : Mesh);
    if(Shell)
    {
        for(const FPart& Part:PartsByCar[CarIndex])
        {
            const FString Name=Part.Name.ToString();
            auto* PartMesh=LoadObject<UStaticMesh>(nullptr,*(RigDir+Name+TEXT(".")+Name));
            if(!ensure(PartMesh)) continue;
            auto* Comp=NewObject<UApexVehicleMesh>(this);
            Comp->SetupAttachment(Body);
            Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Comp->SetStaticMesh(PartMesh);
            Comp->SetRelativeLocation(Part.Pivot);
            if (Part.Name==TEXT("WheelFrontRight") || Part.Name==TEXT("WheelRearRight"))
            {
                const FVector Hub=Body->GetRelativeTransform().TransformPosition(Part.Pivot);
                const bool bFront=Part.Name==TEXT("WheelFrontRight");
                (bFront ? FrontContact : RearContact)=FVector2D(Hub.X,FMath::Abs(Hub.Y));
                const double Radius=Hub.Z-ImportedMeshOffset.Z;
                if(Radius>15. && Radius<80.) (bFront ? FrontWheelRadius : RearWheelRadius)=float(Radius);
            }
            Comp->SetVisibility(!Name.StartsWith(TEXT("Flame")));
            Comp->RegisterComponent();
            MovingParts.Add(Part.Name,Comp);
        }
    }
    // Soft ground contact shadow sized to the scaled car footprint.
    if(auto* Plane=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")))
    {
        ContactShadow->SetStaticMesh(Plane);
        if(auto* Shadow=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Cars/Materials/M_ApexCarContactShadow.M_ApexCarContactShadow")))
            ContactShadow->SetMaterial(0,Shadow);
        const FVector Footprint=Box.GetSize()*Scale;
        ContactShadow->SetRelativeLocation(FVector(0,0,-1.7));
        ContactShadow->SetRelativeRotation(FRotator::ZeroRotator);
        ContactShadow->SetRelativeScale3D(FVector(Footprint.X*1.50/100.,Footprint.Y*1.50/100.,1.));
        ContactShadow->SetVisibility(true);
    }
    auto CollectMaterials=[&](UStaticMeshComponent* Component)
    {
        for(int32 I=0;I<Component->GetNumMaterials();++I)
        {
            const auto* Material=Component->GetMaterial(I);
            if(!Material) continue;
            const FString Name=Material->GetName();
            const FString Lower=Name.ToLower();
            const bool bSecondary=Lower.Contains(TEXT("secondarypaint"));
            const bool bPaint=!bSecondary && (Lower.Equals(TEXT("bodypaint")) ||
                Lower.EndsWith(TEXT("_bodypaint")) || Lower.Contains(TEXT("bodypaint")) ||
                Lower.EndsWith(TEXT("_body")));
            if(bPaint)
            {
                if(auto* Paint=Component->CreateDynamicMaterialInstance(I))
                {
                    SetFactoryPaint(*Paint,CarIndex);
                    PaintMaterials.Add(Paint);
                }
            }
            else if(bSecondary)
            {
                if(auto* Paint=Component->CreateDynamicMaterialInstance(I))
                {
                    SetFactoryFinish(*Paint);
                    SecondaryPaintMaterials.Add(Paint);
                }
            }
            if(Lower.Contains(TEXT("taillamp")) || Lower.Contains(TEXT("taillight")) ||
                Lower.Contains(TEXT("tail_light")))
            {
                if(auto* Tail=Component->CreateDynamicMaterialInstance(I)) TailMaterials.Add(Tail);
            }
            else if(Lower.Contains(TEXT("stoplamp")) || Lower.Contains(TEXT("brakelight")) ||
                Lower.Contains(TEXT("brake_light")))
            {
                if(auto* Stop=Component->CreateDynamicMaterialInstance(I)) StopMaterials.Add(Stop);
            }
        }
    };
    CollectMaterials(Body);
    static const FName Wheels[]={TEXT("WheelFrontLeft"),TEXT("WheelFrontRight"),TEXT("WheelRearLeft"),TEXT("WheelRearRight")};
    static const FName Flames[]={TEXT("Flame0"),TEXT("Flame1"),TEXT("Flame2"),TEXT("Flame3")};
    for(int32 I=0;I<4;++I)
    {
        Rig.Wheels[I]=MovingParts.FindRef(Wheels[I]);
        Rig.Flames[I]=MovingParts.FindRef(Flames[I]);
    }
    Rig.FrontCalipers[0]=MovingParts.FindRef(TEXT("CaliperFrontLeft"));
    Rig.FrontCalipers[1]=MovingParts.FindRef(TEXT("CaliperFrontRight"));
    Rig.Column=MovingParts.FindRef(TEXT("Steering"));
    Rig.Needle=MovingParts.FindRef(TEXT("Needle"));
    Rig.Wing=MovingParts.FindRef(TEXT("Wing"));
    for(const auto& Part:MovingParts) CollectMaterials(Part.Value);
    if(PaintChoice[CarIndex].IsSet()) SetPaintColor(PaintChoice[CarIndex].GetValue());
    UpdateBrakeLights();
    SetupCockpit(CameraSetups[CarIndex][1].Mount);
    LastGear=Gear();
}

void AApexCar::ResetToRoad()
{
    ResetAtStation(StationCm);
}
double AApexCar::TrackHalfWidthCm() const
{
    return ApexRegions::HalfWidthCm(StationCm);
}

void AApexCar::ResetAtStation(double Station)
{
    if(Road) Road->GrassPress.Reset();
    StationCm=Station;
    TravelYaw=AApexRoad::HeadingAt(Station);
    SetActorLocationAndRotation(AApexRoad::RoadPointAt(Station)+FVector(0,0,2),FRotator(0,TravelYaw,0));
    Velocity=FVector::ZeroVector;
    ClearSlide();
    Speed=Steering=ReleasedSteeringTarget=DriftAngle=0;
    bLastSteerFromStick=false;
    RacingLineBlend=PilotSlipRate=HandoffSlip=HandoffTime=0.;
    bReturningToCruise=false;
    bReversing=false;
    UpdateCamera();
    YawVelocity=Spin=RearSpin=RearLock=WingLift=Flash=0;
    EffectiveBrake=EffectiveGas=0.f;
    UpdateBrakeLights();
    bHighSpeed=false;
    LastGear=1;
    TireTrail->ClearTrail();
}

void AApexCar::Tick(float Dt)
{
    Super::Tick(Dt);
    double Remaining=FMath::Clamp(double(Dt),0.,.15);
    while(bDrivingEnabled && Remaining>SMALL_NUMBER)
    {
        const double H=FMath::Min(Remaining,1./90.);
        Step(H);
        Remaining-=H;
    }
    if(Road)
    {
        Road->Stream(StationCm);
        if(bDrivingEnabled) Road->GrassPress.Update(GetActorTransform(),FrontContact,RearContact,Dt);
    }
    if(bDrivingEnabled) Animate(FMath::Clamp(Dt,0.f,.15f));
}

void AApexCar::ClearSlide()
{
    Slide=ESlide::Grip;
    bHandbrakeSpent=Handbrake>.1f;
    SlideHeld=DirectionGap=SlideSide=RearSlip=BodySlipTarget=AwardNotice=0.;
    Attempt = {};
    SlideEntryKmh=BendAssistRate=SweepLoad=0.;
    SweepTurnRate=SweepBodyRate=ExitRemaining=ExitSlip=0.;
    bExitReleased=bUnwindInBend=false;
    LastAward=0;
}

FApexDriftRating AApexCar::LiveDriftRating() const
{
    if (DriftSeconds() <= 0.) return {};
    const double Error = FMath::FindDeltaAngleDegrees(AApexRoad::HeadingAt(StationCm), TravelYaw);
    return Attempt.Finish(SpeedKmh(), Error, ScoreThreshold);
}

void AApexCar::FinishDrift(bool bImpact)
{
    if (bImpact && Slide == ESlide::Sliding) Slide = ESlide::Recovering;
    if (DriftSeconds() <= 0.) return;
    LastAward = bImpact ? 0 : PendingDriftPoints();
    SessionDriftScore += LastAward;
    LastRating = bImpact ? FApexDriftRating{0, TEXT("碰撞中断")} : LiveDriftRating();
    bNewBest = SessionBest != INDEX_NONE && LastRating.Percent > SessionBest;
    SessionBest = FMath::Max(SessionBest, LastRating.Percent);
    AwardNotice = RatingLifetime;
    Attempt = {};
}

void AApexCar::SetBrake(float V)
{
    // S doubles as reverse. A brake takeover must stop and hold, even if
    // the player keeps the pedal down after the car has come to rest.
    if(V<=.1f) bPilotBrakeHeld=false;
    else if(bAssist && Brake<=.1f)
    {
        bPilotBrakeHeld=true;
        SetAssisted(false);
    }
    Brake=FMath::Clamp(V,0.f,1.f);
}

void AApexCar::SetHandbrake(float V)
{
    if(bAssist && V>.1f && Handbrake<=.1f) SetAssisted(false);
    Handbrake=FMath::Clamp(V,0.f,1.f);
}

void AApexCar::UpdateSlide(double H,double Direction)
{
    const bool Held=Handbrake>.1f;
    const double Kmh=SpeedKmh();
    AwardNotice=FMath::Max(0.,AwardNotice-H);
    if(!Held) bHandbrakeSpent=false;
    const bool bTurning=FMath::Abs(Direction)>.1;
    if(Slide!=ESlide::Sliding && Held && !bHandbrakeSpent && !bAssist && Kmh>=18. && bTurning)
    {
        if (Attempt.Seconds == 0.) Attempt.EntryKmh = Kmh;
        AwardNotice = 0.;
        // A new handbrake slide now owns the existing slip. Cancel the
        // independent handoff ease, or a sweep adds the old angle twice.
        if(HandoffTime>0.)
        {
            HandoffTime=0.;
            BodySlipTarget=DriftAngle;
            RearSlip=FMath::SmoothStep(1.,12.,FMath::Abs(DriftAngle));
        }
        Slide=ESlide::Sliding;
        SlideSide=FMath::Sign(Direction);
        SlideEntryKmh=Kmh;
        SweepTurnRate=0.;
        SlideHeld=DirectionGap=0.;
        bHandbrakeSpent=true;
    }
    if(Slide==ESlide::Sliding)
    {
        DirectionGap=bTurning?0.:DirectionGap+H;
        if(!Held || Kmh<12. || bAssist || DirectionGap>.12)
        {
            if(!Held && Kmh>=18. && !bAssist)
            {
                const double TapAngle=(9.-5.*SweepLoad)*FMath::SmoothStep(0.,.07,SlideHeld)*(1.-FMath::SmoothStep(.12,.28,SlideHeld));
                if(TapAngle>0.) BodySlipTarget=SlideSide*FMath::Max(SlideSide*BodySlipTarget,TapAngle);
            }
            Slide=ESlide::Recovering;
            if(DirectionGap>.12) bHandbrakeSpent=false;
        }
        else
        {
            // Keep one continuous slide through the neutral frames between A and D.
            SlideHeld+=H;
            if(Direction*SlideSide<-.1)
            {
                // A deliberate countersteer must not inherit the previous bend's preview.
                SweepLoad=SweepTurnRate=SweepBodyRate=BendAssistRate=0.;
                SlideSide=FMath::Sign(Direction);
            }
            if (FMath::Abs(DriftAngle) >= 8. - 5.5 * SweepLoad)
                Attempt.Sample(H, FMath::Abs(DriftAngle), SweepLoad, bOnShoulder);
        }
    }
    // Fixed rates per second make recovery independent of the render frame rate.
    RearSlip=FMath::FInterpConstantTo(RearSlip,Slide==ESlide::Sliding?1.:0.,H,Slide==ESlide::Sliding?8.:2.8);
    if(Slide==ESlide::Recovering && RearSlip==0. && FMath::Abs(DriftAngle)<4.-3.65*SweepLoad)
    {
        FinishDrift(false);
        Slide=ESlide::Grip;
    }
}

void AApexCar::Step(double H)
{
    if (!Road) return;
    FVector P=GetActorLocation();
    // Reselect a branch only after the car has actually left its own corridor.
    // This allows an off-road approach to hit the rails on the returning leg.
    FVector RoadCenter=AApexRoad::RoadPointAt(StationCm);
    double RoadDistanceSq=FVector::DistSquared2D(P,RoadCenter);
    if(RoadDistanceSq>1100.*1100.)
    {
        const double Candidate=AApexRoad::NearestStation(P,StationCm);
        const FVector OtherCenter=AApexRoad::RoadPointAt(Candidate);
        const double OtherDistanceSq=FVector::DistSquared2D(P,OtherCenter);
        if(FMath::Sqrt(OtherDistanceSq)+250.<FMath::Sqrt(RoadDistanceSq))
        {
            StationCm=Candidate;
            RoadCenter=OtherCenter;
            RoadDistanceSq=OtherDistanceSq;
        }
    }
    const double Input=FMath::Clamp(double(Right-Left+Stick),-1.,1.);
    double CruiseSpeed=112./.036;
    const double BaseYawRate=FMath::Min(Speed*.16, 92000./FMath::Max(750.,Speed));
    // Finish unwinding the racing line before cruise takes over the steering.
    if(bAssist && !bReversing && (bSportPilot || bReturningToCruise))
    {
        StepSportPilot(H,TopSpeed[CarIndex]);
        return;
    }
    if(bAssist)
    {
        for(int32 I=0;I<=20;++I)
        {
            const double Ahead=I*750.;
            const double K=FMath::Max(.000001,FMath::Abs(AApexRoad::CurvatureAt(StationCm+Ahead)));
            CruiseSpeed=FMath::Min(CruiseSpeed,FMath::Sqrt(720./K+2*720.*Ahead));
        }
        const double Ahead=FMath::Clamp(Speed*.50,600.,2400.);
        const FVector Aim=AApexRoad::RoadPointAt(StationCm+Ahead)-P;
        const double TargetAngle=FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(TravelYaw,Aim.Rotation().Yaw));
        const double Requested=FMath::RadiansToDegrees(2.*Speed*FMath::Sin(TargetAngle)/FMath::Max(100.,Aim.Size2D()));
        Steering=FMath::Clamp(Requested/FMath::Max(5.,BaseYawRate),-1.,1.);
    }
    else if(Left>0 && Right>0) Steering=0;
    else if(Stick!=0 && Left==0 && Right==0) Steering=FMath::Clamp(Stick*SteeringResponse,-1.,1.);
    else if(Input!=0)
    {
        if(Input*Steering<0) Steering=0;
        Steering=FMath::Clamp(Steering+Input*H*3.2*SteeringResponse,-1.,1.);
    }
    else Steering=FMath::FInterpConstantTo(Steering,ReleasedSteeringTarget,H,bLastSteerFromStick?6.:.5);
    // A centred stick requests straight wheels. Keep the tunable retained
    // lock for keys and latch it only while steering, as before.
    if(bAssist || Left>0 || Right>0 || Stick!=0)
    {
        bLastSteerFromStick=!bAssist && Left==0 && Right==0;
        ReleasedSteeringTarget=bLastSteerFromStick?0.:RetainedSteering*Steering;
    }
    const double HalfWidth=TrackHalfWidthCm();
    // Gravel feedback starts at the actual edge. Keep the compacted verge
    // drivable so a slide does not lose its steering assist mid-corner.
    constexpr double FirmShoulderLimitCm=ApexRegions::PavedHalfWidthCm;
    const bool OffRoad=RoadDistanceSq>FirmShoulderLimitCm*FirmShoulderLimitCm;
    bOnShoulder=RoadDistanceSq>HalfWidth*HalfWidth;
    const double MaxSpeed=(OffRoad?105.:TopSpeed[CarIndex])/.036;
    const bool bWantsForward=bAssist || bPilotBrakeHeld || Throttle>.1f || Boost>.1f;
    if(!bReversing && !bWantsForward && Brake>.1f && Speed<=.001)
    {
        bReversing=true;
        ClearSlide();
    }
    bReversing=bReversing && (Speed>.001 || (!bWantsForward && Brake>.1f));
    const double HandPressure=bAssist && !bReversing ? 0. : double(Handbrake);
    RearLock=FMath::FInterpConstantTo(RearLock,HandPressure,H,HandPressure>RearLock?2.7:3.5);
    YawVelocity*=FMath::Exp(-6.*H); // residual angular impulse from rail contacts
    if(bReversing)
    {
        StepReverse(H,bWantsForward);
        return;
    }
    bHighSpeed=!bAssist && Boost>.1f && Handbrake<.1f && Brake<.1f;
    const double DriverGas=bPilotBrakeHeld ? 0. : FMath::Clamp(FMath::Max(double(Throttle),bHighSpeed?1.:0.),0.,1.);
    const double Gas=bAssist?FMath::Clamp((CruiseSpeed-Speed)/240.,0.,1.):DriverGas;
    EffectiveGas=Gas;
    // Finish a committed switchback at the end of its curvature ramp.
    // Follow the exit tangent briefly while the tires regain traction.
    // Use the latched entry speed so accelerating out cannot shorten a
    // recovery already under way. Leave room for the next bend at speed.
    const double ExitDuration=FMath::Lerp(.92,.75,FMath::SmoothStep(105.,185.,SlideEntryKmh));
    const bool Countersteer=Input*SlideSide<-.1;
    if(ExitRemaining>0. && FMath::Abs(Input)<.1) bExitReleased=true;
    const bool TurnAgain=ExitRemaining>0. && bExitReleased && FMath::Abs(Input)>.1;
    // Releasing both controls just past the apex used to retain most of
    // the keyboard lock. Only carry a committed slide through its last
    // 35 m. A new input cancels it, and we never pull the car to centre.
    const bool Released=HandPressure<.1 && FMath::Abs(Input)<.1;
    const bool NearExit=Released && SlideHeld>.45 && Slide!=ESlide::Grip &&
        AApexRoad::CurvatureAt(StationCm)*SlideSide>0. &&
        AApexRoad::CurvatureAt(StationCm-500.)*SlideSide>.00026 &&
        AApexRoad::CurvatureAt(StationCm+3500.)==0. &&
        FMath::Abs(FMath::FindDeltaAngleDegrees(TravelYaw,AApexRoad::HeadingAt(StationCm)))<14.;
    const bool OnExit=Slide!=ESlide::Grip && SlideHeld>.28 &&
        AApexRoad::CurvatureAt(StationCm-2.)==0. &&
        AApexRoad::CurvatureAt(StationCm-1100.)*SlideSide>.00026;
    if(OffRoad || bAssist || Countersteer || TurnAgain || FMath::Abs(YawVelocity)>5. ||
        (bUnwindInBend && (!Released || SpeedKmh()<12.)))
    {
        ExitRemaining=0.;
        bUnwindInBend=false;
    }
    else if(ExitRemaining<=0. && !bUnwindInBend && (OnExit || NearExit))
    {
        bUnwindInBend=NearExit;
        ExitRemaining=ExitDuration;
        ExitSlip=FMath::FindDeltaAngleDegrees(AApexRoad::HeadingAt(StationCm),GetActorRotation().Yaw);
        bExitReleased=FMath::Abs(Input)<.1;
        Slide=ESlide::Recovering;
        bHandbrakeSpent=true;
    }
    if(ExitRemaining>0. || bUnwindInBend)
    {
        ExitRemaining=FMath::Max(0.,ExitRemaining-H);
        Steering=FMath::Clamp(Steering,-ExitRemaining/ExitDuration,ExitRemaining/ExitDuration);
        ReleasedSteeringTarget=0.;
        if(Handbrake>.1f) bHandbrakeSpent=true;
    }
    UpdateSlide(H,Input);
    // At 180 km/h a 60 m sweep needs about 48 deg/s. Raise chassis yaw and
    // tire authority together so steering can redirect the car in grip.
    double GripScale=1.;
    if(!bAssist && Slide==ESlide::Grip && !OffRoad && HandPressure==0.)
    {
        const double Kmh=SpeedKmh();
        const double SteeringLoad=FMath::SmoothStep(0.,.2,FMath::Abs(Steering));
        GripScale+=.80*FMath::SmoothStep(55.,120.,Kmh)
                  +1.12*FMath::SmoothStep(120.,180.,Kmh)*SteeringLoad;
    }
    const double YawRate=BaseYawRate*GripScale;

    // On a gentle exit, unwind a little of the held keyboard lock while the
    // tires recover. A fresh steering input always takes precedence.
    const double Curve=Slide==ESlide::Grip ? 0. : AApexRoad::CurvatureAt(StationCm);
    const double GentleSweep=OffRoad ? 0. : FMath::SmoothStep(.000015,.00009,Curve*SlideSide)*
        (1.-FMath::SmoothStep(.00017,.00026,FMath::Abs(Curve)));
    // Keep the turn-in progressive on open roads, even at the end of the
    // curve where the instantaneous curvature drops to zero. A tighter
    // bend or a deliberate reversal always has full steering authority.
    // Peak curvature on either side identifies the 9-10 m transition ramps
    // of a 90/120/180 degree bend, where the local radius alone is misleading.
    double SoftEntry=0.;
    if(Slide==ESlide::Sliding && !OffRoad && (Input*SlideSide>.1 || (Input==0. && SweepLoad>0.)))
    {
        const double Peak=FMath::Max3(FMath::Abs(Curve),FMath::Abs(AApexRoad::CurvatureAt(StationCm-1100.)),
            FMath::Abs(AApexRoad::CurvatureAt(StationCm+1100.)));
        const double Open=1.-FMath::SmoothStep(.00017,.00026,Peak);
        // Read the start of a long bend before the rear axle reaches full lock.
        const double FastSweep=FMath::SmoothStep(110.,145.,SpeedKmh());
        const double Ahead=AApexRoad::CurvatureAt(StationCm+800.+600.*FastSweep)*SlideSide;
        SoftEntry=FMath::Max3(GentleSweep,SweepLoad,FMath::SmoothStep(.00001,.00006,Ahead))*Open;
        const double Load=FMath::Max(GentleSweep,FastSweep*FMath::SmoothStep(.00001,.00006,Ahead))*Open;
        SweepLoad=FMath::FInterpConstantTo(SweepLoad,Load,H,Load>SweepLoad?8.:1.6-1.4*FastSweep);
    }
    else if(Slide==ESlide::Recovering && !Countersteer && !OffRoad && !bAssist)
    {
        SoftEntry=SweepLoad;
        // Release the retained keyboard lock as the rear tires regrip.
        Steering*=FMath::Exp(-10.*SoftEntry*H);
        ReleasedSteeringTarget*=FMath::Exp(-20.*SoftEntry*H);
    }
    else SweepLoad=0.;
    const double Heading=Slide==ESlide::Grip ? 0. : AApexRoad::HeadingAt(StationCm);
    auto RoadOffset=[&]()
    {
        const FVector RoadRight=FRotator(0,Heading,0).RotateVector(FVector::RightVector);
        return FVector::DotProduct(P-RoadCenter,RoadRight);
    };
    double Catch=0.;
    if(Slide==ESlide::Recovering && Left==0 && Right==0 && Stick==0 && !OffRoad && !bAssist)
    {
        const double Overturn=SlideSide*FMath::FindDeltaAngleDegrees(Heading,GetActorRotation().Yaw);
        Catch=(1.-FMath::SmoothStep(.00016,.00026,FMath::Abs(Curve)))*
            FMath::SmoothStep(2.,16.,Overturn)*FMath::SmoothStep(3.,16.,FMath::Abs(DriftAngle));
        const double InwardTravel=SlideSide*FMath::FindDeltaAngleDegrees(Heading,TravelYaw);
        const double InsideOffset=SlideSide*RoadOffset();
        const double InsideLane=FMath::SmoothStep(80.,230.,InsideOffset)*FMath::SmoothStep(-3.,2.,InwardTravel);
        Catch=FMath::Max(Catch,GentleSweep*FMath::Max(InsideLane,FMath::SmoothStep(0.,5.,InwardTravel)));
        const double Unwind=FMath::Exp(-(1.5+2.*GentleSweep)*Catch*H);
        Steering*=Unwind;
        ReleasedSteeringTarget*=Unwind;
    }

    const double SpeedRatio=Speed/MaxSpeed;
    const double Resistance=48.+Speed*.033+400.*SpeedRatio*SpeedRatio;
    const double Pedal=bAssist?FMath::Clamp((Speed-CruiseSpeed)/340.,0.,1.):Brake;
    EffectiveBrake=float(FMath::Max(Pedal,HandPressure));
    const double PreviousYaw=GetActorRotation().Yaw;
    const double SteeredYaw=Steering*YawRate*(1.-.46*SoftEntry);
    // Hand control back immediately, unwinding the existing tail angle
    // separately so manual steering never inherits it as a heading change.
    const double FreeYaw=PreviousYaw-HandoffSlip*FMath::SmoothStep(0.,HandoffDuration,HandoffTime);
    double BodyYaw=FMath::UnwindDegrees(FreeYaw+(SteeredYaw+YawVelocity)*H);
    const double SignedSlip=FMath::Sin(FMath::DegreesToRadians(DriftAngle));
    const double LateralSlip=FMath::Abs(SignedSlip);
    const double PoweredSlide=RearSlip*Gas*FMath::SmoothStep(12.,32.,SpeedKmh());
    const double HandDrag=RearLock*FMath::Lerp(460.,155.,PoweredSlide);
    // Additional tire scrub follows the actual angle; a tap spends little speed.
    const double Scrub=115.*RearSlip*FMath::SmoothStep(.04,.42,LateralSlip)*FMath::SmoothStep(22.,60.,SpeedKmh());
    const double Drag=Resistance+Pedal*BrakeDeceleration+
        (HandDrag+LateralSlip*Speed*.10+Scrub)*(1.-.44*SoftEntry);
    const FVector DriveAxis=FRotator(0,BodyYaw,0).Vector();
    const double RearDrive=FMath::Lerp(1.,.4+.15*PoweredSlide,RearLock);
    const double Engine=(bAssist?540.:835.)*FMath::Max(.50,1.-.45*SpeedRatio);
    const double Extra=bHighSpeed?400.:0.;
    Velocity+=DriveAxis*(Gas*(Engine+Extra)*TorqueScale*(1.-FMath::Clamp(Pedal,0.,1.))*RearDrive*H);
    Velocity=Velocity.GetSafeNormal2D()*FMath::Max(0.,Velocity.Size2D()-Drag*H);
    double NextSpeed=FMath::Min(12000.,Velocity.Size2D());
    if(Slide==ESlide::Sliding && (!OffRoad || SpeedKmh()<75.) && Pedal<.01 && Gas>0.)
    {
        // With throttle held, avoid an initial surge as the handbrake bites and
        // meter the speed spent at full lock. Foot braking and impacts stay independent.
        const double MaxLoss=(1.-.36*SoftEntry)*FMath::Lerp(102.,415.,FMath::SmoothStep(55.,165.,SpeedKmh()));
        const double MinLoss=FMath::Min(MaxLoss,18.-10.*SoftEntry+(1.-.86*SoftEntry)*
            RearSlip*FMath::SmoothStep(.06,.48,LateralSlip)*
            FMath::Lerp(65.,175.,FMath::SmoothStep(48.,95.,SpeedKmh())));
        const double HeldSpeed=FMath::Clamp(NextSpeed,FMath::Max(0.,Speed-MaxLoss*H),FMath::Max(0.,Speed-MinLoss*H));
        NextSpeed=FMath::Lerp(NextSpeed,HeldSpeed,Gas*FMath::SmoothStep(22.,45.,SpeedKmh()));
    }
    Speed=NextSpeed;
    // The tire force can only redirect momentum by a bounded amount per step.
    // With the rear wheels locked, most of the entry velocity remains down-track.
    const double VelocityYaw=Speed>1.?Velocity.Rotation().Yaw:BodyYaw;
    const double Slip=FMath::FindDeltaAngleDegrees(VelocityYaw,BodyYaw);
    constexpr double EffectiveGravity=980.*2.5;
    constexpr double FrontLoad=.55,RearToFrontGrip=.65;
    const double RearFriction=FMath::Lerp(.8,.4,RearLock);
    const double Grip=EffectiveGravity*(FrontLoad*.8+(1.-FrontLoad)*RearToFrontGrip*RearFriction)*(OffRoad?.82:1.);
    const double Kmh=SpeedKmh();
    // Give the front axle room to tighten a slide, tapering the assist at highway speeds.
    const double DriftAssist=1.-.65*FMath::SmoothStep(110.,160.,Kmh);
    const double TireTurn=FMath::RadiansToDegrees(Grip*GripScale*(1.+.32*RearSlip*DriftAssist)/FMath::Max(480.,Speed))*H;
    // At speed, steering commands a turn radius: doubling entry speed must not
    // quadruple the space a held handbrake needs to turn the car.
    const double ArcadeBlend=RearSlip*FMath::SmoothStep(90.,115.,Kmh);
    const double MaxTurn=FMath::Lerp(TireTurn,FMath::RadiansToDegrees(Speed/1700.)*H,ArcadeBlend);
    // Front wheels steer the trajectory; the rear axle seeks a bounded slip angle.
    // Preserve entry momentum as the body rotates, without accumulating yaw each frame.
    const double TightCorner=.12*(1.-FMath::SmoothStep(60.,76.,Kmh));
    const double FastEntry=.38*FMath::SmoothStep(80.,94.,Kmh)*DriftAssist;
    const double FrontTurn=Steering*FMath::Lerp(YawRate*(.80+TightCorner+FastEntry),
        FMath::RadiansToDegrees(Speed/3000.),ArcadeBlend)*H;
    double Turn=FMath::Lerp(Slip,FrontTurn,RearSlip);
    // Rear contact slip reduces the yaw rate of the velocity vector. This
    // lets the tail travel outward, even when front lock follows the bend.
    // Fade the extra displacement near the outside edge, never steer to a line.
    const double OuterRoom=SoftEntry>0. ? 1.-FMath::SmoothStep(140.,370.,-SlideSide*RoadOffset()) : 0.;
    const double SlipRate=24.*SignedSlip*OuterRoom;
    double DesiredAssistRate=0.;
    if(Slide==ESlide::Sliding && !OffRoad && Input*SlideSide>.1)
    {
        // Estimate the curvature of a lane parallel to the road at the driver's
        // current offset. No world-space point pulls the car toward the center.
        const double Preview=FMath::Clamp(Speed*.12,120.,620.);
        const double Bend=FMath::Lerp(Curve,AApexRoad::CurvatureAt(StationCm+Preview),.65);
        const double Lateral=RoadOffset();
        const double ParallelCurve=Bend/(1.-FMath::Clamp(Lateral,-450.,450.)*Bend);
        const double HeadingError=FMath::FindDeltaAngleDegrees(VelocityYaw,Heading);
        const double Weight=FMath::SmoothStep(.000015,.00014,Bend*SlideSide)*
            (1.-FMath::SmoothStep(20.,48.,FMath::Abs(HeadingError)))*
            (1.-FMath::SmoothStep(FirmShoulderLimitCm-110.,FirmShoulderLimitCm,FMath::Abs(Lateral)));
        const double LaneRate=FMath::RadiansToDegrees(Speed*ParallelCurve)+FMath::Clamp(HeadingError*2.,-12.,12.);
        const double Hairpin=FMath::SmoothStep(.00032,.00045,FMath::Abs(Bend));
        DesiredAssistRate=Weight*RearSlip*FMath::Lerp(.48,.84+.10*Hairpin,ArcadeBlend)*
            (LaneRate*FMath::Abs(Steering)-FrontTurn/H);
        // Let the loaded front tires carry the car a little farther into a sweep.
        // Ease off once the velocity points inside or the car reaches the inside lane.
        const double InsideRoom=1.-FMath::SmoothStep(60.,260.,Lateral*SlideSide);
        const double InsideHeading=-HeadingError*SlideSide;
        DesiredAssistRate+=(9.-8.5*SoftEntry)*Steering*RearSlip*GentleSweep*Weight*DriftAssist*
            InsideRoom*(1.-FMath::SmoothStep(3.,14.,InsideHeading));
        // As the inside shoulder approaches, let the front axle settle onto
        // a parallel arc instead of tightening it further at held lock.
        const double InwardSpeed=Speed*FMath::Sin(FMath::DegreesToRadians(InsideHeading));
        const double InsideCatch=FMath::SmoothStep(105.,230.,Lateral*SlideSide+.20*InwardSpeed);
        const double ParallelRate=FMath::RadiansToDegrees(Speed*ParallelCurve)+
            FMath::Clamp(HeadingError*4.,-45.,45.);
        DesiredAssistRate=FMath::Lerp(DesiredAssistRate,RearSlip*(ParallelRate*FMath::Abs(Steering)-FrontTurn/H),
            GentleSweep*InsideCatch);
        const double SweepRate=FMath::RadiansToDegrees(Speed*ParallelCurve)
            +FMath::Clamp(HeadingError*3.-SlipRate,-22.,22.);
        DesiredAssistRate=FMath::Lerp(DesiredAssistRate,
            RearSlip*(SweepRate*FMath::Abs(Steering)-FrontTurn/H),SoftEntry*.985);
    }
    BendAssistRate=FMath::FInterpConstantTo(BendAssistRate,DesiredAssistRate,H,210.);
    Turn+=BendAssistRate*H*RearSlip;
    double AppliedTurn=FMath::Clamp(Turn,-MaxTurn,MaxTurn);
    const double ExitTurn=FMath::Clamp(FMath::FindDeltaAngleDegrees(VelocityYaw,Heading)*1.5,-8.,8.)*H;
    AppliedTurn=FMath::Lerp(AppliedTurn,ExitTurn,.65*Catch);
    if(Slide==ESlide::Recovering && SoftEntry>0.)
    {
        // On release the powered rear tires regain grip. Ease down to the
        // road's changing turn rate instead of snapping to the nose angle.
        const double ExitRate=FMath::RadiansToDegrees(Speed*Curve)+
            FMath::Clamp(FMath::FindDeltaAngleDegrees(VelocityYaw,Heading)*3.,-12.,12.);
        // Short linked bends may already be at their exit after half a second.
        AppliedTurn=FMath::Lerp(AppliedTurn,FMath::Clamp(ExitRate*H,-MaxTurn,MaxTurn),
            .90*SoftEntry*FMath::SmoothStep(.25,.55,SlideHeld));
    }
    // At high speed, blending front lock and arcade yaw directly can apply
    // two opposing corrections on adjacent frames. Limit changes to the
    // travel rate and leave the body free to rotate around that heading.
    const double FastArc=SoftEntry*FMath::SmoothStep(110.,145.,SlideEntryKmh);
    if(FastArc>0.)
    {
        const double DesiredRate=FMath::RadiansToDegrees(Speed*Curve)
            +FMath::Clamp(FMath::FindDeltaAngleDegrees(VelocityYaw,Heading)*5.-SlipRate,-24.,24.);
        const double Authority=Slide==ESlide::Sliding ? FMath::Abs(Steering) : 1.;
        SweepTurnRate=FMath::FInterpConstantTo(SweepTurnRate,DesiredRate*Authority,H,235.);
        AppliedTurn=FMath::Lerp(AppliedTurn,SweepTurnRate*H,FastArc);
    }
    else SweepTurnRate=AppliedTurn/H;
    TravelYaw=FMath::UnwindDegrees(VelocityYaw+AppliedTurn);
    BodyYaw+=ArcadeBlend*(AppliedTurn-SteeredYaw*H);
    const double RemainingSlip=FMath::FindDeltaAngleDegrees(TravelYaw,BodyYaw);
    const double HighSpeedScale=1.-.20*FMath::SmoothStep(95.,120.,Kmh);
    // Curvature is in 1/cm. Open sweeps start near a 70 m radius and the
    // tightest hairpins reach 22 m. Interpolate equally for left and right.
    const double BendSharpness=FMath::SmoothStep(.00014,.00045,FMath::Abs(Curve));
    const double DriftSlipScale=FMath::Lerp(.75,1.43,BendSharpness)-.545*FMath::Max(GentleSweep,SoftEntry)-.048*SoftEntry;
    // A powered rear axle spends part of the tire grip on longitudinal
    // slip. Let it rotate wider when loaded, then catch as rear grip returns.
    const double SweepAngle=(.75+.25*PoweredSlide)*FMath::Lerp(15.,10.,FMath::SmoothStep(98.,165.,Kmh));
    const double TargetSlip=Steering*RearSlip*FMath::SmoothStep(12.,40.,Kmh)*
        FMath::Lerp(36.*HighSpeedScale*DriftSlipScale,SweepAngle,SoftEntry);
    // Steering leads the chassis into the corner; the tail takes a little longer
    // to load up. On a catch let it tuck back in without snapping across center.
    // Model open-bend transient grip over 5-7 m of travel. Clamp the
    // response at walking and motorway speeds to keep taps progressive.
    const double SweepResponse=FMath::Clamp(Speed/(700.-200.*FastArc),2.9,12.);
    // A lifted, loaded rear axle settles more slowly than a brief tap.
    // Preserve the quicker catch for countersteering and shoulder impacts.
    const double Release=Slide==ESlide::Recovering && !bAssist && !Countersteer && !OffRoad
        ? FMath::SmoothStep(.20,.45,SlideHeld)*(1.-Catch)*(1.-BendSharpness) : 0.;
    const double SlipResponse=Slide==ESlide::Sliding?FMath::Lerp(5.8,SweepResponse,SoftEntry):12.+4.*Catch-3.5*Release;
    BodySlipTarget+=(TargetSlip-BodySlipTarget)*(1.-FMath::Exp(-H*SlipResponse));
    const double BodyResponse=Slide==ESlide::Sliding?7.-2.4*SoftEntry:9.-2.*Release;
    BodyYaw+=(BodySlipTarget-RemainingSlip)*(1.-FMath::Exp(-H*BodyResponse));
    if(SoftEntry>0.)
    {
        const double TurnLimit=Slide==ESlide::Sliding?16.+14.*FastArc:22.;
        const double CorrectionRate=Slide==ESlide::Sliding?6.+12.*FastArc:7.5;
        const double DeltaSlip=FMath::Clamp((BodySlipTarget-DriftAngle)*(1.-FMath::Exp(-CorrectionRate*H)),
            -TurnLimit*H,TurnLimit*H);
        // Bound the combined tangent turn and slip correction, including the transition off the curve.
        const double ArcTurn=FMath::FindDeltaAngleDegrees(PreviousYaw,TravelYaw+DriftAngle+DeltaSlip);
        const double YawBound=FMath::Lerp(31.,59.,FMath::SmoothStep(110.,145.,SlideEntryKmh));
        // Limit angular acceleration as well as angular velocity. Crossing
        // from drive to regrip should never reverse the yaw rate in one step.
        const double TargetYawRate=FMath::Clamp(ArcTurn/H,-YawBound,YawBound);
        const double AngularAccel=Slide==ESlide::Sliding?540.:330.;
        const double ArcYaw=PreviousYaw+FMath::FInterpConstantTo(SweepBodyRate,TargetYawRate,H,AngularAccel)*H;
        BodyYaw+=SoftEntry*FMath::FindDeltaAngleDegrees(BodyYaw,ArcYaw);
    }
    if(ExitRemaining>0. || bUnwindInBend)
    {
        const double RoadYaw=AApexRoad::HeadingAt(StationCm);
        const double Correction=FMath::FindDeltaAngleDegrees(VelocityYaw,RoadYaw)*(1.-FMath::Exp(-10.*H));
        double TangentStep=0.;
        if(bUnwindInBend)
        {
            const double K=AApexRoad::CurvatureAt(StationCm);
            const double Offset=FVector::DotProduct(P-RoadCenter,ApexPath::RightAt(StationCm));
            TangentStep=FMath::RadiansToDegrees(Speed*H*K/(1.-K*Offset));
            if(K==0.) bUnwindInBend=false;
        }
        TravelYaw=FMath::UnwindDegrees(VelocityYaw+TangentStep+FMath::Clamp(Correction,-90.*H,90.*H));
        // Correct velocity promptly to clear the barrier. Ease the chassis
        // from its own road-relative angle so it never inherits that snap.
        BodyYaw=RoadYaw+ExitSlip*FMath::SmoothStep(0.,ExitDuration,ExitRemaining);
        BodySlipTarget=FMath::FindDeltaAngleDegrees(TravelYaw,BodyYaw);
        BendAssistRate=0.;
    }
    if(HandoffTime>0.)
    {
        HandoffTime=FMath::Max(0.,HandoffTime-H);
        BodyYaw+=HandoffSlip*FMath::SmoothStep(0.,HandoffDuration,HandoffTime);
    }
    SweepBodyRate=FMath::FindDeltaAngleDegrees(PreviousYaw,BodyYaw)/H;
    Velocity=FRotator(0,TravelYaw,0).Vector()*Speed;
    MoveOnGround(H,PreviousYaw,BodyYaw);
}

void AApexCar::StepReverse(double H,bool bWantsForward)
{
    bHighSpeed=false;
    EffectiveGas=bWantsForward?0.f:Brake;
    EffectiveBrake=bWantsForward?1.f:Handbrake;
    constexpr double ReverseLimit=30./.036;
    const double Drive=EffectiveGas*420.*TorqueScale*(1.-RearLock);
    const double Drag=65.+Speed*.09+RearLock*460.+(bWantsForward?BrakeDeceleration:0.);
    Speed=FMath::Clamp(Speed+(Drive-Drag)*H,0.,ReverseLimit);
    const double PreviousYaw=GetActorRotation().Yaw;
    const double BodyYaw=PreviousYaw+(YawVelocity-Steering*FMath::RadiansToDegrees(Speed/625.))*H;
    Velocity=-FRotator(0,BodyYaw,0).Vector()*Speed;
    MoveOnGround(H,PreviousYaw,BodyYaw);
}

void AApexCar::MoveOnGround(double H,double PreviousYaw,double BodyYaw)
{
    const FVector Previous=GetActorLocation();
    FVector P=Previous+Velocity*H;
    ResolveRailContacts(Previous,P,PreviousYaw,BodyYaw);
    if(Road && ApexStructureCollision::Resolve(*Road,Previous,P,BodyYaw,LengthCm[CarIndex],Velocity,YawVelocity)>300.)
    {
        FinishDrift(true);
    }
    Speed=Velocity.Size2D();
    if(bReversing) TravelYaw=BodyYaw;
    else if(Speed>1.) TravelYaw=Velocity.Rotation().Yaw;
    DriftAngle=FMath::FindDeltaAngleDegrees(TravelYaw,BodyYaw);
    StationCm=AApexRoad::StationAt(P,StationCm);
    const FVector Forward=FRotator(0,BodyYaw,0).Vector(), RightAxis(-Forward.Y,Forward.X,0.);
    auto AxleHeights=[&](const FVector2D& Axle)
    {
        const FVector Center=P+Forward*Axle.X, HalfTrack=RightAxis*Axle.Y;
        return FVector2D(Road->WheelGroundZ(Center-HalfTrack,StationCm),Road->WheelGroundZ(Center+HalfTrack,StationCm));
    };
    const FVector2D Front=AxleHeights(FrontContact), Rear=AxleHeights(RearContact);
    const double FrontZ=.5*(Front.X+Front.Y), RearZ=.5*(Rear.X+Rear.Y);
    const double Grade=(FrontZ-RearZ)/(FrontContact.X-RearContact.X);
    const double CrossGrade=.25*((Front.Y-Front.X)/FrontContact.Y+(Rear.Y-Rear.X)/RearContact.Y);
    P.Z=RearZ-RearContact.X*Grade+2.;
    // A narrow crest between the axles can otherwise rise through the floor.
    if(bOnShoulder) P.Z=FMath::Max(P.Z,Road->WheelGroundZ(P,StationCm)-8.);
    const double Pitch=FMath::RadiansToDegrees(FMath::Atan(Grade));
    const double Bank=-FMath::RadiansToDegrees(FMath::Atan(CrossGrade/FMath::Sqrt(1.+Grade*Grade)));
    // Let a coasting car carry speed downhill and bleed it uphill. Keep
    // cruise control and the calibrated powered slide on their own curves.
    const bool bFreeRoll = !bAssist && Slide==ESlide::Grip && !bReversing
        && EffectiveBrake==0.f && EffectiveGas<1.f && ApexRegions::Index(StationCm)==ApexRegions::Akina;
    if ((bOnShoulder || bFreeRoll) && Speed>0.)
    {
        const FVector Travel=Velocity.GetSafeNormal2D();
        const double Rise=FVector::DotProduct(Travel,Forward)*Grade+FVector::DotProduct(Travel,RightAxis)*CrossGrade;
        const double GradeLoad=bOnShoulder ? 1. : (1.-EffectiveGas)*FMath::SmoothStep(0.,200.,Speed);
        Speed=FMath::Max(0.,Speed-GradeLoad*980.*Rise/(1.+Rise*Rise)*H);
        Velocity=Travel*Speed;
    }
    const double TailLoad=FMath::Clamp(BodySlipTarget/36.,-1.,1.);
    const double Roll=Bank-FMath::Min(1.,Speed/1800.)*(1.8*Steering+1.8*TailLoad);
    const FRotator PreviousPose=GetActorRotation();
    const double Suspension=1.-FMath::Exp(-22.*H);
    TotalDistanceCm+=FVector::Dist2D(P,Previous);
    SetActorLocationAndRotation(P,FRotator(FMath::Lerp(PreviousPose.Pitch,Pitch,Suspension),BodyYaw,
        FMath::Lerp(PreviousPose.Roll,Roll,Suspension)));
}

void AApexCar::ResolveRailContacts(const FVector& Previous,FVector& Position,double PreviousYaw,double BodyYaw)
{
    if(!Road) return;
    NearbyRails.Reset();
    Road->GetRailSegments(StationCm,NearbyRails);
    constexpr double Radius=99.;  // Half body width plus the thickness of the steel beam.
    const double Reach=.5*LengthCm[CarIndex]-Radius;
    const FVector OldAxis=FRotator(0,PreviousYaw,0).Vector();
    const FVector Axis=FRotator(0,BodyYaw,0).Vector();
    const double Inertia=(LengthCm[CarIndex]*LengthCm[CarIndex]+4.*Radius*Radius)/12.;
    for(const auto& Rail:NearbyRails)
    {
        if(FMath::Min(Rail.Key.Z,Rail.Value.Z)>Position.Z+240. ||
           FMath::Max(Rail.Key.Z,Rail.Value.Z)<Position.Z-150.) continue;
        FVector A=Rail.Key,B=Rail.Value;
        A.Z=B.Z=Position.Z;
        if(FVector::DistSquared2D(Position,FMath::ClosestPointOnSegment(Position,A,B))>
           FMath::Square(Reach+Radius+FVector::Dist2D(Previous,Position)+3.)) continue;
        for(double Axle:{Reach,0.,-Reach})
        {
            const FVector Start=Previous+OldAxis*Axle, End=Position+Axis*Axle;
            FVector CarPoint,RailPoint;
            FMath::SegmentDistToSegmentSafe(Start,End,A,B,CarPoint,RailPoint);
            if(FVector::DistSquared2D(CarPoint,RailPoint)>=Radius*Radius) continue;
            FVector Normal=(CarPoint-RailPoint).GetSafeNormal2D();
            if(Normal.IsNearlyZero())
                Normal=(Start-FMath::ClosestPointOnSegment(Start,A,B)).GetSafeNormal2D();
            if(Normal.IsNearlyZero()) continue;
            const FVector Nearest=FMath::ClosestPointOnSegment(End,A,B);
            const double Penetration=Radius-FVector::DotProduct(End-Nearest,Normal);
            if(Penetration<=0.) continue;
            Position+=Normal*(Penetration+.15);
            const double Inward=-FVector::DotProduct(Velocity,Normal);
            if(Inward<=0.) continue;
            if(Inward>300.) FinishDrift(true);
            const FVector TangentVelocity=Velocity+Normal*Inward;
            const double Scrub=FMath::Max(0.,TangentVelocity.Size2D()-.24*Inward);
            Velocity=TangentVelocity.GetSafeNormal2D()*Scrub+Normal*(Inward*.16);
            const double Lever=FVector::CrossProduct(Axis*Axle,Normal).Z;
            YawVelocity+=FMath::Clamp(FMath::RadiansToDegrees(Lever*Inward*.52/Inertia),-90.,90.);
        }
    }
}

void AApexCar::UpdateCamera()
{
    const FCameraSetup& Setup=CameraSetups[CarIndex][CameraIndex];
    Arm->SetRelativeLocation(Setup.Mount);
    Arm->SetRelativeRotation(Setup.Angle);
    Arm->bInheritRoll=CameraIndex!=0;
    Arm->TargetArmLength=Setup.Arm;
    BaseFov=Setup.Fov;
    Camera->FieldOfView=BaseFov;
    AnimateCockpit(0.f);
    ChaseYaw=GetActorRotation().Yaw;
    ChaseYawVelocity=0.;
}
void AApexCar::SetCameraView(int32 Index){CameraIndex=FMath::Clamp(Index,0,3);UpdateCamera();}
void AApexCar::CycleView(){if(bDrivingEnabled) SetCameraView((CameraIndex+1)%4);}
void AApexCar::SelectCar(int32 Index)
{
    CarIndex=FMath::Clamp(Index,0,ApexTune::CarCount-1);
    ApplyCar();
    UpdateCamera();
}
void AApexCar::CycleCar()
{
    const int32 Next=(CarIndex+1)%ApexTune::CarCount;
    if(auto* Driver=Cast<AApexPlayerController>(GetController())) Driver->SelectCar(Next);
    else SelectCar(Next);
}
void AApexCar::SetAssisted(bool bEnable)
{
    if(bEnable && (Brake>.1f || Handbrake>.1f)) return;
    HandoffSlip=FMath::Abs(DriftAngle)>.1 && !bReversing ? DriftAngle : 0.;
    HandoffTime=HandoffSlip!=0. ? HandoffDuration : 0.;
    bAssist=bEnable;
    bSportPilot=bReturningToCruise=false;
    RacingLineBlend=PilotSlipRate=0.;
    Steering=ReleasedSteeringTarget=0.;
    bLastSteerFromStick=false;
    ClearSlide();
}

void AApexCar::ToggleSportPilot()
{
    if(!bAssist) return;
    bSportPilot=!bSportPilot;
    bReturningToCruise=!bSportPilot;
    HandoffTime=0.;
}
void AApexCar::SetDrivingEnabled(bool bEnabled)
{
    bDrivingEnabled=bEnabled;
    Throttle=Brake=Left=Right=Stick=Handbrake=Boost=0;
    bPilotBrakeHeld=false;
    if(bEnabled) Motor->Start();
    else
    {
        Motor->Stop();
        bSportPilot=false;
        SessionDriftScore=0;
        LastRating = {};
        SessionBest = INDEX_NONE;
        bNewBest = false;
        ResetToRoad();
        for(auto* Flame:Rig.Flames) if(Flame) Flame->SetVisibility(false);
    }
}
void AApexCar::SetPaintColor(const FLinearColor& Color)
{
    PaintChoice[CarIndex]=Color;
    for(const auto& Material:PaintMaterials) if(Material) Material->SetVectorParameterValue(TEXT("BaseColorFactor"),Color);
}

void AApexCar::SetPaintFinish(float Finish)
{
    const float Clamped=FMath::Clamp(Finish,0.f,1.f);
    for(const auto& Material:PaintMaterials) if(Material) Material->SetScalarParameterValue(TEXT("Finish"),Clamped);
    for(const auto& Material:SecondaryPaintMaterials) if(Material) Material->SetScalarParameterValue(TEXT("Finish"),Clamped);
}

void AApexCar::SetHandlingTuning(const FApexTuneProfile& Profile)
{
    auto Fraction=[&Profile](EApexTuneParam Param)
    {
        return .01*ApexTune::Spec(Param).Clamp(Profile.Value(Param));
    };
    const FCarHandlingBase& Base=HandlingBase[CarIndex];
    TorqueScale=Base.Torque*Fraction(EApexTuneParam::Torque);
    BrakeDeceleration=1650.*Base.Brake*Fraction(EApexTuneParam::Brake);
    SteeringResponse=Base.Steering*Fraction(EApexTuneParam::Steering);
    RetainedSteering=1.-Fraction(EApexTuneParam::Return);
}

void AApexCar::ApplyTuning(const FApexTuneProfile& Profile)
{
    SetHandlingTuning(Profile);
    if(Profile.bCustomPaint) SetPaintColor(Profile.Paint);
    else if(PaintChoice[CarIndex].IsSet())
    {
        // Drop the RGB override so each body and wing slot inherits its own authored finish.
        for(auto& Paint:PaintMaterials)
        {
            Paint->ClearParameterValues();
            SetFactoryPaint(*Paint,CarIndex);
        }
        PaintChoice[CarIndex].Reset();
    }
    SetPaintFinish(Profile.Finish);
    Livery->Apply(Body,CarIndex,Profile.Strokes);
}
void AApexCar::ToggleAssist(){SetAssisted(!bAssist);}
int32 AApexCar::CurrentSeason() const{return Road?Road->Season:0;}
FString AApexCar::ModelName() const{return Names[CarIndex];}
int32 AApexCar::Gear() const
{
    if(bReversing) return -1;
    constexpr double ShiftAt[]={64.,106.,153.,208.,268.,325.};
    int32 G=1;
    for(double Threshold:ShiftAt) if(SpeedKmh()>Threshold) ++G;
    return G;
}
FString AApexCar::GearLabel() const
{
    if(bReversing) return TEXT("R");
    return FString::Printf(TEXT("%s%d"),bAssist?TEXT("AI "):TEXT("D"),Gear());
}
float AApexCar::RPM() const
{
    return RpmForGear(Gear());
}
float AApexCar::RedlineRPM() const
{
    return float(LimitRpm[CarIndex]);
}
float AApexCar::RpmForGear(int32 CurrentGear) const
{
    constexpr double RedlineAt[]={68.,111.,161.,219.,282.,342.,425.};
    const double RedlineSpeed=CurrentGear<0?48.:RedlineAt[CurrentGear-1];
    const double Idle=IdleRpm[CarIndex], Limit=LimitRpm[CarIndex];
    const double Rev=Idle+SpeedKmh()/RedlineSpeed*(Limit-Idle);
    const double Wheelspin=Handbrake*EffectiveGas*FMath::Clamp(Speed/500.,0.,1.)*(.29-.16*RearSlip)*Limit;
    return float(FMath::Min(Rev+Wheelspin,Limit));
}

void AApexCar::UpdateBrakeLights()
{
    if(EffectiveBrake==LastLampBrake) return;
    LastLampBrake=EffectiveBrake;
    // Keep the supplied texture masks. The GT3 lamps are behind smoked glass.
    const float Running=CarIndex==2 ? 4.2f : 1.65f;
    for(const auto& Lamp:TailMaterials) if(Lamp)
        Lamp->SetScalarParameterValue(TEXT("EmissiveStrength"),Running*(1.f+3.3f*EffectiveBrake));
    for(const auto& Lamp:StopMaterials) if(Lamp) Lamp->SetScalarParameterValue(TEXT("EmissiveStrength"),.08f+6.0f*EffectiveBrake);
}

void AApexCar::Animate(float Dt)
{
    EffectsTime+=Dt;
    if(CameraIndex==0)
    {
        // Place the chase camera behind the direction of travel. The difference between
        // that bearing and the chassis yaw makes the nose turning into the bend visible.
        FRotator Pose=Arm->GetRelativeRotation();
        // Smooth the world-space bearing. Filtering a local offset still lets the
        // chassis swing the camera instantly when the rear tires regain grip.
        const double BodyYaw=GetActorRotation().Yaw;
        // A short, bounded look into the next bend keeps the exit in frame.
        // Remove it off road, in reverse or when facing across the track.
        const double RoadYaw=AApexRoad::HeadingAt(StationCm);
        const double Alignment=FMath::Abs(FMath::FindDeltaAngleDegrees(TravelYaw,RoadYaw));
        const double Forward=bReversing || bOnShoulder ? 0. : 1.-FMath::SmoothStep(16.,45.,Alignment);
        const double Fast=FMath::SmoothStep(40.,120.,SpeedKmh());
        const double Ahead=FMath::Clamp(.60*Speed,600.,2600.);
        const double Bend=FMath::FindDeltaAngleDegrees(RoadYaw,AApexRoad::HeadingAt(StationCm+Ahead));
        const double Lead=Forward*Fast*FMath::Clamp(.22*Bend,-5.,5.);
        const double TargetYaw=BodyYaw-FMath::Clamp(DriftAngle,-42.,42.)*.85*FMath::SmoothStep(5.,20.,SpeedKmh())+Lead;
        const double Error=FMath::FindDeltaAngleDegrees(TargetYaw,ChaseYaw);
        const double Omega=Slide==ESlide::Recovering?8.:12.;
        const double Interval=FMath::Clamp(double(Dt),0.,.15);
        const double Decay=FMath::Exp(-Omega*Interval);
        const double Slope=ChaseYawVelocity+Omega*Error;
        ChaseYaw=FMath::UnwindDegrees(TargetYaw+(Error+Slope*Interval)*Decay);
        ChaseYawVelocity=(ChaseYawVelocity-Omega*Slope*Interval)*Decay;
        Pose.Yaw=FMath::FindDeltaAngleDegrees(BodyYaw,ChaseYaw);
        // Keep the horizon partially level on the climb. Matching the
        // chassis pitch exactly makes even a 10% gradient look flat.
        const double Follow = ApexRegions::Weight(ApexRegions::Akina, StationCm);
        const double Pitch = FMath::Clamp(GetActorRotation().Pitch, -8., 8.);
        // Raise the sightline at speed, especially over a convex crest.
        // Ease back to the authored mount for parking and low-speed turns.
        const FCameraSetup& Setup=CameraSetups[CarIndex][0];
        const FVector Horizon=AApexRoad::RoadPointAt(StationCm+Ahead)-AApexRoad::RoadPointAt(StationCm);
        const double Drop=Pitch-Horizon.Rotation().Pitch;
        const double Lift=Fast*(.68+.32*FMath::SmoothStep(.5,4.,Drop));
        FVector Mount=Setup.Mount;
        Mount.Z+=36.*Lift;
        Arm->SetRelativeLocation(FMath::Lerp(Arm->GetRelativeLocation(),Mount,1.-FMath::Exp(-4.*Interval)));
        const double TargetPitch = Setup.Angle.Pitch - .68 * Follow * Pitch - 2.6*Lift;
        Pose.Pitch = FMath::Lerp(Pose.Pitch, TargetPitch, 1.-FMath::Exp(-7.*Interval));
        Arm->SetRelativeRotation(Pose);
        const double LostKmh=Slide==ESlide::Grip?0.:FMath::Max(0.,SlideEntryKmh-SpeedKmh());
        const double DesiredFov=BaseFov-FMath::Min(2.6,.28*LostKmh);
        Camera->SetFieldOfView(FMath::Lerp(double(Camera->FieldOfView),DesiredFov,1.-FMath::Exp(-4.*Interval)));
    }
    const int32 CurrentGear=Gear();
    const bool bShift=CurrentGear>0 && LastGear>0 && CurrentGear!=LastGear && EffectiveGas>.23f;
    LastGear=CurrentGear;
    Flash=bShift?.14f:FMath::Max(0.f,Flash-Dt);
    const double TravelCm=(bReversing?-Speed:Speed)*Dt;
    Spin=FMath::Fmod(Spin+FMath::RadiansToDegrees(TravelCm/FrontWheelRadius),360.);
    RearSpin=FMath::Fmod(RearSpin+FMath::RadiansToDegrees(TravelCm*(1.-RearLock)/RearWheelRadius),360.);
    const double Deflection=Steering*(31.-12.*FMath::Clamp(Speed/5000.,0.,1.));
    for(int32 I=0;I<4;++I)
    {
        if(auto* Wheel=Rig.Wheels[I]) Wheel->SetRelativeRotation(FRotator(I<2?-Spin:-RearSpin,I<2?Deflection:0.,0.));
    }
    for(auto* Caliper:Rig.FrontCalipers) if(Caliper) Caliper->SetRelativeRotation(FRotator(0,Deflection,0));
    const float EngineRpm=RpmForGear(CurrentGear);
    AnimateCockpit(Dt);
    if(Rig.Column)
    {
        const FVector Axis=FVector(1.,0.,-ColumnSlope[CarIndex]).GetSafeNormal();
        Rig.Column->SetRelativeRotation(FQuat(Axis,FMath::DegreesToRadians(-Steering*95.)));
    }
    if(Rig.Needle) Rig.Needle->SetRelativeRotation(FRotator(0,0,-133.+266.*EngineRpm/LimitRpm[CarIndex]));
    UpdateBrakeLights();
    WingLift=FMath::FInterpTo(WingLift,FMath::SmoothStep(1800.,4300.,Speed),double(Dt),5.);
    if(auto* Wing=Rig.Wing)
    {
        if(WingLiftCm[CarIndex]!=0.)
            Wing->SetRelativeLocation(FVector(WingPivot[CarIndex][0],WingPivot[CarIndex][1],WingPivot[CarIndex][2]+WingLiftCm[CarIndex]*WingLift));
        Wing->SetRelativeRotation(FRotator(-WingAngle[CarIndex]*WingLift*(.25+.75*EffectiveBrake),0,0));
    }
    for(int32 I=0;I<4;++I) if(auto* Flame=Rig.Flames[I])
    {
        Flame->SetVisibility(!bHighSpeed && Flash>0);
        if(Flame->IsVisible()) Flame->SetRelativeScale3D(FVector(Flash*6.*(.83+.17*FMath::Sin(EffectsTime*97+I*5)),1,1));
    }
    const float Slip=FMath::Clamp(float(FMath::Abs(DriftAngle)/48.+Handbrake*.23)*float(FMath::Min(1.,Speed/500.)),0.f,1.f);
    FApexSoundFrame Sound;
    Sound.Mix=GetDefault<UApexPreferences>()->Mix;
    Sound.Rpm=EngineRpm; Sound.Load=EffectiveGas; Sound.Wind=FMath::Clamp(float(Speed/10000.),0.f,1.f);
    Sound.Slip=Slip; Sound.Boost=0; Sound.Gravel=bOnShoulder?FMath::Min(1.f,Sound.Wind*3.f):0;
    const double ScrubSpeed=Speed*.01*FMath::Abs(FMath::Sin(FMath::DegreesToRadians(DriftAngle)));
    Sound.DriftRub=Slide!=ESlide::Grip && !bOnShoulder ? FMath::SmoothStep(.65,9.,ScrubSpeed) : 0.f;
    Sound.Cylinders=Cylinders[CarIndex];
    if(Motor->IsPlaying()) Motor->Drive(Sound,bShift);
    const auto* RearLeft=Rig.Wheels[2];
    const auto* RearRight=Rig.Wheels[3];
    if(RearLeft && RearRight)
    {
        const FVector Drop=GetActorUpVector()*RearWheelRadius;
        TireTrail->Render(Dt,RearLeft->GetComponentLocation()-Drop,RearRight->GetComponentLocation()-Drop,
            Camera->GetComponentTransform(),Slip,Speed,bOnShoulder,CurrentSeason());
    }
}

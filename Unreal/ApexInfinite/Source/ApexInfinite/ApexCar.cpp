#include "ApexCar.h"
#include "ApexSeasons.h"
#include "ApexRoad.h"
#include "ApexMotorSound.h"
#include "ApexTireTrail.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/SpringArmComponent.h"

namespace
{
const TCHAR* CarIds[] = {TEXT("aventador"),TEXT("huayra"),TEXT("veyron")};
const TCHAR* Names[] = {TEXT("Aventador SVJ"),TEXT("Huayra R"),TEXT("Veyron 16.4")};
const double TopSpeed[] = {350.,370.,407.};
const double LengthCm[] = {494.3,460.,446.2};
struct FPart { FName Name; FVector Pivot; };
const TArray<FPart> PartsByCar[]={
#include "ApexPartOffsets.inl"
};
}

AApexCar::AApexCar()
{
    PrimaryActorTick.bCanEverTick=true;
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("GroundPivot"));
    Body=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    Body->SetupAttachment(RootComponent);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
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
}

void AApexCar::BeginPlay()
{
    Super::BeginPlay();
    for(TActorIterator<AApexRoad> It(GetWorld());It;++It) { Road=*It; break; }
    ApplyCar();
    ResetToRoad();
    UpdateCamera();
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
    I->BindAction("SeasonBack",IE_Pressed,this,&AApexCar::PreviousSeason);
    I->BindAction("SeasonNext",IE_Pressed,this,&AApexCar::FollowingSeason);
    I->BindAction("AutoDrive",IE_Pressed,this,&AApexCar::ToggleAssist);
    I->BindAction("ResetCar",IE_Pressed,this,&AApexCar::ResetToRoad);
}

void AApexCar::ApplyCar()
{
    const FString Id=CarIds[CarIndex];
    for(auto& Part:MovingParts) Part.Value->DestroyComponent();
    MovingParts.Empty();
    PaintMaterials.Reset();
    BrakeMaterials.Reset();
    Body->EmptyOverrideMaterials();
    const FString Path=FString::Printf(TEXT("/Game/Cars/%s/SM_%s.SM_%s"),*Id,*Id,*Id);
    UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
    bFallback=!Mesh;
    FrontContact=FVector2D(136.,88.);
    RearContact=FVector2D(-136.,86.);
    if(!Mesh)
    {
        UE_LOG(LogTemp,Warning,TEXT("Apex: missing vehicle asset %s"),*Path);
        Mesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    }
    Body->SetStaticMesh(Mesh);
    if(!Mesh) return;
    if(bFallback)
    {
        Body->SetRelativeTransform(FTransform(FRotator::ZeroRotator,FVector(0,0,50),FVector(4.,1.85,1.)));
        return;
    }
    const FBox Box=Mesh->GetBoundingBox().TransformBy(FTransform(ImportedMeshRotation).ToMatrixWithScale());
    const double Scale=LengthCm[CarIndex]/FMath::Max(1.,Box.GetSize().X);
    const FVector Pivot(Box.GetCenter().X,Box.GetCenter().Y,Box.Min.Z);
    Body->SetRelativeTransform(FTransform(ImportedMeshRotation,ImportedMeshOffset-Pivot*Scale,FVector(Scale)));
    const FString RigDir=FString::Printf(TEXT("/Game/Cars/Rig/%s/"),*Id);
    const FString ShellPath=FString::Printf(TEXT("/Game/Cars/Blender/SM_%s_shell.SM_%s_shell"),*Id,*Id);
    auto* Shell=LoadObject<UStaticMesh>(nullptr,*ShellPath);
    if(!Shell) Shell=LoadObject<UStaticMesh>(nullptr,*(RigDir+TEXT("Body.Body")));
    if(Shell)
    {
        Body->SetStaticMesh(Shell);
        for(const FPart& Part:PartsByCar[CarIndex])
        {
            const FString Name=Part.Name.ToString();
            auto* PartMesh=LoadObject<UStaticMesh>(nullptr,*(RigDir+Name+TEXT(".")+Name));
            if(!ensure(PartMesh)) continue;
            auto* Comp=NewObject<UStaticMeshComponent>(this);
            Comp->SetupAttachment(Body);
            Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Comp->SetStaticMesh(PartMesh);
            Comp->SetRelativeLocation(Part.Pivot);
            if (Part.Name==TEXT("WheelFrontRight") || Part.Name==TEXT("WheelRearRight"))
            {
                const FVector Hub=Body->GetRelativeTransform().TransformPosition(Part.Pivot);
                (Part.Name==TEXT("WheelFrontRight") ? FrontContact : RearContact)=FVector2D(Hub.X,FMath::Abs(Hub.Y));
            }
            Comp->SetVisibility(!Name.StartsWith(TEXT("Flame")));
            Comp->RegisterComponent();
            MovingParts.Add(Part.Name,Comp);
        }
    }
    auto CollectMaterials=[&](UStaticMeshComponent* Component)
    {
        for(int32 I=0;I<Component->GetNumMaterials();++I)
        {
            const auto* Material=Component->GetMaterial(I);
            if(!Material) continue;
            const FString Name=Material->GetName();
            if(Name.EndsWith(TEXT("_body")))
            {
                if(auto* Paint=Component->CreateDynamicMaterialInstance(I))
                {
                    Paint->SetScalarParameterValue(TEXT("RoughnessFactor"),.34f);
                    Paint->SetScalarParameterValue(TEXT("ClearCoatRoughnessFactor"),.25f);
                    PaintMaterials.Add(Paint);
                }
            }
            if(Name.EndsWith(TEXT("Lamp"))) BrakeMaterials.Add(Component->CreateDynamicMaterialInstance(I));
        }
    };
    CollectMaterials(Body);
    if(auto* Wing=MovingParts.Find(TEXT("Wing"))) CollectMaterials(*Wing);
    if(PaintChoice[CarIndex].IsSet()) SetPaintColor(PaintChoice[CarIndex].GetValue());
    LastGear=Gear();
}

void AApexCar::ResetToRoad()
{
    ResetAtStation(StationCm);
}
void AApexCar::ResetAtStation(double Station)
{
    StationCm=Station;
    TravelYaw=AApexRoad::HeadingAt(Station);
    SetActorLocationAndRotation(AApexRoad::RoadPointAt(Station)+FVector(0,0,2),FRotator(0,TravelYaw,0));
    Velocity=FVector::ZeroVector;
    ClearSlide();
    Speed=Steering=ReleasedSteeringTarget=DriftAngle=0;
    bReversing=false;
    UpdateCamera();
    YawVelocity=Spin=RearSpin=RearLock=WingLift=Flash=0;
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
    if(Road) Road->Stream(StationCm);
    if(bDrivingEnabled) Animate(Dt);
}

void AApexCar::ClearSlide()
{
    Slide=ESlide::Grip;
    bHandbrakeSpent=Handbrake>.1f;
    SlideHeld=DirectionGap=SlideSide=SlideTime=RearSlip=BodySlipTarget=AwardNotice=0.;
    SlideEntryKmh=BendAssistRate=0.;
    LastAward=0;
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
        if(Slide==ESlide::Grip) SlideTime=0.;
        Slide=ESlide::Sliding;
        SlideSide=FMath::Sign(Direction);
        SlideEntryKmh=Kmh;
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
                const double TapAngle=9.*FMath::SmoothStep(0.,.07,SlideHeld)*(1.-FMath::SmoothStep(.12,.28,SlideHeld));
                if(TapAngle>0.) BodySlipTarget=SlideSide*FMath::Max(SlideSide*BodySlipTarget,TapAngle);
            }
            Slide=ESlide::Recovering;
            if(DirectionGap>.12) bHandbrakeSpent=false;
        }
        else
        {
            // Keep one continuous slide through the neutral frames between A and D.
            SlideHeld+=H;
            if(FMath::Abs(Direction)>.1) SlideSide=FMath::Sign(Direction);
            if(FMath::Abs(DriftAngle)>=8.) SlideTime+=H;
        }
    }
    // Fixed rates per second make recovery independent of the render frame rate.
    RearSlip=FMath::FInterpConstantTo(RearSlip,Slide==ESlide::Sliding?1.:0.,H,Slide==ESlide::Sliding?8.:2.8);
    if(Slide==ESlide::Recovering && RearSlip==0. && FMath::Abs(DriftAngle)<4.)
    {
        if(SlideTime+.000001>=.7 && Kmh>=12.)
        {
            LastAward=FMath::RoundToInt(100.*SlideTime);
            SessionDriftScore+=LastAward;
            AwardNotice=2.2;
        }
        Slide=ESlide::Grip;
        SlideTime=0.;
    }
}

void AApexCar::Step(double H)
{
    if (!Road) return;
    FVector P=GetActorLocation();
    // Reselect a branch only after the car has actually left its own corridor.
    // This allows an off-road approach to hit the rails on the returning leg.
    const double CurrentRoadDistance=FVector::Dist2D(P,AApexRoad::RoadPointAt(StationCm));
    if(CurrentRoadDistance>1100.)
    {
        const double Candidate=AApexRoad::NearestStation(P,StationCm);
        const double OtherDistance=FVector::Dist2D(P,AApexRoad::RoadPointAt(Candidate));
        if(OtherDistance+250.<CurrentRoadDistance) StationCm=Candidate;
    }
    const double Input=FMath::Clamp(double(Right-Left+Stick),-1.,1.);
    double CruiseSpeed=112./.036;
    const double BaseYawRate=FMath::Min(Speed*.16, 92000./FMath::Max(750.,Speed));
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
    else if(Stick!=0 && Left==0 && Right==0) Steering=Stick;
    else if(Input!=0)
    {
        if(Input*Steering<0) Steering=0;
        Steering=FMath::Clamp(Steering+Input*H*3.2,-1.,1.);
    }
    else Steering=FMath::FInterpConstantTo(Steering,ReleasedSteeringTarget,H,.5);
    // Sample while the driver is steering so the release target never creeps toward zero.
    if(bAssist || Left>0 || Right>0 || Stick!=0) ReleasedSteeringTarget=.86*Steering;
    const bool OffRoad=FVector::DistSquared2D(P,AApexRoad::RoadPointAt(StationCm))>580.*580.;
    bOnShoulder=OffRoad;
    const double MaxSpeed=(OffRoad?105.:TopSpeed[CarIndex])/.036;
    const bool bWantsForward=bAssist || Throttle>.1f || Boost>.1f;
    if(!bReversing && !bWantsForward && Brake>.1f && Speed<=.001)
    {
        bReversing=true;
        ClearSlide();
    }
    if(bReversing)
    {
        if(Speed>.001 || (!bWantsForward && Brake>.1f))
        {
            StepReverse(H,bWantsForward);
            return;
        }
        bReversing=false;
    }
    bHighSpeed=!bAssist && Boost>.1f && Handbrake<.1f && Brake<.1f;
    const double Gas=bAssist?FMath::Clamp((CruiseSpeed-Speed)/240.,0.,1.):FMath::Clamp(FMath::Max(double(Throttle),bHighSpeed?1.:0.),0.,1.);
    EffectiveGas=Gas;
    const double HandPressure=bAssist?0.:double(Handbrake);
    RearLock=FMath::FInterpConstantTo(RearLock,HandPressure,H,HandPressure>RearLock?2.7:3.5);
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
    const double Curve=AApexRoad::CurvatureAt(StationCm);
    const double GentleSweep=OffRoad ? 0. : FMath::SmoothStep(.000015,.00009,Curve*SlideSide)*
        (1.-FMath::SmoothStep(.00017,.00026,FMath::Abs(Curve)));
    const double Heading=AApexRoad::HeadingAt(StationCm);
    double Catch=0.;
    if(Slide==ESlide::Recovering && Left==0 && Right==0 && Stick==0 && !OffRoad && !bAssist)
    {
        const double Overturn=SlideSide*FMath::FindDeltaAngleDegrees(Heading,GetActorRotation().Yaw);
        Catch=(1.-FMath::SmoothStep(.00016,.00026,FMath::Abs(Curve)))*
            FMath::SmoothStep(2.,16.,Overturn)*FMath::SmoothStep(3.,16.,FMath::Abs(DriftAngle));
        const double InwardTravel=SlideSide*FMath::FindDeltaAngleDegrees(Heading,TravelYaw);
        const FVector RoadRight=FRotator(0,Heading,0).RotateVector(FVector::RightVector);
        const double InsideOffset=SlideSide*FVector::DotProduct(P-AApexRoad::RoadPointAt(StationCm),RoadRight);
        const double InsideLane=FMath::SmoothStep(80.,230.,InsideOffset)*FMath::SmoothStep(-3.,2.,InwardTravel);
        Catch=FMath::Max(Catch,GentleSweep*FMath::Max(InsideLane,FMath::SmoothStep(0.,5.,InwardTravel)));
        const double Unwind=FMath::Exp(-(1.5+2.*GentleSweep)*Catch*H);
        Steering*=Unwind;
        ReleasedSteeringTarget*=Unwind;
    }

    const double SpeedRatio=Speed/MaxSpeed;
    const double Resistance=48.+Speed*.033+400.*SpeedRatio*SpeedRatio;
    const double Pedal=bAssist?FMath::Clamp((Speed-CruiseSpeed)/340.,0.,1.):Brake;
    const double PreviousYaw=GetActorRotation().Yaw;
    YawVelocity*=FMath::Exp(-6.*H); // residual angular impulse from rail contacts
    double BodyYaw=FMath::UnwindDegrees(PreviousYaw+(Steering*YawRate+YawVelocity)*H);
    const double LateralSlip=FMath::Abs(FMath::Sin(FMath::DegreesToRadians(DriftAngle)));
    const double PoweredSlide=RearSlip*Gas*FMath::SmoothStep(12.,32.,SpeedKmh());
    const double HandDrag=RearLock*FMath::Lerp(460.,155.,PoweredSlide);
    // Additional tire scrub follows the actual angle; a tap spends little speed.
    const double Scrub=115.*RearSlip*FMath::SmoothStep(.04,.42,LateralSlip)*FMath::SmoothStep(22.,60.,SpeedKmh());
    const double Drag=Resistance+Pedal*1650.+HandDrag+LateralSlip*Speed*.10+Scrub;
    const FVector DriveAxis=FRotator(0,BodyYaw,0).Vector();
    const double RearDrive=FMath::Lerp(1.,.4+.15*PoweredSlide,RearLock);
    const double Engine=(bAssist?540.:835.)*FMath::Max(.50,1.-.45*SpeedRatio);
    const double Extra=bHighSpeed?400.:0.;
    Velocity+=DriveAxis*(Gas*(Engine+Extra)*(1.-FMath::Clamp(Pedal,0.,1.))*RearDrive*H);
    Velocity=Velocity.GetSafeNormal2D()*FMath::Max(0.,Velocity.Size2D()-Drag*H);
    double NextSpeed=FMath::Min(12000.,Velocity.Size2D());
    if(Slide==ESlide::Sliding && (!OffRoad || SpeedKmh()<75.) && Pedal<.01 && Gas>0.)
    {
        // With throttle held, avoid an initial surge as the handbrake bites and
        // meter the speed spent at full lock. Foot braking and impacts stay independent.
        const double MaxLoss=FMath::Lerp(102.,415.,FMath::SmoothStep(55.,165.,SpeedKmh()));
        const double MinLoss=FMath::Min(MaxLoss,18.+RearSlip*FMath::SmoothStep(.06,.48,LateralSlip)*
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
    double DesiredAssistRate=0.;
    if(Slide==ESlide::Sliding && !OffRoad && Input*SlideSide>.1)
    {
        // Estimate the curvature of a lane parallel to the road at the driver's
        // current offset. No world-space point pulls the car toward the center.
        const double Preview=FMath::Clamp(Speed*.12,120.,620.);
        const double Bend=FMath::Lerp(Curve,AApexRoad::CurvatureAt(StationCm+Preview),.65);
        const FVector RoadRight=FRotator(0,Heading,0).RotateVector(FVector::RightVector);
        const double Lateral=FVector::DotProduct(P-AApexRoad::RoadPointAt(StationCm),RoadRight);
        const double ParallelCurve=Bend/(1.-FMath::Clamp(Lateral,-450.,450.)*Bend);
        const double HeadingError=FMath::FindDeltaAngleDegrees(VelocityYaw,Heading);
        const double Weight=FMath::SmoothStep(.000015,.00014,Bend*SlideSide)*
            (1.-FMath::SmoothStep(20.,48.,FMath::Abs(HeadingError)))*
            (1.-FMath::SmoothStep(470.,580.,FMath::Abs(Lateral)));
        const double LaneRate=FMath::RadiansToDegrees(Speed*ParallelCurve)+FMath::Clamp(HeadingError*2.,-12.,12.);
        const double Hairpin=FMath::SmoothStep(.00032,.00045,FMath::Abs(Bend));
        DesiredAssistRate=Weight*RearSlip*FMath::Lerp(.48,.84+.10*Hairpin,ArcadeBlend)*
            (LaneRate*FMath::Abs(Steering)-FrontTurn/H);
        // Let the loaded front tires carry the car a little farther into a sweep.
        // Ease off once the velocity points inside or the car reaches the inside lane.
        const double InsideRoom=1.-FMath::SmoothStep(60.,260.,Lateral*SlideSide);
        const double InsideHeading=-HeadingError*SlideSide;
        DesiredAssistRate+=9.*Steering*RearSlip*GentleSweep*Weight*DriftAssist*
            InsideRoom*(1.-FMath::SmoothStep(3.,14.,InsideHeading));
        // As the inside shoulder approaches, let the front axle settle onto
        // a parallel arc instead of tightening it further at held lock.
        const double InwardSpeed=Speed*FMath::Sin(FMath::DegreesToRadians(InsideHeading));
        const double InsideCatch=FMath::SmoothStep(105.,230.,Lateral*SlideSide+.20*InwardSpeed);
        const double ParallelRate=FMath::RadiansToDegrees(Speed*ParallelCurve)+
            FMath::Clamp(HeadingError*4.,-45.,45.);
        DesiredAssistRate=FMath::Lerp(DesiredAssistRate,RearSlip*(ParallelRate*FMath::Abs(Steering)-FrontTurn/H),
            GentleSweep*InsideCatch);
    }
    BendAssistRate=FMath::FInterpConstantTo(BendAssistRate,DesiredAssistRate,H,210.);
    Turn+=BendAssistRate*H*RearSlip;
    double AppliedTurn=FMath::Clamp(Turn,-MaxTurn,MaxTurn);
    const double ExitTurn=FMath::Clamp(FMath::FindDeltaAngleDegrees(VelocityYaw,Heading)*1.5,-8.,8.)*H;
    AppliedTurn=FMath::Lerp(AppliedTurn,ExitTurn,.65*Catch);
    TravelYaw=FMath::UnwindDegrees(VelocityYaw+AppliedTurn);
    BodyYaw+=ArcadeBlend*(AppliedTurn-Steering*YawRate*H);
    const double RemainingSlip=FMath::FindDeltaAngleDegrees(TravelYaw,BodyYaw);
    const double HighSpeedScale=1.-.20*FMath::SmoothStep(95.,120.,Kmh);
    // Curvature is in 1/cm. Open sweeps start near a 70 m radius and the
    // tightest hairpins reach 22 m. Interpolate equally for left and right.
    const double BendSharpness=FMath::SmoothStep(.00014,.00045,FMath::Abs(Curve));
    const double DriftSlipScale=FMath::Lerp(.75,1.43,BendSharpness)-.545*GentleSweep;
    const double TargetSlip=Steering*36.*RearSlip*HighSpeedScale*FMath::SmoothStep(12.,40.,Kmh)*DriftSlipScale;
    // Steering leads the chassis into the corner; the tail takes a little longer
    // to load up. On a catch let it tuck back in without snapping across center.
    const double SlipResponse=Slide==ESlide::Sliding?5.8:12.+4.*Catch;
    BodySlipTarget+=(TargetSlip-BodySlipTarget)*(1.-FMath::Exp(-H*SlipResponse));
    BodyYaw+=(BodySlipTarget-RemainingSlip)*(1.-FMath::Exp(-H*(Slide==ESlide::Sliding?7.:9.)));
    Velocity=FRotator(0,TravelYaw,0).Vector()*Speed;
    MoveOnGround(H,PreviousYaw,BodyYaw);
}

void AApexCar::StepReverse(double H,bool bWantsForward)
{
    bHighSpeed=false;
    EffectiveGas=bWantsForward?0.f:Brake;
    RearLock=FMath::FInterpConstantTo(RearLock,double(Handbrake),H,Handbrake>RearLock?2.7:3.5);
    constexpr double ReverseLimit=30./.036;
    const double Drive=EffectiveGas*420.*(1.-RearLock);
    const double Drag=65.+Speed*.09+RearLock*460.+(bWantsForward?1650.:0.);
    Speed=FMath::Clamp(Speed+(Drive-Drag)*H,0.,ReverseLimit);
    const double PreviousYaw=GetActorRotation().Yaw;
    YawVelocity*=FMath::Exp(-6.*H);
    const double BodyYaw=PreviousYaw+(YawVelocity-Steering*FMath::RadiansToDegrees(Speed/625.))*H;
    Velocity=-FRotator(0,BodyYaw,0).Vector()*Speed;
    MoveOnGround(H,PreviousYaw,BodyYaw);
}

void AApexCar::MoveOnGround(double H,double PreviousYaw,double BodyYaw)
{
    const FVector Previous=GetActorLocation();
    FVector P=Previous+Velocity*H;
    ResolveRailContacts(Previous,P,PreviousYaw,BodyYaw);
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
    const double Pitch=FMath::RadiansToDegrees(FMath::Atan(Grade));
    const double Bank=-FMath::RadiansToDegrees(FMath::Atan(CrossGrade/FMath::Sqrt(1.+Grade*Grade)));
    if (bOnShoulder && Speed>0.)
    {
        const FVector Travel=Velocity.GetSafeNormal2D();
        const double Rise=FVector::DotProduct(Travel,Forward)*Grade+FVector::DotProduct(Travel,RightAxis)*CrossGrade;
        Speed=FMath::Max(0.,Speed-980.*Rise/(1.+Rise*Rise)*H);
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
            if(Inward>300.) { SlideTime=0.; if(Slide==ESlide::Sliding) Slide=ESlide::Recovering; }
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
    static const FVector Mounts[]={FVector(-25,0,93),FVector(-34,-34,99),FVector(114,0,95),FVector(0,0,70)};
    static const FRotator Angles[]={FRotator(-7,0,0),FRotator(-8,0,0),FRotator(-4,0,0),FRotator(-10,38,0)};
    static const float Arms[]={690,0,0,1020}, Fovs[]={86,84,77,71};
    Arm->SetRelativeLocation(Mounts[CameraIndex]);
    Arm->SetRelativeRotation(Angles[CameraIndex]);
    Arm->bInheritRoll=CameraIndex!=0;
    Arm->TargetArmLength=Arms[CameraIndex];
    BaseFov=Fovs[CameraIndex];
    Camera->FieldOfView=BaseFov;
    ChaseYaw=GetActorRotation().Yaw;
    ChaseYawVelocity=0.;
}
void AApexCar::SetCameraView(int32 Index){CameraIndex=FMath::Clamp(Index,0,3);UpdateCamera();}
void AApexCar::CycleView(){if(bDrivingEnabled) SetCameraView((CameraIndex+1)%4);}
void AApexCar::SelectCar(int32 Index){CarIndex=FMath::Clamp(Index,0,2);ApplyCar();}
void AApexCar::CycleCar(){SelectCar((CarIndex+1)%3);}
void AApexCar::SetSeason(int32 Index){if(Road) Road->NextSeason(ApexSeasons::Clamp(Index)-Road->Season);}
void AApexCar::SetAssisted(bool bEnable){bAssist=bEnable;Steering=ReleasedSteeringTarget=0;ClearSlide();}
void AApexCar::SetDrivingEnabled(bool bEnabled)
{
    bDrivingEnabled=bEnabled;
    Throttle=Brake=Left=Right=Stick=Handbrake=Boost=0;
    if(bEnabled) Motor->Start();
    else
    {
        Motor->Stop();
        SessionDriftScore=0;
        ResetToRoad();
        for(const auto& Entry:MovingParts)
            if(Entry.Key.ToString().StartsWith(TEXT("Flame"))) Entry.Value->SetVisibility(false);
    }
}
void AApexCar::SetPaintColor(const FLinearColor& Color)
{
    PaintChoice[CarIndex]=Color;
    for(const auto& Material:PaintMaterials) if(Material) Material->SetVectorParameterValue(TEXT("BaseColorFactor"),Color);
}
void AApexCar::PreviousSeason(){if(Road) Road->NextSeason(-1);}
void AApexCar::FollowingSeason(){if(Road) Road->NextSeason(1);}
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
    constexpr double RedlineAt[]={68.,111.,161.,219.,282.,342.,425.};
    constexpr double Idle[]={950.,1000.,850.}, Limit[]={8700.,9000.,7000.};
    const double RedlineSpeed=bReversing?48.:RedlineAt[Gear()-1];
    const double Rev=Idle[CarIndex]+SpeedKmh()/RedlineSpeed*(Limit[CarIndex]-Idle[CarIndex]);
    const double Wheelspin=Handbrake*EffectiveGas*FMath::Clamp(Speed/500.,0.,1.)*(.29-.16*RearSlip)*Limit[CarIndex];
    return float(FMath::Min(Rev+Wheelspin,Limit[CarIndex]));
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
        const double TargetYaw=BodyYaw-FMath::Clamp(DriftAngle,-42.,42.)*.85*FMath::SmoothStep(5.,20.,SpeedKmh());
        const double Error=FMath::FindDeltaAngleDegrees(TargetYaw,ChaseYaw);
        const double Omega=Slide==ESlide::Recovering?8.:12.;
        const double Interval=FMath::Clamp(double(Dt),0.,.15);
        const double Decay=FMath::Exp(-Omega*Interval);
        const double Slope=ChaseYawVelocity+Omega*Error;
        ChaseYaw=FMath::UnwindDegrees(TargetYaw+(Error+Slope*Interval)*Decay);
        ChaseYawVelocity=(ChaseYawVelocity-Omega*Slope*Interval)*Decay;
        Pose.Yaw=FMath::FindDeltaAngleDegrees(BodyYaw,ChaseYaw);
        Arm->SetRelativeRotation(Pose);
        const double LostKmh=Slide==ESlide::Grip?0.:FMath::Max(0.,SlideEntryKmh-SpeedKmh());
        const double DesiredFov=BaseFov-FMath::Min(2.6,.28*LostKmh);
        Camera->SetFieldOfView(FMath::Lerp(double(Camera->FieldOfView),DesiredFov,1.-FMath::Exp(-4.*Interval)));
    }
    const int32 CurrentGear=Gear();
    const bool bShift=CurrentGear>0 && LastGear>0 && CurrentGear!=LastGear && EffectiveGas>.23f;
    LastGear=CurrentGear;
    Flash=bShift?.14f:FMath::Max(0.f,Flash-Dt);
    const double Radius=(CarIndex==1?34.5:35.5)*Body->GetRelativeScale3D().Z;
    const double WheelTravel=FMath::RadiansToDegrees((bReversing?-Speed:Speed)*Dt/Radius);
    Spin=FMath::Fmod(Spin+WheelTravel,360.);
    RearSpin=FMath::Fmod(RearSpin+WheelTravel*(1.-RearLock),360.);
    const double Deflection=Steering*(31.-12.*FMath::Clamp(Speed/5000.,0.,1.));
    static const FName Wheels[]={TEXT("WheelFrontLeft"),TEXT("WheelFrontRight"),TEXT("WheelRearLeft"),TEXT("WheelRearRight")};
    static const FName Brakes[]={TEXT("CaliperFrontLeft"),TEXT("CaliperFrontRight")};
    for(int32 I=0;I<4;++I)
    {
        if(auto* Wheel=MovingParts.Find(Wheels[I])) (*Wheel)->SetRelativeRotation(FRotator(I<2?-Spin:-RearSpin,I<2?Deflection:0.,0));
        if(I<2) if(auto* Caliper=MovingParts.Find(Brakes[I])) (*Caliper)->SetRelativeRotation(FRotator(0,Deflection,0));
    }
    if(auto* Column=MovingParts.Find(TEXT("Steering"))) (*Column)->SetRelativeRotation(FRotator(0,0,Steering*95));
    if(auto* Pointer=MovingParts.Find(TEXT("Needle"))) (*Pointer)->SetRelativeRotation(FRotator(0,0,-133.+266.*RPM()/8700.));
    const float Braking=FMath::Max(bReversing?FMath::Max(Throttle,Boost):Brake,Handbrake);
    for(const auto& Lamp:BrakeMaterials) if(Lamp) Lamp->SetScalarParameterValue(TEXT("EmissiveStrength"),.66f+4.5f*Braking);
    WingLift=FMath::FInterpTo(WingLift,FMath::SmoothStep(1800.,4300.,Speed),double(Dt),5.);
    if(auto* Wing=MovingParts.Find(TEXT("Wing")))
    {
        if(CarIndex==2) (*Wing)->SetRelativeLocation(FVector(-193.4,0,79.5+19.6*WingLift));
        (*Wing)->SetRelativeRotation(FRotator(-(CarIndex==2?19.5:CarIndex==1?8.9:2.5)*WingLift*(.25+.75*Braking),0,0));
    }
    static const FName Flames[]={TEXT("Flame0"),TEXT("Flame1"),TEXT("Flame2"),TEXT("Flame3")};
    for(int32 I=0;I<4;++I) if(auto* Flame=MovingParts.Find(Flames[I]))
    {
        (*Flame)->SetVisibility(!bHighSpeed && Flash>0);
        if((*Flame)->IsVisible()) (*Flame)->SetRelativeScale3D(FVector(Flash*6.*(.83+.17*FMath::Sin(EffectsTime*97+I*5)),1,1));
    }
    const float Slip=FMath::Clamp(float(FMath::Abs(DriftAngle)/48.+Handbrake*.23)*float(FMath::Min(1.,Speed/500.)),0.f,1.f);
    FApexSoundFrame Sound;
    Sound.Mix=GetDefault<UApexPreferences>()->Mix;
    Sound.Rpm=RPM(); Sound.Load=EffectiveGas; Sound.Wind=FMath::Clamp(float(Speed/10000.),0.f,1.f);
    Sound.Slip=Slip; Sound.Boost=0; Sound.Gravel=bOnShoulder?FMath::Min(1.f,Sound.Wind*3.f):0;
    const double ScrubSpeed=Speed*.01*FMath::Abs(FMath::Sin(FMath::DegreesToRadians(DriftAngle)));
    Sound.DriftRub=Slide!=ESlide::Grip && !bOnShoulder ? FMath::SmoothStep(1.2,12.,ScrubSpeed) : 0.f;
    Sound.Cylinders=CarIndex==2?16:12;
    if(Motor->IsPlaying()) Motor->Drive(Sound,bShift);
    const auto* RearLeft=MovingParts.Find(Wheels[2]);
    const auto* RearRight=MovingParts.Find(Wheels[3]);
    if(RearLeft && RearRight)
    {
        const FVector Drop=GetActorUpVector()*Radius;
        TireTrail->Render(Dt,(*RearLeft)->GetComponentLocation()-Drop,(*RearRight)->GetComponentLocation()-Drop,
            Camera->GetComponentTransform(),Slip,Speed,bOnShoulder,CurrentSeason());
    }
}

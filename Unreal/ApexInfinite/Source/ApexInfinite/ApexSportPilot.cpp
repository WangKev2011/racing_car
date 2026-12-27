#include "ApexCar.h"
#include "ApexRegions.h"

// All distances in cm, time in seconds. Repeating geometry lets all cars share
// one line. Only the current car's speed, brakes and heading enter pursuit.
namespace ApexPilot
{
constexpr double Spacing=500.;
constexpr int32 Count=int32(ApexPath::CycleLengthCm/Spacing);
static_assert(Count*Spacing==ApexPath::CycleLengthCm);

struct FNode
{
    double Offset=0.;
    double SpeedSq=0.;
    double Length=0.;
    double Drift=0.;
};

struct FLine
{
    TArray<FNode> Nodes;
    FLine()
    {
        Nodes.SetNum(Count);
        TArray<double> Bend,Room,Offset,Trial,Residual;
        Bend.Reserve(Count);
        Room.Reserve(Count);
        Offset.SetNumZeroed(Count);
        Trial.SetNumZeroed(Count);
        Residual.SetNumZeroed(Count);
        for(int32 I=0;I<Count;++I)
        {
            const double S=Spacing*I;
            Bend.Add(ApexPath::Curvature(S)*Spacing*Spacing);
            // Allow for a rotated rear overhang and the pursuit error at turn-in.
            // Leave room for the full 4.82 x 2.40 m envelope, including
            // the outside corner while the chassis is crossing the line.
            Room.Add(ApexRegions::HalfWidthCm(S)-305.);
        }

        // Minimise squared curvature in a linearised road frame. At a node
        // k_line * ds^2 ~= k_road * ds^2 + d[i-1] - 2*d[i] + d[i+1].
        // Project each step onto the usable road, solving linked corners
        // together. The small centring penalty unwinds the line on straights.
        for(int32 Pass=0;Pass<120;++Pass)
        {
            for(int32 I=0;I<Count;++I)
                Residual[I]=Bend[I]+Trial[(I+Count-1)%Count]-2.*Trial[I]+Trial[(I+1)%Count];
            const double Momentum=double(Pass)/(Pass+3.);
            for(int32 I=0;I<Count;++I)
            {
                const double Gradient=Residual[(I+Count-1)%Count]-2.*Residual[I]+Residual[(I+1)%Count]+.001*Trial[I];
                const double Next=FMath::Clamp(Trial[I]-Gradient/16.01,-Room[I],Room[I]);
                Trial[I]=Next+Momentum*(Next-Offset[I]);
                Offset[I]=Next;
            }
        }

        // Smooth the transitions where the solution touches a lateral bound.
        for(int32 I=0;I<Count;++I)
        {
            const int32 L=(I+Count-1)%Count, R=(I+1)%Count;
            Nodes[I].Offset=(Offset[L]+2.*Offset[I]+Offset[R])*.25;
            const double K=(Bend[L]+2.*Bend[I]+Bend[R])/(4.*Spacing*Spacing);
            const double Load=FMath::SmoothStep(.000025,.000125,FMath::Abs(K));
            Nodes[I].Drift=FMath::Sign(K)*Load*(13.+19.*FMath::SmoothStep(.00014,.00044,FMath::Abs(K)));
        }
        for(int32 I=0;I<Count;++I)
        {
            const double S=Spacing*I;
            const FVector A=ApexPath::PointAt(S-Spacing,Nodes[(I+Count-1)%Count].Offset);
            const FVector B=ApexPath::PointAt(S,Nodes[I].Offset);
            const FVector C=ApexPath::PointAt(S+Spacing,Nodes[(I+1)%Count].Offset);
            const double Turn=FMath::FindDeltaAngleDegrees((B-A).Rotation().Yaw,(C-B).Rotation().Yaw);
            Nodes[I].Length=FVector::Dist2D(B,C);
            const double Curvature=FMath::Abs(FMath::DegreesToRadians(Turn))/
                (.5*(Nodes[I].Length+FVector::Dist2D(A,B)));
            const double LateralGrip=2440.-330.*ApexRegions::Weight(ApexRegions::Rainforest,S);
            Nodes[I].SpeedSq=LateralGrip/FMath::Max(.000001,Curvature);
        }
    }

    double Sample(double S,double FNode::*Member) const
    {
        const double T=ApexPath::NormalizeStation(S)/Spacing;
        const int32 I=FMath::Min(Count-1,int32(T));
        return FMath::Lerp(Nodes[I].*Member,Nodes[(I+1)%Count].*Member,T-I);
    }

    // The most restrictive future braking point wins, including over lap zero.
    double SpeedLimit(double S,double MaxSpeed,double Decel) const
    {
        const double T=ApexPath::NormalizeStation(S)/Spacing;
        int32 I=FMath::Min(Count-1,int32(T));
        double V2=FMath::Min(MaxSpeed*MaxSpeed,Nodes[I].SpeedSq);
        double Distance=Nodes[I].Length*(1.-(T-I));
        while(2.*Decel*Distance<V2)
        {
            I=(I+1)%Count;
            V2=FMath::Min(V2,Nodes[I].SpeedSq+2.*Decel*Distance);
            Distance+=Nodes[I].Length;
        }
        return FMath::Sqrt(V2);
    }
};
}

void AApexCar::StepSportPilot(double H,double TopKmh)
{
    using namespace ApexPilot;
    static const FLine Line;
    const FVector P=GetActorLocation();
    const FApexRoadFrame Frame=ApexPath::FrameAt(StationCm);
    const double Lateral=FVector::DotProduct(P-Frame.Center,Frame.Right);
    const double Room=TrackHalfWidthCm()-FMath::Abs(Lateral);
    bOnShoulder=Room<0.;
    bHighSpeed=false;
    AwardNotice=FMath::Max(0.,AwardNotice-H);
    RearLock=FMath::Max(0.,RearLock-3.5*H);
    YawVelocity*=FMath::Exp(-6.*H);
    RacingLineBlend=FMath::FInterpConstantTo(RacingLineBlend,bSportPilot?1.:0.,H,1.25);

    // Use the car's own torque, drag and top speed. Reserve engine braking
    // for profiles that deliberately turn the mechanical brakes down to zero.
    const double Braking=FMath::Max(960.,BrakeDeceleration);
    const double MaxSpeed=TopKmh/.036;
    double Target=Line.SpeedLimit(StationCm,MaxSpeed,.84*Braking);
    const double Facing=FMath::Abs(FMath::FindDeltaAngleDegrees(TravelYaw,ApexPath::HeadingDeg(StationCm)));
    if(!bSportPilot) Target=FMath::Min(Target,112./.036);
    if(Room<130. || Facing>35.) Target=FMath::Min(Target,65./.036);
    const double SpeedRatio=Speed/MaxSpeed;
    const double Drag=48.+Speed*.033+400.*SpeedRatio*SpeedRatio+RearSlip*95.;
    const double Drive=(835.*(1.-.45*SpeedRatio)+400.)*TorqueScale;
    const double Request=(Target-Speed)*9.+Drag;
    EffectiveGas=FMath::Clamp(Request/Drive,0.,1.);
    EffectiveBrake=FMath::Clamp(-Request/Braking,0.,1.);
    Speed=FMath::Max(0.,Speed+(EffectiveGas*Drive-EffectiveBrake*Braking-Drag)*H);

    // Pursue with the velocity vector, not the nose: in a drift the two
    // headings are intentionally different. Integrate motion through the
    // normal ground, barrier and building solver, never snap onto the spline.
    const double Ahead=FMath::Clamp(Speed*.32,670.,2100.);
    const double AimS=StationCm+Ahead;
    const double Offset=Line.Sample(AimS,&FNode::Offset)*RacingLineBlend;
    const FVector Aim=ApexPath::PointAt(AimS,Offset)-P;
    const double Error=FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(TravelYaw,Aim.Rotation().Yaw));
    const double K=2.*FMath::Sin(Error)/FMath::Max(380.,Aim.Size2D());
    const double Limit=FMath::Min(.00145,3850./FMath::Max(1.,Speed*Speed));
    const double Turn=FMath::Clamp(K,-Limit,Limit);
    TravelYaw=FMath::UnwindDegrees(TravelYaw+FMath::RadiansToDegrees(Speed*Turn)*H);
    Velocity=FRotator(0.,TravelYaw,0.).Vector()*Speed;

    // Rear breakaway leads the apex. A critically damped slip response
    // allows the tail to settle after the front tires straighten.
    const double Load=FMath::SmoothStep(48.,84.,SpeedKmh())*FMath::SmoothStep(110.,225.,Room);
    const double TargetSlip=bSportPilot ? Load*Line.Sample(StationCm+.20*Speed,&FNode::Drift) : 0.;
    const double Omega=FMath::Abs(TargetSlip)>FMath::Abs(DriftAngle) ? 8. : 5.1;
    const double Delta=DriftAngle-TargetSlip;
    const double Slope=PilotSlipRate+Omega*Delta;
    const double Decay=FMath::Exp(-Omega*H);
    PilotSlipRate=FMath::Clamp((PilotSlipRate-Omega*Slope*H)*Decay,-68.,68.);
    const double Next=TargetSlip+(Delta+Slope*H)*Decay;
    BodySlipTarget=DriftAngle+FMath::Clamp(Next-DriftAngle,-68.*H,68.*H);
    const double PreviousYaw=GetActorRotation().Yaw;
    const double BodyYaw=FMath::UnwindDegrees(TravelYaw+BodySlipTarget);
    RearSlip=FMath::SmoothStep(1.,12.,FMath::Abs(BodySlipTarget));
    Slide=RearSlip==0. ? ESlide::Grip : (FMath::Abs(TargetSlip)>2. ? ESlide::Sliding : ESlide::Recovering);
    const double Lock=FMath::RadiansToDegrees(FMath::Atan((FrontContact.X-RearContact.X)*Turn));
    Steering=FMath::FInterpTo(Steering,FMath::Clamp((Lock-BodySlipTarget*.67)/21.,-1.,1.),H,14.);
    ReleasedSteeringTarget=0.;
    MoveOnGround(H,PreviousYaw,BodyYaw);

    if(!bSportPilot && RacingLineBlend==0. && FMath::Abs(DriftAngle)<.15 && SpeedKmh()<114.)
    {
        bReturningToCruise=false;
        PilotSlipRate=0.;
        ClearSlide();
    }
}

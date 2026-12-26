#include "ApexWheelSpray.h"
#include "ApexCar.h"
#include "ApexRegions.h"
#include "ApexWetland.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr int32 SpraySection=1;
// Mirror the analytic puddle lobes in import_regions.py. The shader's tiny
// texture-driven shoreline breakup is averaged over the tire contact patch.
double PuddleDepth(double StationCm,double LateralCm)
{
    const double St=ApexPath::NormalizeStation(StationCm)*.01;
    const double K=FMath::FloorToDouble((St-6994.)/81.+.5);
    const double Y=St-(6994.+81.*K)-(FMath::Frac((K+1.)*.41521+.112)-.5)*28.;
    if(FMath::Abs(Y)>8.) return 0.;
    const double XSeed=FMath::Frac((K+1.)*.69273+.913), ZSeed=FMath::Frac((K+1.)*.75683+.115);
    const double X=LateralCm*.01-(XSeed-.5)*2.+.17*FMath::Sin(Y*1.8)+.12*FMath::Cos(Y*3.9)+Y*(ZSeed-.5)*.38;
    const double U=X/(.53+.56*ZSeed), V=Y/(2.4+3.95*XSeed);
    const double Rim=FMath::Sqrt(FMath::Min(U*U+V*V,FMath::Square((U-.78)*1.84)+FMath::Square((V+.36)*1.44)))
        +.13*FMath::Sin(X*4.6+Y);
    return 1.-FMath::SmoothStep(.54,1.05,Rim);
}
}

void FApexWheelSpray::Initialize(UProceduralMeshComponent& Mesh)
{
    Positions.SetNumZeroed(Capacity*4);
    Colors.SetNumZeroed(Capacity*4);
    TArray<FVector2D> UV;
    TArray<int32> Indices;
    UV.Reserve(Capacity*4);
    Indices.Reserve(Capacity*6);
    for(int32 I=0;I<Capacity*4;I+=4)
    {
        UV.Append({FVector2D(.13,.13),FVector2D(.87,.13),FVector2D(.87,.87),FVector2D(.13,.87)});
        Indices.Append({I,I+1,I+2,I,I+2,I+3});
    }
    Mesh.SetMaterial(SpraySection,Mesh.GetMaterial(0));
    Mesh.CreateMeshSection(SpraySection,Positions,Indices,{},UV,Colors,{},false);
}

void FApexWheelSpray::Reset(UProceduralMeshComponent& Mesh)
{
    if(Active) Mesh.SetMeshSectionVisible(SpraySection,false);
    if(bSeeded || Active)
    {
        for(auto& D:Drops) D.Age=-1.f;
        for(auto& C:Carry) C=0.f;
    }
    Active=Next=Emitted=0;
    bSeeded=false;
}

void FApexWheelSpray::Update(UProceduralMeshComponent& Mesh,const AApexCar& Car,float Dt,float Speed,
    const FVector& Left,const FVector& Right,const FTransform& View)
{
    const double S=Car.RoadStation();
    const int32 Before=Emitted;
    const double HalfWidth=Car.TrackHalfWidthCm();
    const FVector Forward=Car.GetActorForwardVector().GetSafeNormal2D(), Side=Car.GetActorRightVector().GetSafeNormal2D();
    const FVector Front=Car.GetActorLocation()+Car.GetActorForwardVector()*Car.FrontAxleX();
    const FVector Half=Car.GetActorRightVector()*Car.FrontHalfTrack();
    const FVector Patch[]={Front-Half,Front+Half,Left,Right};
    if(bSeeded && (FMath::Abs(S-LastS)>2200. || FVector::DistSquared2D(Left,Last[2])>2000.*2000.)) Reset(Mesh);
    const float Force=FMath::SmoothStep(50.f,2550.f,Speed);
    const int32 Steps=bSeeded && Speed>50.f ? FMath::Clamp(FMath::CeilToInt(FVector::Dist2D(Left,Last[2])/28.),1,72) : 0;
    for(int32 I=1;I<=Steps;++I)
    {
        const double T=double(I)/Steps, Hint=FMath::Lerp(LastS,S,T);
        const auto Frame=ApexPath::FrameAt(Hint);
        const FVector Along(Frame.Right.Y,-Frame.Right.X,0.);
        for(int32 W=0;W<4;++W)
        {
            FVector P=FMath::Lerp(Last[W],Patch[W],T);
            const double Lat=FVector::DotProduct(P-Frame.Center,Frame.Right);
            const double Station=Hint+FVector::DotProduct(P-Frame.Center,Along);
            if(FMath::Abs(P.Z-Frame.Center.Z)>22.) continue;
            const bool OnTrack=FMath::Abs(Lat)<=HalfWidth;
            const float Depth=float(OnTrack ? PuddleDepth(Station,Lat)
                : ApexWetland::Sample(Station,Lat<0. ? -1. : 1.).Depth(Lat));
            if(Depth<.02f) { Carry[W]=0.f; continue; }
            const FVector Out=W%2 ? Side : -Side;
            const float Power=FMath::Sqrt(Force*Depth);
            Carry[W]+=Dt/Steps*Power*(W<2 ? 610.f : 480.f);
            const double Surface=Frame.Center.Z+(OnTrack ? 0. : ApexWetland::SurfaceZ);
            P.Z=Surface+2.;
            while(Carry[W]>=1.f)
            {
                Carry[W]-=1.f;
                FDrop& D=Drops[Next];
                Next=(Next+1)%Capacity;
                ++Emitted;
                D.bFine=Rand.FRand()<.73f;
                D.Size=D.bFine ? Rand.FRandRange(.9f,2.7f) : Rand.FRandRange(5.f,12.f);
                D.Age=-float(T)*Dt;
                D.Ground=Surface;
                D.P=P+Out*Rand.FRandRange(4.f,16.f)+Forward*Rand.FRandRange(-11.f,9.f);
                D.V=Out*Rand.FRandRange(130.f,620.f)*Power+Forward*(Speed*Rand.FRandRange(-.13f,.23f))+
                    FVector::UpVector*Rand.FRandRange(80.f,D.bFine ? 445.f : 275.f)*Power;
            }
        }
    }
    for(int32 I=0;I<4;++I) Last[I]=Patch[I];
    LastS=S;
    bSeeded=true;
    if(!Active && Emitted==Before) return;
    if(Positions.IsEmpty()) Initialize(Mesh);
    const FVector ViewSide=View.GetUnitAxis(EAxis::Y), Up=View.GetUnitAxis(EAxis::Z);
    const bool bWasActive=Active>0;
    Active=0;
    for(int32 I=0;I<Capacity;++I)
    {
        FDrop& D=Drops[I];
        const int32 V=4*I;
        if(D.Age<-.5f)
        {
            Positions[V]=Positions[V+1]=Positions[V+2]=Positions[V+3]=Left;
            continue;
        }
        D.Age+=Dt;
        const double A=FMath::Max(0.,double(D.Age));
        FVector P=D.P+D.V*A-FVector::UpVector*(490.*A*A);
        const FVector Velocity=D.V-FVector::UpVector*(980.*A);
        FVector X,Y;
        FColor Color;
        if(P.Z<=D.Ground+.5)
        {
            // Impact leaves a rapidly expanding, fading secondary splash.
            const double Hit=(D.V.Z+FMath::Sqrt(D.V.Z*D.V.Z+2940.))/980.;
            const double Fade=(A-Hit)/.16;
            if(D.bFine || Fade>=1.)
            {
                D.Age=-1.f;
                Positions[V]=Positions[V+1]=Positions[V+2]=Positions[V+3]=Left;
                continue;
            }
            P=D.P+D.V*Hit;
            P.Z=D.Ground+.5;
            X=Side*(6.+Fade*13.);
            Y=Forward*(8.+Fade*16.);
            Color=FColor(143,155,149,uint8(91.*(1.-Fade)));
        }
        else
        {
            const FVector Axis=(ViewSide*FVector::DotProduct(Velocity,ViewSide)+Up*FVector::DotProduct(Velocity,Up)).GetSafeNormal();
            X=FVector::CrossProduct(Axis,View.GetUnitAxis(EAxis::X))*D.Size;
            Y=Axis*(D.Size+FMath::Min(8.,Velocity.Size()*.009));
            Color=D.bFine ? FColor(220,234,239,228) : FColor(148,141,122,145);
        }
        Positions[V]=P-X-Y; Positions[V+1]=P+X-Y; Positions[V+2]=P+X+Y; Positions[V+3]=P-X+Y;
        Colors[V]=Colors[V+1]=Colors[V+2]=Colors[V+3]=Color;
        ++Active;
    }
    if(bWasActive!=(Active>0) || !Active) Mesh.SetMeshSectionVisible(SpraySection,Active>0);
    if(Active) Mesh.UpdateMeshSection(SpraySection,Positions,{},{},Colors,{});
}

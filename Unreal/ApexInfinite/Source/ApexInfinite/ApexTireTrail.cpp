#include "ApexTireTrail.h"
#include "ApexCar.h"
#include "ApexMudTracks.h"
#include "ApexRegions.h"
#include "ApexSeasons.h"
#include "Materials/MaterialInterface.h"

void UApexTireTrail::BeginPlay()
{
    Super::BeginPlay();
    SetAbsolute(true,true,true);
    SetWorldTransform(FTransform::Identity);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetCastShadow(false);
    SetVisibleInRayTracing(false);
    SetVisibility(false);
    SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Cars/Effects/M_TireMist.M_TireMist")));
    Points.SetNumZeroed(Puffs*4);
    Colors.SetNumZeroed(Puffs*4);
    TArray<FVector2D> UV;
    TArray<int32> Indices;
    UV.Reserve(Puffs*4);
    Indices.Reserve(Puffs*6);
    for(int32 I=0;I<Puffs*4;I+=4)
    {
        UV.Append({FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1)});
        Indices.Append({I,I+1,I+2,I,I+2,I+3});
    }
    CreateMeshSection(0,Points,Indices,{},UV,Colors,{},false);
}

void UApexTireTrail::ClearTrail()
{
    if(MudTracks) MudTracks->ResetTracks();
    Spray.Reset(*this);
    if(bHasPuffs) SetMeshSectionVisible(0,false);
    for(auto& P:Smoke) P.Age=P.Life;
    Carry=SlidingSeconds=0;
    bEmitting=false;
    bHasPuffs=false;
    SetVisibility(false);
}

int32 UApexTireTrail::MudSegmentCount() const { return MudTracks ? MudTracks->SegmentCount() : 0; }
double UApexTireTrail::MudLengthCm() const { return MudTracks ? MudTracks->LengthCm() : 0.; }

void UApexTireTrail::Render(float Dt,FVector Left,FVector Right,const FTransform& View,
    float Slip,float Speed,bool bDust,int32 Season)
{
    // Rolling tires press wet soil even when there is no slide or smoke.
    if(const auto* Car=Cast<AApexCar>(GetOwner()))
    {
        const double S=Car->RoadStation();
        if(ApexRegions::Index(S)==ApexRegions::Rainforest && ApexRegions::Weight(ApexRegions::Rainforest,S)>.25)
        {
            if(!MudTracks)
            {
                MudTracks=NewObject<UApexMudTracks>(GetOwner(),TEXT("RainforestMudTracks"));
                MudTracks->SetupAttachment(Car->GetRootComponent());
                MudTracks->InitializeTracks();
                MudTracks->RegisterComponent();
            }
            MudTracks->Advance(Left,Right,S,Slip);
            Spray.Update(*this,*Car,Dt,Speed,Left,Right,View);
        }
        else if(MudTracks)
        {
            MudTracks->ResetTracks();
            Spray.Reset(*this);
        }
    }
    const float Density=Speed>90 ? FMath::Max(Slip,bDust?.52f:0.f) : 0.f;
    // Accumulate heat only under sustained road slip. Store the load at
    // birth so releasing the brake doesn't shrink previously emitted puffs.
    const bool bSliding=!bDust && Density>.245f;
    SlidingSeconds=FMath::Clamp(SlidingSeconds+Dt*(bSliding?1.f:-4.f),0.f,2.6f);
    const float Load=bSliding?FMath::SmoothStep(0.f,2.6f,SlidingSeconds):0.f;
    const float Rate=Density*28.f+(bSliding?6.f+16.f*Load:0.f);
    const float Events=Dt*Rate;
    Carry=Rate>0.f ? FMath::Min(Carry+Events,8.f) : 0.f;
    const FVector FromLeft=bEmitting?LastLeft:Left, FromRight=bEmitting?LastRight:Right;
    LastLeft=Left; LastRight=Right; bEmitting=Rate>0.f;
    if(Carry<1.f && !bHasPuffs)
    {
        if(IsVisible()!=(Spray.Active>0)) SetVisibility(Spray.Active>0);
        return;
    }
    while(Carry>=1.f)
    {
        Carry-=1.f;
        const float Fraction=FMath::Clamp(1.f-Carry/FMath::Max(Events,.001f),0.f,1.f);
        const FVector L=FMath::Lerp(FromLeft,Left,Fraction);
        const FVector R=FMath::Lerp(FromRight,Right,Fraction);
        const FVector Axle=(R-L).GetSafeNormal2D();
        for(int32 Wheel=0;Wheel<2;++Wheel)
        {
            FPuff& P=Smoke[Next];
            Next=(Next+1)%Puffs;
            P.Position=(Wheel?R:L)+FVector(Random.FRandRange(-10,10),Random.FRandRange(-8,8),12);
            // Turbulence rolls each plume outwards from its own contact patch.
            const FVector Outward=Wheel?Axle:-Axle;
            P.Drift=FVector(Random.FRandRange(-33,33),Random.FRandRange(-43,43),Random.FRandRange(48,109))+
                Outward*(bDust?0.f:Random.FRandRange(14.f,45.f)*(1.f+Load));
            P.Age=0; P.Load=Load; P.Life=Random.FRandRange(.56f,1.12f)+Load*.67f;
            P.Tint=!bDust ? FLinearColor(.67f,.71f,.76f) : Season==ApexSeasons::Winter ? FLinearColor(.76f,.84f,.89f)
                : Season==2 ? FLinearColor(.50f,.29f,.16f) : FLinearColor(.53f,.42f,.28f);
        }
    }
    const FVector Side=View.GetUnitAxis(EAxis::Y),Up=View.GetUnitAxis(EAxis::Z);
    const FVector Eye=View.GetLocation();
    const bool bHadPuffs=bHasPuffs;
    bHasPuffs=false;
    for(int32 I=0;I<Puffs;++I)
    {
        FPuff& P=Smoke[I];
        const int32 V=4*I;
        P.Age=FMath::Min(P.Age+Dt,P.Life);
        if(P.Age>=P.Life)
        {
            Points[V]=Points[V+1]=Points[V+2]=Points[V+3]=Eye;
            continue;
        }
        bHasPuffs=true;
        P.Position+=P.Drift*Dt;
        const float T=P.Age/P.Life;
        // Variation in lifetime breaks up the contour without flickering.
        const float Spread=FMath::Clamp(P.Life-.67f*P.Load,.56f,1.12f);
        const float Radius=(27+99*T+P.Load*(11+45*T))*(.68f+.41f*Spread);
        const FVector W=Side*(Radius*(1.05f+.23f*T)),H=Up*Radius;
        Points[V]=P.Position-W-H; Points[V+1]=P.Position+W-H;
        Points[V+2]=P.Position+W+H; Points[V+3]=P.Position-W+H;
        P.Tint.A=(.51f+.25f*P.Load)*FMath::Min(1.f,P.Age*18)*(1-T);
        Colors[V]=Colors[V+1]=Colors[V+2]=Colors[V+3]=P.Tint.ToFColor(true);
    }
    SetVisibility(bHasPuffs || Spray.Active>0);
    if(bHadPuffs!=bHasPuffs) SetMeshSectionVisible(0,bHasPuffs);
    if(bHasPuffs) UpdateMeshSection(0,Points,{},{},Colors,{});
}

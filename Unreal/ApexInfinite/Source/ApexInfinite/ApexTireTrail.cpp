#include "ApexTireTrail.h"
#include "ApexSeasons.h"
#include "Materials/MaterialInterface.h"

void UApexTireTrail::ClearTrail()
{
    for(auto& P:Smoke) P.Age=P.Life;
    Carry=0;
    SetVisibility(false);
}

void UApexTireTrail::Render(float Dt,FVector Left,FVector Right,const FTransform& View,
    float Slip,float Speed,bool bDust,int32 Season)
{
    const float Density=Speed>90 ? FMath::Max(Slip,bDust?.52f:0.f) : 0.f;
    Carry=FMath::Min(Carry+Dt*28*Density,6.f);
    while(Carry>=1.f)
    {
        Carry-=1.f;
        for(FVector Patch:{Left,Right})
        {
            FPuff& P=Smoke[Next++%Puffs];
            P.Position=Patch+FVector(Random.FRandRange(-10,10),Random.FRandRange(-8,8),12);
            P.Drift=FVector(Random.FRandRange(-24,24),Random.FRandRange(-40,40),Random.FRandRange(43,102));
            P.Age=0; P.Life=Random.FRandRange(.56f,1.12f);
        P.Tint=!bDust ? FLinearColor(.67,.71,.76) : Season==ApexSeasons::Winter ? FLinearColor(.76,.84,.89)
            : Season==2 ? FLinearColor(.50,.29,.16) : FLinearColor(.53,.42,.28);
        }
    }
    bool bAny=false;
    for(auto& P:Smoke) if(P.Age<P.Life){ P.Age+=Dt; P.Position+=P.Drift*Dt; bAny=true; }
    SetVisibility(bAny);
    if(!bAny) return;
    constexpr int32 Count=Puffs;
    if(!bReady)
    {
        SetAbsolute(true,true,true);
        SetWorldTransform(FTransform::Identity);
        SetCollisionEnabled(ECollisionEnabled::NoCollision);
        SetCastShadow(false);
        SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Cars/Effects/M_TireMist.M_TireMist")));
        Points.SetNumZeroed(Count*4); Colors.SetNumZeroed(Count*4);
        TArray<int32> Indices;
        for(int32 I=0;I<Count*4;I+=4)
        {
            UV.Append({FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1)});
            Indices.Append({I,I+1,I+2,I,I+2,I+3});
        }
        CreateMeshSection_LinearColor(0,Points,Indices,Normals,UV,Colors,{},false);
        bReady=true;
    }
    const FVector Side=View.GetUnitAxis(EAxis::Y),Up=View.GetUnitAxis(EAxis::Z);
    const FVector Eye=View.GetLocation();
    auto Quad=[&](int32 I,FVector P,FVector W,FVector H,FLinearColor Color)
    {
        I*=4;
        Points[I]=P-W-H; Points[I+1]=P+W-H; Points[I+2]=P+W+H; Points[I+3]=P-W+H;
        for(int32 J=0;J<4;++J) Colors[I+J]=Color;
    };
    for(int32 I=0;I<Puffs;++I)
    {
        const FPuff& P=Smoke[I];
        const float T=FMath::Min(1.f,P.Age/P.Life);
        const float Radius=22+96*T;
        auto Color=P.Tint; Color.A=.51f*FMath::Min(1.f,P.Age*18)*(1-T);
        Quad(I,T<1?P.Position:Eye,Side*Radius,Up*Radius,Color);
    }
    UpdateMeshSection_LinearColor(0,Points,Normals,UV,Colors,{});
}

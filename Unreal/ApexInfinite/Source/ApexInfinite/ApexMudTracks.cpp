#include "ApexMudTracks.h"
#include "ApexCar.h"
#include "ApexRegions.h"
#include "Materials/MaterialInstanceDynamic.h"

void UApexMudTracks::InitializeTracks()
{
    SetAbsolute(true,true,true);
    SetRelativeTransform(FTransform::Identity);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
    SetCastShadow(false);
    SetVisibleInRayTracing(false);
    SetVisibility(false);
    auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/World/Materials/M_ApexRoadDetail.M_ApexRoadDetail"));
    if(!ensure(Base)) return;
    auto* Mud=UMaterialInstanceDynamic::Create(Base,this);
    Mud->SetScalarParameterValue(TEXT("Roughness"),.42f);
    Mud->SetScalarParameterValue(TEXT("Specular"),.28f);
    for(int32 I=0;I<Blocks;++I) SetMaterial(I,Mud);

    // Each quad strip owns both end rows, so recycled blocks, reversing and
    // leaving the road never connect two unrelated sets of wheel positions.
    Positions.SetNumZeroed(PerBlock*4*Columns);
    Colors.SetNumZeroed(Positions.Num());
    UV.Reserve(Positions.Num());
    Indices.Reserve(PerBlock*2*(Columns-1)*6);
    for(int32 I=0;I<PerBlock;++I)
        for(int32 Wheel=0;Wheel<2;++Wheel)
        {
            const int32 Start=UV.Num();
            for(int32 Row=0;Row<2;++Row)
                for(int32 C=0;C<Columns;++C)
                    UV.Emplace(Wheel*.5+C*.05,(I+Row)*.2/1.65);
            for(int32 C=0;C<Columns-1;++C)
            {
                const int32 A=Start+C, B=A+Columns;
                Indices.Append({A,A+1,B+1,A,B+1,B});
            }
        }
}

void UApexMudTracks::ResetTracks()
{
    if(!bAnchored) return;
    bAnchored=false;
    LastDirection=FVector::ZeroVector;
    Block=Cursor=Stored=0;
    SetVisibility(false);
    ClearAllMeshSections();
}

void UApexMudTracks::MakeRow(FRow& Row, const FVector& Left, const FVector& Right,
    double Hint, const FVector& Direction, float Slip)
{
    // The rainforest road is on a flat datum. Check each patch independently
    // against its own road cross-section, leaving room for the whole tread and
    // the road tessellation error at the changing road edge.
    const FVector Side(-Direction.Y,Direction.X,0.);
    const FVector Origin=GetComponentLocation();
    // The driving simulation already knows the branch. Project the short rear
    // overhang locally instead of running a 22-iteration road search per tire.
    const FApexRoadFrame CarFrame=ApexPath::FrameAt(Hint);
    const FVector Forward(CarFrame.Right.Y,-CarFrame.Right.X,0.);
    const double Curvature=ApexPath::Curvature(Hint);
    const double SafeHalfWidth=CastChecked<AApexCar>(GetOwner())->TrackHalfWidthCm()-24.;
    for(int32 Wheel=0;Wheel<2;++Wheel)
    {
        FVector P=Wheel ? Right : Left;
        const FVector Offset=P-CarFrame.Center;
        const double Scale=FMath::Clamp(1.-Curvature*FVector::DotProduct(Offset,CarFrame.Right),.7,1.3);
        const double S=Hint+FVector::DotProduct(Offset,Forward)/Scale;
        const FApexRoadFrame Frame=ApexPath::FrameAt(S);
        const auto Blend=ApexRegions::BlendAt(S);
        const double Soil=Blend.Weight(ApexRegions::Rainforest);
        Row.Contact[Wheel]=ApexRegions::Index(S)==ApexRegions::Rainforest && Soil>.25 &&
            FVector::DistSquared2D(P,Frame.Center)<FMath::Square(SafeHalfWidth) && FMath::Abs(P.Z-Frame.Center.Z)<25.;
        P.Z=Frame.Center.Z;
        P-=Origin;

        // Raised ragged shoulders, darker longitudinal channels and angled
        // blocks in the compressed tread. Vary in world space, never by time.
        const double Grain=FMath::Sin(S*.097+Wheel*3.2);
        const double Width=(14.3+Slip*2.2+Grain*.9)*FMath::SmoothStep(.25,.6,Soil);
        const double Lug=FMath::Cos(S*.157+Wheel*.8);
        static constexpr double Profile[Columns]={21.,6.,12.,5.,12.,6.,21.};
        for(int32 C=0;C<Columns;++C)
        {
            const double U=2.*C/(Columns-1)-1.;
            const double Edge=FMath::Abs(U);
            const double Height=.32+.24*Edge*Edge+.035*Grain;
            Row.Position[Wheel][C]=P+Side*(Width*U)+Direction*(4.*(1.-Edge))+FVector(0,0,Height);
            const double Tone=Profile[C]*(1.+.11*Grain-.16*Slip+.26*Lug*(1.-Edge));
            Row.Color[Wheel][C]=FColor(FMath::RoundToInt(Tone),FMath::RoundToInt(Tone*.61),
                FMath::RoundToInt(Tone*.32),255);
        }
    }
}

void UApexMudTracks::Append(const FRow& A, const FRow& B)
{
    if(!Cursor)
    {
        // Unused quads are degenerate and stay near the car for tight bounds.
        Positions.Init(A.Position[0][0],PerBlock*4*Columns);
        Stored=FMath::Min(Stored,(Blocks-1)*PerBlock);
    }
    int32 V=Cursor*4*Columns;
    for(int32 Wheel=0;Wheel<2;++Wheel)
    {
        const bool bPrint=A.Contact[Wheel] && B.Contact[Wheel];
        for(const FRow* Row:{&A,&B})
            for(int32 C=0;C<Columns;++C,++V)
            {
                Positions[V]=bPrint ? Row->Position[Wheel][C] : A.Position[Wheel][0];
                Colors[V]=Row->Color[Wheel][C];
            }
    }
    ++Cursor;
    ++Stored;
}

void UApexMudTracks::Upload()
{
    if(Block>=GetNumSections()) CreateMeshSection(Block,Positions,Indices,{},UV,Colors,{},false);
    else UpdateMeshSection(Block,Positions,{},{},Colors,{});
    if(!IsVisible()) SetVisibility(true);
}

void UApexMudTracks::Advance(const FVector& Left, const FVector& Right, double StationCm, float Slip)
{
    if(Positions.IsEmpty()) return;
    const FVector Travel=((Left-LastLeft)+(Right-LastRight))*.5;
    const double Distance=Travel.Size2D();
    if(!bAnchored || Distance>1800. || FMath::Abs(StationCm-LastStation)>2200. ||
        FVector::DistSquared2D(Right-Left,LastRight-LastLeft)>95.*95.)
    {
        ResetTracks();
        SetWorldLocation((Left+Right)*.5);
        LastLeft=Left;
        LastRight=Right;
        LastStation=StationCm;
        bAnchored=true;
        return;
    }
    if(Distance<StepCm) return;

    // Sample by distance, carrying any remainder to the next frame, and split
    // long frames into short chords instead of one large polygon across a turn.
    const FVector Direction=Travel.GetSafeNormal2D();
    if(FVector::DotProduct(Direction,LastDirection)<.65)
        MakeRow(Previous,LastLeft,LastRight,LastStation,Direction,Slip);
    LastDirection=Direction;
    const int32 Steps=FMath::FloorToInt(Distance/StepCm);
    const FVector StartL=LastLeft, StartR=LastRight;
    const double StartS=LastStation;
    bool bDirty=false;
    for(int32 I=1;I<=Steps;++I)
    {
        const double T=I*StepCm/Distance;
        LastLeft=FMath::Lerp(StartL,Left,T);
        LastRight=FMath::Lerp(StartR,Right,T);
        LastStation=FMath::Lerp(StartS,StationCm,T);
        FRow Row;
        MakeRow(Row,LastLeft,LastRight,LastStation,Direction,Slip);
        if((Previous.Contact[0] && Row.Contact[0]) || (Previous.Contact[1] && Row.Contact[1]))
        {
            if(Cursor==PerBlock)
            {
                if(bDirty) Upload();
                Block=(Block+1)%Blocks;
                Cursor=0;
            }
            Append(Previous,Row);
            bDirty=true;
        }
        Previous=Row;
    }
    if(bDirty) Upload();
}

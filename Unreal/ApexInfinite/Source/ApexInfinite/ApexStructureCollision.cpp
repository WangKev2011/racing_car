#include "ApexStructureCollision.h"
#include "ApexRoad.h"
#include <initializer_list>
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"

namespace ApexStructureCollision
{
namespace
{
// Local centimetres, measured from the SourceArt GLBs at bumper to roof
// height (24..135 cm). Keep separate solids for open forecourts and posts.
// Heights extend down through the foundation skirts on sloped terrain.
struct FFootprint
{
    double X0,X1,Y0,Y1;
    double Bottom=-240., Top=400.;
};
struct FObstacle
{
    FVector Center, X, Y;
    double HalfX, HalfY, Bottom, Top, Radius;
};

// Single active driver. Switching PIE worlds invalidates the snapshot.
TWeakObjectPtr<AApexRoad> OwnerRoad;
TArray<FObstacle> Obstacles;

void Add(const FTransform& Frame,const FFootprint& B)
{
    const FVector Center=Frame.TransformPosition({(B.X0+B.X1)*.5,(B.Y0+B.Y1)*.5,0.});
    const FVector Scale=Frame.GetScale3D().GetAbs();
    const double HX=(B.X1-B.X0)*.5*Scale.X, HY=(B.Y1-B.Y0)*.5*Scale.Y;
    Obstacles.Add(FObstacle{Center,Frame.GetUnitAxis(EAxis::X),Frame.GetUnitAxis(EAxis::Y),
        HX,HY,Center.Z+B.Bottom*Scale.Z,Center.Z+B.Top*Scale.Z,FMath::Sqrt(HX*HX+HY*HY)});
}

void Collect(AApexRoad& Road)
{
    TArray<FTransform> Instances;
    const UStaticMesh* Chapel=nullptr;
    Road.GetChapelInstances(Instances,Chapel);
    for(const FTransform& Frame:Instances)
    {
        // Churchyard walls, nave, tower and porch.
        Add(Frame,{-1124,893,-653,613,-240,125});
        Add(Frame,{-730,875,-315,315,-240,925});
        Add(Frame,{-240,115,-505,-275});
    }

    auto Place=[&](const TCHAR* Name,std::initializer_list<FFootprint> Parts)
    {
        Road.GetLandmarkInstances(Name,Instances);
        for(const FTransform& Frame:Instances)
            for(const FFootprint& Part:Parts) Add(Frame,Part);
    };
    Place(TEXT("LmGantry"),{{-47,47,-810,-667},{-47,47,667,810}});
    Place(TEXT("LmTorii"),{{-72,72,-832,-688},{-72,72,688,832},
        {-22,22,-962,-918},{-22,22,918,962}});
    Place(TEXT("LmRockArch"),{{-532,501,-1407,-734,-295,650},{-445,553,759,1455,-295,650}});
    Place(TEXT("LmMountainHouse"),{{-378,378,-360,288},{-450,-395,-170,-9}});
    Place(TEXT("LmWaterTower"),{{-146,146,-146,146,-60,995}});
    Place(TEXT("LmShrine"),{{-383,383,-243,229}});
    Place(TEXT("LmTougeStop"),{{-475,195,-105,275},{-543,410,-205,-105},
        {-660,-202,-455,-255},{-185,5,-280,-223},{20,210,-360,-303},{465,480,-215,-125}});
    Place(TEXT("LmForestLodge"),{{-590,580,-370,370,-240,800},{-642,585,-435,-370}});
    Place(TEXT("LmCastleRuin"),{{-950,949,-838,750,-300,1850}});
    Place(TEXT("LmBoathouse"),{{-320,349,-460,65},{-152,-137,102,998},{110,333,102,1000}});
    Place(TEXT("LmMarshalPost"),{{-25,200,34,200},{-166,-136,-148,102},
        {-235,-60,-280,-210},{-45,65,-280,-175},{77,203,-150,-93},{91,139,-245,-203}});
    Place(TEXT("LmMarshalBooth"),{{-31,336,-213,136},{-527,-513,-152,-138},{-527,-513,138,152},
        {-297,-283,-152,-138},{-297,-283,138,152},{-67,-53,-152,-138},{-67,-53,138,152}});
    Place(TEXT("LmGrandstand"),{{-750,750,-387,374,-150,740}});
    Place(TEXT("LmCatchFence"),{{-216,216,-21,21,-100,368},{-197,-193,85,131},{193,197,85,131}});
    Place(TEXT("LmGasStation"),{{-730,184,57,415},{-470,-310,-325,-268},
        {-92,-48,-307,-263},{-92,-48,-7,37},{488,532,-7,37},{-770,-700,-470,-400},
        {-10,86,-185,-125},{220,316,-185,-125},{140,666,-546,-263},
        {561,636,37,111},{564,636,240,298},{646,674,376,404}});
    Place(TEXT("LmMotel"),{{-680,520,112,460},{260,640,-140,150},{-810,-588,-10,150},
        {-808,-732,-478,-402},{-145,320,-269,-60}});
    Place(TEXT("LmWindpump"),{{-177,177,-177,177},{110,328,-257,0},{342,558,-228,-102}});
    Place(TEXT("LmOasis"),{{580,880,-560,-360},{-795,-645,-670,-650},
        {-130,-115,-462,-168},{115,130,-462,-168}});
    Place(TEXT("LmUtilityPole"),{{-18,18,-20,20,-160,800}});
    Place(TEXT("LmHairpinBoard"),{{-5,5,-5,5}});
    Place(TEXT("LmMirror"),{{-8,8,-7,7}});
    Place(TEXT("LmRoadSign"),{{-10,10,-29,29}});

    // The procedural sign section contains one face quad per posted sign.
    // Its lower edge is 164 cm above ground and 13.8 cm in front of the post.
    constexpr int32 SignSection=5;
    TInlineComponentArray<UProceduralMeshComponent*> Components(&Road);
    for(auto* Component:Components)
    {
        if (const auto* Wall=Component->GetProcMeshSection(AApexRoad::RetainingSection);
            Wall && Wall->bSectionVisible)
        {
            const auto& Face=Wall->ProcVertexBuffer;
            // Each segment is a front quad followed by its cap.
            for(int32 I=0; I+7<Face.Num(); I+=8)
            {
                const FVector& A=Face[I].Position;
                const FVector& B=Face[I+1].Position;
                const double H=FMath::Max(Face[I+2].Position.Z-B.Z,Face[I+3].Position.Z-A.Z);
                if(H<105.) continue;
                const double HalfLength=FVector::Dist2D(A,B)*.5;
                const FTransform Frame((B-A).GetSafeNormal2D().Rotation(),(A+B)*.5);
                Add(Frame*Component->GetComponentTransform(),{-HalfLength,HalfLength,-12.,12.,-80.,H});
            }
        }
        const auto* Section=Component->GetProcMeshSection(SignSection);
        if(!Section || !Section->bSectionVisible) continue;
        const auto& V=Section->ProcVertexBuffer;
        for(int32 I=0;I+3<V.Num();I+=4)
        {
            const FVector Center=(V[I].Position+V[I+1].Position)*.5-V[I].Normal*13.8-FVector(0,0,164);
            Add(FTransform(V[I].Normal.Rotation(),Center)*Component->GetComponentTransform(),{-6,6,-6,6,-40,246});
        }
    }
}
}

void Rebuild(AApexRoad& Road)
{
    OwnerRoad=&Road;
    Obstacles.Reset();
    Collect(Road);
}

// Sweep the body rectangle along one driving substep. Testing both pairs of
// separating axes catches glancing corner impacts and thin posts at speed.
double Resolve(AApexRoad& Road,const FVector& Previous,FVector& Position,
    double BodyYaw,double Length,FVector& Velocity,double& YawVelocity)
{
    if(OwnerRoad.Get()!=&Road) Rebuild(Road);
    constexpr double HalfWidth=95.;
    const double HalfLength=.5*Length;
    const FVector Forward=FRotator(0,BodyYaw,0).Vector(), Right(-Forward.Y,Forward.X,0.);
    const double Reach=FMath::Sqrt(HalfLength*HalfLength+HalfWidth*HalfWidth)+FVector::Dist2D(Position,Previous);
    double Impact=0.;
    for(const FObstacle& B:Obstacles)
    {
        if(Position.Z+135.<B.Bottom || Position.Z+10.>B.Top ||
            FVector::DistSquared2D(Previous,B.Center)>FMath::Square(Reach+B.Radius)) continue;
        double Enter=-DBL_MAX, Leave=1., Depth=DBL_MAX;
        FVector Normal=FVector::ZeroVector, PushAxis=FVector::ZeroVector;
        double Push=0.;
        for(const FVector& Axis:{B.X,B.Y,Forward,Right})
        {
            const double R=B.HalfX*FMath::Abs(B.X|Axis)+B.HalfY*FMath::Abs(B.Y|Axis)
                +HalfLength*FMath::Abs(Forward|Axis)+HalfWidth*FMath::Abs(Right|Axis);
            const double Start=(Previous-B.Center)|Axis, End=(Position-B.Center)|Axis;
            const double Delta=End-Start;
            if(R-FMath::Abs(End)<Depth)
            {
                Depth=R-FMath::Abs(End);
                PushAxis=End<0. ? -Axis : Axis;
            }
            if(FMath::Abs(Delta)<1.e-8)
            {
                if(FMath::Abs(Start)>=R) { Enter=2.; break; }
                continue;
            }
            const double Sign=Delta>0. ? -1. : 1.;
            const double NearTime=(Sign*R-Start)/Delta;
            if(NearTime>Enter)
            {
                Enter=NearTime;
                Normal=Axis*Sign;
                Push=R-Sign*End;
            }
            Leave=FMath::Min(Leave,(-Sign*R-Start)/Delta);
            if(Enter>Leave) break;
        }
        if(Enter>Leave || Leave<0.) continue;
        // A change in yaw can start this translation already overlapping.
        if(Enter<0.) { Normal=PushAxis; Push=Depth; }
        if(Push<=0.) continue;
        Position+=Normal*(Push+.15);
        const double Inward=-(Velocity|Normal);
        if(Inward<=0.) continue;
        Impact=FMath::Max(Impact,Inward);
        const FVector Tangent=Velocity+Normal*Inward;
        Velocity=Tangent.GetSafeNormal2D()*FMath::Max(0.,Tangent.Size2D()-.24*Inward)+Normal*(.16*Inward);
        const double Lever=FMath::Clamp((B.Center-Position)|Forward,-HalfLength,HalfLength);
        const double Inertia=(Length*Length+4.*HalfWidth*HalfWidth)/12.;
        YawVelocity+=FMath::Clamp(FMath::RadiansToDegrees(Lever*(Right|Normal)*Inward*.52/Inertia),-90.,90.);
    }
    return Impact;
}
}

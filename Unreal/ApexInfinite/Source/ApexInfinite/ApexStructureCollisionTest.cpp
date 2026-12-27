#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ApexStructureCollision.h"
#include "ApexCar.h"
#include "ApexRoad.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexStructureCollisionTest,"ApexInfinite.StructureCollision",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FApexStructureCollisionTest::RunTest(const FString&)
{
    UWorld* World=GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if(!TestNotNull(TEXT("Game world"),World)) return false;
    TActorIterator<AApexRoad> Roads(World);
    TActorIterator<AApexCar> Cars(World);
    if(!Roads || !Cars) { AddError(TEXT("Expected a road and driver")); return false; }
    AApexRoad& Road=**Roads;
    const double SavedStation=Cars->RoadStation();
    Road.Stream(8000.);
    {
        const FVector Start=AApexRoad::RoadPointAt(8000.,-800.);
        FVector End=AApexRoad::RoadPointAt(8000.,-945.);
        const FVector Axis=(End-Start).GetSafeNormal2D();
        FVector Velocity=Axis*8100.;
        double Spin=0.;
        const double Hit=ApexStructureCollision::Resolve(Road,Start,End,Axis.Rotation().Yaw,460.,Velocity,Spin);
        TestTrue(TEXT("Akina cut retaining wall blocks a car leaving the road"),Hit>8000. && (Velocity|Axis)<0.);
    }
    struct FCase { double S; const TCHAR* Name; double WallX,Y; bool Passage; };
    const FCase Cases[]={
        {13000.,TEXT("Chapel"),-1124.,0.,false},
        {56000.,TEXT("LmMountainHouse"),-378.,0.,false},
        {64000.,TEXT("LmGantry"),-47.,740.,true},
        {100560.,TEXT("LmTorii"),-72.,760.,true},
        {356000.,TEXT("LmMountainHouse"),-378.,0.,false},
        {500600.,TEXT("LmRockArch"),-445.,950.,true},
        {530200.,TEXT("LmMotel"),-680.,315.,false},
        {600600.,TEXT("LmRockArch"),-445.,950.,true},
        {733200.,TEXT("LmGrandstand"),-750.,0.,false}
    };
    for(const FCase& C:Cases)
    {
        Road.Stream(C.S);
        TArray<FTransform> Instances;
        if(C.S==13000.)
        {
            const UStaticMesh* Mesh=nullptr;
            Road.GetChapelInstances(Instances,Mesh);
        }
        else Road.GetLandmarkInstances(C.Name,Instances);
        const FVector Focus=AApexRoad::RoadPointAt(C.S);
        const FTransform* Frame=nullptr;
        for(const auto& T:Instances)
            if(FVector::Dist2D(Focus,T.GetLocation())<3500.) { Frame=&T; break; }
        const FString Label=FString::Printf(TEXT("%s at %.0f cm"),C.Name,C.S);
        if(!TestNotNull(Label,Frame)) continue;

        const FVector Axis=Frame->GetUnitAxis(EAxis::X);
        const FVector Wall=Frame->TransformPosition(FVector(C.WallX,C.Y,0.));
        const FVector Start=Wall-Axis*270.;
        FVector End=Start+Axis*90., Velocity=Axis*8100.;
        double Spin=0.;
        const double Hit=ApexStructureCollision::Resolve(Road,Start,End,Axis.Rotation().Yaw,460.,Velocity,Spin);
        TestTrue(Label+TEXT(" blocks car and rebounds"),Hit>8000. && (Velocity|Axis)<0. && ((Wall-End)|Axis)>=229.);

        const FVector Below=Start-FVector(0.,0.,700.);
        End=Below+Axis*90.;
        Velocity=Axis*8100.;
        ApexStructureCollision::Resolve(Road,Below,End,Axis.Rotation().Yaw,460.,Velocity,Spin);
        TestTrue(Label+TEXT(" clear below foundation"),End.Equals(Below+Axis*90.,.01));

        if(!C.Passage) continue;
        for(double Lateral:{-300.,0.,300.})
        {
            const FVector A=AApexRoad::RoadPointAt(C.S-800.,Lateral);
            const FVector B=AApexRoad::RoadPointAt(C.S+800.,Lateral);
            End=B;
            Velocity=Axis*8100.;
            ApexStructureCollision::Resolve(Road,A,End,Axis.Rotation().Yaw,460.,Velocity,Spin);
            TestTrue(Label+TEXT(" clear through opening"),End.Equals(B,.01));
        }
    }
    Road.Stream(SavedStation);
    return !HasAnyErrors();
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
#include "ApexRouteMap.h"
#include "ApexRoadPath.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexTurnPreviewTest, "ApexInfinite.TurnPreview",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FApexTurnPreviewTest::RunTest(const FString&)
{
    using namespace ApexRouteMap;
    const FTurn Start=UpcomingTurn(0.);
    TestTrue(TEXT("Opening right sweep"),Start.Direction==1 && Start.Shape==ETurnShape::Sweep &&
        FMath::Abs(Start.Metres-52)<=1);
    const FTurn Right=UpcomingTurn(102000.);
    TestTrue(TEXT("First 90-degree turn is tight, not a hairpin"),Right.Direction==1 &&
        Right.Shape==ETurnShape::Tight && FMath::Abs(Right.Metres-11)<=1);
    const FTurn Approach=UpcomingTurn(152500.);
    TestTrue(TEXT("Warn at least three seconds ahead at 180 km/h"),Approach.Direction==1 &&
        Approach.Shape==ETurnShape::Hairpin && FMath::Abs(Approach.Metres-133)<=1 &&
        Approach.IsNear(180.) && !Approach.IsNear(90.));
    for (double S : {165900.,169000.,173500.})
    {
        const FTurn Bend=UpcomingTurn(S);
        TestTrue(TEXT("Right hairpin classification holds through both transition ramps"),
            Bend.Direction==1 && Bend.Shape==ETurnShape::Hairpin && Bend.Metres==0);
    }
    const FTurn Second=UpcomingTurn(177800.);
    TestTrue(TEXT("Distance to second hairpin follows centreline, not the nearest road"),
        Second.Direction==-1 && Second.Shape==ETurnShape::Hairpin &&
        FMath::Abs(Second.Metres-48)<=1 && Second.IsNear(0.));
    for (double Lap : {-1.,0.,1.,8.})
    {
        const double Base=Lap*ApexPath::CycleLengthCm;
        const FTurn Seam=UpcomingTurn(Base-1500.);
        TestTrue(TEXT("Preview wraps across the lap seam"),Seam.Direction==1 &&
            Seam.Shape==ETurnShape::Sweep && Seam.Metres==Start.Metres+15);
        const FTurn Forest=UpcomingTurn(Base+700000.);
        TestTrue(TEXT("Rainforest entry reveals the right hairpin"),Forest.Direction==1 &&
            Forest.Shape==ETurnShape::Hairpin && FMath::Abs(Forest.Metres-35)<=1);
    }
    AddInfo(FString::Printf(TEXT("Akina turn preview: right hairpin %d m at 1525 m, left hairpin %d m at 1778 m"),
        Approach.Metres,Second.Metres));
    return true;
}
#endif

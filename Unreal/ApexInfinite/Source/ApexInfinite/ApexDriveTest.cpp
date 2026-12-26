#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ApexCar.h"
#include "ApexRegions.h"
#include "ApexRoad.h"
#include "ApexPlayerController.h"
#include "ApexMotorSound.h"
#include "ApexTireTrail.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "Engine/GameViewportClient.h"
#include "InputKeyEventArgs.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexDriveTest,"ApexInfinite.Drive",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Inspect the triangles submitted for rendering, including terrain belonging to the
// opposite leg of a switchback. Sampling the height formula alone misses folded faces.
static double TerrainAboveLane(AApexRoad* Road,const FVector& Point)
{
    double Highest=-1.e8;
    TInlineComponentArray<UProceduralMeshComponent*> Components(Road);
    for(auto* Component:Components)
    {
        const FBox Box=Component->Bounds.GetBox();
        if(Point.X<Box.Min.X || Point.X>Box.Max.X || Point.Y<Box.Min.Y || Point.Y>Box.Max.Y) continue;
        for(int32 I=0;I<Component->GetNumSections();++I)
        {
            const auto* Material=Component->GetMaterial(I);
            if(!Material || !Material->GetMaterial()->GetName().Contains(TEXT("Terrain"))) continue;
            const auto* Section=Component->GetProcMeshSection(I);
            if(!Section || !Section->bSectionVisible) continue;
            const FVector Local=Component->GetComponentTransform().InverseTransformPosition(Point);
            const auto& Vertices=Section->ProcVertexBuffer;
            const auto& Indices=Section->ProcIndexBuffer;
            for(int32 J=0;J+2<Indices.Num();J+=3)
            {
                const FVector A=Vertices[Indices[J]].Position,B=Vertices[Indices[J+1]].Position,C=Vertices[Indices[J+2]].Position;
                if(Local.X<FMath::Min3(A.X,B.X,C.X) || Local.X>FMath::Max3(A.X,B.X,C.X) ||
                   Local.Y<FMath::Min3(A.Y,B.Y,C.Y) || Local.Y>FMath::Max3(A.Y,B.Y,C.Y)) continue;
                const FVector AB=B-A,AC=C-A,AP=Local-A;
                const double Area=AB.X*AC.Y-AB.Y*AC.X;
                if(FMath::Abs(Area)<.01) continue;
                const double U=(AP.X*AC.Y-AP.Y*AC.X)/Area,V=(AB.X*AP.Y-AB.Y*AP.X)/Area;
                if(U>=0. && V>=0. && U+V<=1.) Highest=FMath::Max(Highest,A.Z+AB.Z*U+AC.Z*V-Local.Z);
            }
        }
    }
    return Highest;
}

bool FApexDriveTest::RunTest(const FString& Parameters)
{
    AApexCar* Car=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
    {
        UWorld* World=Context.World();
        if(!World || !World->IsGameWorld()) continue;
        APlayerController* PC=World->GetFirstPlayerController();
        if(PC) Car=Cast<AApexCar>(PC->GetPawn());
        if(Car) break;
    }
    if(!TestNotNull(TEXT("Game mode possesses the driving pawn on Entry"),Car)) return false;
    if(!TestNotNull(TEXT("Road present"),Car->Road.Get())) return false;
    auto* PC=CastChecked<AApexPlayerController>(Car->GetController());
    TestTrue(TEXT("Starts in garage"), PC->GetPlayState()==EApexPlayState::Garage);
    const int32 OriginalCar=Car->CurrentCarIndex();
    PC->SelectCar(0);
    PC->StartDriving();
    PC->SetSmartDrive(false); PC->SetCameraView(0);
    auto Advance=[&](int32 N){while(N-->0) Car->Step(1./90.);};
    Car->ResetAtStation(0.);
    for(int32 I=0;I<ApexTune::CarCount;++I)
    {
        TestFalse(Car->ModelName()+TEXT(" loaded"),Car->IsFallback());
        TestTrue(TEXT("Close-view Blender shell is active"),Car->Body->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Game/Cars/Blender/")));
        TestTrue(TEXT("Animated wheel meshes"),Car->HasWheel(0) && Car->HasWheel(1) && Car->HasWheel(2) && Car->HasWheel(3));
        TestTrue(TEXT("Wheels placed at signed front/rear axle centers"),
            Car->FrontAxleX()>50. && Car->RearAxleX()<-50. && Car->FrontHalfTrack()>60. && Car->RearHalfTrack()>60.);
        TestTrue(TEXT("Editable body finish"),Car->PaintMaterials.Num()>0);
        Car->CycleCar();
    }
    // The calibration values below are for the factory Bugatti Divo (car 0), even if the player has saved a tune.
    Car->SetHandlingTuning(FApexTuneProfile{});
    // Each boundary must be reversible, even when crossing the repeating seam.
    for (int32 Region=0; Region<ApexRegions::Count; ++Region)
    {
        const double S=ApexRegions::StartCm(Region);
        TestEqual(TEXT("Region enters at the advertised station"),ApexRegions::Index(S),Region);
        TestEqual(TEXT("Region repeats next lap"),ApexRegions::Index(S+ApexPath::CycleLengthCm),Region);
        TestEqual(TEXT("Reverse travel crosses to previous region"),ApexRegions::Index(S-.1),
            (Region+ApexRegions::Count-1)%ApexRegions::Count);
        Car->Road->Stream(S+20000.);
        TestEqual(TEXT("Climate follows route"),Car->CurrentSeason(),Region==0 ? 2 : Region==1 ? 3 : 1);
        // A sky-pass mountain can be painted over by the HDRI despite having
        // valid geometry. Verify depth-writing materials as well as visibility.
        const bool bMountain = Region == ApexRegions::Akina || Region == ApexRegions::Snow;
        TestTrue(TEXT("Distant mountain group loaded"), Car->Road->SnowPeaks.Num() >= 3);
        for (UStaticMeshComponent* Peak : Car->Road->SnowPeaks)
        {
            if (!TestNotNull(TEXT("Peak component"), Peak)) continue;
            TestEqual(TEXT("Peaks follow the mountain sections"), Peak->IsVisible(), bMountain);
            TestTrue(TEXT("Peaks skip ray tracing and collision"), !Peak->bVisibleInRayTracing &&
                Peak->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
            UMaterialInterface* Surface = Peak->GetMaterial(0);
            TestTrue(TEXT("Mountain material writes depth ahead of the sky"),
                Surface && Surface->GetMaterial() && !Surface->GetMaterial()->bIsSky);
        }
    }
    for (const FApexRailSegment& Rail : ApexPath::RailSegments())
        TestTrue(TEXT("Rainforest is clear of rail geometry and colliders"),
            Rail.EndS <= ApexRegions::StartCm(ApexRegions::Rainforest));
    TestTrue(TEXT("Factory Divo has a 3.65 m surfaced road"),
        FMath::IsNearlyEqual(Car->TrackHalfWidthCm()*2.,365.37,1.));
    const double Flat=ApexPath::ElevationAt(680000.);
    for(double S=-15000.;S<=915000.;S+=500.)
    {
        double Weight=0.;
        for(int32 I=0; I<ApexRegions::Count; ++I) Weight+=ApexRegions::Weight(I,S);
        TestTrue(TEXT("No climate gap or overlap"),FMath::IsNearlyEqual(Weight,1.,1.e-6));
        if (S>=680000. && S<=900000.)
            TestTrue(TEXT("Off-road stage stays level"),FMath::IsNearlyEqual(ApexPath::ElevationAt(S),Flat,.01));
    }
    Car->Road->Stream(0.);
    double SweptAngle=0.;
    bool HasRightAngle=false,HasWideTurn=false,HasHairpin=false;
    for(double S=0.;S<=900000.;S+=100.)
    {
        const double Delta=FMath::FindDeltaAngleDegrees(AApexRoad::HeadingAt(S),AApexRoad::HeadingAt(S+100.));
        if(FMath::Abs(Delta)<.00001 || Delta*SweptAngle<0)
        {
            const double Turn=FMath::Abs(SweptAngle);
            HasRightAngle |= FMath::Abs(Turn-90.)<1.;
            HasWideTurn |= FMath::Abs(Turn-120.)<1.;
            HasHairpin |= FMath::Abs(Turn-180.)<1.;
            SweptAngle=0.;
        }
        SweptAngle+=Delta;
    }
    TestTrue(TEXT("Route has individually continuous 90, 120 and 180 degree corners"),HasRightAngle && HasWideTurn && HasHairpin);
    for(double Station:{3000.,105000.,137000.,169000.,185000.,246000.,470000.,550000.,708000.})
    {
        Car->Road->Stream(Station);
        double Highest=-1.e8;
        for(double Ahead=0;Ahead<=7000.;Ahead+=500.)
            for(double Lat:{-430.,-Car->TrackHalfWidthCm(),0.,Car->TrackHalfWidthCm(),430.})
                Highest=FMath::Max(Highest,TerrainAboveLane(Car->Road,AApexRoad::RoadPointAt(Station+Ahead,Lat)));
        TestTrue(FString::Printf(TEXT("Rendered terrain clears lanes near %.0f m (max offset %.1f cm)"),Station*.01,Highest),Highest<2.);
    }
    Car->Road->Stream(Car->RoadStation());
    Car->ResetAtStation(75000.);
    Car->SetThrottle(1);
    Advance(210);
    TestTrue(TEXT("Launch lies between the two previous tunes"),Car->SpeedKmh()>51 && Car->SpeedKmh()<74);
    int32 LaunchTicks=210;
    while(Car->SpeedKmh()<100 && LaunchTicks<1080){Advance(1);++LaunchTicks;}
    AddInfo(FString::Printf(TEXT("Unboosted 0-100 km/h: %.2f s"),LaunchTicks/90.));
    TestTrue(TEXT("Midpoint street acceleration"),LaunchTicks>=335 && LaunchTicks<445);
    Car->SetRight(1);
    Advance(15);
    Car->SetRight(0);
    const double Held=Car->Steering;
    Advance(8);
    TestTrue(TEXT("Released wheel unwinds slightly and progressively"),Held>.1 && Car->Steering<Held && Car->Steering>.86*Held);
    Advance(90);
    TestTrue(TEXT("Released wheel stops unwinding at 86 percent"),FMath::IsNearlyEqual(Car->Steering,Held*.86));
    Car->SetLeft(1);
    Advance(1);
    TestTrue(TEXT("Opposite key selects left"),Car->Steering<0);
    Car->SetRight(1);
    Advance(1);
    Car->SetLeft(0);Car->SetRight(0);
    const double Heading=Car->TravelYaw;
    Advance(100);
    TestTrue(TEXT("Neutral steering holds world heading"),FMath::IsNearlyEqual(Heading,Car->TravelYaw));

    // Odometer accumulates the distance actually travelled and is shown beside the map.
    Car->ResetAtStation(0.);Car->Road->Stream(0.);
    Car->SetThrottle(0);Car->SetBrake(0);Car->SetBoost(0);Car->SetLeft(0);Car->SetRight(0);Car->SetHandbrake(0);
    Car->Speed=50./.036;Car->Velocity=Car->GetActorForwardVector().GetSafeNormal2D()*Car->Speed;
    const double OdoStart=Car->TotalKm();
    Advance(45);
    const double OdoDelta=Car->TotalKm()-OdoStart;
    AddInfo(FString::Printf(TEXT("Odometer over 0.5 s coasting from 50 km/h: %.2f m"),OdoDelta*1000.));
    TestTrue(TEXT("Odometer records the distance travelled"),OdoDelta>0.003 && OdoDelta<0.02);

    // Low-speed grip steering must be tight enough to corner without drifting.
    Car->ResetAtStation(0.);Car->Road->Stream(0.);
    Car->SetThrottle(0);Car->SetBrake(0);Car->SetBoost(0);Car->SetLeft(0);Car->SetRight(0);Car->SetHandbrake(0);
    Car->Speed=20./.036;Car->Velocity=Car->GetActorForwardVector().GetSafeNormal2D()*Car->Speed;
    Car->SetRight(1);
    Advance(45); // let the steering wheel ramp up to full lock
    const FVector LowTurnStart=Car->GetActorLocation();
    const double LowTurnYaw=Car->TravelYaw;
    Advance(45); // measure the steady full-lock cornering
    Car->SetRight(0);
    const double Turned=FMath::Abs(FMath::FindDeltaAngleDegrees(LowTurnYaw,Car->TravelYaw));
    const double Chord=FVector::Dist2D(LowTurnStart,Car->GetActorLocation());
    const double TurnRadius=Chord/FMath::Max(1.e-3,2.*FMath::Sin(FMath::DegreesToRadians(Turned*.5)));
    AddInfo(FString::Printf(TEXT("Low-speed 20 km/h full lock: %.1f deg over 0.5 s, turn radius %.2f m"),Turned,TurnRadius*.01));
    TestTrue(TEXT("Low-speed grip turn is tight enough to corner without drifting"),TurnRadius<460. && Turned>36.);

    // Drive both 45-degree Gobi bends with keyboard axes, coasting and at speed.
    const double GobiBendLength=7800.*FMath::DegreesToRadians(45.)+1300.;
    for(double EntryKmh : {120.,180.})
    for(bool MaintainSpeed : {false,true})
    for(int32 Side : {-1,1})
    {
        const double Start=816000.+(Side>0 ? GobiBendLength+16000. : 0.);
        Car->ResetAtStation(Start);
        Car->Road->Stream(Start);
        Car->Speed=EntryKmh/.036;
        Car->Velocity=Car->GetActorForwardVector()*Car->Speed;
        const double EntryHeading=Car->TravelYaw;
        double MaxOffset=0.,MaxSlip=0.,MinKmh=EntryKmh;
        const int32 KeyStart=EntryKmh>120. ? 2 : 8;
        const int32 HoldTicks=EntryKmh>120. ? 22 : 16;
        for(int32 Tick=0;Tick<360 && Car->RoadStation()<Start+GobiBendLength+1200.;++Tick)
        {
            Car->SetThrottle(MaintainSpeed && Car->SpeedKmh()<EntryKmh+.2);
            const bool TurnKey=Tick>=KeyStart && Tick<KeyStart+HoldTicks-(MaintainSpeed?0:1);
            const bool Center=Side*FMath::FindDeltaAngleDegrees(EntryHeading,Car->TravelYaw)>=44.;
            Car->SetLeft(Center || (Side<0 && TurnKey));
            Car->SetRight(Center || (Side>0 && TurnKey));
            Advance(1);
            MinKmh=FMath::Min(MinKmh,Car->SpeedKmh());
            MaxOffset=FMath::Max(MaxOffset,FVector::Dist2D(Car->GetActorLocation(),AApexRoad::RoadPointAt(Car->RoadStation())));
            MaxSlip=FMath::Max(MaxSlip,FMath::Abs(Car->DriftAngle));
        }
        const double Angle=Side*FMath::FindDeltaAngleDegrees(EntryHeading,Car->TravelYaw);
        AddInfo(FString::Printf(TEXT("%.0f km/h %s %s 45-degree grip bend: %.1f degrees, max offset %.2f m, peak slip %.1f degrees, minimum %.1f km/h"),
            EntryKmh,MaintainSpeed?TEXT("sustained"):TEXT("coasting"),Side<0?TEXT("left"):TEXT("right"),Angle,MaxOffset*.01,MaxSlip,MinKmh));
        TestTrue(TEXT("Keyboard steering completes bend on pavement in grip"),
            Car->RoadStation()>=Start+GobiBendLength+1200. && FMath::Abs(Angle-45.)<2. && MaxOffset<450. && MaxSlip<3.
            && Car->Slide==AApexCar::ESlide::Grip && (!MaintainSpeed || MinKmh>=EntryKmh-.01));
        Car->SetLeft(0);Car->SetRight(0);Car->SetThrottle(0);
    }

    Car->CycleView(); TestEqual(TEXT("Cockpit view"),Car->CameraIndex,1);
    Car->CycleView(); TestEqual(TEXT("Hood view"),Car->CameraIndex,2);
    Car->CycleView(); TestEqual(TEXT("Cinematic view"),Car->CameraIndex,3);
    Car->CycleView(); TestEqual(TEXT("Chase view"),Car->CameraIndex,0);
    Car->ToggleAssist(); TestTrue(TEXT("Smart drive"),Car->IsAssisted());
    Advance(650);Car->ToggleAssist();
    Car->ResetAtStation(0); Car->SetAssisted(true);
    double WorstTracking=0;
    for(int32 I=0;I<40000 && Car->RoadStation()<915000.;++I)
    {
        Advance(1);
        const FVector P=Car->GetActorLocation();
        WorstTracking=FMath::Max(WorstTracking,FVector::Dist2D(P,AApexRoad::RoadPointAt(Car->RoadStation())));
        if(I%90==0) Car->Road->Stream(Car->RoadStation());
    }
    AddInfo(FString::Printf(TEXT("Cruise reached %.0f m, max lateral error %.1f cm"),Car->RoadStation()*.01,WorstTracking));
    TestTrue(TEXT("Cruise follows a full route including the hairpins"),Car->RoadStation()>=915000 && WorstTracking<560);
    Car->SetAssisted(false);
    Car->ResetAtStation(0); Car->Road->Stream(0);
    Car->Speed=87./.036; Car->Velocity=Car->GetActorForwardVector().GetSafeNormal2D()*Car->Speed;
    const FVector DriftEntry=Car->GetActorLocation();
    const double EntryYaw=Car->TravelYaw,EntrySpeed=Car->Speed;
    Car->SetThrottle(0);
    Car->SetRight(1);Car->SetHandbrake(1);
    Advance(45);
    const FVector SlideTravel=Car->GetActorLocation()-DriftEntry;
    AddInfo(FString::Printf(TEXT("Coasting drift at %.1f km/h: %.2f m in 0.5 s, velocity turn %.1f deg, slip %.1f deg, speed retained %.1f percent"),
        EntrySpeed*.036,SlideTravel.Size2D()*.01,FMath::FindDeltaAngleDegrees(EntryYaw,Car->TravelYaw),Car->DriftAngle,100.*Car->Speed/EntrySpeed));
    TestTrue(TEXT("Unpowered half-second slide carries entry momentum while body rotates"),
        FVector::DotProduct(SlideTravel,FRotator(0,EntryYaw,0).Vector())>EntrySpeed*.40 &&
        FMath::Abs(FMath::FindDeltaAngleDegrees(EntryYaw,Car->TravelYaw))<24 &&
        FMath::Abs(Car->DriftAngle)>15 && Car->Speed>EntrySpeed*.78);
    Car->SetThrottle(1);
    double WorstSlip=0;
    for(int32 I=0;I<200;++I){Advance(1);WorstSlip=FMath::Max(WorstSlip,FMath::Abs(Car->DriftAngle));}
    TestTrue(TEXT("Sustained assisted drift has stable sideslip"),WorstSlip>22 && WorstSlip<40);
    Car->SetHandbrake(0);Car->SetRight(0);Advance(160);
    TestTrue(TEXT("Rear grip recovers on release"),FMath::Abs(Car->DriftAngle)<2);
    for(int32 Frames:{40,63,131,207})
    {
        Car->ResetAtStation(0);Car->SetRight(0);Car->SetLeft(0);Car->SetHandbrake(0);
        Car->Speed=85./.036;Car->Velocity=FVector(Car->Speed,0,0);
        Car->SetHandbrake(1);Advance(1);
        TestTrue(TEXT("Handbrake alone cannot start a scored slide"),Car->Slide==AApexCar::ESlide::Grip);
        const int32 Before=Car->DriftScore();
        Car->SetRight(1);
        for(int32 I=0;I<Frames+65 && Car->SlideTime+1.e-6<Frames/90.;++I) Advance(1);
        TestEqual(TEXT("Score held until exit"),Car->DriftScore(),Before);
        Car->SetRight(0);Car->SetLeft(1); // countersteer with brake still down
        const double EndSpeed=Car->Speed;
        Car->SetThrottle(0);
        Advance(10);
        TestTrue(TEXT("Opposite input transfers a held slide to the other side"),Car->Slide==AApexCar::ESlide::Sliding && Car->SlideSide<0. && Car->RearLock>.99);
        Car->SetHandbrake(0);
        for(int32 I=0;I<90 && Car->Slide!=AApexCar::ESlide::Grip;++I) Advance(1);
        const int32 Settled=Car->DriftScore();
        TestTrue(TEXT("Only qualifying drifts earn points"),Frames<63?Settled==Before:Settled>Before);
        Advance(30);
        TestEqual(TEXT("One settlement per handbrake hold"),Car->DriftScore(),Settled);
        TestTrue(TEXT("A completed drift cannot accelerate a coasting car"),Car->Speed<=EndSpeed);
        Car->SetLeft(0); Car->SetHandbrake(0);Car->SetThrottle(1);Advance(1);
    }
    Car->SetBoost(1);Advance(5);Car->Animate(.016f);
    TestTrue(TEXT("High-speed throttle has no visual flame"),Car->IsHighSpeedActive() &&
        (!Car->MovingParts.Contains(TEXT("Flame0")) || !Car->MovingParts[TEXT("Flame0")]->IsVisible()));
    Car->SetBoost(0);
    auto SeedStraight=[&](double Kmh,double Station=75000.)
    {
        Car->SetHandbrake(0);Car->SetLeft(0);Car->SetRight(0);Car->SetThrottle(1);
        Car->ResetAtStation(Station);
        Car->Speed=Kmh/.036;Car->Velocity=Car->GetActorForwardVector().GetSafeNormal2D()*Car->Speed;
    };
    auto MeasureAngle=[&](double Kmh)
    {
        SeedStraight(Kmh);
        Car->SetRight(1);Car->SetHandbrake(1);Advance(90);
        return FMath::Abs(Car->DriftAngle);
    };
    for(int32 HoldFrames : {8,72,135})
    {
        SeedStraight(75.,0.);
        Car->SetRight(1); Car->SetHandbrake(1);
        double Peak=0.;
        for(int32 J=0;J<HoldFrames;++J)
        {
            Advance(1);Car->Animate(1.f/90);
            Peak=FMath::Max(Peak,FMath::Abs(Car->DriftAngle));
        }
        Car->SetHandbrake(0);
        const double EntryCam=Car->ChaseYaw;
        const double ReleaseSpeed=Car->SpeedKmh();
        const double FovDrop=Car->BaseFov-Car->Camera->FieldOfView;
        Advance(1);Car->Animate(1.f/90);
        TestTrue(TEXT("Camera carries its heading across a handbrake release"),
            FMath::Abs(FMath::FindDeltaAngleDegrees(EntryCam,Car->ChaseYaw))<2.);
        for(int32 J=0;J<90;++J)
        {
            Advance(1); Car->Animate(1.f/90);
            Peak=FMath::Max(Peak,FMath::Abs(Car->DriftAngle));
        }
        AddInfo(FString::Printf(TEXT("Handbrake held %.2f s: peak slip %.1f deg, release speed %.1f km/h from 75"),HoldFrames/90.,Peak,ReleaseSpeed));
        TestTrue(TEXT("Tap gives a short flick and a held handbrake sustains the tail"),
            (HoldFrames==8 ? Peak>1. && Peak<14. : Peak>20. && ReleaseSpeed<75.) &&
            Car->Slide==AApexCar::ESlide::Grip && FMath::Abs(Car->DriftAngle)<2.);
        if(HoldFrames==135)
        {
            TestTrue(TEXT("Sustained powered drift spends noticeable speed without braking hard"),ReleaseSpeed>66. && ReleaseSpeed<70.5);
            TestTrue(TEXT("Chase FOV eases in with lost speed and recovers on exit"),
                FovDrop>.7 && FovDrop<2.7 && FMath::Abs(Car->BaseFov-Car->Camera->FieldOfView)<.4);
        }
    }
    SeedStraight(50.,0.);
    Car->SetThrottle(0);Car->SetBrake(1);
    Advance(35);
    TestTrue(TEXT("S first slows a moving car in drive"),Car->Gear()>0 && Car->SpeedKmh()>0. && Car->SpeedKmh()<50.);
    int32 BrakeTicks=0;
    while(Car->Speed>.001 && BrakeTicks++<180) Advance(1);
    TestTrue(TEXT("Foot brake reaches rest before reverse"),Car->Speed<=.001 && Car->Gear()>0);
    const double StoppedStation=Car->RoadStation(),StoppedYaw=Car->GetActorRotation().Yaw;
    Advance(360);
    AddInfo(FString::Printf(TEXT("Held S: %.1f km/h reverse, %.1f m behind stop"),Car->SpeedKmh(),(StoppedStation-Car->RoadStation())*.01));
    TestTrue(TEXT("S backs through the start line without spinning the body"),Car->RoadStation()<0. && Car->RoadStation()<StoppedStation-1500.
        && Car->GearLabel()==TEXT("R") && Car->SpeedKmh()<=30.01 && FMath::Abs(FMath::FindDeltaAngleDegrees(StoppedYaw,Car->GetActorRotation().Yaw))<1.);
    Car->SetRight(1);Advance(30);
    TestTrue(TEXT("Right wheel lock in reverse turns the nose left"),FMath::FindDeltaAngleDegrees(StoppedYaw,Car->GetActorRotation().Yaw)<-3.);
    Car->SetRight(0);Car->SetBrake(0);Car->SetThrottle(1);Advance(10);
    TestTrue(TEXT("W slows reverse motion before driving forward"),Car->Gear()<0 && Car->SpeedKmh()<29.);
    Advance(120);
    TestTrue(TEXT("W regains forward drive"),Car->Gear()>0 && FVector::DotProduct(Car->Velocity,Car->GetActorForwardVector())>300.);

    SeedStraight(75.,0.);
    Car->SetHandbrake(1);
    const int32 ChainStart=Car->DriftScore();
    for(int32 Side:{1,-1,1,-1})
    {
        Car->SetRight(Side>0);Car->SetLeft(Side<0);
        const double HeadingBefore=Car->TravelYaw;
        Advance(66);
        TestTrue(TEXT("Held handbrake links opposite signed arcs and tail angles"),Car->Slide==AApexCar::ESlide::Sliding
            && Side*Car->DriftAngle>14. && Side*FMath::FindDeltaAngleDegrees(HeadingBefore,Car->TravelYaw)>8.);
        Car->SetRight(1);Car->SetLeft(1);Advance(2);
        TestEqual(TEXT("Key rollover does not bank or break the chain"),Car->DriftScore(),ChainStart);
    }
    Car->SetHandbrake(0);Car->SetRight(0);Car->SetLeft(0);Advance(100);
    TestTrue(TEXT("Linked S slide banks after release"),Car->DriftScore()>ChainStart);
    SeedStraight(80);
    Car->SetHandbrake(1); Car->SetBoost(1);
    const int32 StraightScore=Car->DriftScore();
    Advance(9);
    TestTrue(TEXT("Handbrake pressure builds gradually in first tenth"),Car->RearLock>.21 && Car->RearLock<.36);
    Advance(81);
    AddInfo(FString::Printf(TEXT("Straight handbrake, throttle and boost held: 80 to %.1f km/h in 1 s"),Car->SpeedKmh()));
    TestTrue(TEXT("Straight handbrake slows more gently under full throttle without yaw or boost"),Car->SpeedKmh()>68. && Car->SpeedKmh()<80. && FMath::Abs(Car->DriftAngle)<1. && !Car->IsHighSpeedActive());
    Car->Animate(.016f);
    const double LockedRearSpin=Car->RearSpin,FrontSpin=Car->Spin;
    Car->Animate(.016f);
    TestTrue(TEXT("Rear wheels lock independently of rolling front wheels"),Car->RearSpin==LockedRearSpin && FrontSpin!=Car->Spin);
    Advance(1800);
    TestTrue(TEXT("Sustained handbrake holds the vehicle still and earns no points"),Car->SpeedKmh()<.01 && Car->DriftScore()==StraightScore);
    Car->SetHandbrake(0);Car->SetBoost(0);Advance(90);
    TestTrue(TEXT("Releasing the handbrake permits a normal launch"),Car->SpeedKmh()>8.);
    const double UrbanAngle=MeasureAngle(80),FastAngle=MeasureAngle(145);
    AddInfo(FString::Printf(TEXT("Slip after 1 s: %.1f deg at 80 vs %.1f deg at 145 km/h entry"),UrbanAngle,FastAngle));
    TestTrue(TEXT("High-speed drift limits rear swing"),FastAngle>15. && FastAngle<UrbanAngle*.86);

    // A gentle sweep should slide with a smaller tail angle than a tight hairpin:
    // drift authority scales with curvature, so sharp corners swing wider and
    // gentle corners stay tame.
    auto DriftPeakSlip=[&](double Station,double Kmh,bool bMeasureSweep=false)
    {
        Car->SetHandbrake(0);Car->SetLeft(0);Car->SetRight(0);Car->SetThrottle(1);
        Car->ResetAtStation(Station);Car->Road->Stream(Station);
        Car->Speed=Kmh/.036;Car->Velocity=Car->GetActorForwardVector().GetSafeNormal2D()*Car->Speed;
        const double Side=FMath::Sign(AApexRoad::CurvatureAt(Station));
        const FVector Entry=Car->GetActorLocation();
        const double EntryYaw=Car->TravelYaw;
        const FVector Inside=FRotator(0.,EntryYaw,0.).RotateVector(FVector::RightVector)*Side;
        Car->SetLeft(Side<0.);Car->SetRight(Side>0.);Car->SetHandbrake(1);
        double Peak=0.;
        double EntrySlip=0.;
        for(int32 I=0;I<90;++I)
        {
            Advance(1);
            Peak=FMath::Max(Peak,FMath::Abs(Car->DriftAngle));
            if(I==26) EntrySlip=Peak;
        }
        AddInfo(FString::Printf(TEXT("Slide at %.1f m: 0.30 s slip %.2f deg, 1 s speed %.2f km/h"), Station*.01,EntrySlip,Car->SpeedKmh()));
        if(bMeasureSweep)
        {
            const double Inward=FVector::DotProduct(Car->GetActorLocation()-Entry,Inside)*.01;
            const double Nose=Side*FMath::FindDeltaAngleDegrees(EntryYaw,Car->GetActorRotation().Yaw);
            AddInfo(FString::Printf(TEXT("Gentle sweep side %+.0f at 1 s: inward %.2f m, nose %.1f deg, peak slip %.1f deg"),Side,Inward,Nose,Peak));
            TestTrue(TEXT("Gentle drift carries inward while keeping the nose shallow"),
                Inward>2.6 && Inward<4.5 && Nose>19. && Nose<31. && Peak<10.);
            TestTrue(TEXT("Sweep engagement is progressive and saves momentum"),
                EntrySlip<1.85 && Peak>EntrySlip+3. && Car->SpeedKmh()>74.3 && Car->SpeedKmh()<=Kmh);
        }
        Car->SetHandbrake(0);Car->SetRight(0);Car->SetLeft(0);
        return Peak;
    };
    // Sample actual rendered smoke geometry at equal slip, independent of
    // how much steering the physics model needs for a particular turn.
    Car->TireTrail->ClearTrail();
    auto SmokeAfter=[&](int32 Frames)
    {
        for(int32 I=0;I<Frames;++I)
            Car->TireTrail->Render(1.f/60.f,FVector(0.,-80.,0.),FVector(0.,80.,0.),
                FTransform::Identity,.48f,2300.f,false,0);
        const auto* Section=Car->TireTrail->GetProcMeshSection(0);
        int32 Live=0;
        if(Section) for(int32 I=0; I<Section->ProcVertexBuffer.Num(); I+=4)
            Live+=!Section->ProcVertexBuffer[I].Position.Equals(Section->ProcVertexBuffer[I+2].Position);
        return Live;
    };
    const int32 BriefPuffs=SmokeAfter(24), HeldPuffs=SmokeAfter(144);
    AddInfo(FString::Printf(TEXT("Same slip smoke: 0.4 s %d, 2.8 s %d live puffs"),BriefPuffs,HeldPuffs));
    TestTrue(TEXT("Both tires build a denser plume during a sustained slide"),
        BriefPuffs>0 && HeldPuffs>BriefPuffs*2);
    for(int32 I=0;I<135;++I) Car->TireTrail->Render(1.f/60.f,FVector::ZeroVector,
        FVector::ZeroVector,FTransform::Identity,0.f,2300.f,false,0);
    TestFalse(TEXT("Tire smoke dissipates after regrip"),Car->TireTrail->IsVisible());
    Car->TireTrail->ClearTrail();

    const double GentlePeak=DriftPeakSlip(6100.,75.,true);
    DriftPeakSlip(20865.,75.,true);
    const double SwitchbackPeak=DriftPeakSlip(135000.,75.);
    const double HairpinPeak=DriftPeakSlip(169000.,75.);
    AddInfo(FString::Printf(TEXT("Drift tail angle: gentle sweep %.1f deg, 120-deg switchback %.1f deg, 180-deg hairpin %.1f deg"),
        GentlePeak,SwitchbackPeak,HairpinPeak));
    AddInfo(FString::Printf(TEXT("Curvature (1/cm): gentle %.6f, switchback %.6f, hairpin %.6f"),
        AApexRoad::CurvatureAt(6100.),AApexRoad::CurvatureAt(135000.),AApexRoad::CurvatureAt(169000.)));
    TestTrue(TEXT("Gentle-curve drift keeps a mild tail angle (scaled by curvature)"),GentlePeak<33.);
    TestTrue(TEXT("Switchback drift exceeds the gentle sweep"),SwitchbackPeak>GentlePeak);
    TestTrue(TEXT("Hairpin swings the tail wider than a switchback"),HairpinPeak>SwitchbackPeak);
    TestTrue(TEXT("Sharp hairpin swings the tail wider than a gentle sweep"),HairpinPeak>GentlePeak*1.5);
    TestTrue(TEXT("Hairpin drift authority is boosted by curvature"),HairpinPeak>45.);

    for(int32 Side:{-1,1})
    {
        SeedStraight(55.);
        Car->SetLeft(Side<0);Car->SetRight(Side>0);Car->SetHandbrake(1);
        Advance(15);
        const double InitialSlip=Side*Car->DriftAngle;
        Advance(30);
        AddInfo(FString::Printf(TEXT("Slide builds from %.1f degrees at 0.17 s to %.1f at 0.50 s"),InitialSlip,Side*Car->DriftAngle));
        TestTrue(TEXT("Chassis starts turning before the tail reaches its held angle"),InitialSlip>=0. && InitialSlip<12. && Side*Car->DriftAngle>InitialSlip+10.);
        TestTrue(TEXT("Three held inputs set the tail sliding within half a second"),Side*Car->DriftAngle>16 && Car->SpeedKmh()>50.);
        for(int32 I=0;I<135;++I){Advance(1);Car->Animate(1.f/90.f);}
        const double NoseInFrame=-Side*Car->Arm->GetRelativeRotation().Yaw;
        const double ForwardSpeed=FVector::DotProduct(Car->Velocity,Car->GetActorForwardVector());
        AddInfo(FString::Printf(TEXT("Chase view: %.1f degrees of visible nose yaw, %.1f km/h along the car"),NoseInFrame,ForwardSpeed*.036));
        TestTrue(TEXT("Chase view reveals the nose turning while the car carries forward speed"),NoseInFrame>20. && NoseInFrame<43. && ForwardSpeed>Car->Speed*.74);
        AddInfo(FString::Printf(TEXT("Powered %s slide after 2 s: %.1f km/h from 55, %.1f deg sideslip"),Side<0?TEXT("left"):TEXT("right"),Car->SpeedKmh(),Car->DriftAngle));
        TestTrue(TEXT("Three held inputs sustain a controlled two-second slide"),Side*Car->DriftAngle>20. && Side*Car->DriftAngle<40. && Car->SpeedKmh()>48. && Car->SpeedKmh()<67.);
    }
    // Release both controls mid-sweep, as a player does when the exit comes into view.
    SeedStraight(75.,6100.);
    Car->SetRight(1);Car->SetHandbrake(1);Advance(52);
    Car->SetRight(0);Car->SetHandbrake(0);
    const double SweepReleaseYaw=Car->TravelYaw;
    const double SweepRoadYaw=AApexRoad::HeadingAt(Car->RoadStation());
    Advance(45);
    const double SweepOvershoot=FMath::FindDeltaAngleDegrees(SweepReleaseYaw,Car->TravelYaw)-
        (AApexRoad::HeadingAt(Car->RoadStation())-SweepRoadYaw);
    AddInfo(FString::Printf(TEXT("Gentle exit: %.2f degrees of extra travel turn over the first 0.5 s"),SweepOvershoot));
    TestTrue(TEXT("Neutral release settles the gentle sweep without countersteering"),SweepOvershoot>=-2. && SweepOvershoot<12.);

    // Drive the complete mirrored 30-degree sweeps. Release the slide on sight
    // of the exit, then straighten the wheels when lined up with the straight.
    for(int32 Side : {1,-1})
    {
        const double LengthCm=7000.*FMath::DegreesToRadians(30.)+1100.;
        const double Start=Side>0 ? 5000. : 15000.+LengthCm;
        SeedStraight(75.,Start);
        Car->Road->Stream(Start);
        const double SweepStartYaw=Car->TravelYaw;
        double WorstOffset=0.;
        bool Released=false,Centered=false;
        for(int32 Frame=0;Frame<400 && Car->RoadStation()<Start+LengthCm+1000.;++Frame)
        {
            const double SweepTurn=Side*FMath::FindDeltaAngleDegrees(SweepStartYaw,Car->TravelYaw);
            if(!Released && SweepTurn>=24.)
                AddInfo(FString::Printf(TEXT("Sweep release at %.1f m into turn, road heading change %.1f deg, offset %.2f m"),
                    (Car->RoadStation()-Start)*.01,Side*FMath::FindDeltaAngleDegrees(SweepStartYaw,AApexRoad::HeadingAt(Car->RoadStation())),
                    .01*FVector::Dist2D(Car->GetActorLocation(),AApexRoad::RoadPointAt(Car->RoadStation()))));
            Released|=SweepTurn>=24.;
            Centered|=SweepTurn>=30.;
            Car->SetLeft(Centered || (!Released && Side<0));
            Car->SetRight(Centered || (!Released && Side>0));
            Car->SetHandbrake(!Released);
            Advance(1);
            WorstOffset=FMath::Max(WorstOffset,FVector::Dist2D(Car->GetActorLocation(),AApexRoad::RoadPointAt(Car->RoadStation())));
        }
        AddInfo(FString::Printf(TEXT("Full gentle drift side %d: max lane offset %.2f m, exit slip %.1f deg"),Side,WorstOffset*.01,Car->DriftAngle));
        TestTrue(TEXT("A single drift entry and release complete the sweep on pavement"),
            Released && Centered && Car->RoadStation()>=Start+LengthCm+1000. && WorstOffset<440. && FMath::Abs(Car->DriftAngle)<3.);
    }

    // Two players enter the same right-hander on parallel lines. Sample where their
    // paths cross the same station, independently of their distance travelled.
    double ApexOffsets[2]={};
    for(int32 I=0;I<2;++I)
    {
        SeedStraight(160.,103000.);
        Car->SetActorLocation(AApexRoad::RoadPointAt(103000.,I==0?-150.:150.)+FVector(0,0,2));
        Car->SetRight(1);Car->SetHandbrake(1);
        double PeakAssistSlew=0.;
        for(int32 J=0;J<150 && Car->RoadStation()<106100.;++J)
        {
            const double PreviousRate=Car->BendAssistRate;
            Advance(1);
            PeakAssistSlew=FMath::Max(PeakAssistSlew,90.*FMath::Abs(Car->BendAssistRate-PreviousRate));
        }
        TestTrue(TEXT("Corner assistance ramps up and both approaches reach the apex"),PeakAssistSlew>0. && PeakAssistSlew<211. && Car->RoadStation()>=106100.);
        const FVector Center=AApexRoad::RoadPointAt(Car->RoadStation());
        const FVector Right=FRotator(0,AApexRoad::HeadingAt(Car->RoadStation()),0).RotateVector(FVector::RightVector);
        ApexOffsets[I]=FVector::DotProduct(Car->GetActorLocation()-Center,Right);
    }
    AddInfo(FString::Printf(TEXT("Parallel entries 3 m apart: %.2f m apart at apex"),(ApexOffsets[1]-ApexOffsets[0])*.01));
    TestTrue(TEXT("Inside and outside approaches hold distinct paved lines through the apex"),
        ApexOffsets[1]-ApexOffsets[0]>200. && FMath::Max(FMath::Abs(ApexOffsets[0]),FMath::Abs(ApexOffsets[1]))<490.);
    // Drive the first mountain right-hander from its approach to the end of its exit transition.
    for(double EntryKmh:{80.,90.})
    {
        SeedStraight(EntryKmh,103000.);
        Car->Road->Stream(Car->RoadStation());
        Car->SetRight(1);Car->SetHandbrake(1);
        double MaxCornerOffset=0.;
        int32 CornerTicks=0;
        for(;CornerTicks<315 && Car->RoadStation()<109027.;++CornerTicks)
        {
            Advance(1);
            MaxCornerOffset=FMath::Max(MaxCornerOffset,FVector::Dist2D(Car->GetActorLocation(),AApexRoad::RoadPointAt(Car->RoadStation())));
        }
        AddInfo(FString::Printf(TEXT("Mountain 90-degree bend at %.0f: %.1f m station, %.1f km/h exit, %.2f m max center offset"),EntryKmh,Car->RoadStation()*.01,Car->SpeedKmh(),MaxCornerOffset*.01));
        TestTrue(TEXT("Powered slide follows an entire mountain right-hander"),Car->RoadStation()>=109027. && MaxCornerOffset<490. && Car->SpeedKmh()>65. && Car->DriftAngle>15.);
    }
    for (const auto& Bend : {FVector(103000.,109027.,1.), FVector(116027.,122053.,-1.),
                             FVector(132053.,138917.,1.), FVector(182593.,190405.,-1.)})
    {
        for(double Entry : {140.,185.})
        {
            SeedStraight(Entry,Bend.X);Car->Road->Stream(Bend.X);
            Car->SetRight(Bend.Z>0);Car->SetLeft(Bend.Z<0);Car->SetHandbrake(1);
            double WorstOffset=0.;
            for(int32 I=0;I<300 && Car->RoadStation()<Bend.Y;++I)
            {
                Advance(1);
                WorstOffset=FMath::Max(WorstOffset,FVector::Dist2D(Car->GetActorLocation(),AApexRoad::RoadPointAt(Car->RoadStation())));
            }
            AddInfo(FString::Printf(TEXT("Fast switchback %.0f m at %.0f km/h: exit %.1f km/h, max offset %.2f m"),Bend.X*.01,Entry,Car->SpeedKmh(),WorstOffset*.01));
            TestTrue(TEXT("Held throttle and inside steering complete high-speed switchback on pavement"),Car->RoadStation()>=Bend.Y
                && WorstOffset<490. && Car->Slide==AApexCar::ESlide::Sliding && Car->SpeedKmh()>Entry*.76 && Bend.Z*Car->DriftAngle>12.);
        }
    }
    SeedStraight(90.,103000.);Car->Road->Stream(103000.);
    const double ApproachYaw=Car->TravelYaw;
    Car->SetLeft(1);Car->SetHandbrake(1);
    double WrongWayYaw=0.,WrongWayOffset=0.;
    for(int32 I=0;I<100;++I)
    {
        Advance(1);
        WrongWayYaw=FMath::Min(WrongWayYaw,FMath::FindDeltaAngleDegrees(ApproachYaw,Car->TravelYaw));
        WrongWayOffset=FMath::Max(WrongWayOffset,FVector::Dist2D(Car->GetActorLocation(),AApexRoad::RoadPointAt(Car->RoadStation())));
    }
    AddInfo(FString::Printf(TEXT("Steering away from the bend: peak wrong-way yaw %.1f deg, lateral miss %.2f m, remaining speed %.1f km/h"),WrongWayYaw,WrongWayOffset*.01,Car->SpeedKmh()));
    TestTrue(TEXT("Wrong-way steering can still miss the right-hander"),WrongWayYaw<-8. && WrongWayOffset>400. && Car->SpeedKmh()<75.);
    SeedStraight(0.);Car->SetThrottle(0);
    Car->SetBoost(1);
    int32 BoostTicks=0;
    while(Car->SpeedKmh()<100. && BoostTicks<800){Advance(1);++BoostTicks;}
    AddInfo(FString::Printf(TEXT("Shift-assisted 0-100 km/h: %.2f s"),BoostTicks/90.));
    TestTrue(TEXT("High-speed throttle improves launch over the previous 3.06 s tune"),BoostTicks<255 && BoostTicks>190);
    Advance(630);
    TestTrue(TEXT("Shift alone still drives after the old six-second limit"),Car->IsHighSpeedActive() && Car->SpeedKmh()>150.);
    Car->SetBoost(0);
    const double LiftSpeed=Car->Speed;
    Advance(9);
    TestTrue(TEXT("Releasing Shift with no W coasts immediately"),!Car->IsHighSpeedActive() && Car->Speed<LiftSpeed);
    SeedStraight(80.);
    Advance(30);
    const double RegularSpeed=Car->SpeedKmh();
    SeedStraight(80.);
    Car->SetBoost(1);Advance(30);
    TestTrue(TEXT("Adding Shift to W selects the faster throttle"),Car->SpeedKmh()>RegularSpeed+3.);
    Car->SetBoost(0);
    const double BeforeRelease=Car->SpeedKmh();
    Advance(30);
    TestTrue(TEXT("Releasing Shift with W held returns to normal acceleration"),!Car->IsHighSpeedActive() && Car->SpeedKmh()>BeforeRelease
        && Car->SpeedKmh()-BeforeRelease<=RegularSpeed-80.);
    Car->ResetAtStation(130000.);
    Car->Road->Stream(Car->RoadStation());
    TArray<TPair<FVector,FVector>> Rails;
    Car->Road->GetRailSegments(Car->RoadStation(),Rails);
    if(TestTrue(TEXT("Mountain road supplies collision segments from visible rails"),!Rails.IsEmpty()))
    {
        const auto& Rail=Rails[Rails.Num()/2];
        const FVector Mid=(Rail.Key+Rail.Value)*.5;
        const double S=AApexRoad::StationAt(Mid,Car->RoadStation());
        const FVector Tangent=(Rail.Value-Rail.Key).GetSafeNormal2D();
        FVector Normal(-Tangent.Y,Tangent.X,0.);
        if(FVector::DotProduct(AApexRoad::RoadPointAt(S)-Mid,Normal)<0) Normal=-Normal;
        Car->ResetAtStation(S);
        Car->SetThrottle(0);Car->SetBoost(0);
        FVector Start=Mid+Normal*525.;
        Start.Z=AApexRoad::RoadPointAt(S).Z+2.;
        Car->TravelYaw=(-Normal).Rotation().Yaw;
        Car->SetActorLocationAndRotation(Start,FRotator(0,Car->TravelYaw,0));
        Car->Velocity=-Normal*4600.;Car->Speed=4600.;
        Advance(9);
        AddInfo(FString::Printf(TEXT("Rail impact: %.1f -> %.1f km/h; outgoing normal %.2f m/s"),
            4600.*.036,Car->Speed*.036,FVector::DotProduct(Car->Velocity,Normal)*.01));
        TestTrue(TEXT("Head-on guardrail impact separates body, reverses inward speed and dissipates energy"),
            FVector::DotProduct(Car->GetActorLocation()-Mid,Normal)>170. &&
            FVector::DotProduct(Car->Velocity,Normal)>0. && Car->Speed<2000.);
        Car->ResetAtStation(S);
        const FVector Approach=Tangent*2300.-Normal*1500.;
        Car->TravelYaw=Approach.Rotation().Yaw;
        Start=Mid+Normal*325.-Tangent*225.;
        Start.Z=AApexRoad::RoadPointAt(S).Z+2.;
        Car->SetActorLocationAndRotation(Start,FRotator(0,Car->TravelYaw,0));
        Car->Velocity=Approach;Car->Speed=Approach.Size2D();
        Advance(14);
        TestTrue(TEXT("Oblique impact carries the car along the guardrail"),
            FVector::DotProduct(Car->GetActorLocation()-Start,Tangent)>200. &&
            FVector::DotProduct(Car->Velocity,Tangent)>1000. &&
            FVector::DotProduct(Car->GetActorLocation()-Mid,Normal)>95. &&
            Car->Speed<Approach.Size2D()*.90);
    }
    Car->ResetAtStation(0.);Car->Road->Stream(0.);
    Car->TravelYaw=90.;Car->Velocity=FVector(0,1800,0);Car->Speed=1800.;
    Car->SetActorRotation(FRotator(0,90,0));
    Advance(55);
    TestTrue(TEXT("Unguarded shoulder permits leaving the road"),
        FVector::Dist2D(Car->GetActorLocation(),AApexRoad::RoadPointAt(Car->RoadStation()))>950.);
    // Use the submitted terrain triangles as an independent ground truth.
    const double HillStation=163500.;
    Car->ResetAtStation(HillStation);
    Car->Road->Stream(HillStation);
    FVector Hill=FVector::ZeroVector, Uphill=FVector::ForwardVector;
    double Steepest=0.;
    for(double Lat=3300.;Lat<=12000.;Lat+=1050.)
    {
        const FVector Site=AApexRoad::RoadPointAt(HillStation,Lat)*FVector(1,1,0);
        const FVector DX(120.,0,0), DY(0,120.,0);
        const FVector Gradient((TerrainAboveLane(Car->Road,Site+DX)-TerrainAboveLane(Car->Road,Site-DX))/240.,
            (TerrainAboveLane(Car->Road,Site+DY)-TerrainAboveLane(Car->Road,Site-DY))/240.,0.);
        if(Gradient.Size()>Steepest) { Steepest=Gradient.Size();Hill=Site;Uphill=Gradient.GetSafeNormal(); }
    }
    TestTrue(TEXT("Mountain test site has a measurable slope"),Steepest>.10);
    Hill.Z=TerrainAboveLane(Car->Road,Hill)+2.;
    for(int32 Direction : {0,45,90,180})
    {
        Car->ResetAtStation(HillStation);
        const double Yaw=Uphill.Rotation().Yaw+Direction;
        Car->SetActorLocationAndRotation(Hill,FRotator(0,Yaw,0));
        for(int32 J=0;J<40;++J) Car->MoveOnGround(1./90.,Yaw,Yaw);
        const auto Pose=Car->GetActorRotation();
        AddInfo(FString::Printf(TEXT("Mountain tire contact at %d degrees to ascent: pitch %.1f roll %.1f"),Direction,Pose.Pitch,Pose.Roll));
        TestTrue(TEXT("Grounded chassis reacts to uphill, traverse and downhill orientation"),
            Direction==0?Pose.Pitch>5. : Direction==180?Pose.Pitch<-5. : Pose.Roll>5. && (Direction!=45 || Pose.Pitch>5.));
        TestTrue(TEXT("Ground pivot follows visible hillside"),FMath::Abs(Car->GetActorLocation().Z-Hill.Z)<25.);
    }
    // Approach the pavement from the unguarded shoulder at an angle.
    constexpr double ReturnStation=75000.;
    Car->ResetAtStation(ReturnStation);Car->Road->Stream(ReturnStation);
    FVector StartOnDirt=AApexRoad::RoadPointAt(ReturnStation,1300.);
    StartOnDirt.Z=Car->Road->WheelGroundZ(StartOnDirt,ReturnStation)+2.;
    Car->TravelYaw=AApexRoad::HeadingAt(ReturnStation)-50.;
    const FRotator ApproachPose(0.,Car->TravelYaw,0.);
    Car->SetActorLocationAndRotation(StartOnDirt,ApproachPose);
    Car->SetThrottle(0);Car->Speed=1800.;Car->Velocity=ApproachPose.Vector()*Car->Speed;
    Advance(78);
    const FVector Returned=Car->GetActorLocation();
    const FVector RoadCenter=AApexRoad::RoadPointAt(Car->RoadStation());
    TestTrue(TEXT("Car drives back from dirt and settles onto the asphalt"),
        FVector::Dist2D(Returned,RoadCenter)<440. && FMath::Abs(Returned.Z-RoadCenter.Z-2.)<3. &&
        FMath::Abs(Car->GetActorRotation().Roll)<4.);
    const double HeldSpeed=Car->Speed;
    PC->HandlePauseOrBack();
    TestTrue(TEXT("Esc pauses with pointer"),PC->GetPlayState()==EApexPlayState::Paused && PC->IsPaused() && PC->bShowMouseCursor);
    PC->ResumeDriving();
    TestTrue(TEXT("Continue retains speed"),PC->GetPlayState()==EApexPlayState::Driving && HeldSpeed==Car->Speed);
    PC->PauseDriving();PC->ReturnToGarage();
    PC->SelectCar(OriginalCar);
    TestTrue(TEXT("Return to garage can start another drive"),PC->GetPlayState()==EApexPlayState::Garage && Car->Speed==0 && !PC->IsPaused());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexNewCarsDriveTest,"ApexInfinite.NewCars.Drive",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FApexNewCarsDriveTest::RunTest(const FString&)
{
    UWorld* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.World() && Context.World()->IsGameWorld()) { World=Context.World(); break; }
    if(!TestNotNull(TEXT("Running game world"),World)) return false;
    AApexCar* Car=World->SpawnActor<AApexCar>();
    if(!TestNotNull(TEXT("Independent new-car test vehicle"),Car)) return false;
    ON_SCOPE_EXIT { Car->Destroy(); };
    if(!TestNotNull(TEXT("Road surface"),Car->Road.Get())) return false;
    Car->SetDrivingEnabled(false);
    auto Advance=[&](int32 N){while(N-->0) Car->Step(1./90.);};
    const FApexTuneProfile Factory;
    for(int32 Model=0;Model<ApexTune::CarCount;++Model)
    {
        Car->SelectCar(Model);
        Car->SetHandlingTuning(Factory);
        TestFalse(Car->ModelName()+TEXT(" loaded"),Car->IsFallback());
        TestTrue(TEXT("Supplied car uses the close-view Blender shell"),
            Car->Body->GetStaticMesh() && Car->Body->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Game/Cars/Blender/SM_")));
        TestTrue(TEXT("Supplied car rig has four wheels at their supplied centers"),
            Car->HasWheel(0) && Car->HasWheel(1) && Car->HasWheel(2) && Car->HasWheel(3) &&
            Car->FrontAxleX()>50. && Car->RearAxleX()<-50. &&
            Car->FrontHalfTrack()>60. && Car->RearHalfTrack()>60. && Car->WheelRadius()>20.f);
        TestTrue(TEXT("Supplied car body paint is editable"),Car->PaintMaterials.Num()>0);
        // Independent widths in cm, from the canonical glTF metadata.
        constexpr double Widths[]={219.22,209.85,205.65,202.57,227.85,209.96,210.31,235.88};
        static_assert(UE_ARRAY_COUNT(Widths)==ApexTune::CarCount);
        const double Lane=Car->TrackHalfWidthCm()*2.;
        AddInfo(FString::Printf(TEXT("%s road %.2f cm, side clearance %.2f cm"),*Car->ModelName(),Lane,(Lane-Widths[Model])*.5));
        TestTrue(TEXT("Each side clears one third of the imported car width"),
            FMath::Abs((Lane-Widths[Model])*.5-Widths[Model]/3.)<1.);

        Car->ResetAtStation(75000.);
        Car->SetThrottle(1);Car->SetBrake(0);Car->SetBoost(0);Car->SetLeft(0);Car->SetRight(0);Car->SetHandbrake(0);
        int32 LaunchTicks=0;
        while(Car->SpeedKmh()<100. && LaunchTicks<900){Advance(1);++LaunchTicks;}
        AddInfo(FString::Printf(TEXT("%s unboosted 0-100 km/h: %.2f s"),*Car->ModelName(),LaunchTicks/90.));
        TestTrue(TEXT("Supplied car launches to 100 km/h in a plausible time"),LaunchTicks>=240 && LaunchTicks<560);

        Car->SetThrottle(0);Car->SetBrake(1);
        Car->ResetAtStation(75000.);
        Car->Speed=100./.036;Car->Velocity=Car->GetActorForwardVector().GetSafeNormal2D()*Car->Speed;
        const double StartStation=Car->RoadStation();
        int32 BrakeTicks=0;
        while(Car->Speed>.001 && BrakeTicks<600){Advance(1);++BrakeTicks;}
        const double BrakeDistance=(Car->RoadStation()-StartStation)*.01;
        AddInfo(FString::Printf(TEXT("%s 100-0 km/h braking: %.2f m"),*Car->ModelName(),BrakeDistance));
        TestTrue(TEXT("Supplied car brakes from 100 km/h in a plausible distance"),BrakeDistance>18. && BrakeDistance<45.);
        Car->SetBrake(0);

        Car->ResetAtStation(0.);Car->Road->Stream(0.);
        Car->SetThrottle(0);Car->SetBrake(0);Car->SetBoost(0);Car->SetLeft(0);Car->SetRight(0);Car->SetHandbrake(0);
        Car->SetAssisted(true);
        double WorstTracking=0.;
        for(int32 I=0;I<40000 && Car->RoadStation()<915000.;++I)
        {
            Advance(1);
            WorstTracking=FMath::Max(WorstTracking,FVector::Dist2D(Car->GetActorLocation(),AApexRoad::RoadPointAt(Car->RoadStation())));
            if(I%90==0) Car->Road->Stream(Car->RoadStation());
        }
        AddInfo(FString::Printf(TEXT("%s autopilot reached %.0f m, max lateral error %.1f cm"),
            *Car->ModelName(),Car->RoadStation()*.01,WorstTracking));
        TestTrue(TEXT("Supplied car smart-drive autopilot follows the full route including hairpins"),
            Car->RoadStation()>=915000 && WorstTracking<560.);
        Car->SetAssisted(false);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexAudioTest,"ApexInfinite.Sound",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FApexAudioTest::RunTest(const FString&)
{
    auto* Motor=NewObject<UApexMotorSound>();
    int32 Rate=48000;Motor->Init(Rate);
    auto Measure=[&](){
        float Samples[4096];
        Motor->OnGenerateAudio(Samples,UE_ARRAY_COUNT(Samples));
        double Total=0;
        for(float V:Samples){if(!FMath::IsFinite(V) || FMath::Abs(V)>.95f) return -1.;Total+=V*V;}
        return Total/UE_ARRAY_COUNT(Samples);
    };
    Measure();
    const double Idle=Measure();
    Motor->Target.Rpm=7500;Motor->Target.Load=1;Motor->Target.Slip=.8f;Motor->Target.Boost=1;
    Measure();const double Loaded=Measure();
    TestTrue(TEXT("Idle is audible"),Idle>.0001);
    TestTrue(TEXT("Loaded engine with boost and tire slip is louder and bounded"),Loaded>Idle*1.6);
    TestTrue(TEXT("Firing frequency follows RPM"),Motor->Frequency>690);
    Motor->Target.DriftRub=1.f;
    TestTrue(TEXT("Tread noise builds smoothly during first audio block"),Measure()>0 && Motor->RubLevel>.5f && Motor->RubLevel<.85f);
    for(int32 I=0;I<6;++I) Measure();
    // A fixed whine correlates very strongly at its period. Check the isolated
    // tyre bus across 600-2000 Hz for repeated tones as well as audible energy.
    const FApexMix OriginalMix=Motor->Target.Mix;
    Motor->Target.Mix.Motor=Motor->Target.Mix.Wind=Motor->Target.Mix.Road=0.f;
    for(int32 I=0;I<4;++I) Measure();
    float Rubber[4096];
    Motor->OnGenerateAudio(Rubber,UE_ARRAY_COUNT(Rubber));
    double Energy=0., PeakCorrelation=0.;
    for(float V:Rubber) Energy+=V*V;
    for(int32 Lag=24;Lag<=80;++Lag)
    {
        double Cross=0.;
        for(int32 I=Lag;I<4096;++I) Cross+=Rubber[I]*Rubber[I-Lag];
        PeakCorrelation=FMath::Max(PeakCorrelation,FMath::Abs(Cross)/FMath::Max(1.e-8,Energy));
    }
    AddInfo(FString::Printf(TEXT("Rubber RMS %.4f, maximum periodic correlation %.3f"),FMath::Sqrt(Energy/4096.),PeakCorrelation));
    TestTrue(TEXT("Skid sound stays audible without a fixed whistle"),Energy>.4 && PeakCorrelation<.50);
    Motor->Target.Mix=OriginalMix;
    Motor->Target.DriftRub=0.f;
    TestTrue(TEXT("Regrip leaves a brief audible tire release"),Measure()>0 && Motor->RubLevel>.35f && Motor->RubLevel<.65f);
    for(int32 I=0;I<10;++I) Measure();
    TestTrue(TEXT("Tire layer fades away on straightening"),Motor->RubLevel<.001f);
    Motor->Target.Mix.Motor=Motor->Target.Mix.Wind=Motor->Target.Mix.Tires=Motor->Target.Mix.Road=0.f;
    Motor->Target.Gravel=.8f;Motor->Target.Wind=.7f;Motor->Target.DriftRub=.7f;
    for(int32 I=0;I<9;++I) Measure();
    TestTrue(TEXT("All four mix buses at zero yield silence"),Measure()<1.e-9);
    for(auto Gain : {&FApexMix::Motor,&FApexMix::Tires,&FApexMix::Wind,&FApexMix::Road})
    {
        Motor->Target.Mix.*Gain=1.f;
        for(int32 I=0;I<8;++I) Measure();
        TestTrue(TEXT("Each isolated audio bus has its own audible signal"),Measure()>.00001);
        Motor->Target.Mix.*Gain=0.f;
    }
    return true;
}

// Optional captures exercise the standalone viewport and the same menu controller
// used by mouse actions, including UI compositing over the moving world.
class FApexCaptureSequence : public IAutomationLatentCommand
{
public:
    FApexCaptureSequence(const FString& InDir,FAutomationTestBase* InTest):Dir(InDir),Test(InTest) {}
    bool Update() override
    {
        const double Now=FPlatformTime::Seconds();
        if(Stage==13 && LastFrameTime>0) FrameTimes.Add((Now-LastFrameTime)*1000.);
        LastFrameTime=Now;
        if(Now<WaitUntil || FScreenshotRequest::IsScreenshotRequested()) return false;
#if WITH_EDITOR
        if(FAssetCompilingManager::Get().GetNumRemainingAssets()>0) return false;
#endif
        AApexPlayerController* PC=nullptr;
        for(const auto& Context:GEngine->GetWorldContexts())
            if(Context.World() && Context.World()->IsGameWorld())
                PC=Cast<AApexPlayerController>(Context.World()->GetFirstPlayerController());
        if(!PC || !PC->GetActiveCar()) return false;
        const TCHAR* File=nullptr;
        switch(Stage++)
        {
            case 0:
            {
                PC->EnterGarage(false);
                PC->SelectPaint(3);
                int32 Preset;
                if(FParse::Value(FCommandLine::Get(),TEXT("ApexCaptureQuality="),Preset))
                    PC->SetQualityLevel(Preset);
                int32 Mode;
                if(FParse::Value(FCommandLine::Get(),TEXT("ApexCaptureRT="),Mode))
                {
                    PC->SetRayTracingMode(Mode);
                    Test->TestEqual(TEXT("Requested lighting mode available"),PC->GetRayTracingMode(),Mode);
                }
                break;
            }
            case 1: File=TEXT("garage.png"); break;
            case 2:
                if (!bOpenedTuning)
                {
                    ClickLabel(TEXT("开始驾驶"));
                    Test->TestTrue(TEXT("Click start opens pre-drive tuning"),PC->GetActiveModal()==EApexMenuModal::PreDrive);
                    bOpenedTuning=true;
                    --Stage;
                    WaitUntil=Now+.35;
                    return false;
                }
                if (!bCapturedTuning)
                {
                    File=TEXT("pre-drive.png");
                    bCapturedTuning=true;
                    --Stage;
                    break;
                }
                if(FParse::Param(FCommandLine::Get(),TEXT("ApexRecordDrive"))) UAudioMixerBlueprintLibrary::StartRecordingOutput(PC,10);
                ClickLabel(TEXT("进入驾驶")); Test->TestTrue(TEXT("Confirm setup enters drive"),PC->GetPlayState()==EApexPlayState::Driving);
                PC->SetSmartDrive(true);break;
            case 3:
                if(FParse::Param(FCommandLine::Get(),TEXT("ApexProfileLights"))) PC->ConsoleCommand(TEXT("profilegpu"));
                File=TEXT("drive.png");break;
            case 4:
                if(FParse::Param(FCommandLine::Get(),TEXT("ApexRecordDrive")))
                    UAudioMixerBlueprintLibrary::StopRecordingOutputToAnyPath(PC,EAudioRecordingExportType::WavFile,TEXT("acceleration"),Dir);
                PC->HandlePauseOrBack();break;
            case 5: File=TEXT("pause.png");break;
            case 6: ClickLabel(TEXT("继续驾驶"));Test->TestTrue(TEXT("Click continue resumes drive"),PC->GetPlayState()==EApexPlayState::Driving);PC->SetCameraView(1);break;
            case 7: File=TEXT("cockpit.png");break;
            case 8: PC->SetCameraView(0);PC->GetActiveCar()->ResetAtStation(550000);break;
            case 9: File=TEXT("open-road.png");break;
            case 10: PC->GetActiveCar()->ResetAtStation(240000);PC->SetCameraView(3);break;
            case 11: File=TEXT("lake.png");break;
            case 12: PC->GetActiveCar()->ResetAtStation(139000);PC->SetCameraView(0);break;
            case 13:
                File=TEXT("mountain-pass.png");
                if(FrameTimes.Num()>10)
                {
                    FrameTimes.Sort();
                    Test->AddInfo(FString::Printf(TEXT("Mountain approach: %d frames, median %.1f ms, p95 %.1f ms"),
                        FrameTimes.Num(),FrameTimes[FrameTimes.Num()/2],FrameTimes[FMath::FloorToInt(FrameTimes.Num()*.95)]));
                }
                break;
            case 14: PC->SetCameraView(0); PC->GetActiveCar()->ResetAtStation(410000);break;
            case 15: File=TEXT("winter-switchback.png");break;
            case 16:
                PC->SetSmartDrive(false);PC->GetActiveCar()->ResetAtStation(99700.);
                Key(PC,EKeys::W,IE_Pressed);break;
            case 17:
                if(FParse::Param(FCommandLine::Get(),TEXT("ApexRecordSlide"))) UAudioMixerBlueprintLibrary::StartRecordingOutput(PC,5);
                Key(PC,EKeys::D,IE_Pressed);Key(PC,EKeys::SpaceBar,IE_Pressed);break;
            case 18:
                Test->TestTrue(TEXT("Keyboard drift produces tire feedback"),PC->GetActiveCar()->DriftFeedback()>.12);
                File=TEXT("drift.png");break;
            case 19:
                Key(PC,EKeys::SpaceBar,IE_Released);Key(PC,EKeys::D,IE_Released);break;
            case 20:
                Test->TestTrue(TEXT("Keyboard drift banks points on exit"),PC->GetActiveCar()->DriftAward()>0);
                File=TEXT("drift-exit.png");break;
            case 21:
                if(FParse::Param(FCommandLine::Get(),TEXT("ApexRecordSlide")))
                    UAudioMixerBlueprintLibrary::StopRecordingOutputToAnyPath(PC,EAudioRecordingExportType::WavFile,TEXT("drift-audio"),Dir);
                Key(PC,EKeys::W,IE_Released);PC->HandlePauseOrBack();break;
            default: ClickLabel(TEXT("返回车库"));Test->TestTrue(TEXT("Click return opens garage"),PC->GetPlayState()==EApexPlayState::Garage);return true;
        }
        if(File) FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir,File),true,false);
        WaitUntil=FPlatformTime::Seconds()+(Stage==13?10.:(File?.25:3.));
        if(Stage==18) WaitUntil=Now+1.35;
        if(Stage==20) WaitUntil=Now+.8;
        return false;
    }
private:
    static void Key(AApexPlayerController* PC,FKey Button,EInputEvent Event)
    {
        PC->InputKey(FInputKeyEventArgs(GEngine->GameViewport->Viewport,FInputDeviceId::CreateFromInternalId(0),
            Button,Event,Event==IE_Pressed?1.f:0.f,false,FPlatformTime::Cycles64()));
    }
    static TSharedPtr<SWidget> FindLabel(TSharedRef<SWidget> Node,const FString& Label)
    {
        if(!Node->GetVisibility().IsVisible()) return nullptr;
        if(Node->GetType()==TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(Node)->GetText().ToString().StartsWith(Label)) return Node;
        auto* Children=Node->GetChildren();
        for(int32 I=0;I<Children->Num();++I)
            if(auto Found=FindLabel(Children->GetChildAt(I),Label)) return Found;
        return nullptr;
    }
    void ClickLabel(const FString& Label)
    {
        auto Window=GEngine->GameViewport->GetWindow();
        if(!Window) return;
        auto Node=FindLabel(Window.ToSharedRef(),Label);
        if(!Node){Test->AddError(TEXT("Missing visible button ")+Label);return;}
        const auto& Geometry=Node->GetCachedGeometry();
        const FVector2D Point=Geometry.LocalToAbsolute(Geometry.GetLocalSize()*.5f);
        auto& Slate=FSlateApplication::Get();
        auto Path=Slate.LocateWindowUnderMouse(Point,{Window.ToSharedRef()},true);
        if(!Path.IsValid()) Slate.GeneratePathToWidgetUnchecked(Node.ToSharedRef(),Path,EVisibility::All);
        Slate.RoutePointerMoveEvent(Path,FPointerEvent(0,Point,Point-FVector2D(2,2),{},EKeys::Invalid,0,FModifierKeysState()),false);
        for(bool Down:{true,false})
        {
            TSet<FKey> Keys;
            if(Down) Keys.Add(EKeys::LeftMouseButton);
            FPointerEvent Event(0,Point,Point,Keys,EKeys::LeftMouseButton,0,FModifierKeysState());
            if(Down) Slate.RoutePointerDownEvent(Path,Event);
            else Slate.RoutePointerUpEvent(Path,Event);
        }
    }
    FString Dir;
    FAutomationTestBase* Test;
    TArray<double> FrameTimes;
    double LastFrameTime=0;
    bool bOpenedTuning=false, bCapturedTuning=false;
    int32 Stage=0;
    double WaitUntil=0;
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexRenderTest,"ApexInfinite.Capture",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FApexRenderTest::RunTest(const FString&)
{
    FString Dir;
    if(FParse::Value(FCommandLine::Get(),TEXT("ApexCaptureDir="),Dir))
    {
        IFileManager::Get().MakeDirectory(*Dir,true);
        ADD_LATENT_AUTOMATION_COMMAND(FApexCaptureSequence(Dir,this));
    }
    return true;
}
#endif

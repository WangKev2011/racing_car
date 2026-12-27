#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ApexCar.h"
#include "ApexMudTracks.h"
#include "ApexPlayerController.h"
#include "ApexRegions.h"
#include "ApexTireTrail.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

namespace
{
class FMudTrailDriveCommand final : public IAutomationLatentCommand
{
public:
    FMudTrailDriveCommand(FAutomationTestBase* InTest, AApexPlayerController* InPC, const FString& InDir)
        : Test(InTest), PC(InPC), Dir(InDir) {}

    bool Update() override
    {
        AApexCar* Car=PC.IsValid() ? PC->GetActiveCar() : nullptr;
        auto* Trail=Car ? Car->FindComponentByClass<UApexTireTrail>() : nullptr;
        if(!Trail)
        {
            Test->AddError(TEXT("Lost the driving pawn or tire component"));
            return true;
        }
        const double Now=FPlatformTime::Seconds();
        if(!Deadline)
        {
            Deadline=Now+120.;
            Car->ResetAtStation(640000.);
            PC->SetSmartDrive(true);
            return false;
        }
        if(Now>Deadline)
        {
            Test->AddError(TEXT("Timed out driving or capturing the rainforest tire trail"));
            return true;
        }
        if(bClearing)
        {
            if(Car->RoadStation()<725900.) return false;
            if(AfterPool==0) AfterPool=Trail->SplashEmitted();
            if(Car->RoadStation()<727500.) return false;
            Test->TestEqual(TEXT("Droplets dissipate after the puddle"),Trail->SplashCount(),0);
            Test->TestEqual(TEXT("Dry tyres no longer displace water"),Trail->SplashEmitted(),AfterPool);
            return Finish(*Car,*Trail);
        }
        if(!bInMud)
        {
            if(Car->RoadStation()<640600.) return false;
            Test->TestEqual(TEXT("No tire impressions on desert asphalt"),Trail->MudSegmentCount(),0);
            Test->TestEqual(TEXT("No water spray on desert asphalt"),Trail->SplashEmitted(),0);
            Car->ResetAtStation(StartCm);
            bInMud=true;
            return false;
        }
        if(!ReadyAt)
        {
            // Roll past a complete 64 m ring to exercise reuse of the first block.
            if(Car->RoadStation()<StartCm+7400.) return false;
            if(bSplashShot && Car->RoadStation()<724730.) return false;
            if(bSplashShot && Trail->SplashCount()<15 && Car->RoadStation()<725100.) return false;
            auto* Mud=Car->FindComponentByClass<UApexMudTracks>();
            if(!Test->TestNotNull(TEXT("Rainforest wheel mesh"),Mud)) return true;
            Test->TestTrue(TEXT("Bounded two-track history after recycling"),
                Mud->IsVisible() && Mud->GetNumSections()==4 &&
                Trail->MudLengthCm()>=4800. && Trail->MudLengthCm()<=6400.);
            VerifyGeometry(*Mud,Trail->MudSegmentCount(),ApexPath::ElevationAt(Car->RoadStation()));
            Test->AddInfo(FString::Printf(TEXT("Rear wheels: %d pairs, %.1f m retained at %.1f m"),
                Trail->MudSegmentCount(),Trail->MudLengthCm()*.01,Car->RoadStation()*.01));
            if(bSplashShot)
            {
                Test->TestTrue(TEXT("Wheel contacts produced bounded airborne spray"),Trail->SplashCount()>0 &&
                    Trail->SplashCount()<=384 && Trail->SplashEmitted()>15 && Trail->IsVisible());
                // A sheet spanning the whole wheel or a cropped radial UV
                // would leave a hard edge even at a grazing camera angle.
                if (const auto* Spray=Trail->GetProcMeshSection(1))
                {
                    const auto& Points=Spray->ProcVertexBuffer;
                    bool bSoft=true;
                    int32 Live=0;
                    for(int32 J=0; J+3<Points.Num() && J<384*4; J+=4)
                    {
                        if(Points[J].Position.Equals(Points[J+2].Position,.001)) continue;
                        ++Live;
                        bSoft &= FVector::Dist(Points[J].Position,Points[J+2].Position)<100.;
                        for(int32 K=0; K<4; ++K)
                            bSoft &= (Points[J+K].UV0-FVector2D(.5,.5)).SizeSquared()>=.25;
                    }
                    Test->TestEqual(TEXT("Every live water drop has one quad"),Live,Trail->SplashCount());
                    Test->TestTrue(TEXT("Water fades before each edge, without giant arcs"),bSoft);
                }
                else Test->AddError(TEXT("Missing wheel spray mesh"));
                Test->AddInfo(FString::Printf(TEXT("Puddle: %d active / %d emitted at %.2f m"),
                    Trail->SplashCount(),Trail->SplashEmitted(),Car->RoadStation()*.01));
            }

            // Freeze the real drive frame and frame both the rear wheels and
            // the imprints. The usual chase camera only sees the newest 2 m.
            Car->SetActorTickEnabled(false);
            const FVector Rear=Car->GetActorLocation()-Car->GetActorForwardVector()*450.;
            const FVector Eye=bSplashShot ? Car->GetActorLocation()-Car->GetActorForwardVector()*705.+
                Car->GetActorRightVector()*172.+FVector(0,0,147) :
                Rear-Car->GetActorForwardVector()*670.+Car->GetActorRightVector()*205.+FVector(0,0,460);
            const FVector Aim=bSplashShot ? Car->GetActorLocation()-Car->GetActorForwardVector()*165.+FVector(0,0,54) : Rear;
            auto* Camera=Car->GetWorld()->SpawnActor<ACameraActor>(Eye,(Aim-Eye).Rotation());
            if(!Test->TestNotNull(TEXT("Mud inspection camera"),Camera)) return true;
            Camera->GetCameraComponent()->bConstrainAspectRatio=false;
            Camera->GetCameraComponent()->SetFieldOfView(66.f);
            PC->SetViewTarget(Camera);
            ShotCamera=Camera;
            ReadyAt=Now+1.3;
            return false;
        }
        if(Now<ReadyAt || FScreenshotRequest::IsScreenshotRequested()) return false;
#if WITH_EDITOR
        if(FAssetCompilingManager::Get().GetNumRemainingAssets()>0)
        {
            ReadyAt=Now+.4;
            return false;
        }
#endif
        if(Pending.IsEmpty())
        {
            Pending=FPaths::Combine(Dir,FGuid::NewGuid().ToString()+TEXT(".png"));
            FScreenshotRequest::RequestScreenshot(Pending,false,false);
            return false;
        }
        const FString Output=FPaths::Combine(Dir,bChase ? TEXT("rainforest-splash-chase.png") :
            (bSplashShot ? TEXT("rainforest-splash.png") : TEXT("rainforest-mud-tracks.png")));
        IFileManager& Files=IFileManager::Get();
        if(Files.FileSize(*Pending)<=0 || !Files.Move(*Output,*Pending,true))
            Test->AddError(TEXT("Failed to write ")+Output);
        else Test->AddInfo(TEXT("Mud tracks screenshot: ")+Output);
        if(!bSplashShot)
        {
            PC->SetViewTarget(Car);
            if(ShotCamera.IsValid()) ShotCamera->Destroy();
            Car->SetActorTickEnabled(true);
            bSplashShot=true;
            ReadyAt=0.;
            Pending.Reset();
            return false;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("ApexSprayProbe")))
        {
            if(!bChase)
            {
                PC->SetViewTarget(Car);
                if(ShotCamera.IsValid()) ShotCamera->Destroy();
                bChase=true;
                Pending.Reset();
                ReadyAt=Now+.45;
                return false;
            }
            if(!bClearing)
            {
                Car->SetActorTickEnabled(true);
                bClearing=true;
                return false;
            }
        }
        return Finish(*Car,*Trail);
    }

    ~FMudTrailDriveCommand() override
    {
        if(ShotCamera.IsValid()) ShotCamera->Destroy();
    }

private:
    bool Finish(AApexCar& Car, UApexTireTrail& Trail)
    {
        Car.ResetAtStation(ApexPath::CycleLengthCm);
        Test->TestEqual(TEXT("Reset clears all imprints"),Trail.MudSegmentCount(),0);
        Test->TestEqual(TEXT("Reset clears all spray"),Trail.SplashCount(),0);
        return true;
    }

    void VerifyGeometry(UApexMudTracks& Mud,int32 Expected,double Datum)
    {
        int32 Pairs=0;
        bool bGrounded=true, bContinuous=true;
        const FTransform Pose=Mud.GetComponentTransform();
        for(int32 I=0;I<Mud.GetNumSections();++I)
        {
            const auto* Section=Mud.GetProcMeshSection(I);
            if(!Section) continue;
            const auto& V=Section->ProcVertexBuffer;
            for(int32 J=0;J+27<V.Num();J+=28)
            {
                const double WidthL=FVector::Dist2D(V[J].Position,V[J+6].Position);
                const double WidthR=FVector::Dist2D(V[J+14].Position,V[J+20].Position);
                if(WidthL<.01 && WidthR<.01) continue;
                ++Pairs;
                const double Track=FVector::Dist2D(V[J+3].Position,V[J+17].Position);
                bContinuous &= WidthL>23. && WidthL<37. && WidthR>23. && WidthR<37. && Track>110. && Track<215.;
                for(int32 K=0;K<28;++K)
                {
                    const double Height=Pose.TransformPosition(V[J+K].Position).Z-Datum;
                    bGrounded &= Height>.15 && Height<.85;
                    if(K%14<7) bContinuous &= FVector::Dist2D(V[J+K].Position,V[J+K+7].Position)<45.;
                }
            }
        }
        Test->TestEqual(TEXT("Both rear wheel strips persisted"),Pairs,Expected);
        Test->TestTrue(TEXT("No hovering or buried tread"),bGrounded);
        Test->TestTrue(TEXT("Distinct paired treads without long triangles"),bContinuous);
    }

    static constexpr double StartCm=716600.;
    FAutomationTestBase* Test;
    TWeakObjectPtr<AApexPlayerController> PC;
    TWeakObjectPtr<ACameraActor> ShotCamera;
    FString Dir, Pending;
    double Deadline=0., ReadyAt=0.;
    bool bInMud=false, bSplashShot=false, bChase=false, bClearing=false;
    int32 AfterPool=0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexMudTrailTest,"ApexInfinite.MudTrail",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)
bool FApexMudTrailTest::RunTest(const FString&)
{
    UWorld* World=GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* PC=World ? Cast<AApexPlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Car=PC ? PC->GetActiveCar() : nullptr;
    if(!TestNotNull(TEXT("Game viewport with an active driving pawn"),Car)) return false;
    FString Dir;
    FParse::Value(FCommandLine::Get(),TEXT("ApexCaptureDir="),Dir);
    if(Dir.IsEmpty()) Dir=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Screenshots/MudTrail"));
    Dir=FPaths::ConvertRelativePathToFull(Dir);
    IFileManager::Get().MakeDirectory(*Dir,true);
    const bool bGarage=PC->GetPlayState()==EApexPlayState::Garage;
    const bool bAssist=Car->IsAssisted(), bTick=Car->IsActorTickEnabled();
    const double Station=Car->RoadStation();
    if(bGarage) PC->StartDriving();
    ADD_LATENT_AUTOMATION_COMMAND(FMudTrailDriveCommand(this,PC,Dir));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([WeakPC=TWeakObjectPtr<AApexPlayerController>(PC),bGarage,bAssist,bTick,Station]()
    {
        if(auto* Controller=WeakPC.Get())
        {
            if(auto* Driver=Controller->GetActiveCar())
            {
                Driver->SetActorTickEnabled(bTick);
                Driver->ResetAtStation(Station);
                Controller->SetSmartDrive(bAssist);
                Controller->SetViewTarget(Driver);
                if(bGarage) Controller->EnterGarage(false);
            }
        }
        return true;
    }));
    return true;
}
#endif

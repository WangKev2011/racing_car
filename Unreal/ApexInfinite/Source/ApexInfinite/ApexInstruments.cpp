#include "ApexCar.h"
#include "CanvasItem.h"
#include "Engine/Font.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
// The cockpit hit target and the render target must use the same layout.
FVector2f ModeLabelUV(int32 Index)
{
    if (Index==1) return {.5f,.61f};
    if (Index==2 || Index==5) return {.5f,.762f};
    return {Index==3 ? .684f : .736f,.437f};
}

void Face(UProceduralMeshComponent* Panel,UCanvasRenderTarget2D* Target,
    FVector Center,double Width,double Height,float Brightness,double Tilt=0.)
{
    const FVector Right(0,Width*.5,0), Up=FVector(Tilt,0,1).GetSafeNormal()*Height*.5;
    TArray<FVector> Corners{Center-Right+Up,Center+Right+Up,Center+Right-Up,Center-Right-Up};
    TArray<FVector2D> UV{{0,0},{1,0},{1,1},{0,1}};
    Panel->CreateMeshSection(0,Corners,{0,1,2,0,2,3},{},UV,{},{},false);
    auto* Master=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Cars/Cockpit/M_Instrument.M_Instrument"));
    if(auto* Mat=Panel->CreateDynamicMaterialInstance(0,Master))
    {
        Mat->SetTextureParameterValue(TEXT("Screen"),Target);
        Mat->SetScalarParameterValue(TEXT("Light"),Brightness);
    }
}

// Rasterize at instrument resolution instead of magnifying the small HUD bitmap font.
void Readout(UCanvas* Canvas,UFont* Font,const FString& Text,FName Typeface,float Size,float WidthScale,
    float X,float Y,FLinearColor Color)
{
    FCanvasTextItem Item({X,Y},FText::FromString(Text),FSlateFontInfo(Font,Size,Typeface),Color);
    Item.bCentreX=Item.bCentreY=true;
    Item.Scale=FVector2D(WidthScale,1.);
    Canvas->DrawItem(Item);
}

void Label(UCanvas* Canvas,const FString& Value,float X,float Y,float Height,FLinearColor Color)
{
    if(!GEngine) return;
    UFont* Font=GEngine->GetLargeFont();
    if(!Font) return;
    const float Factor=Height/FMath::Max(1.,Canvas->K2_TextSize(Font,TEXT("8"),FVector2D(1.,1.)).Y);
    Canvas->K2_DrawText(Font,Value,FVector2D(X,Y),FVector2D(Factor,Factor),Color,0.f,
        FLinearColor::Transparent,FVector2D::ZeroVector,true,true,false,FLinearColor::Transparent);
}
}

void AApexCar::SetupCockpit(const FVector& Eye)
{
    if(Rig.Column) FactoryColumnPosition=Rig.Column->GetRelativeLocation();
    const bool bInsert=CarIndex==1 || CarIndex==3;
    if(bInsert)
    {
        CabinDash->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Cars/Cockpit/CabinDash.CabinDash")));
        CabinWheel->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,CarIndex==1 ?
            TEXT("/Game/Cars/Cockpit/TrackWheel.TrackWheel"):TEXT("/Game/Cars/Cockpit/RoadWheel.RoadWheel")));
        // Keep these exterior-only vehicles' inserts inside the driver's near field.
        CabinDash->SetRelativeLocation(Eye);
        CabinWheel->SetRelativeLocation(Eye+FVector(39.,0.,CarIndex==1?-31.5:-26.5));
    }

    auto Screen=[this](int32 W,int32 H,bool bCluster)
    {
        auto* Target=UCanvasRenderTarget2D::CreateCanvasRenderTarget2D(this,UCanvasRenderTarget2D::StaticClass(),W,H);
        Target->ClearColor=FLinearColor(.002f,.004f,.008f,1.f);
        // PF_B8G8R8A8 with bForceLinearGamma=false already encodes sRGB on
        // write. Canvas otherwise applies a second 1/2.2 curve to the LEDs.
        if (bCluster) Target->TargetGamma=1.f;
        Target->InitCustomFormat(W,H,PF_B8G8R8A8,false);
        return Target;
    };
    if(!InstrumentTexture)
    {
        // FCanvasTextItem needs a UFont even when the glyphs come from Slate's default face.
        InstrumentFont=NewObject<UFont>(this);
        InstrumentFont->FontCacheType=EFontCacheType::Runtime;
        InstrumentFont->RuntimeFontSource=ERuntimeFontSource::CoreStyleDefault;
        InstrumentTexture=Screen(1280,512,true);
        InstrumentTexture->OnCanvasRenderTargetUpdate.AddDynamic(this,&AApexCar::DrawCluster);
    }
    if(CarIndex==0) Face(InstrumentPanel,InstrumentTexture,FVector(72.4,-39.115,86.3),30.5,11.8,2.1f,.16);
    else if(CarIndex==2) Face(InstrumentPanel,InstrumentTexture,FVector(13.8,-40.25,78.4),15.9,10.4,2.2f,.1);
    else if(CarIndex==4) Face(InstrumentPanel,InstrumentTexture,FVector(58.,-37.6,76.1),31.,12.,2.1f,.12);
    else if(CarIndex==5) Face(InstrumentPanel,InstrumentTexture,FVector(59.,-32.04,74.),24.,9.3,2.1f,.12);
    else if(CarIndex==6) Face(InstrumentPanel,InstrumentTexture,FVector(56.9,-32.34,75.3),24.6,8.7,2.1f,.16);
    else if(CarIndex==7) Face(InstrumentPanel,InstrumentTexture,FVector(58.,-33.4,77.),26.,10.,2.1f,.12);
    else Face(InstrumentPanel,InstrumentTexture,Eye+FVector(51.6,0.,-21.2),40.3,14.6,1.9f);

    RearPlate->SetVisibility(CarIndex==0);
    if(CarIndex==0 && !PlateTexture)
    {
        PlateTexture=Screen(512,256,false);
        PlateTexture->OnCanvasRenderTargetUpdate.AddDynamic(this,&AApexCar::DrawPlate);
        PlateTexture->UpdateResource();
        Face(RearPlate,PlateTexture,FVector(-222.95,0.,69.7),29.5,14.15,.68f,.136);
    }
    InstrumentElapsed=1.f;
}

void AApexCar::AnimateCockpit(float Dt)
{
    const bool bView=bDrivingEnabled && CameraIndex==1 && InstrumentTexture;
    const bool bInsert=bView && (CarIndex==1 || CarIndex==3);
    if(CabinDash->IsVisible()!=bInsert)
    {
        CabinDash->SetVisibility(bInsert);
        CabinWheel->SetVisibility(bInsert);
    }
    if(InstrumentPanel->IsVisible()!=bView) InstrumentPanel->SetVisibility(bView);
    // Give the driver clearance above the LaFerrari rim, including at full lock.
    if(CarIndex==6 && Rig.Column)
    {
        const double Scale=bView ? .83 : 1.;
        if(!FMath::IsNearlyEqual(Rig.Column->GetRelativeScale3D().X,Scale))
        {
            Rig.Column->SetRelativeScale3D(FVector(Scale));
            Rig.Column->SetRelativeLocation(FactoryColumnPosition-FVector(0.,0.,bView ? 7.8 : 0.));
        }
    }
    if(!bView) return;
    if(bInsert)
        CabinWheel->SetRelativeRotation(FQuat(FVector(.978148,0.,-.207912),FMath::DegreesToRadians(-Steering*95.)));
    InstrumentElapsed+=Dt;
    if(Dt<=0.f || InstrumentElapsed>=1.f/30.f)
    {
        InstrumentElapsed=0.f;
        InstrumentTexture->FastUpdateResource();
    }
}

bool AApexCar::PilotLabelWorldPosition(FVector& OutPoint) const
{
    if (!IsAssisted() || CameraIndex!=1 || Gear()<0 || !InstrumentPanel || !InstrumentPanel->IsVisible()) return false;
    const FProcMeshSection* Section=InstrumentPanel->GetProcMeshSection(0);
    if (!Section || Section->ProcVertexBuffer.Num()!=4) return false;
    const auto& V=Section->ProcVertexBuffer;
    const FVector2f UV=ModeLabelUV(CarIndex);
    const FVector Local=V[0].Position + (V[1].Position-V[0].Position)*UV.X + (V[3].Position-V[0].Position)*UV.Y;
    OutPoint=InstrumentPanel->GetComponentTransform().TransformPosition(Local);
    return true;
}

void AApexCar::DrawCluster(UCanvas* Surface,int32 W,int32 H)
{
    if (!Surface || !InstrumentFont || W<=0 || H<=0) return;

    // The projected size differs for each dashboard. Keep the redline, needle
    // and shift lamps tied to the same RPM that drives this car's engine.
    static const FLinearColor Accents[]={
        {.015f,.58f,1.f}, {.98f,.47f,.012f}, {.002f,.78f,.35f}, {.008f,.58f,.54f},
        {.53f,.95f,.075f}, {1.f,.24f,.01f}, {1.f,.69f,.014f}, {1.f,.70f,.34f}
    };
    static_assert(UE_ARRAY_COUNT(Accents)==ApexTune::CarCount);
    const FLinearColor Accent=Accents[CarIndex];
    const FLinearColor White(.90f,.96f,1.f), Amber(1.f,.37f,.006f), Red(1.f,.026f,.008f);
    const FLinearColor Dim(.048f,.067f,.084f), Silver(.36f,.46f,.57f);
    const FLinearColor LampOff(.009f,.014f,.019f), ShiftRed(1.f,.006f,.002f);
    const bool bTrack=CarIndex==1 || CarIndex==2 || CarIndex==5;
    const bool bNarrow=CarIndex==2, b911=CarIndex==3;
    const FName FaceName=CarIndex==1 ? TEXT("BoldItalic") : bNarrow ? TEXT("BoldCondensed") :
        CarIndex==7 ? TEXT("Medium") : TEXT("Bold");
    const float Revs=RPM(), Limit=RedlineRPM(), Fraction=FMath::Clamp(Revs/Limit,0.f,1.f);
    const int32 Selected=Gear();
    const FString GearText=Selected<0 ? TEXT("R") : FString::FromInt(Selected);
    const FString SpeedText=FString::FromInt(FMath::RoundToInt(SpeedKmh()));
    const FString RevText=FString::FromInt(FMath::RoundToInt(Revs));
    const FLinearColor PilotColor=IsSportPilot() ? Amber : FLinearColor(.1f,.92f,.44f);
    const FLinearColor GearColor=Selected<0 ? Amber : IsAssisted() ? PilotColor : White;
    const TCHAR* Mode=Selected<0 ? TEXT("REV") : IsAssisted() ? TEXT("AI") : TEXT("D");
    const FVector2f ModeUV=ModeLabelUV(CarIndex);
    const FLinearColor ModeColor=IsAssisted() && Selected>=0 ? PilotColor : Accent;
    auto Line=[Surface](FVector2D A,FVector2D B,float Width,FLinearColor Color)
    {
        Surface->K2_DrawLine(A,B,Width,Color);
    };
    // A thick line extends beyond both ends and joins neighbouring LEDs.
    // Opaque tiles retain the gaps even when every shift lamp is illuminated.
    auto Lamp=[Surface](float X,float Y,float Width,float Height,float Angle,FLinearColor Color)
    {
        Surface->K2_DrawTexture(nullptr,{X-Width*.5f,Y-Height*.5f},{Width,Height},
            {0.,0.},{1.,1.},Color,BLEND_Opaque,Angle,{.5,.5});
    };
    auto Text=[&](const FString& Value,float X,float Y,float Size,FLinearColor Color,float Width=1.f)
    {
        Readout(Surface,InstrumentFont,Value,FaceName,Size,Width,X*W,Y*H,Color);
    };

    if (bTrack)
    {
        // A high, segmented rev counter leaves room for the GT3's shift
        // display and the low steering rim in the two road cars.
        const float Start=CarIndex==1 ? .165f : .075f;
        const float End=1.f-Start;
        const float Slant=CarIndex==1 ? .018f : CarIndex==5 ? .009f : 0.f;
        const int32 Count=bNarrow ? 20 : 28;
        const float Step=(End-Start)*W/Count;
        const float Tilt=FMath::RadiansToDegrees(FMath::Atan2(Slant*W,H*.115f));
        for (int32 I=0;I<Count;++I)
        {
            const float T=(I+.5f)/Count;
            const float X=Start*W+Step*(I+.5f);
            const FLinearColor Lit=T>.90f ? ShiftRed : T>.75f ? Amber : Accent;
            Lamp(X+Slant*W*.5f,H*.1525f,Step*.70f,H*.115f,Tilt,T<=Fraction ? Lit : LampOff);
        }
        // Tick numbers are in thousands. Label only whole engine speeds.
        for (int32 Mark=0;Mark*1000<=Limit;Mark+=2)
        {
            const float X=FMath::Lerp(Start,End,Mark*1000.f/Limit);
            Text(FString::FromInt(Mark),X,.28f,40.f,Silver,bNarrow ? 1.5f : 1.f);
        }
        const float SpeedX=CarIndex==1 ? .29f : .225f;
        const float RpmX=1.f-SpeedX;
        const float Width=bNarrow ? 1.34f : CarIndex==1 ? .86f : 1.f;
        // The lower edge of the V12 dash insert covers the bottom of the screen.
        const bool bV12=CarIndex==1;
        const float DigitsY=bV12 ? .45f : .535f;
        const float UnitsY=ModeUV.Y;
        const float UnitSize=bV12 ? 36.f : 46.f;
        Text(SpeedText,SpeedX,DigitsY,bV12 ? 108.f : 139.f,White,Width);
        Text(TEXT("KM/H"),SpeedX,UnitsY,UnitSize,Accent,Width);
        Text(GearText,.50f,DigitsY,bV12 ? 112.f : 146.f,GearColor,Width);
        Text(Mode,ModeUV.X,ModeUV.Y,UnitSize,ModeColor,Width);
        Text(RevText,RpmX,DigitsY,bV12 ? 87.f : 96.f,White,Width);
        Text(TEXT("RPM"),RpmX,UnitsY,UnitSize,Accent,Width);
        return;
    }

    // Physical dial aspect ratio, including the wide Porsche insert. The lift
    // keeps the dial hub and all three readouts above the steering boss.
    const float Aspect=b911 ? 40.3f/14.6f : CarIndex==4 ? 31.f/12.f :
        CarIndex==6 ? 24.6f/8.7f : CarIndex==7 ? 26.f/10.f : 30.5f/11.8f;
    const float Stretch=float(W)/(Aspect*H);
    const FVector2D Hub(W*.50,H*.475);
    const float Radius=H*(b911 ? .365f : .398f);
    auto Point=[&](float T,float R)
    {
        const float A=FMath::DegreesToRadians(137.f+266.f*T);
        return Hub+FVector2D(FMath::Cos(A)*Stretch,FMath::Sin(A))*(R*Radius);
    };
    // Polished bezel with a dark reveal and a narrow band near the limit.
    constexpr int32 Sectors=56;
    FVector2D Previous=Point(0.f,1.f);
    for (int32 I=1;I<=Sectors;++I)
    {
        const float T=float(I)/Sectors;
        const FVector2D Next=Point(T,1.f);
        Line(Previous,Next,14.f,Dim);
        Line(Previous,Next,5.f,T>.89f ? Red : T<=Fraction ? Accent : Silver);
        Previous=Next;
    }
    for (int32 Mark=0;Mark*250<=Limit;++Mark)
    {
        const float T=Mark*250.f/Limit;
        const bool bMajor=Mark%4==0;
        Line(Point(T,.934f),Point(T,bMajor ? .78f : .86f),bMajor ? 8.f : 4.f,
            T>=.89f ? Red : bMajor ? White : Silver);
        if (bMajor)
        {
            const FVector2D P=Point(T,.625f);
            Readout(Surface,InstrumentFont,FString::FromInt(Mark/4),TEXT("Bold"),39.f,Stretch,
                float(P.X),float(P.Y),T>=.89f ? Red : White);
        }
    }
    // Two strokes give the moving hand a wider root and a fine illuminated tip.
    const FLinearColor Needle=CarIndex==7 ? Amber : Red;
    Line(Point(Fraction,-.16f),Point(Fraction,.94f),8.f,Needle);
    Line(Hub,Point(Fraction,.43f),15.f,Needle);
    Line(Hub-FVector2D(0.,7.),Hub+FVector2D(0.,7.),22.f,Silver);
    Line(Hub-FVector2D(0.,4.),Hub+FVector2D(0.,4.),14.f,Dim);

    // Keep three-digit speeds, units and shift lights inside the 911 paddles.
    const float SpeedX=b911 ? .27f : .218f;
    const float GearX=1.f-SpeedX;
    Text(SpeedText,SpeedX,.46f,b911 ? 118.f : 136.f,White,b911 ? .78f : .91f);
    Text(TEXT("KM/H"),SpeedX,b911 ? .646f : .708f,b911 ? 37.f : 48.f,Accent);
    Text(GearText,GearX+.029f,.414f,124.f,GearColor);
    Text(Mode,ModeUV.X,ModeUV.Y,55.f,ModeColor);
    Text(RevText+TEXT(" RPM"),GearX,b911 ? .625f : .685f,b911 ? 39.f : 46.f,White,b911 ? .78f : .96f);

    // Progressive shift lights, including a red pair at the top of the range.
    for (int32 I=0;I<6;++I)
    {
        const float X=W*(GearX+(I-2.5f)*(b911 ? .019f : .027f));
        const FLinearColor Lit=I>=4 ? ShiftRed : I>=2 ? Amber : Accent;
        Lamp(X,H*(b911 ? .237f : .181f),b911 ? 17.f : 24.f,18.f,0.f,Fraction>=.57f+.07f*I ? Lit : LampOff);
    }
}

void AApexCar::DrawPlate(UCanvas* Surface,int32 W,int32 H)
{
    const FLinearColor Trim(.55f,.66f,.74f);
    Surface->K2_DrawLine({16,16},{496,16},6,Trim);
    Surface->K2_DrawLine({16,240},{496,240},6,Trim);
    Surface->K2_DrawLine({16,16},{16,240},6,Trim);
    Surface->K2_DrawLine({496,16},{496,240},6,Trim);
    Label(Surface,TEXT("DIVO"),256,100,120,FLinearColor::White);
    Label(Surface,TEXT("MOLSHEIM"),256,190,39,Trim);
}

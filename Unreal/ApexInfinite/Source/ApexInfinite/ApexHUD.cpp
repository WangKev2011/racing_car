#include "ApexHUD.h"
#include "ApexPreferences.h"
#include "ApexRegions.h"
#include "ApexCar.h"
#include "ApexPlayerController.h"
#include "ApexRoad.h"
#include "CanvasItem.h"
#include "Engine/Font.h"
#include "GlobalRenderResources.h"
#include "Containers/StaticArray.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"

#include "ApexRouteMap.h"

namespace
{
const FName PilotSwitch(TEXT("PilotSwitch"));
const FName PilotCluster(TEXT("PilotCluster"));

FLinearColor PilotAccent(const AApexCar* Car)
{
    return Car->IsSportPilot() ? FLinearColor(1.f,.46f,.08f) : FLinearColor(.24f,.94f,.65f);
}

FLinearColor TurnAccent(const ApexRouteMap::FTurn& Turn,double Speed)
{
    using ApexRouteMap::ETurnShape;
    if(!Turn.IsNear(Speed)) return FLinearColor(.76f,.88f,1.f);
    if(Turn.Shape==ETurnShape::Hairpin) return FLinearColor(1.f,.30f,.14f);
    if(Turn.Shape==ETurnShape::Tight) return FLinearColor(1.f,.66f,.13f);
    return FLinearColor(.27f,.96f,1.f);
}

FString DistanceToTurn(const ApexRouteMap::FTurn& Turn)
{
    return Turn.Metres>0 ? FString::Printf(TEXT("%d m"),Turn.Metres) : FString(TEXT("弯中"));
}

// The runtime face is shared with the instruments so the glyph atlas is
// rasterised at the display size even on a bright high-DPI snow stage.
void DialText(UCanvas* Canvas, const AApexCar* Car, const FString& Value,
              FVector2D Center, float Size, FLinearColor Color, FName Face=TEXT("Bold"))
{
    UFont* Font=Car->DriverFont();
    if(!Font) return;
    FCanvasTextItem Item(Center,FText::FromString(Value),FSlateFontInfo(Font,FMath::Max(8.f,Size),Face),Color);
    Item.bCentreX=Item.bCentreY=true;
    Canvas->DrawItem(Item);
}

void DrawGaugeShade(UCanvas* Canvas, FVector2D Center, float Scale)
{
    // Two rings in a single submission. Preserve peripheral vision while
    // providing enough contrast under the speed and the unlit tach ticks.
    using V=FVector2D;
    FCanvasTriangleItem Dial(V::ZeroVector,V::ZeroVector,V::ZeroVector,GWhiteTexture);
    Dial.BlendMode=SE_BLEND_Translucent;
    constexpr int32 Slices=60;
    Dial.TriangleList.Reset(Slices*3);
    const FLinearColor Core(.006f,.013f,.025f,.89f);
    const FLinearColor Edge(.009f,.019f,.033f,.75f);
    const FLinearColor Clear(.009f,.019f,.033f,0.f);
    auto Add=[&](V A,V B,V C,FLinearColor CA,FLinearColor CB,FLinearColor CC)
    {
        auto& T=Dial.TriangleList.AddDefaulted_GetRef();
        T.V0_Pos=A; T.V1_Pos=B; T.V2_Pos=C;
        T.V0_UV=T.V1_UV=T.V2_UV=V::ZeroVector;
        T.V0_Color=CA; T.V1_Color=CB; T.V2_Color=CC;
    };
    V Inner=Center+V(82.*Scale,0.), Outer=Center+V(93.*Scale,0.);
    for(int32 I=1; I<=Slices; ++I)
    {
        const double A=I*(2.*UE_DOUBLE_PI/Slices);
        const V Dir=V(FMath::Cos(A),FMath::Sin(A))*Scale;
        const V B=Center+Dir*82., C=Center+Dir*93.;
        Add(Center,Inner,B,Core,Edge,Edge);
        Add(Inner,Outer,C,Edge,Clear,Clear);
        Add(Inner,C,B,Edge,Clear,Edge);
        Inner=B; Outer=C;
    }
    Canvas->DrawItem(Dial);
}

void DrawRatingArc(UCanvas* Canvas, FVector2D Center, float S, int32 Percent, FLinearColor Accent, float Pulse)
{
    // A single expanding crest marks settlement without shaking the camera.
    constexpr int32 Ticks = 32;
    for (int32 I = 0; I < Ticks; ++I)
    {
        const double A = FMath::DegreesToRadians(132. + (I + .5) * 276. / Ticks);
        const FVector2D D = FVector2D(FMath::Cos(A), FMath::Sin(A)) * S;
        const float Fill = FMath::Clamp(Percent * .01f * Ticks - I, 0.f, 1.f);
        const float Crest = Pulse * Fill;
        const auto Color = FMath::Lerp(FLinearColor(.085f,.13f,.18f), Accent, Fill);
        Canvas->K2_DrawLine(Center + D*22., Center + D*(26. + 2.*Fill + 5.*Crest),
            2.45f*S, FMath::Lerp(Color, FLinearColor::White, Crest*.6f));
    }
}

void DrawDriftReadout(UCanvas* Canvas, const AApexCar* Car, float S)
{
    const double Seconds = Car->DriftSeconds();
    const bool bSliding = Seconds > 0.;
    const double Left = Car->RatingTimeLeft();
    if (!bSliding && Left <= 0.) return;
    const FApexDriftRating Rating = bSliding ? Car->LiveDriftRating() : Car->LastDriftRating();
    const double Age = AApexCar::RatingLifetime - Left;
    const float Pulse = !bSliding && Age < .42 ? float(FMath::Sin(UE_DOUBLE_PI * Age / .42)) : 0.f;
    const float Reveal = bSliding ? float(FMath::SmoothStep(0., .14, Seconds)) : float(FMath::SmoothStep(0., .22, Left));
    const float X = Canvas->ClipX - 226.f*S + (1.f-Reveal)*228.f*S;
    const float Y = Canvas->ClipY - (Car->CurrentCameraIndex()==1 ? 76.f : 245.f)*S;
    const bool bCelebrate = !bSliding && (Rating.Percent >= 95 || Car->IsNewDriftBest());
    const FLinearColor Accent = bCelebrate ? FLinearColor(1.f,.74f,.22f)
        : FMath::Lerp(FLinearColor(1.f,.58f,.11f), FLinearColor(.20f,.98f,.76f),
            FMath::SmoothStep(50.f, 90.f, float(Rating.Percent)));
    auto Strip=[&](float Offset,float Top,float Width,float Height,FLinearColor Color)
    {
        Canvas->K2_DrawTexture(nullptr,{X+Offset*S,Y+Top*S},{Width*S,Height*S},{0.,0.},{1.,1.},Color,BLEND_Translucent,0.f,{0.,0.});
    };
    auto Text=[&](const FString& Label, float Dx, float Dy, float Size, FLinearColor Color)
    {
        DialText(Canvas,Car,Label,{X+Dx*S,Y+Dy*S},Size*S,Color);
    };
    Strip(0,-38,198,76,FLinearColor(.005f,.014f,.028f,.9f));
    Strip(0,-38,3,76,Accent);
    if (bCelebrate && Age < .56)
    {
        // A short fan of sparks on the outside of the dial. No emitter,
        // frame history or particles in the player's line of sight.
        const FVector2D Center(X+40*S, Y-2*S);
        const double T = Age/.56;
        for (int32 I=0; I<9; ++I)
        {
            const double A = FMath::DegreesToRadians(148. + I*18.);
            const FVector2D D = FVector2D(FMath::Cos(A),FMath::Sin(A))*S;
            const double R = 35. + T*(2.-T)*(I%2 ? 18. : 32.);
            Canvas->K2_DrawLine(Center+D*R,Center+D*(R+12.*(1.-T)),1.8f*S,Accent);
        }
    }
    DrawRatingArc(Canvas,{X+40*S,Y-2*S},S,Rating.Percent,Accent,Pulse);
    DialText(Canvas,Car,FString::FromInt(Rating.Percent),{X+40*S,Y-2*S},(16.f+Pulse*1.5f)*S,
        FLinearColor::White,TEXT("BoldItalic"));
    Text(TEXT("/100"),40,17,8,Accent);
    Text(TEXT("完美度"),96,-22,10,FLinearColor::White);
    Text(bSliding ? TEXT("实时") : Car->IsNewDriftBest() ? TEXT("新最佳") : TEXT("结算"),163,-22,10,Accent);
    if (bSliding)
    {
        const float Fraction=FMath::Clamp(float(Seconds/AApexCar::ScoreThreshold),0.f,1.f);
        Strip(76,29,108,2,FLinearColor(.28f,.34f,.42f,.5f));
        Strip(76,29,108*Fraction,2,Accent);
        Text(FString::Printf(TEXT("%.1f s"),FMath::FloorToDouble(Seconds*10.+1.e-5)*.1),96,-2,13,FLinearColor::White);
        Text(FString::Printf(TEXT("%.0f°"),Car->DriftDegrees()),161,-2,13,FLinearColor::White);
        const int32 Pending=Car->PendingDriftPoints();
        Text(Pending ? FString::Printf(TEXT("预计积分 +%d"),Pending)
            : FString::Printf(TEXT("%.1f s 起分"),AApexCar::ScoreThreshold),130,17,10,Accent);
    }
    else
    {
        Text(Rating.Tip,130,0,13,Accent);
        Text(FString::Printf(TEXT("+%d   总分 %d"),Car->DriftAward(),Car->DriftScore()),130,22,
            Car->DriftScore()>=10000 ? 9 : 10,FLinearColor::White);
    }
}
}

void AApexHUD::DrawHUD()
{
    Super::DrawHUD();

    APlayerController* OwningPC = GetOwningPlayerController();
    const AApexPlayerController* ApexPC = Cast<AApexPlayerController>(OwningPC);
    const AApexCar* Car = OwningPC ? Cast<AApexCar>(OwningPC->GetPawn()) : nullptr;
    if (!Canvas || !Car) return;

    const EApexPlayState State = ApexPC ? ApexPC->GetPlayState() : EApexPlayState::Driving;

    if (State != EApexPlayState::Driving || (ApexPC && ApexPC->IsScenicView())) return;
    const float Scale = FMath::Clamp(Canvas->ClipY / 820.f, 0.65f, 1.35f);
    if (Car->CurrentCameraIndex() == 1)
    {
        DrawWindshield(Car);
    }
    else
    {
        DrawRouteMinimap(Car, Scale);
        DrawRightGauge(Car, ApexPC, Scale);
    }
    if (Car->IsAssisted()) DrawPilotSwitch(Car, Scale);
    else DrawDriftReadout(Canvas, Car, Scale);
}

void AApexHUD::NotifyHitBoxClick(FName BoxName)
{
    Super::NotifyHitBoxClick(BoxName);
    if (!bShowHUD || bShowDebugInfo || (BoxName!=PilotSwitch && BoxName!=PilotCluster)) return;
    const AApexPlayerController* PC=Cast<AApexPlayerController>(GetOwningPlayerController());
    if (!PC || PC->GetPlayState()!=EApexPlayState::Driving || PC->IsPaused() || PC->IsScenicView()) return;
    AApexCar* Car=PC->GetActiveCar();
    if (Car && Car->IsAssisted() && (BoxName!=PilotCluster || Car->CurrentCameraIndex()==1))
        Car->ToggleSportPilot();
}

void AApexHUD::DrawPilotSwitch(const AApexCar* Car, float S)
{
    // The physical cluster is animated with the car. Pick the projected AI
    // glyph itself, even on a banked road or during a camera transition.
    FVector LabelPosition;
    if (Car->PilotLabelWorldPosition(LabelPosition))
    {
        const FVector P=Project(LabelPosition);
        if (P.Z>0. && P.X>0. && P.X<Canvas->ClipX && P.Y>0. && P.Y<Canvas->ClipY)
            AddHitBox({P.X-23.*S,P.Y-17.*S},{46.*S,34.*S},PilotCluster,true);
    }

    // Keep the full mode name at the same position in every camera, including
    // cars where the steering wheel can pass in front of the small AI glyph.
    UFont* Font=GEngine ? GEngine->GetSmallFont() : nullptr;
    if (!Font) return;
    const float X=Canvas->ClipX-118.f*S, Y=Canvas->ClipY-52.f*S;
    const float Left=X-66.f*S, Top=Y-16.f*S;
    AddHitBox({Left,Top},{132.f*S,32.f*S},PilotSwitch,true);
    const bool bHover=HitBoxesOver.Contains(PilotSwitch) || HitBoxesOver.Contains(PilotCluster);
    const FLinearColor Accent=PilotAccent(Car);
    const FLinearColor Ink(.012f,.022f,.037f,.94f);
    DrawRect(Ink,Left,Top,132.f*S,32.f*S);
    DrawRect(Accent,Left,Top,39.f*S,32.f*S);
    if (bHover)
    {
        DrawRect(Accent.CopyWithNewOpacity(.16f),Left+39.f*S,Top,93.f*S,32.f*S);
        DrawRect(Accent,Left,Top+30.f*S,132.f*S,2.f*S);
    }
    auto Label=[&](const FString& Value,float Offset,float Width,FLinearColor Color)
    {
        float W=0.f,H=0.f;
        GetTextSize(Value,W,H,Font,S);
        const float Fit=FMath::Min(1.f,Width*S/FMath::Max(W,1.f));
        DrawText(Value,Color,X+Offset*S-W*Fit*.5f,Y-H*Fit*.5f,Font,S*Fit);
    };
    Label(TEXT("AI"),-46.5f,33.f,Ink);
    Label(Car->IsSportPilot() ? TEXT("高速漂移") : TEXT("巡航"),9.f,62.f,FLinearColor::White);
    const auto* Prefs=GetDefault<UApexPreferences>();
    const FString Action=bHover ? (Car->IsSportPilot() ? TEXT("点击切回巡航") : TEXT("点击高速漂移"))
        : Prefs->KeyLabel("PilotMode")+TEXT(" 切换  ·  ")+Prefs->KeyLabel("AutoDrive")+TEXT(" 接管");
    DrawRect(Ink,Left,Top+32.f*S,132.f*S,21.f*S);
    DialText(Canvas,Car,Action,{X,Y+26.f*S},10.f*S,FLinearColor::White);
    // Opposing arrows make the mode switch discoverable without a permanent hint.
    for (float Side : {-1.f,1.f})
    {
        const float TipX=X+(52.f+6.f*Side)*S, TipY=Y-3.f*Side*S;
        DrawLine(TipX-12.f*Side*S,TipY,TipX,TipY,Accent,1.6f*S);
        DrawLine(TipX-4.f*Side*S,TipY-4.f*Side*S,TipX,TipY,Accent,1.6f*S);
    }
}

void AApexHUD::DrawPanel(float X, float Y, float W, float H, float Scale)
{
    const FLinearColor Border(1.f, 1.f, 1.f, .18f);
    DrawRect(FLinearColor(.012f,.024f,.041f,.78f), X, Y, W, H);
    DrawLine(X, Y, X+W, Y, Border, Scale);
    DrawLine(X+W, Y, X+W, Y+H, Border, Scale);
    DrawLine(X+W, Y+H, X, Y+H, Border, Scale);
    DrawLine(X, Y+H, X, Y, Border, Scale);
}

void AApexHUD::DrawCorner(float X, float Y, float DX, float DY, float Scale)
{
    const FLinearColor Amber(1.f, .58f, .16f, .82f);
    DrawLine(X, Y, X+DX*Scale, Y, Amber, 2.f*Scale);
    DrawLine(X, Y, X, Y+DY*Scale, Amber, 2.f*Scale);
}

void AApexHUD::DrawRightGauge(const AApexCar* Car, const AApexPlayerController* PC, float Scale)
{
    const float CX = Canvas->ClipX - 118.f * Scale;
    const float CY = Canvas->ClipY - 104.f * Scale;
    const float RpmFrac = FMath::Clamp(Car->RPM() / Car->RedlineRPM(), 0.f, 1.f);

    DrawGaugeShade(Canvas,{CX,CY},Scale);
    constexpr int32 ArcSegs = 40;
    constexpr float StartDeg = 140.f;
    constexpr float SweepDeg = 246.f;
    // Only the needle moves; the unit vectors for the dial never change.
    static const auto Directions = [] {
        TStaticArray<FVector2f, ArcSegs+1> Points;
        for (int32 I=0; I<=ArcSegs; ++I)
        {
            const float Angle=FMath::DegreesToRadians(StartDeg+SweepDeg*(float(I)/ArcSegs));
            Points[I]=FVector2f(FMath::Cos(Angle), FMath::Sin(Angle));
        }
        return Points;
    }();
    const float R = 70.f * Scale;
    for (int32 I=0; I<ArcSegs; ++I)
    {
        const auto& A=Directions[I];
        const auto& B=Directions[I+1];
        DrawLine(CX+A.X*R, CY+A.Y*R, CX+B.X*R, CY+B.Y*R,
            FLinearColor(.06f, .08f, .12f, .30f), 14.f*Scale);
    }
    for (int32 I=0; I<=ArcSegs; ++I)
    {
        const float Frac = float(I) / ArcSegs;
        const FVector2f& Dir = Directions[I];
        const bool bMajor = I % 5 == 0;
        const float Inner = (bMajor ? 69.f : 74.f) * Scale;
        const float Outer = 83.f * Scale;
        const bool bRed = Frac >= .87f;
        FLinearColor TickCol(.95f, .96f, .98f, .90f);
        if (Frac > RpmFrac) TickCol = bRed ? FLinearColor(.85f,.20f,.18f,.26f) : FLinearColor(.75f,.80f,.88f,.22f);
        else if (bRed) TickCol = FLinearColor(.98f,.18f,.16f,.96f);
        else if (Frac >= .72f) TickCol = FLinearColor(1.f,.62f,.16f,.94f);

        DrawLine(
            CX + Dir.X * Inner, CY + Dir.Y * Inner,
            CX + Dir.X * Outer, CY + Dir.Y * Outer,
            TickCol, (bMajor ? 2.4f : 1.7f) * Scale);
    }

    // Crisp glowing crimson RPM indicator tip.
    {
        const float NeedleAngle = FMath::DegreesToRadians(StartDeg + SweepDeg * RpmFrac);
        const FVector2f NDir(FMath::Cos(NeedleAngle), FMath::Sin(NeedleAngle));
        DrawLine(
            CX + NDir.X * (62.f * Scale), CY + NDir.Y * (62.f * Scale),
            CX + NDir.X * (87.f * Scale), CY + NDir.Y * (87.f * Scale),
            FLinearColor(1.0f, 0.24f, 0.16f, 0.98f), 3.0f * Scale);
    }

    // The click target remains fixed below the unit, even at three digits.
    DialText(Canvas,Car,FString::FromInt(FMath::RoundToInt32(Car->SpeedKmh())),
        {CX-2.f*Scale,CY-8.f*Scale},34.f*Scale,FLinearColor::White,TEXT("BoldItalic"));
    const bool bPilot=Car->IsAssisted();
    const FString Gear=bPilot ? FString::Printf(TEXT("D%d"),Car->Gear()) : Car->GearLabel();
    DialText(Canvas,Car,Gear+TEXT("   KM/H"),
        {CX,CY+21.f*Scale},10.5f*Scale,bPilot ? PilotAccent(Car) : FLinearColor(.78f,.91f,1.f));
    if(!bPilot)
    {
        const auto* Prefs=GetDefault<UApexPreferences>();
        const FString Hint=Prefs->KeyLabel("AutoDrive")+TEXT(" 智驾  ·  ")+Prefs->KeyLabel("PauseMenu");
        DialText(Canvas,Car,Hint,{CX,CY+52.f*Scale},9.5f*Scale,FLinearColor(.86f,.92f,1.f));
    }
    if(PC && PC->IsAudioMuted())
        DialText(Canvas,Car,TEXT("静音"),{CX+86.f*Scale,CY+54.f*Scale},10.f*Scale,FLinearColor::White);
}

void AApexHUD::DrawWindshield(const AApexCar* Car)
{
    // Fixed to the driver's glass. Match horizontal cockpit FOV on narrower
    // displays, and cap the vertical footprint for ultrawide windshields.
    const float S=FMath::Min(Canvas->ClipX/1600.f,Canvas->ClipY/900.f);
    if (S<=0.f) return;
    const float EyeX=.5f*Canvas->ClipX+168.f*S;
    const float EyeY=.5f*Canvas->ClipY-(Car->CurrentCarIndex()==0 ? 92.f : 109.f)*S;
    using V=FVector2D;
    const V Eye(EyeX,EyeY);
    const FLinearColor Cyan(.12f,.91f,1.f,.94f), Ice(.86f,1.f,1.f,.98f);
    const FLinearColor Shade(.002f,.018f,.041f,.78f);
    const auto Turn=ApexRouteMap::UpcomingTurn(Car->RoadStation());
    const bool bShowTurn=Turn.Direction && Car->Gear()>=0;

    // A single translucent mesh allows real alpha on the canvas. Thick debug
    // lines would ignore alpha and leave opaque streaks on the windshield.
    FCanvasTriangleItem Glass(V::ZeroVector,V::ZeroVector,V::ZeroVector,GWhiteTexture);
    Glass.BlendMode=SE_BLEND_Translucent;
    Glass.TriangleList.Reset(600);
    auto Tri=[&](V A,V B,V C,FLinearColor CA,FLinearColor CB,FLinearColor CC)
    {
        auto& T=Glass.TriangleList.AddDefaulted_GetRef();
        T.V0_Pos=Eye+A*S; T.V1_Pos=Eye+B*S; T.V2_Pos=Eye+C*S;
        T.V0_UV=T.V1_UV=T.V2_UV=V::ZeroVector;
        T.V0_Color=CA; T.V1_Color=CB; T.V2_Color=CC;
    };
    auto Stroke=[&](V A,V B,double Width,FLinearColor Color)
    {
        const V Dir=(B-A).GetSafeNormal();
        const V N=V(-Dir.Y,Dir.X)*(.5*Width);
        A-=Dir*.35; B+=Dir*.35;
        Tri(A-N,A+N,B+N,Color,Color,Color);
        Tri(B+N,B-N,A-N,Color,Color,Color);
    };

    // Soft falloff across the combiner keeps white snow and bright sky from
    // washing out the route without a hard rectangular panel.
    constexpr int32 Slices=28;
    const V Mid(46.,-38.);
    V Prev(192.,-38.);
    const FLinearColor Ink(.002f,.013f,.025f,.63f), Edge(.002f,.013f,.025f,0.f);
    for (int32 I=1;I<=Slices;++I)
    {
        const double Angle=2.*UE_DOUBLE_PI*I/Slices;
        const V Next=Mid+V(146.*FMath::Cos(Angle),83.*FMath::Sin(Angle));
        Tri(Mid,Prev,Next,Ink,Edge,Edge);
        Prev=Next;
    }

    // Ground in metres -> perspective plane -> shallow cylindrical glass.
    // Keep the projection in the vehicle frame even when sliding sideways.
    auto Project=[](FVector2f P)
    {
        const float Depth=1.f/(1.f-.006f*P.Y);
        const float X=P.X*1.15f*Depth;
        return FVector2f(X,P.Y*Depth+.00065f*X*X+.046f*X);
    };
    const FLinearColor Grid(.19f,.77f,.94f,.22f);
    for (float Y : {-12.f,-40.f,-86.f,-166.f})
    {
        float Extent=46.f-.065f*Y;
        V A(Project({-Extent,Y}));
        for (int32 I=1;I<=6;++I)
        {
            const V B(Project({Extent*(I/3.f-1.f),Y}));
            Stroke(A,B,1.,Grid);
            A=B;
        }
    }
    for (float X : {-38.f,-19.f,19.f,38.f})
        Stroke(V(Project({X,8.f})),V(Project({X,-191.f})),.95,Grid);

    struct FStroke { V A,B; float Width,Opacity; bool bAhead; };
    constexpr int32 Samples=70;
    TArray<FStroke,TInlineAllocator<Samples>> Route;
    ApexRouteMap::Trace(*Car,{0.f,0.f},{.01f,.01f},{-165.f,-252.f},{165.f,20.f},
        2000.,26000.,Samples,[&](FVector2f A,FVector2f B,double Station,float Progress)
        {
            A=Project(A); B=Project(B);
            if (!ApexRouteMap::ClipSegment(A,B,-60.f,-100.f,60.f,19.f)) return;
            const float Depth=FMath::Clamp(1.f+.006f*(A.Y+B.Y)*.5f,.40f,1.f);
            const float Alpha=(1.f-FMath::SmoothStep(.69f,1.f,Progress))*
                (1.f-FMath::SmoothStep(46.f,62.f,FMath::Abs(A.X)));
            Route.Add({V(A),V(B),8.f*Depth,Alpha,Station>=Car->RoadStation()});
        });
    // Draw farther road first so the approaching leg wins at a hairpin.
    for (int32 Layer=0;Layer<3;++Layer)
    {
        for (int32 I=Route.Num()-1;I>=0;--I)
        {
            const FStroke& Seg=Route[I];
            FLinearColor Color=Layer==0 ? Shade : Layer==1 ? Cyan : Ice;
            Color.A*=Seg.Opacity*(Seg.bAhead ? 1.f : .35f);
            Stroke(Seg.A,Seg.B,Layer==0 ? Seg.Width+4. : Layer==1 ? Seg.Width : Seg.Width*.40,Color);
        }
    }

    // Two facets around the exact driver origin, with a contrasting silhouette.
    for (double Side : {-1.,1.})
    {
        const FLinearColor Tip=Side<0. ? Ice : Cyan;
        Tri({0.,-16.},{Side*13.,11.},{0.,6.},Shade,Shade,Shade);
        Tri({0.,-12.},{Side*9.,8.},{0.,4.},Ice,Tip,Tip);
    }
    // The upcoming bend stays readable even when it is beyond the projection.
    const FLinearColor Cue=TurnAccent(Turn,Car->SpeedKmh());
    // Keep the readout on the combiner, above the turning wheel spokes.
    const FLinearColor Back(.003f,.013f,.025f,.72f);
    const V TL(61.,-100.),TR(216.,-100.),BL(61.,8.),BR(216.,8.);
    Tri(TL,TR,BR,Back,Back,Back);
    Tri(TL,BR,BL,Back,Back,Back);
    const V Arrow(82.,-81.);
    for (int32 Pass=0;Pass<2 && bShowTurn;++Pass)
    {
        const FLinearColor Color=Pass ? Cue : Shade;
        ApexRouteMap::TurnGlyph(Turn,[&](V A,V B)
        {
            Stroke(Arrow+A,Arrow+B,Pass ? 3.8f : 7.f,Color);
        });
    }
    Canvas->DrawItem(Glass);

    if (bShowTurn)
    {
        DialText(Canvas,Car,Turn.Name(),Eye+V(125.,-81.)*S,13.f*S,FLinearColor::White);
        DialText(Canvas,Car,DistanceToTurn(Turn),Eye+V(182.,-81.)*S,13.f*S,Cue);
    }
    else DialText(Canvas,Car,Car->Gear()<0 ? TEXT("倒车") : TEXT("直行"),Eye+V(138.,-81.)*S,13.f*S,Ice);
    DialText(Canvas,Car,FString::FromInt(FMath::RoundToInt32(Car->SpeedKmh())),
        Eye+V(110.,-46.)*S,25.f*S,Ice,TEXT("BoldItalic"));
    DialText(Canvas,Car,TEXT("km/h"),Eye+V(173.,-42.)*S,12.f*S,Cyan);
    const double Station=AApexPlayerController::DisplayStationCm(Car->RoadStation());
    const FString Position=FString::Printf(TEXT("%s    %.2f km"),ApexRegions::Name(ApexRegions::Index(Station)),Station*.00001);
    DialText(Canvas,Car,Position,Eye+V(138.,-12.)*S,11.f*S,Ice);
}

void AApexHUD::DrawRouteMinimap(const AApexCar* Car, float Scale)
{
    const float MapX = 22.f * Scale;
    const float MapY = 20.f * Scale;
    const float MapW = 166.f * Scale;
    const float MapH = 166.f * Scale;

    DrawPanel(MapX, MapY, MapW, MapH, Scale);
    DrawCorner(MapX, MapY, 10.f, 10.f, Scale);
    DrawCorner(MapX+MapW, MapY+MapH, -10.f, -10.f, Scale);

    const double StationCm=AApexPlayerController::DisplayStationCm(Car->RoadStation());
    const int32 Region=ApexRegions::Index(StationCm);
    const FString Header=FString::Printf(TEXT("%02d  %s"),Region+1,ApexRegions::Name(Region));
    DialText(Canvas,Car,Header,{MapX+MapW*.5f,MapY+14.f*Scale},11.5f*Scale,FLinearColor::White);

    // Keep route position and the actual distance driven clearly distinct.
    const float Below=MapY+MapH;
    DrawRect(FLinearColor(.005f,.014f,.028f,.84f),MapX,Below,MapW,48.f*Scale);
    auto DistanceRow=[&](float Y,const TCHAR* Name,double Km,FLinearColor Color)
    {
        DialText(Canvas,Car,Name,{MapX+38.f*Scale,Below+Y*Scale},10.5f*Scale,FLinearColor(.84f,.90f,1.f));
        DialText(Canvas,Car,FString::Printf(TEXT("%.2f km"),Km),{MapX+115.f*Scale,Below+Y*Scale},11.5f*Scale,Color);
    };
    DistanceRow(13.f,TEXT("环线位置"),StationCm*.00001,FLinearColor(.37f,.90f,1.f));
    DistanceRow(34.f,TEXT("行驶里程"),Car->TotalKm(),FLinearColor(1.f,.73f,.31f));

    // Hold the next instruction above the road, never on the horizon.
    const auto Turn=ApexRouteMap::UpcomingTurn(Car->RoadStation());
    if (Car->Gear()>=0 && Turn.Direction!=0)
    {
        const float X=Canvas->ClipX*.5f-97.f*Scale, Y=MapY;
        const FLinearColor Accent=TurnAccent(Turn,Car->SpeedKmh());
        DrawRect(FLinearColor(.005f,.014f,.028f,.85f),X,Y,194.f*Scale,47.f*Scale);
        DrawRect(Accent,X,Y,3.f*Scale,47.f*Scale);
        ApexRouteMap::TurnGlyph(Turn,[&](FVector2D A,FVector2D B)
        {
            DrawLine(X+(27.f+A.X)*Scale,Y+(23.f+A.Y)*Scale,
                X+(27.f+B.X)*Scale,Y+(23.f+B.Y)*Scale,Accent,3.3f*Scale);
        });
        DialText(Canvas,Car,Turn.Name(),{X+80.f*Scale,Y+23.f*Scale},15.f*Scale,FLinearColor::White);
        DialText(Canvas,Car,DistanceToTurn(Turn),{X+154.f*Scale,Y+23.f*Scale},15.f*Scale,Accent);
    }

    // Sample by distance along the route so both legs of a hairpin are visible.
    const float OriginX = MapX + MapW * 0.5f;
    const float OriginY = MapY + MapH * 0.73f;
    const float CmToPx = (MapH * 0.62f) / 37000.f;

    const float ClipMinX = MapX + 8.f * Scale;
    const float ClipMaxX = MapX + MapW - 8.f * Scale;
    const float ClipMinY = MapY + 24.f * Scale;
    const float ClipMaxY = MapY + MapH - 8.f * Scale;

    constexpr int32 Samples = 72;
    constexpr double BackDistCm = 9000.0;
    constexpr double AheadDistCm = 52000.0;

    struct FRouteSeg { FVector2f A, B; float Fade, Bend; };
    TArray<FRouteSeg, TInlineAllocator<Samples>> Segs;
    ApexRouteMap::Trace(*Car, {OriginX, OriginY}, {CmToPx, CmToPx},
        {ClipMinX, ClipMinY}, {ClipMaxX, ClipMaxY}, BackDistCm, AheadDistCm, Samples,
        [&](FVector2f A, FVector2f B, double Station, float Progress)
        {
            const float Fade = 1.f - FMath::Square(FMath::Max(0.f, (Progress-.55f)/.45f))*.60f;
            const float Bend = FMath::Clamp(float(FMath::Abs(AApexRoad::CurvatureAt(Station))*5500.), 0.f, 1.f);
            Segs.Add({A, B, Fade, Bend});
        });

    // Pass 1: continuous dark outer road casing.
    for (const FRouteSeg& Seg : Segs)
    {
        DrawLine(Seg.A.X, Seg.A.Y, Seg.B.X, Seg.B.Y,
            FLinearColor(0.04f, 0.06f, 0.10f, 0.68f * Seg.Fade), 6.2f * Scale);
    }

    // Pass 2: continuous colored road course on top of the casing.
    for (const FRouteSeg& Seg : Segs)
    {
        const FLinearColor RoadCol = FMath::Lerp(
            FLinearColor(0.90f, 0.94f, 0.99f, 0.92f * Seg.Fade),
            FLinearColor(1.0f, 0.60f, 0.16f, 0.98f * Seg.Fade),
            Seg.Bend * 0.85f);
        DrawLine(Seg.A.X, Seg.A.Y, Seg.B.X, Seg.B.Y, RoadCol, 3.0f * Scale);
    }

    // Crisp upward-pointing driver chevron marker at (OriginX, OriginY).
    const FVector2f Nose(OriginX, OriginY - 7.5f * Scale);
    const FVector2f LeftWing(OriginX - 5.5f * Scale, OriginY + 5.0f * Scale);
    const FVector2f RightWing(OriginX + 5.5f * Scale, OriginY + 5.0f * Scale);
    const FVector2f Tail(OriginX, OriginY + 2.2f * Scale);
    const FLinearColor MarkerCol(1.0f, 0.64f, 0.18f, 1.f);
    DrawLine(LeftWing.X, LeftWing.Y, Nose.X, Nose.Y, MarkerCol, 2.4f * Scale);
    DrawLine(Nose.X, Nose.Y, RightWing.X, RightWing.Y, MarkerCol, 2.4f * Scale);
    DrawLine(LeftWing.X, LeftWing.Y, Tail.X, Tail.Y, FLinearColor(0.98f, 0.99f, 1.f, 0.95f), 1.8f * Scale);
    DrawLine(RightWing.X, RightWing.Y, Tail.X, Tail.Y, FLinearColor(0.98f, 0.99f, 1.f, 0.95f), 1.8f * Scale);

    if(Car->IsFallback())
        DialText(Canvas,Car,TEXT("模型加载失败"),{MapX+MapW*.5f,Below+65.f*Scale},11.f*Scale,FLinearColor::Yellow);
}

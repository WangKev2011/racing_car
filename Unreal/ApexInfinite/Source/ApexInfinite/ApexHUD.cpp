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

void DialText(UCanvas* Canvas, const AApexCar* Car, const FString& Value,
              FVector2D Center, float Size, FLinearColor Color, FName Face=TEXT("Bold"))
{
    UFont* Font=Car->DriverFont();
    if(!Font) return;
    FCanvasTextItem Item(Center,FText::FromString(Value),FSlateFontInfo(Font,FMath::Max(8.f,Size),Face),Color);
    Item.bCentreX=Item.bCentreY=true;
    Canvas->DrawItem(Item);
}

void DrawCapsule(UCanvas* Canvas, FVector2D Center, float HalfW, float Radius,
                 FLinearColor Fill, FLinearColor Border, float BorderWidth)
{
    using V = FVector2D;
    constexpr int32 Arc = 12;
    const float Straight = FMath::Max(0.f, HalfW - Radius);
    TArray<V, TInlineAllocator<(Arc + 1) * 2>> Ring;
    for (int32 I = 0; I <= Arc; ++I)
    {
        const double A = -UE_DOUBLE_HALF_PI + UE_DOUBLE_PI * I / Arc;
        Ring.Add(Center + V(Straight + Radius * FMath::Cos(A), Radius * FMath::Sin(A)));
    }
    for (int32 I = 0; I <= Arc; ++I)
    {
        const double A = UE_DOUBLE_HALF_PI + UE_DOUBLE_PI * I / Arc;
        Ring.Add(Center + V(-Straight + Radius * FMath::Cos(A), Radius * FMath::Sin(A)));
    }
    FCanvasTriangleItem Shape(V::ZeroVector, V::ZeroVector, V::ZeroVector, GWhiteTexture);
    Shape.BlendMode = SE_BLEND_Translucent;
    const int32 N = Ring.Num();
    Shape.TriangleList.Reserve(N);
    for (int32 I = 0; I < N; ++I)
    {
        auto& T = Shape.TriangleList.AddDefaulted_GetRef();
        T.V0_Pos = Center; T.V1_Pos = Ring[I]; T.V2_Pos = Ring[(I + 1) % N];
        T.V0_UV = T.V1_UV = T.V2_UV = V::ZeroVector;
        T.V0_Color = T.V1_Color = T.V2_Color = Fill;
    }
    Canvas->DrawItem(Shape);
    if (Border.A > 0.f && BorderWidth > 0.f)
    {
        for (int32 I = 0; I < N; ++I)
            Canvas->K2_DrawLine(Ring[I], Ring[(I + 1) % N], BorderWidth, Border);
    }
}

void DrawDot(UCanvas* Canvas, FVector2D Center, float Radius, FLinearColor Color)
{
    using V = FVector2D;
    constexpr int32 Slices = 14;
    FCanvasTriangleItem Disc(V::ZeroVector, V::ZeroVector, V::ZeroVector, GWhiteTexture);
    Disc.BlendMode = SE_BLEND_Translucent;
    Disc.TriangleList.Reserve(Slices);
    V Prev = Center + V(Radius, 0.);
    for (int32 I = 1; I <= Slices; ++I)
    {
        const double A = 2. * UE_DOUBLE_PI * I / Slices;
        const V Next = Center + V(Radius * FMath::Cos(A), Radius * FMath::Sin(A));
        auto& T = Disc.TriangleList.AddDefaulted_GetRef();
        T.V0_Pos = Center; T.V1_Pos = Prev; T.V2_Pos = Next;
        T.V0_UV = T.V1_UV = T.V2_UV = V::ZeroVector;
        T.V0_Color = T.V1_Color = T.V2_Color = Color;
        Prev = Next;
    }
    Canvas->DrawItem(Disc);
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
    const bool bCelebrate = !bSliding && (Rating.Percent >= 95 || Car->IsNewDriftBest());
    const FLinearColor Accent = bCelebrate ? FLinearColor(1.f,.74f,.22f)
        : FMath::Lerp(FLinearColor(1.f,.58f,.11f), FLinearColor(.20f,.98f,.76f),
            FMath::SmoothStep(50.f, 90.f, float(Rating.Percent)));

    if (Car->CurrentCameraIndex() == 1)
    {
        // Cockpit AR windshield HUD: projected onto the upper-left glass above
        // the steering wheel and road horizon, leaving the road and right-side
        // navigation completely unobstructed.
        const float WS = FMath::Min(Canvas->ClipX / 1600.f, Canvas->ClipY / 900.f);
        if (WS <= 0.f) return;
        const float Alpha = Reveal;
        const float X = Canvas->ClipX * .5f - 175.f * WS;
        const float Y = Canvas->ClipY * .5f - 176.f * WS - (1.f - Reveal) * 14.f * WS;
        const FLinearColor HudAccent = Accent.CopyWithNewOpacity(Alpha * .96f);
        const FLinearColor HudWhite(0.90f, 0.99f, 1.f, Alpha * .96f);
        const FLinearColor HudSub(0.68f, 0.92f, 1.f, Alpha * .84f);
        const FLinearColor Shade(.002f, .016f, .034f, Alpha * .62f);

        // Soft feathered radial combiner backdrop (no hard opaque box on glass).
        using V = FVector2D;
        constexpr int32 Slices = 24;
        const V Mid(X + 94. * WS, Y);
        V Prev = Mid + V(112. * WS, 0.);
        FCanvasTriangleItem Glass(V::ZeroVector, V::ZeroVector, V::ZeroVector, GWhiteTexture);
        Glass.BlendMode = SE_BLEND_Translucent;
        Glass.TriangleList.Reserve(Slices);
        const FLinearColor Ink(.002f, .014f, .028f, Alpha * .50f), Edge(.002f, .014f, .028f, 0.f);
        for (int32 I = 1; I <= Slices; ++I)
        {
            const double A = 2. * UE_DOUBLE_PI * I / Slices;
            const V Next = Mid + V(112. * WS * FMath::Cos(A), 42. * WS * FMath::Sin(A));
            auto& T = Glass.TriangleList.AddDefaulted_GetRef();
            T.V0_Pos = Mid; T.V1_Pos = Prev; T.V2_Pos = Next;
            T.V0_UV = T.V1_UV = T.V2_UV = V::ZeroVector;
            T.V0_Color = Ink; T.V1_Color = Edge; T.V2_Color = Edge;
            Prev = Next;
        }
        Canvas->DrawItem(Glass);

        // Subtle holographic hairline underline.
        Canvas->K2_DrawLine({X + 66.f*WS, Y + 25.f*WS}, {X + 184.f*WS, Y + 25.f*WS}, 1.2f*WS, HudAccent.CopyWithNewOpacity(Alpha * .38f));

        const FVector2D DialCenter(X + 34.f * WS, Y);
        if (bCelebrate && Age < .56)
        {
            const double T = Age / .56;
            for (int32 I = 0; I < 9; ++I)
            {
                const double A = FMath::DegreesToRadians(148. + I * 18.);
                const FVector2D D = FVector2D(FMath::Cos(A), FMath::Sin(A)) * WS;
                const double R = 30. + T * (2. - T) * (I % 2 ? 15. : 26.);
                Canvas->K2_DrawLine(DialCenter + D*R, DialCenter + D*(R + 10.*(1. - T)), 1.6f*WS, HudAccent);
            }
        }
        DrawRatingArc(Canvas, DialCenter, WS * .88f, Rating.Percent, HudAccent, Pulse);
        auto HudText = [&](const FString& Label, float Dx, float Dy, float Size, FLinearColor Color, FName Face = TEXT("Bold"))
        {
            DialText(Canvas, Car, Label, {X + Dx*WS + 1.f*WS, Y + Dy*WS + 1.f*WS}, Size*WS, Shade, Face);
            DialText(Canvas, Car, Label, {X + Dx*WS, Y + Dy*WS}, Size*WS, Color, Face);
        };
        HudText(FString::FromInt(Rating.Percent), 34.f, -2.f, 15.f + Pulse*1.4f, HudWhite, TEXT("BoldItalic"));
        HudText(TEXT("/100"), 34.f, 15.f, 7.5f, HudAccent);
        HudText(TEXT("完美度"), 94.f, -18.f, 9.5f, HudSub);
        HudText(bSliding ? TEXT("实时") : Car->IsNewDriftBest() ? TEXT("新最佳") : TEXT("结算"), 154.f, -18.f, 9.5f, HudAccent);
        if (bSliding)
        {
            const float Fraction = FMath::Clamp(float(Seconds / AApexCar::ScoreThreshold), 0.f, 1.f);
            Canvas->K2_DrawLine({X + 70.f*WS, Y + 25.f*WS}, {X + (70.f + 112.f*Fraction)*WS, Y + 25.f*WS}, 2.2f*WS, HudAccent);
            HudText(FString::Printf(TEXT("%.1f s"), FMath::FloorToDouble(Seconds*10. + 1.e-5)*.1), 94.f, 0.f, 12.f, HudWhite);
            HudText(FString::Printf(TEXT("%.0f°"), Car->DriftDegrees()), 154.f, 0.f, 12.f, HudWhite);
            const int32 Pending = Car->PendingDriftPoints();
            HudText(Pending ? FString::Printf(TEXT("预计积分 +%d"), Pending)
                : FString::Printf(TEXT("%.1f s 起分"), AApexCar::ScoreThreshold), 124.f, 15.f, 9.2f, HudAccent);
        }
        else
        {
            HudText(Rating.Tip, 124.f, 0.f, 12.f, HudAccent);
            HudText(FString::Printf(TEXT("+%d   总分 %d"), Car->DriftAward(), Car->DriftScore()), 124.f, 16.f,
                Car->DriftScore() >= 10000 ? 8.5f : 9.2f, HudWhite);
        }
        return;
    }

    const float X = Canvas->ClipX - 226.f*S + (1.f-Reveal)*228.f*S;
    const float Y = Canvas->ClipY - 245.f*S;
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

    if (State != EApexPlayState::Driving) return;
    const float Scale = FMath::Clamp(Canvas->ClipY / 820.f, 0.65f, 1.35f);
    if (Car->CurrentCameraIndex() == 1)
    {
        DrawWindshield(Car);
    }
    else
    {
        DrawRouteMinimap(Car, Scale);
        DrawOdometer(Car, Scale);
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
    if (!PC || PC->GetPlayState()!=EApexPlayState::Driving || PC->IsPaused()) return;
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

    const bool bCockpit = Car->CurrentCameraIndex() == 1;
    const float X = Canvas->ClipX - (bCockpit ? 96.f : 118.f) * S;
    const float Y = Canvas->ClipY - (bCockpit ? 40.f : 48.f) * S;
    const float HalfW = (bCockpit ? 58.f : 60.f) * S;
    const float Radius = 12.f * S;
    AddHitBox({X - HalfW, Y - Radius}, {HalfW * 2.f, Radius * 2.f}, PilotSwitch, true);

    const bool bHover = HitBoxesOver.Contains(PilotSwitch) || HitBoxesOver.Contains(PilotCluster);
    const FLinearColor Accent = PilotAccent(Car);
    const FLinearColor Glass = bHover
        ? FLinearColor(.018f, .032f, .052f, .88f)
        : FLinearColor(.008f, .016f, .030f, .74f);
    const FLinearColor Rim = Accent.CopyWithNewOpacity(bHover ? .92f : .52f);
    DrawCapsule(Canvas, {X, Y}, HalfW, Radius, Glass, Rim, (bHover ? 1.5f : 1.1f) * S);
    if (bHover)
        DrawCapsule(Canvas, {X, Y}, HalfW - 2.f*S, Radius - 2.f*S, Accent.CopyWithNewOpacity(.11f), FLinearColor::Transparent, 0.f);

    // Soft glowing status beacon on the left endcap.
    const FVector2D DotPos(X - (HalfW - 11.5f*S), Y);
    DrawDot(Canvas, DotPos, 5.2f * S, Accent.CopyWithNewOpacity(.24f));
    DrawDot(Canvas, DotPos, 2.7f * S, Accent);

    // Crisp vector typography matching the rest of the HUD.
    const FString Tag = bCockpit ? FString(TEXT("AI")) : Car->GearLabel();
    const float TagX = X - (bCockpit ? 31.f : 28.f) * S;
    DialText(Canvas, Car, Tag, {TagX, Y}, 9.2f * S, Accent, TEXT("Bold"));

    const float DivX = X - (bCockpit ? 18.f : 12.f) * S;
    DrawLine(DivX, Y - 5.5f*S, DivX, Y + 5.5f*S, FLinearColor(1.f, 1.f, 1.f, .18f), 1.f * S);

    const float ModeX = X + (bCockpit ? 10.f : 14.f) * S;
    DialText(Canvas, Car, Car->IsSportPilot() ? TEXT("高速漂移") : TEXT("巡航"),
        {ModeX, Y}, 9.4f * S, FLinearColor(.95f, .97f, 1.f, .96f), TEXT("Bold"));

    // Delicate swap chevron pair near the right endcap.
    const FLinearColor ArrowCol = Accent.CopyWithNewOpacity(bHover ? 1.f : .82f);
    for (float Side : {-1.f, 1.f})
    {
        const float TipX = X + (HalfW - 10.5f*S) + 4.f*Side*S;
        const float TipY = Y - 2.5f*Side*S;
        DrawLine(TipX - 8.f*Side*S, TipY, TipX, TipY, ArrowCol, 1.3f*S);
        DrawLine(TipX - 3.f*Side*S, TipY - 2.8f*Side*S, TipX, TipY, ArrowCol, 1.3f*S);
    }
}

void AApexHUD::DrawPanel(float X, float Y, float W, float H, float Scale)
{
    const FLinearColor Border(1.f, 1.f, 1.f, .18f);
    DrawRect(FLinearColor(.02f, .03f, .05f, .44f), X, Y, W, H);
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

    // Subtle translucent ring arc guide (no opaque backing box).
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

    // Centered bold digital speed readout with subtle shadow for bright-sky legibility.
    const FString SpeedStr = FString::FromInt(FMath::RoundToInt32(Car->SpeedKmh()));
    float W = 0.f, H = 0.f;
    UFont* LargeFont = GEngine ? GEngine->GetLargeFont() : nullptr;
    UFont* SmallFont = GEngine ? GEngine->GetSmallFont() : nullptr;

    if (LargeFont)
    {
        GetTextSize(SpeedStr, W, H, LargeFont, 2.05f * Scale);
        DrawText(SpeedStr, FLinearColor(0.f, 0.f, 0.f, 0.55f), CX - W * 0.5f + 1.5f, CY - H * 0.55f + 1.5f, LargeFont, 2.05f * Scale);
        DrawText(SpeedStr, FLinearColor(0.98f, 0.99f, 1.f, 0.96f), CX - W * 0.5f, CY - H * 0.55f, LargeFont, 2.05f * Scale);
    }

    if (SmallFont)
    {
        const FString GearUnit = Car->IsAssisted() ? FString(TEXT("KM/H")) : Car->GearLabel()+TEXT("  KM/H");
        GetTextSize(GearUnit, W, H, SmallFont, 0.95f * Scale);
        const FLinearColor GearCol = Car->IsAssisted()
            ? FLinearColor(0.84f, 0.90f, 0.96f, 0.85f)
            : FLinearColor(0.92f, 0.94f, 0.98f, 0.88f);
        DrawText(GearUnit, FLinearColor(0.f, 0.f, 0.f, 0.55f), CX - W * 0.5f + 1.f, CY + 13.f * Scale + 1.f, SmallFont, 0.95f * Scale);
        DrawText(GearUnit, GearCol, CX - W * 0.5f, CY + 13.f * Scale, SmallFont, 0.95f * Scale);

        // Ultra-subtle micro hint below gauge.
        const bool bMuted = PC && PC->IsAudioMuted();
        const FString Hint = FString(bMuted?TEXT("MUTED  |  "):TEXT(""))+GetDefault<UApexPreferences>()->KeyLabel("PauseMenu");
        GetTextSize(Hint, W, H, SmallFont, 0.72f * Scale);
        DrawText(Hint, FLinearColor(0.84f, 0.88f, 0.94f, 0.50f), CX - W * 0.5f, CY + (Car->IsAssisted() ? 74.f : 57.f) * Scale, SmallFont, 0.72f * Scale);
    }
}

void AApexHUD::DrawOdometer(const AApexCar* Car, float Scale)
{
    const float OdoX = 200.f * Scale, OdoY = 20.f * Scale;
    const float OdoH = 72.f * Scale;
    DrawPanel(OdoX, OdoY, 152.f * Scale, OdoH, Scale);
    DrawCorner(OdoX, OdoY+OdoH, 10.f, -10.f, Scale);

    UFont* SmallFont = GEngine ? GEngine->GetSmallFont() : nullptr;
    UFont* LargeFont = GEngine ? GEngine->GetLargeFont() : nullptr;

    if (SmallFont)
    {
        const FString Label = TEXT("TOTAL  \u603B\u91CC\u7A0B");
        DrawText(Label, FLinearColor(0.88f, 0.92f, 0.97f, 0.78f), OdoX + 9.f * Scale, OdoY + 6.f * Scale, SmallFont, 0.72f * Scale);
    }

    const FString OdoStr = FString::Printf(TEXT("%.2f KM"), Car->TotalKm());
    if (LargeFont)
    {
        DrawText(OdoStr, FLinearColor(0.f, 0.f, 0.f, 0.55f), OdoX + 9.f * Scale + 1.5f, OdoY + 25.f * Scale + 1.5f, LargeFont, 1.25f * Scale);
        DrawText(OdoStr, FLinearColor(1.0f, 0.64f, 0.18f, 0.98f), OdoX + 9.f * Scale, OdoY + 25.f * Scale, LargeFont, 1.25f * Scale);
    }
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
    const FLinearColor Amber(1.f,.64f,.13f,.99f);
    const auto Turn=ApexRouteMap::UpcomingTurn(Car->RoadStation());
    const bool bClose=Turn.Direction!=0 && Turn.Metres<60;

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
    const FLinearColor Cue=bClose ? Amber : Ice;
    const double D=Turn.Direction;
    const V Arrow(109.,-75.);
    for (int32 Pass=0;Pass<2;++Pass)
    {
        const FLinearColor Color=Pass ? Cue : Shade;
        const float Width=Pass ? 4.f : 7.f;
        const V Tip=Arrow+V(D*12.,-10.);
        const V Elbow=Arrow+V(-D*8.,-10.);
        Stroke(Elbow,Arrow+V(-D*8.,10.),Width,Color);
        if (D!=0.) Stroke(Elbow,Tip,Width,Color);
        for (double Side : {-1.,1.})
            Stroke(Tip,Tip+(D==0. ? V(Side*8.,8.) : V(-D*8.,Side*8.)),Width,Color);
    }
    Canvas->DrawItem(Glass);

    if (!GEngine) return;
    auto Label=[&](const FString& Value,float Y,UFont* Font,float Size,FLinearColor Color)
    {
        if (!Font) return;
        float W=0.f,H=0.f;
        GetTextSize(Value,W,H,Font,Size*S);
        const float X=EyeX+109.f*S-W*.5f, Top=EyeY+Y*S-H*.5f;
        for (V Offset : {V(-1.,0.),V(1.,0.),V(0.,-1.),V(0.,1.5)})
            DrawText(Value,Shade,X+float(Offset.X)*S,Top+float(Offset.Y)*S,Font,Size*S);
        DrawText(Value,Color,X,Top,Font,Size*S);
    };
    const FString Instruction=Turn.Direction==0 ? TEXT("直行") : Turn.Metres==0 ?
        (Turn.Direction<0 ? TEXT("左弯") : TEXT("右弯")) : FString::Printf(TEXT("%d m"),Turn.Metres);
    Label(Instruction,-47.f,GEngine->GetLargeFont(),1.45f,Cue);
    const double Station=AApexPlayerController::DisplayStationCm(Car->RoadStation());
    const int32 Region=ApexRegions::Index(Station);
    Label(FString::Printf(TEXT("%02d  %s"),Region+1,ApexRegions::Name(Region)),-21.f,GEngine->GetSmallFont(),1.06f,Cyan);
    Label(FString::Printf(TEXT("%.2f KM"),Station*.00001),-3.f,GEngine->GetSmallFont(),.95f,Ice);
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

    // Minimal header strip inside top of minimap card.
    UFont* SmallFont = GEngine ? GEngine->GetSmallFont() : nullptr;
    if (SmallFont)
    {
        const double Station = AApexPlayerController::DisplayStationCm(Car->RoadStation());
        const int32 Region = ApexRegions::Index(Station);
        const FString Header = FString::Printf(TEXT("%02d  %s"), Region + 1, ApexRegions::Name(Region));
        const FString Distance = FString::Printf(TEXT("%.2f KM"), Station * .00001);
        float W = 0.f, H = 0.f;
        GetTextSize(Distance, W, H, SmallFont, .80f * Scale);
        DrawText(Header, FLinearColor::White, MapX + 9.f * Scale, MapY + 5.f * Scale, SmallFont, .84f * Scale);
        DrawText(Distance, FLinearColor(1.f, .72f, .36f), MapX + MapW - W - 9.f * Scale, MapY + 5.f * Scale, SmallFont, .80f * Scale);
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

    if (SmallFont)
    {
        const FString Caption = Car->ModelName().ToUpper();
        DrawText(Caption, FLinearColor(0.f, 0.f, 0.f, 0.55f), MapX + 3.f * Scale, MapY + MapH + 7.f * Scale, SmallFont, 0.78f * Scale);
        DrawText(Caption, FLinearColor(0.92f, 0.95f, 0.99f, 0.78f), MapX + 2.f * Scale, MapY + MapH + 6.f * Scale, SmallFont, 0.78f * Scale);
        if (Car->IsFallback())
        {
            DrawText(TEXT("Vehicle mesh missing"), FLinearColor::Yellow, MapX + 2.f * Scale, MapY + MapH + 22.f * Scale, SmallFont, 0.80f * Scale);
        }
    }
}

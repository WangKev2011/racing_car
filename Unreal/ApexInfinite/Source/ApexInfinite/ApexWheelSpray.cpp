#include "ApexWheelSpray.h"
#include "ApexCar.h"
#include "ApexEffectGeometry.h"
#include "ApexRegions.h"
#include "ApexWetland.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr int32 SpraySection = 1;

// Mirror the analytic puddle lobes in import_regions.py. The shader's tiny
// texture-driven shoreline breakup is averaged over the tire contact patch.
double PuddleDepth(double StationCm, double LateralCm)
{
    const double St = ApexPath::NormalizeStation(StationCm) * .01;
    const double K = FMath::FloorToDouble((St - 6994.) / 81. + .5);
    const double Y = St - (6994. + 81. * K) - (FMath::Frac((K + 1.) * .41521 + .112) - .5) * 28.;
    if (FMath::Abs(Y) > 8.) return 0.;
    const double XSeed = FMath::Frac((K + 1.) * .69273 + .913), ZSeed = FMath::Frac((K + 1.) * .75683 + .115);
    const double X = LateralCm * .01 - (XSeed - .5) * 2. + .17 * FMath::Sin(Y * 1.8) + .12 * FMath::Cos(Y * 3.9) + Y * (ZSeed - .5) * .38;
    const double U = X / (.53 + .56 * ZSeed), V = Y / (2.4 + 3.95 * XSeed);
    const double Rim = FMath::Sqrt(FMath::Min(U * U + V * V, FMath::Square((U - .78) * 1.84) + FMath::Square((V + .36) * 1.44)))
        + .13 * FMath::Sin(X * 4.6 + Y);
    return 1. - FMath::SmoothStep(.54, 1.05, Rim);
}

// Compute 3D rotated tangent basis for true tumbling leaves and angular clods.
void BuildTumbleFrame(const FVector& SeedAxisA, const FVector& SeedAxisB, double AngleA, double AngleB,
    FVector& OutForward, FVector& OutRight, FVector& OutNormal)
{
    double SinA = 0., CosA = 1., SinB = 0., CosB = 1.;
    FMath::SinCos(&SinA, &CosA, AngleA);
    FMath::SinCos(&SinB, &CosB, AngleB);
    const FVector A = SeedAxisA.GetSafeNormal();
    const FVector B = (SeedAxisB - A * FVector::DotProduct(SeedAxisB, A)).GetSafeNormal();
    const FVector C = FVector::CrossProduct(A, B).GetSafeNormal();
    OutForward = (A * CosA + B * SinA).GetSafeNormal();
    const FVector TempRight = (-A * SinA + B * CosA).GetSafeNormal();
    OutRight = (TempRight * CosB + C * SinB).GetSafeNormal();
    OutNormal = FVector::CrossProduct(OutForward, OutRight).GetSafeNormal();
}
}

void FApexWheelSpray::Initialize(UProceduralMeshComponent& Mesh)
{
    Positions.SetNumZeroed(TotalQuads * 4);
    Colors.SetNumZeroed(TotalQuads * 4);
    TArray<FVector2D> UV;
    TArray<int32> Indices;
    UV.Reserve(TotalQuads * 4);
    Indices.Reserve(TotalQuads * 6);

    for (int32 Q = 0; Q < TotalQuads; ++Q)
    {
        const int32 Base = Q * 4;
        if (Q < WaterSlots)
        {
            // Soft-core droplet/streak UV inside M_TireMist radial falloff.
            constexpr double Lo = 0.;
            constexpr double Hi = 1.0 - Lo;
            UV.Append({FVector2D(Lo, Lo), FVector2D(Hi, Lo), FVector2D(Hi, Hi), FVector2D(Lo, Hi)});
        }
        else
        {
            const int32 FragLocal = Q - WaterSlots;
            // Primary quad (even): crisp dense core for angular clods/leaves/snow chunks.
            // Secondary quad (odd): crisp for folded leaf/clod facet, slightly softer for snow wisp.
            const double Lo = (FragLocal % 2 == 0) ? 0.39 : 0.33;
            const double Hi = 1.0 - Lo;
            UV.Append({FVector2D(Lo, Lo), FVector2D(Hi, Lo), FVector2D(Hi, Hi), FVector2D(Lo, Hi)});
        }
        Indices.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
    }

    Mesh.SetMaterial(SpraySection, Mesh.GetMaterial(0));
    Mesh.CreateMeshSection(SpraySection, Positions, Indices, {}, UV, Colors, {}, false);
}

void FApexWheelSpray::Reset(UProceduralMeshComponent& Mesh)
{
    if (Active) Mesh.SetMeshSectionVisible(SpraySection, false);
    if (bSeeded || Active)
    {
        for (auto& D : WaterDrops) D.Age = -1.f;
        for (auto& F : Fragments) F.Age = -1.f;
        for (auto& C : Carry) C = 0.f;
    }
    Active = ActiveWater = NextWater = NextFragment = Emitted = 0;
    FragmentCarry = 0.f;
    bSeeded = false;
}

void FApexWheelSpray::EmitFragments(const FVector* Patch, const FVector& Forward, const FVector& Side,
    double Station, float Dt, float Speed, float Kick, bool bSnow, float WheelRadius)
{
    // Scale fragment rate by both tire slip/kick and rolling speed so spinning tires
    // visibly eject snow chunks, mud clods, and torn verge foliage along the tread arc.
    const float SpeedNorm = FMath::SmoothStep(180.f, 2400.f, Speed);
    const float EffectiveKick = bSnow ? FMath::Max(Kick, SpeedNorm * 0.46f) : Kick;
    if (EffectiveKick <= 0.01f)
    {
        FragmentCarry = 0.f;
        return;
    }

    const float Events = Dt * EffectiveKick * (bSnow ? 118.f : 155.f);
    FragmentCarry += Events;
    if (FragmentCarry < 1.f) return;

    const auto Frame = ApexPath::FrameAt(Station);
    const double Verge = ApexRegions::HalfWidthCm(Station) - 68.;
    const double RimR = FMath::Clamp(double(WheelRadius), 28., 44.);
    const double TreadSpeed = FMath::Clamp(double(Speed), 320., 3400.);

    while (FragmentCarry >= 1.f)
    {
        FragmentCarry -= 1.f;
        const float T = FMath::Clamp(1.f - FragmentCarry / FMath::Max(Events, 1e-4f), 0.f, 1.f);
        for (int32 W = 2; W <= 3; ++W)
        {
            FDrop& D = Fragments[NextFragment];
            NextFragment = (NextFragment + 1) % FragmentSlots;

            const FVector Out = (W == 2) ? -Side : Side;
            const FVector BasePatch = FMath::Lerp(Last[W], Patch[W], double(T));
            const double Lateral = FMath::Abs(FVector::DotProduct(BasePatch - Frame.Center, Frame.Right));
            const bool bOnVerge = Lateral > Verge;

            // Choose fragment species from local surface: snow chunks, wet clods, torn leaves, or verge grass.
            if (bSnow)
            {
                D.Kind = EKind::Snow;
            }
            else
            {
                const float Roll = Rand.FRand();
                if (bOnVerge && Roll < 0.24f) D.Kind = EKind::Grass;
                else if (Roll < (bOnVerge ? 0.56f : 0.11f)) D.Kind = EKind::Leaf;
                else D.Kind = EKind::Clod;
            }

            // Release point wraps realistically around the rear lower-to-mid spinning tire tread arc.
            const double ReleaseRad = FMath::DegreesToRadians(double(Rand.FRandRange(10.f, 44.f)));
            double SinR = 0., CosR = 1.;
            FMath::SinCos(&SinR, &CosR, ReleaseRad);
            const double TreadOffsetY = Rand.FRandRange(-11.5f, 11.5f);
            D.P = BasePatch - Forward * (RimR * SinR + 4.) + Out * TreadOffsetY + FVector::UpVector * (RimR * (1. - CosR) + 2.5);
            D.Ground = BasePatch.Z;
            D.Wheel = uint8(W);
            D.Age = -T * Dt;
            D.Tone = Rand.FRand();
            D.FlutterPhase = Rand.FRandRange(0.f, float(UE_TWO_PI));

            // True tire-tangent ejection: predominantly backward & upward off the spinning rear tread,
            // with restrained outward spray proportional to slip/kick rather than random sideways scatter.
            const FVector TangentDir = (-Forward * CosR + FVector::UpVector * SinR).GetSafeNormal();
            const double LaunchMag = TreadSpeed * Rand.FRandRange(0.24f, 0.56f) * (0.58 + 0.52 * EffectiveKick);
            const double OutSpray = Rand.FRandRange(22.f, 165.f) * (0.45 + 0.75 * EffectiveKick);
            const double ExtraLift = Rand.FRandRange(65.f, 210.f) * (0.55 + 0.45 * EffectiveKick);

            D.V = TangentDir * LaunchMag + Out * OutSpray + FVector::UpVector * ExtraLift;

            // Random 3D tumble orientation frame.
            const FVector RandDir = FVector(Rand.FRandRange(-1.f, 1.f), Rand.FRandRange(-1.f, 1.f), Rand.FRandRange(-1.f, 1.f)).GetSafeNormal();
            D.AxisA = RandDir.IsNearlyZero() ? Forward : RandDir;
            D.AxisB = FVector::CrossProduct(D.AxisA, FMath::Abs(D.AxisA.Z) < 0.9 ? FVector::UpVector : Forward).GetSafeNormal();

            if (D.Kind == EKind::Leaf)
            {
                D.Size = Rand.FRandRange(3.5f, 7.8f);
                D.Drag = Rand.FRandRange(2.9f, 4.4f);      // High drag: leaves brake rapidly and hang in the wake!
                D.Spin = Rand.FRandRange(6.5f, 14.5f) * (Rand.FRand() < 0.5f ? -1.f : 1.f);
                D.FlutterAmp = Rand.FRandRange(38.f, 88.f);
                D.Life = Rand.FRandRange(0.75f, 1.45f);
                D.V *= 0.84;
                D.V.Z *= 0.72;
            }
            else if (D.Kind == EKind::Grass)
            {
                D.Size = Rand.FRandRange(5.5f, 10.5f);
                D.Drag = Rand.FRandRange(2.4f, 3.8f);
                D.Spin = Rand.FRandRange(9.f, 18.f) * (Rand.FRand() < 0.5f ? -1.f : 1.f);
                D.FlutterAmp = Rand.FRandRange(24.f, 56.f);
                D.Life = Rand.FRandRange(0.55f, 1.05f);
                D.V *= 0.90;
            }
            else if (D.Kind == EKind::Snow)
            {
                D.Size = Rand.FRandRange(0.7f, 3.0f);
                D.Drag = Rand.FRandRange(1.1f, 2.2f);
                D.Spin = Rand.FRandRange(5.f, 12.f) * (Rand.FRand() < 0.5f ? -1.f : 1.f);
                D.FlutterAmp = Rand.FRandRange(8.f, 22.f);
                D.Life = Rand.FRandRange(0.42f, 0.88f);
            }
            else // Heavy wet mud clod
            {
                D.Size = Rand.FRandRange(0.75f, 3.35f);
                D.Drag = Rand.FRandRange(0.22f, 0.55f);    // Heavy clods fly cleanly on tight parabolic arcs.
                D.Spin = Rand.FRandRange(8.f, 17.f) * (Rand.FRand() < 0.5f ? -1.f : 1.f);
                D.FlutterAmp = 0.f;
                D.Life = Rand.FRandRange(0.45f, 0.95f);
            }
        }
    }
}

// Release droplets in world space. The squeeze jet leaves the shoulder of
// the contact patch; water lifted by the tread leaves behind the wheel.
void FApexWheelSpray::EmitWater(const FVector& Contact, const FVector& Travel, const FVector& Out,
    double Surface, double RimRadius, float Power, float Mud, float Age, bool bRear)
{
    auto& D = WaterDrops[NextWater];
    NextWater = (NextWater + 1) % WaterSlots;
    ++Emitted;
    D.Ground = Surface;
    D.Age = Age;
    D.Energy = Power;
    D.Tone = Rand.FRand();
    D.Mud = FMath::Clamp(Mud + Rand.FRandRange(-.13f,.22f),0.f,.95f);
    const bool bSideJet = Rand.FRand() < (bRear ? .47f : .81f);
    D.bMist = Rand.FRand() < .24f;
    D.Drag = D.bMist ? Rand.FRandRange(4.f,6.f) : Rand.FRandRange(1.05f,3.2f);
    D.Life = D.bMist ? Rand.FRandRange(.16f,.32f) : Rand.FRandRange(.32f,.62f);
    D.Size = D.bMist ? Rand.FRandRange(8.f,16.f) : Rand.FRandRange(.68f,1.72f);
    const FVector Along = Travel.GetSafeNormal2D();
    const double Speed = FMath::Min(Travel.Size2D(),3500.);
    if (bSideJet)
    {
        // Fast low fan with occasional finer, higher beads at its crest.
        const double Reach = Rand.FRandRange(.42f,1.f);
        D.P = Contact + Out * Rand.FRandRange(10.f,16.f) + Along * Rand.FRandRange(-7.f,9.f);
        D.P.Z = Surface + Rand.FRandRange(1.4f,4.2f);
        D.V = Along * (Speed * Rand.FRandRange(.22f,.67f))
            + Out * (Reach * Power * (475. + Speed*.17))
            + FVector::UpVector * (Power * (65. + Rand.FRandRange(55.f,346.f)*(1.32-.52*Reach)));
    }
    else
    {
        const double Angle = Rand.FRandRange(.09f,.53f);
        double SinR, CosR;
        FMath::SinCos(&SinR, &CosR, Angle);
        D.P = Contact - Along * (RimRadius*SinR + 3.) + Out * Rand.FRandRange(-8.f,14.f);
        D.P.Z = Surface + 1.8 + RimRadius*(1.-CosR);
        // The contact point is nearly stationary relative to the road.
        // Subtract tread speed from hub speed before applying air drag.
        const double Tread = Speed * Rand.FRandRange(.78f,1.08f);
        D.V = Along * (Speed-Tread*CosR) + Out * (Rand.FRandRange(-80.f,260.f)*Power)
            + FVector::UpVector * (Power * FMath::Min(525.,75. + Tread*SinR*.54));
    }
    if (D.bMist) D.V.Z *= .69;
}

void FApexWheelSpray::DrawWater(const FTransform& View, const FVector& Anchor)
{
    const FVector Sight = View.GetUnitAxis(EAxis::X);
    const FVector Up = View.GetUnitAxis(EAxis::Z);
    for (int32 I=0; I<WaterSlots; ++I)
    {
        auto& D = WaterDrops[I];
        const int32 V = I * 4;
        auto Retire = [&]()
        {
            D.Age = -1.f;
            Positions[V] = Positions[V+1] = Positions[V+2] = Positions[V+3] = Anchor;
        };
        if (D.Age < 0.f || D.Age >= D.Life) { Retire(); continue; }
        const double Time = D.Age;
        const double Exp = FMath::Exp(-D.Drag * Time);
        const double Integral = (1.-Exp)/D.Drag;
        const double Gravity = D.bMist ? 460. : 980.;
        const FVector P = D.P + D.V*Integral - FVector::UpVector * (Gravity * (Time-Integral)/D.Drag);
        const double Height = P.Z-D.Ground;
        if (Height <= .4) { Retire(); continue; }
        const FVector Velocity = D.V*Exp - FVector::UpVector*(Gravity*Integral);
        const FVector ScreenV = FVector::VectorPlaneProject(Velocity, Sight);
        const FVector Axis = ScreenV.GetSafeNormal(1.e-5,Up);
        const FVector Across = FVector::CrossProduct(Axis,Sight);
        const float T = D.Age / D.Life;
        const float NearFade = float(FMath::SmoothStep(60.,225.,(P-View.GetLocation())|Sight));
        const float Fade = NearFade * (1.f-FMath::SmoothStep(.48f,1.f,T)) *
            float(FMath::SmoothStep(.4,3.,Height)) * (.32f+.68f*D.Energy);
        const double Radius = D.bMist ? D.Size*(.64+1.26*T) : D.Size;
        const double Stretch = D.bMist ? Radius*1.25 : Radius + FMath::Min(3.6,ScreenV.Size()*.0045);
        const FVector Cross = Across * Radius;
        const FVector Long = Axis * Stretch;
        Positions[V]   = P-Cross-Long;
        Positions[V+1] = P+Cross-Long;
        Positions[V+2] = P+Cross+Long;
        Positions[V+3] = P-Cross+Long;
        const FLinearColor Water = FMath::Lerp(FLinearColor(.27f,.33f,.35f),FLinearColor(.88f,.93f,.96f),D.Tone);
        const FLinearColor Color = FMath::Lerp(Water,FLinearColor(.20f,.129f,.073f),D.Mud);
        const float Alpha = Fade * (D.bMist ? .22f : .92f);
        Colors[V] = Colors[V+1] = ApexFX::ToTranslucentColor(Color*.74f,Alpha*(D.bMist ? .65f : .34f));
        Colors[V+2] = Colors[V+3] = ApexFX::ToTranslucentColor(Color,Alpha);
        ++ActiveWater;
    }
    Active += ActiveWater;
}

void FApexWheelSpray::Update(UProceduralMeshComponent& Mesh, const AApexCar& Car, float Dt, float Speed,
    const FVector& Left, const FVector& Right, const FTransform& View, bool bSnow, float Kick)
{
    const double S = Car.RoadStation();
    const FVector Forward = Car.GetActorForwardVector().GetSafeNormal2D();
    const FVector Side = Car.GetActorRightVector().GetSafeNormal2D();
    const FVector Front = Car.GetActorLocation() + Car.GetActorForwardVector() * Car.FrontAxleX();
    const FVector Half = Car.GetActorRightVector() * Car.FrontHalfTrack();
    const FVector Patch[] = {Front - Half, Front + Half, Left, Right};

    if (bSeeded && (FMath::Abs(S - LastS) > 2200. || FVector::DistSquared2D(Left, Last[2]) > 2000. * 2000.))
    {
        Reset(Mesh);
    }

    const int32 Before = Emitted;
    const int32 OldFragment = NextFragment;
    if (bSeeded && (Kick > 0.f || (bSnow && Speed > 220.f)))
    {
        EmitFragments(Patch, Forward, Side, S, Dt, Speed, Kick, bSnow, Car.WheelRadius());
    }
    else
    {
        FragmentCarry = 0.f;
    }

    // Older drops continue ballistically after the last wet patch. There is
    // no wheel-attached mesh to follow the car onto dry ground.
    if (ActiveWater)
        for (auto& D : WaterDrops) if (D.Age >= 0.f) D.Age += Dt;
    const float Force = FMath::SmoothStep(60.f,2250.f,Speed);
    const double Dist = bSeeded ? FVector::Dist2D(Left,Last[2]) : 0.;
    const int32 Steps = (!bSnow && bSeeded && Force > 0.f && Dt > 0.f && Dist > .001)
        ? FMath::Clamp(FMath::CeilToInt(Dist / 18.),1,96) : 0;
    const double RimR = FMath::Clamp(double(Car.WheelRadius()),28.,44.);
    for (int32 I=0; I<Steps; ++I)
    {
        const double Mid = (I+.5)/Steps;
        const double Hint = FMath::Lerp(LastS,S,Mid);
        const auto Frame = ApexPath::FrameAt(Hint);
        const FVector Along(Frame.Right.Y,-Frame.Right.X,0.);
        for (int32 W=0; W<4; ++W)
        {
            const FVector Delta = Patch[W]-Last[W];
            const FVector Offset = Last[W]+Delta*Mid-Frame.Center;
            const double Lat = Offset|Frame.Right;
            const double Station = Hint + (Offset|Along);
            const bool OnTrack = FMath::Abs(Lat) <= ApexRegions::HalfWidthCm(Station);
            const float Depth = float(OnTrack ? PuddleDepth(Station,Lat) :
                ApexWetland::Sample(Station,Lat<0. ? -1. : 1.).Depth(Lat));
            if (Depth<.02f || FMath::Abs(Offset.Z)>22.)
            {
                Carry[W] = 0.f;
                continue;
            }
            const double Surface = Frame.Center.Z + (OnTrack ? 0. : ApexWetland::SurfaceZ);
            const float Power = FMath::Sqrt(Force*Depth);
            const FVector Out = (W%2) ? Side : -Side;
            const FVector Travel = Delta.GetSafeNormal2D()*double(Speed);
            const float Mud = (OnTrack ? .24f : .12f) + (W>=2 ? Kick*.43f : 0.f);
            const float Events = (Dt/Steps)*Power*(W<2 ? 680.f : 590.f);
            Carry[W] += Events;
            // Distribute births over the path, not all at this frame's endpoint.
            while (Carry[W] >= 1.f)
            {
                Carry[W] -= 1.f;
                const double T = (I+FMath::Clamp(1.-Carry[W]/Events,0.,1.))/Steps;
                EmitWater(Last[W]+Delta*T,Travel,Out,Surface,RimR,Power,Mud,float((1.-T)*Dt),W>=2);
            }
        }
    }
    for (int32 I=0; I<4; ++I) Last[I] = Patch[I];
    LastS = S;
    bSeeded = true;
    if (!Active && Emitted == Before && OldFragment == NextFragment) return;
    if (Positions.IsEmpty()) Initialize(Mesh);

    const FVector ViewForward = View.GetUnitAxis(EAxis::X);
    const FVector ViewSide = View.GetUnitAxis(EAxis::Y);
    const FVector ViewUp = View.GetUnitAxis(EAxis::Z);
    const bool bWasActive = Active > 0;
    Active = ActiveWater = 0;
    DrawWater(View,Left);

    // 2-quad ballistic fragments: jagged mud clods, folded leaves and snow.
    const int32 FragQuadBase = WaterSlots;
    const FVector SunDir = FVector(-0.35, 0.25, 0.90).GetSafeNormal();
    for (int32 I = 0; I < FragmentSlots; ++I)
    {
        FDrop& D = Fragments[I];
        const int32 Q0 = FragQuadBase + I * 2;
        const int32 V0 = Q0 * 4;
        const int32 V1 = (Q0 + 1) * 4;
        if (D.Age < -.5f)
        {
            Positions[V0] = Positions[V0 + 1] = Positions[V0 + 2] = Positions[V0 + 3] = Left;
            Positions[V1] = Positions[V1 + 1] = Positions[V1 + 2] = Positions[V1 + 3] = Left;
            continue;
        }

        D.Age += Dt;
        const double A = FMath::Max(0., double(D.Age));
        const bool bLeaf = D.Kind == EKind::Leaf;
        const bool bGrass = D.Kind == EKind::Grass;
        const bool bFoliage = bLeaf || bGrass;
        const bool bSnowChunk = D.Kind == EKind::Snow;

        const double Gravity = bLeaf ? 290. : bGrass ? 380. : bSnowChunk ? 760. : 980.;
        const double K = FMath::Max(0.08, double(D.Drag));
        const double ExpTerm = FMath::Exp(-K * A);
        const double DragInt = (1. - ExpTerm) / K;

        FVector Center = D.P + D.V * DragInt - FVector::UpVector * ((Gravity / K) * (A - DragInt));
        const FVector CurVel = D.V * ExpTerm - FVector::UpVector * ((Gravity / K) * (1. - ExpTerm));

        // Foliage catches aerodynamic flutter & car rear-wake vortex swirl as it slows down.
        if (bFoliage)
        {
            const double FlutterT = A * (bLeaf ? 7.5 : 10.5) + double(D.FlutterPhase);
            const FVector Inward = (D.Wheel == 2) ? Side : -Side;
            const double WakePull = FMath::SmoothStep(0.08, 0.55, A) * 28.;
            Center += Side * (FMath::Sin(FlutterT) * double(D.FlutterAmp) * FMath::Min(1., A * 2.2))
                + FVector::UpVector * (FMath::Cos(FlutterT * 1.4) * double(D.FlutterAmp) * 0.24)
                + Inward * WakePull;
        }

        if (A >= double(D.Life) || Center.Z < D.Ground - 8.)
        {
            D.Age = -1.f;
            Positions[V0] = Positions[V0 + 1] = Positions[V0 + 2] = Positions[V0 + 3] = Left;
            Positions[V1] = Positions[V1 + 1] = Positions[V1 + 2] = Positions[V1 + 3] = Left;
            continue;
        }

        const double LifeFade = FMath::Min(1., (double(D.Life) - A) * 7.5);
        const double Size = double(D.Size) * (0.45 + 0.55 * LifeFade);

        FVector Fwd3, Right3, Norm3;
        BuildTumbleFrame(D.AxisA, D.AxisB, double(D.FlutterPhase) + A * double(D.Spin),
            double(D.FlutterPhase) * 1.7 + A * double(D.Spin) * 0.63, Fwd3, Right3, Norm3);

        const float SunDot = float(FMath::Abs(FVector::DotProduct(Norm3, SunDir)));
        const float Shade = 0.22f + 0.78f * SunDot;

        if (bLeaf)
        {
            // True 3D folded two-lobe broadleaf / rainforest leaf silhouette along midrib.
            const FVector BasePt = Center - Fwd3 * (Size * 0.62);
            const FVector MidPt = Center + Fwd3 * (Size * 0.08) - Norm3 * (Size * 0.08);
            const FVector TipPt = Center + Fwd3 * (Size * 0.78) + Norm3 * (Size * 0.10);
            const FVector LobeL = Center + Fwd3 * (Size * 0.04) - Right3 * (Size * 0.46) + Norm3 * (Size * 0.24);
            const FVector LobeR = Center + Fwd3 * (Size * 0.04) + Right3 * (Size * 0.46) + Norm3 * (Size * 0.22);

            Positions[V0] = BasePt;
            Positions[V0 + 1] = MidPt;
            Positions[V0 + 2] = TipPt;
            Positions[V0 + 3] = LobeL;

            Positions[V1] = BasePt;
            Positions[V1 + 1] = LobeR;
            Positions[V1 + 2] = TipPt;
            Positions[V1 + 3] = MidPt;

            // Varied natural rainforest leaf palette: emerald, wet dark olive, and muddy fallen ochre-green.
            FLinearColor LeafDark, LeafLit;
            if (D.Tone < 0.45f)
            {
                LeafDark = FLinearColor(0.03f, 0.11f, 0.02f);
                LeafLit = FLinearColor(0.16f, 0.36f, 0.07f);
            }
            else if (D.Tone < 0.78f)
            {
                LeafDark = FLinearColor(0.04f, 0.09f, 0.02f);
                LeafLit = FLinearColor(0.24f, 0.33f, 0.08f);
            }
            else
            {
                LeafDark = FLinearColor(0.09f, 0.06f, 0.02f);
                LeafLit = FLinearColor(0.32f, 0.23f, 0.08f);
            }

            const float Alpha = float(FMath::Min(1., LifeFade * 1.4));
            const FColor CMid = ApexFX::ShadeTranslucent(LeafDark, LeafLit, Shade * 0.95f, Alpha);
            const FColor CLobeL = ApexFX::ShadeTranslucent(LeafDark, LeafLit, FMath::Clamp(Shade + 0.18f, 0.f, 1.f), Alpha);
            const FColor CLobeR = ApexFX::ShadeTranslucent(LeafDark, LeafLit, FMath::Clamp(Shade - 0.16f, 0.f, 1.f), Alpha);
            const FColor CTip = ApexFX::ShadeTranslucent(LeafDark, LeafLit, FMath::Clamp(Shade + 0.10f, 0.f, 1.f), Alpha);

            Colors[V0] = CMid; Colors[V0 + 1] = CMid; Colors[V0 + 2] = CTip; Colors[V0 + 3] = CLobeL;
            Colors[V1] = CMid; Colors[V1 + 1] = CLobeR; Colors[V1 + 2] = CTip; Colors[V1 + 3] = CMid;
        }
        else if (bGrass)
        {
            // Bent 2-segment torn grass blade tumbling through the air.
            const FVector RootPt = Center - Fwd3 * (Size * 0.85);
            const FVector MidPt = Center + Norm3 * (Size * 0.12);
            const FVector TipPt = Center + Fwd3 * (Size * 0.90) - Norm3 * (Size * 0.22);
            const FVector WRoot = Right3 * (Size * 0.13);
            const FVector WMid = Right3 * (Size * 0.10);
            const FVector WTip = Right3 * (Size * 0.025);

            Positions[V0] = RootPt - WRoot;
            Positions[V0 + 1] = RootPt + WRoot;
            Positions[V0 + 2] = MidPt + WMid;
            Positions[V0 + 3] = MidPt - WMid;

            Positions[V1] = MidPt - WMid;
            Positions[V1 + 1] = MidPt + WMid;
            Positions[V1 + 2] = TipPt + WTip;
            Positions[V1 + 3] = TipPt - WTip;

            const FLinearColor DarkGrass(0.03f, 0.10f, 0.02f);
            const FLinearColor LitGrass(0.20f, 0.42f, 0.09f);
            const float Alpha = float(FMath::Min(1., LifeFade * 1.4));
            const FColor CBase = ApexFX::ShadeTranslucent(DarkGrass, LitGrass, Shade * 0.65f, Alpha);
            const FColor CMid = ApexFX::ShadeTranslucent(DarkGrass, LitGrass, Shade, Alpha);
            const FColor CTip = ApexFX::ShadeTranslucent(DarkGrass, LitGrass, FMath::Clamp(Shade + 0.22f, 0.f, 1.f), Alpha);

            Colors[V0] = CBase; Colors[V0 + 1] = CBase; Colors[V0 + 2] = CMid; Colors[V0 + 3] = CMid;
            Colors[V1] = CMid; Colors[V1 + 1] = CMid; Colors[V1 + 2] = CTip; Colors[V1 + 3] = CTip;
        }
        else if (bSnowChunk)
        {
            // Quad 0: Irregular crystalline snow clod; Quad 1: Companion sheared powder wisp trailing behind velocity!
            const FVector AxisA = (ViewSide * FVector::DotProduct(Fwd3, ViewSide) + ViewUp * FVector::DotProduct(Fwd3, ViewUp)).GetSafeNormal();
            const FVector AxisB = FVector::CrossProduct(AxisA.IsNearlyZero() ? ViewSide : AxisA, ViewForward).GetSafeNormal();
            const FVector U0 = (AxisA.IsNearlyZero() ? ViewSide : AxisA) * (Size * 0.95);
            const FVector W0 = AxisB * (Size * (0.62 + 0.28 * D.Tone));

            Positions[V0] = Center - U0 * 0.85 - W0 * 0.45;
            Positions[V0 + 1] = Center + U0 * 0.45 - W0 * 0.92;
            Positions[V0 + 2] = Center + U0 * 1.05 + W0 * 0.58;
            Positions[V0 + 3] = Center - U0 * 0.42 + W0 * 0.88;

            const float Alpha = float(LifeFade);
            const FColor SnowLit = ApexFX::ToTranslucentColor(FLinearColor(0.92f, 0.96f, 1.00f), Alpha);
            const FColor SnowShadow = ApexFX::ToTranslucentColor(FLinearColor(0.50f, 0.66f, 0.80f), Alpha);
            Colors[V0] = SnowShadow; Colors[V0 + 1] = SnowShadow;
            Colors[V0 + 2] = SnowLit; Colors[V0 + 3] = SnowLit;

            // Trailing velocity-sheared powder smear behind the flying snow chunk.
            const FVector VelDir = CurVel.GetSafeNormal();
            const FVector TrailAxis = (ViewSide * FVector::DotProduct(VelDir, ViewSide) + ViewUp * FVector::DotProduct(VelDir, ViewUp)).GetSafeNormal();
            const FVector TAxis = TrailAxis.IsNearlyZero() ? ViewSide : TrailAxis;
            const FVector TCross = FVector::CrossProduct(TAxis, ViewForward).GetSafeNormal();
            const double TrailLen = Size * 2.4 + FMath::Min(14., CurVel.Size() * 0.014);
            const FVector TailCenter = Center - VelDir * (TrailLen * 0.45);
            Positions[V1] = TailCenter - TAxis * (TrailLen * 0.65) - TCross * (Size * 1.15);
            Positions[V1 + 1] = TailCenter - TAxis * (TrailLen * 0.65) + TCross * (Size * 1.15);
            Positions[V1 + 2] = Center + TAxis * (Size * 0.4) + TCross * (Size * 0.65);
            Positions[V1 + 3] = Center + TAxis * (Size * 0.4) - TCross * (Size * 0.65);

            const FColor WispHead = ApexFX::ToTranslucentColor(FLinearColor(0.84f, 0.91f, 0.97f), 0.34f * Alpha);
            const FColor WispTail = ApexFX::ToTranslucentColor(FLinearColor(0.68f, 0.79f, 0.89f), 0.04f * Alpha);
            Colors[V1] = WispTail; Colors[V1 + 1] = WispTail;
            Colors[V1 + 2] = WispHead; Colors[V1 + 3] = WispHead;
        }
        else
        {
            // Irregular 2-faceted wet mud clod: jagged silhouette + satellite splinter with top/bottom wet shading.
            const FVector U0 = (ViewSide * FVector::DotProduct(Fwd3, ViewSide) + ViewUp * FVector::DotProduct(Fwd3, ViewUp)).GetSafeNormal();
            const FVector SafeU = U0.IsNearlyZero() ? ViewSide : U0;
            const FVector SafeW = FVector::CrossProduct(SafeU, ViewForward).GetSafeNormal();

            const double R = Size;
            Positions[V0] = Center - SafeU * (R * 0.95) - SafeW * (R * 0.35);
            Positions[V0 + 1] = Center + SafeU * (R * 0.55) - SafeW * (R * 0.85);
            Positions[V0 + 2] = Center + SafeU * (R * 1.05) + SafeW * (R * 0.42);
            Positions[V0 + 3] = Center - SafeU * (R * 0.32) + SafeW * (R * 0.92);

            // Offset jagged secondary facet/splinter that rotates with the clod.
            const FVector SubC = Center + SafeU * (R * 0.58) + SafeW * (R * 0.45);
            const double SubR = R * (0.48 + 0.25 * D.Tone);
            Positions[V1] = SubC - SafeU * (SubR * 0.8) - SafeW * (SubR * 0.6);
            Positions[V1 + 1] = SubC + SafeU * (SubR * 0.9) - SafeW * (SubR * 0.4);
            Positions[V1 + 2] = SubC + SafeU * (SubR * 0.5) + SafeW * (SubR * 0.9);
            Positions[V1 + 3] = SubC - SafeU * (SubR * 0.7) + SafeW * (SubR * 0.7);

            const float Alpha = float(FMath::Min(1., LifeFade * 1.5));
            const FLinearColor MudDark(0.055f, 0.030f, 0.014f);
            const FLinearColor MudMid(0.16f, 0.095f, 0.048f);
            const FLinearColor MudWetHighlight(0.30f, 0.19f, 0.10f);
            const FColor CShadow = ApexFX::ToTranslucentColor(MudDark, Alpha);
            const FColor CLit = ApexFX::ShadeTranslucent(MudMid, MudWetHighlight, Shade, Alpha);
            const FColor CSub = ApexFX::ShadeTranslucent(MudDark, MudMid, Shade * 0.85f, Alpha);

            Colors[V0] = CShadow; Colors[V0 + 1] = CShadow;
            Colors[V0 + 2] = CLit; Colors[V0 + 3] = CLit;
            Colors[V1] = CShadow; Colors[V1 + 1] = CSub;
            Colors[V1 + 2] = CLit; Colors[V1 + 3] = CSub;
        }

        ++Active;
    }

    if (bWasActive != (Active > 0) || !Active)
    {
        Mesh.SetMeshSectionVisible(SpraySection, Active > 0);
    }
    if (Active)
    {
        Mesh.UpdateMeshSection(SpraySection, Positions, {}, {}, Colors, {});
    }
}

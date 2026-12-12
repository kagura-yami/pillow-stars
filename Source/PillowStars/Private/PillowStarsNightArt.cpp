#include "PillowStarsNightArt.h"

#include "Brushes/SlateDynamicImageBrush.h"
#include "Math/RandomStream.h"

namespace PillowStarsNightArt
{
namespace
{
constexpr int32 Width = 316;
constexpr int32 Height = 204;
constexpr int32 Horizon = 88;
constexpr float Radius = 23.0f;

// Work directly in the display palette (0..255). The panel owns the baked brush
// and normal Slate draws never run the landscape generator again.
struct FLandscape
{
    TArray<FVector3f> Colors;
    FRandomStream Seed{4127};

    FLandscape() { Colors.SetNumUninitialized(Width * Height); }
    FVector3f& At(int32 X, int32 Y) { return Colors[Y * Width + X]; }

    void Dab(int32 X, int32 Y, const FVector3f& Tint, float Weight)
    {
        if (X >= 0 && X < Width && Y >= 0 && Y < Height)
        {
            FVector3f& Pixel = At(X, Y);
            Pixel = FMath::Lerp(Pixel, Tint, FMath::Clamp(Weight, 0.0f, 1.0f));
        }
    }

    void Sky(FVector3f Zenith, FVector3f Haze)
    {
        for (int32 Y = 0; Y < Height; ++Y)
        {
            const float T = FMath::SmoothStep(-14.0f, 106.0f, static_cast<float>(Y));
            const FVector3f Row = FMath::Lerp(Zenith, Haze, T);
            for (int32 X = 0; X < Width; ++X)
            {
                At(X, Y) = Row;
            }
        }
    }

    void Star(int32 X, int32 Y, float Strength)
    {
        constexpr int32 Reach = 8;
        for (int32 Dy = -Reach; Dy <= Reach; ++Dy)
        {
            for (int32 Dx = -Reach; Dx <= Reach; ++Dx)
            {
                const float Distance = static_cast<float>(Dx * Dx + Dy * Dy);
                const float Core = (Dx == 0 || Dy == 0) ? 1.0f / (1.0f + Distance * 0.23f) : 0.0f;
                Dab(X + Dx, Y + Dy, {235, 238, 255}, Strength * (Core + 0.31f / (1.0f + Distance * 0.22f)));
            }
        }
    }

    void MilkyWay()
    {
        Sky({10, 15, 38}, {63, 87, 130});
        // A soft diagonal arm with an irregular, split dust lane.
        for (int32 X = 0; X < Width; ++X)
        {
            const float Center = 93.0f - X * 0.33f + 4.5f * FMath::Sin(X * 0.03f);
            const float Band = 11.0f + 3.8f * FMath::Sin(X * 0.058f);
            for (int32 Y = 0; Y < 108; ++Y)
            {
                const float Offset = Y - Center + 3.5f * (Seed.FRand() - 0.5f);
                const float Glow = 1.0f / (1.0f + FMath::Square(Offset / Band));
                const float Lane = 1.0f / (1.0f + FMath::Square((Offset + 2.0f) / 3.2f));
                At(X, Y) += FVector3f(64, 60, 83) * (Glow * (0.56f + 0.56f * Seed.FRand()) - Lane * 0.52f);
            }
        }
        // Dense fine points in the arm, wider spacing away from the galactic plane.
        for (int32 I = 0; I < 1280; ++I)
        {
            const int32 X = Seed.RandRange(0, Width - 1);
            const int32 Y = I < 460 ? Seed.RandRange(0, 112)
                : FMath::RoundToInt(94.0f - X * 0.33f + 38.0f * (Seed.FRand() - Seed.FRand()));
            Dab(X, Y, {210, 222, 254}, 0.09f + FMath::Square(Seed.FRand()) * (I < 460 ? 0.66f : 0.37f));
        }
        Star(54, 33, 0.75f);
        Star(112, 58, 1.0f);
        Star(155, 22, 0.55f);
        Star(207, 52, 0.64f);
        Star(237, 37, 0.94f);
        Star(267, 48, 0.52f);

        // Stagger the three ridges so the sky opens into a valley under the stars.
        for (int32 X = 0; X < Width; ++X)
        {
            const float Crags = 2.5f * FMath::Sin(0.21f * X) + 1.65f * FMath::Sin(0.39f * X) + 2.0f * Seed.FRand();
            const float Far = 90.0f - 25.0f * FMath::Clamp(1.0f - FMath::Abs(X - 79) / 54.0f, 0.0f, 1.0f)
                + 4.0f * FMath::Sin(0.068f * X) + Crags;
            const float Mid = 108.0f - 36.0f * FMath::Clamp(1.0f - FMath::Abs(X - 249) / 77.0f, 0.0f, 1.0f)
                + 7.0f * FMath::Sin(0.09f * X) + Crags * 0.54f;
            const float Near = 129.0f - FMath::Abs(X - 161) * 0.235f + 5.0f * FMath::Cos(X * 0.055f) + Crags * 0.4f;
            for (int32 Y = FMath::FloorToInt(Far) - 1; Y < Height; ++Y)
            {
                Dab(X, Y, {41, 56, 88}, Y - Far + 1.0f);
            }
            for (int32 Y = FMath::FloorToInt(Mid) - 1; Y < Height; ++Y)
            {
                Dab(X, Y, {24, 35, 64}, Y - Mid + 1.0f);
            }
            for (int32 Y = FMath::FloorToInt(Near) - 1; Y < Height; ++Y)
            {
                Dab(X, Y, {14, 21, 40}, Y - Near + 1.0f);
            }
        }
    }

    void Pine(int32 X, int32 Tip, int32 Size, const FVector3f& Tint)
    {
        const float Spread = 0.135f + 0.065f * Seed.FRand();
        const float Tier = FMath::Max(2.0f, Size * 0.092f);
        for (int32 J = 0; J < Size; ++J)
        {
            const float Fan = 0.57f + 0.43f * FMath::Frac(J / Tier);
            const float Half = 0.6f + J * Spread * Fan;
            const int32 Left = FMath::RoundToInt(Half * (0.64f + 0.57f * Seed.FRand()));
            const int32 Right = FMath::RoundToInt(Half * (0.64f + 0.57f * Seed.FRand()));
            for (int32 Dx = -Left; Dx <= Right; ++Dx)
            {
                const int32 Drop = FMath::RoundToInt(FMath::Abs(Dx) * 0.48f);
                Dab(X + Dx, Tip + J + Drop, Tint, 1.0f);
            }
        }
    }

    void PineRain()
    {
        Sky({13, 40, 48}, {114, 153, 143});
        const FVector3f Shades[] = {{60, 101, 98}, {30, 72, 73}, {13, 48, 53}, {7, 28, 35}};
        for (int32 Layer = 0; Layer < 4; ++Layer)
        {
            const int32 Step = 3 + Layer * 2;
            for (int32 X = 0; X < Width; X += Step)
            {
                const float Ridge = 72.0f + 20.0f * Layer + 12.0f * FMath::Sin(X * 0.025f + Layer * 2.0f)
                    - 20.0f * FMath::Square((X - 172.0f) / 158.0f);
                const int32 Base = FMath::RoundToInt(Ridge);
                const int32 Tree = Seed.RandRange(6 + 3 * Layer, 15 + 7 * Layer);
                Pine(X, Base - Tree, Tree + 5, Shades[Layer]);
                for (int32 Y = Base; Y < Height; ++Y)
                {
                    for (int32 Dx = 0; Dx < Step; ++Dx)
                    {
                        Dab(X + Dx, Y, Shades[Layer], 1.0f);
                    }
                }
            }
            // Threads of mist sit between the ranges and continue behind the foreground trees.
            if (Layer < 3)
            {
                for (int32 X = 0; X < Width; ++X)
                {
                    const float HeightOfMist = 69.0f + 18.0f * Layer + 7.0f * FMath::Sin(X * 0.032f + Layer);
                    for (int32 Y = 32; Y < 148; ++Y)
                    {
                        Dab(X, Y, {140, 180, 160}, 0.45f / (1.0f + FMath::Square((Y - HeightOfMist) / 9.0f)));
                    }
                }
            }
        }
        Pine(286, 13, 124, Shades[3]);
        Pine(254, 43, 100, Shades[3]);
        Pine(20, 31, 103, Shades[3]);
        Pine(49, 58, 80, Shades[3]);
        for (int32 I = 0; I < 265; ++I)
        {
            const int32 X = Seed.RandRange(0, Width + 5);
            const int32 Y = Seed.RandRange(-12, 125);
            const int32 Length = Seed.RandRange(4, 16);
            const float Light = Seed.FRand() * 0.39f;
            for (int32 J = 0; J < Length; ++J)
            {
                const float Drift = J * 0.33f;
                const float Weight = Light * (1.0f - FMath::Square(2.0f * J / Length - 1.0f));
                const int32 Column = X - FMath::FloorToInt(Drift);
                Dab(Column, Y + J, {189, 220, 218}, Weight * (1.0f - FMath::Frac(Drift)));
                Dab(Column - 1, Y + J, {189, 220, 218}, Weight * FMath::Frac(Drift));
            }
        }
    }

    void MoonlitSea()
    {
        Sky({9, 19, 41}, {76, 97, 130});
        constexpr float MoonX = 151.0f;
        for (int32 X = 0; X < Width; ++X)
        {
            const float Island = Horizon - FMath::Max(0.0f, 26.0f - X * 0.23f)
                - FMath::Max(0.0f, X * 0.36f - 88.0f) + 3.0f * FMath::Sin(X * 0.098f) + Seed.FRand();
            for (int32 Y = 0; Y < Horizon; ++Y)
            {
                const float R2 = FMath::Square(X - MoonX) + FMath::Square(Y - 42.0f);
                const float Shadow = FMath::Square(X - MoonX - 7.5f) + FMath::Square(Y - 36.0f);
                At(X, Y) += FVector3f(78, 59, 37) / (1.0f + R2 / 1030.0f);
                const float Disc = FMath::Clamp((330.0f - R2) / 33.0f, 0.0f, 1.0f);
                Dab(X, Y, {246, 222, 171}, Disc * FMath::SmoothStep(238.0f, 275.0f, Shadow));
                Dab(X, Y, {17, 35, 56}, Y - Island + 1.0f);
            }
        }
        for (int32 Y = Horizon; Y < Height; ++Y)
        {
            const float Depth = static_cast<float>(Y - Horizon);
            const float DistanceFade = 1.0f / (1.0f + Depth / 26.0f);
            const float Phase = Seed.FRand() * 6.28f;
            const float RippleX = MoonX + (Seed.FRand() - 0.5f) * (9.0f + Depth * 0.7f);
            const float RippleWidth = 7.0f + Seed.FRand() * (14.0f + 0.52f * Depth);
            const float Specular = (0.24f + 0.84f * Seed.FRand()) * DistanceFade;
            for (int32 X = 0; X < Width; ++X)
            {
                const float Waves = FMath::Sin(X * 0.19f + Phase) * 0.5f + 0.5f;
                const float Glint = Specular * (0.5f + Waves) / (1.0f + FMath::Square((X - RippleX) / RippleWidth));
                At(X, Y) = FVector3f(9, 21, 40) + FVector3f(40, 55, 74) * (DistanceFade * (0.42f + 0.56f * Waves))
                    + FVector3f(194, 155, 89) * Glint;
            }
        }
    }

    // Compact, soft-edged pools of light. Only visit pixels inside the local bounds.
    void Glow(int32 Cx, int32 Cy, int32 Rx, int32 Ry, const FVector3f& Light)
    {
        const float InvX = 1.0f / (Rx * Rx);
        const float InvY = 1.0f / (Ry * Ry);
        for (int32 Y = FMath::Max(0, Cy - Ry); Y <= FMath::Min(Height - 1, Cy + Ry); ++Y)
        {
            const float Row = 1.0f - FMath::Square(Y - Cy) * InvY;
            for (int32 X = FMath::Max(0, Cx - Rx); X <= FMath::Min(Width - 1, Cx + Rx); ++X)
            {
                const float Falloff = FMath::Max(0.0f, Row - FMath::Square(X - Cx) * InvX);
                At(X, Y) += Light * (Falloff * Falloff);
            }
        }
    }

    void FireflyMeadow()
    {
        Sky({7, 23, 45}, {63, 155, 146});
        Glow(133, 68, 152, 66, {42, 52, 13});
        for (int32 X = 0; X < Width; ++X)
        {
            const float Valley = FMath::Square((X - 150.0f) / 160.0f);
            const float Far = 64.0f - Valley * 19.0f + 6.0f * FMath::Sin(X * 0.053f)
                + 2.0f * FMath::Cos(X * 0.14f) + 1.2f * Seed.FRand();
            const float Woods = 79.0f - Valley * 25.0f - 6.0f * FMath::Sin(X * 0.036f) - 4.0f * Seed.FRand();
            const float Field = 85.0f - Valley * 7.0f + 2.0f * FMath::Cos(X * 0.038f);
            for (int32 Y = FMath::FloorToInt(FMath::Min(Far, Woods)); Y < Height; ++Y)
            {
                Dab(X, Y, {22, 76, 90}, Y - Far + 1.0f);
                Dab(X, Y, {9, 49, 56}, Y - Woods + 1.0f);
                const float Light = FMath::Clamp(1.0f - (Y - Field) / 39.0f, 0.0f, 1.0f);
                Dab(X, Y, FVector3f(6, 30, 34) + FVector3f(26, 68, 31) * Light, Y - Field + 1.0f);
            }
        }
        Glow(147, 78, 156, 16, {22, 53, 26});

        // Layer bent blades from the far bank to the two dark foreground tufts.
        for (int32 I = 0; I < 1000; ++I)
        {
            const int32 X = Seed.RandRange(0, Width - 1);
            const int32 Root = 87 + I / 20;
            const float Side = FMath::Square((X - 156.0f) / 154.0f);
            const float Scale = (Root - 83) * (0.18f + 0.39f * Seed.FRand()) + Side * 44.0f * Seed.FRand();
            const int32 Size = FMath::RoundToInt(Scale) + 2;
            const float Bend = (Seed.FRand() - 0.44f) * Scale * 0.78f;
            const FVector3f Green = FVector3f(1, 21, 23) + FVector3f(52, 87, 36)
                * (FMath::Square(Seed.FRand()) * (1.0f - 0.7f * Side));
            for (int32 J = 0; J < Size; ++J)
            {
                const float T = static_cast<float>(J) / Size;
                const float Stem = X + Bend * T * (0.5f + 0.5f * T);
                const int32 Column = FMath::FloorToInt(Stem);
                const float Frac = Stem - Column;
                Dab(Column, Root - J, Green, 1.0f - Frac);
                Dab(Column + 1, Root - J, Green, Frac);
            }
        }
        for (int32 I = 0; I < 64; ++I)
        {
            const int32 X = Seed.RandRange(0, Width - 1);
            const int32 Y = Seed.RandRange(47, 113);
            Glow(X, Y, 4, 4, FVector3f(55, 63, 12) * Seed.FRand());
            Dab(X, Y, {227, 243, 113}, 0.20f + 0.62f * Seed.FRand());
        }
        // The larger, closer insects have a golden centre and green light on the grass.
        const FIntVector Lights[] = {{17, 73, 2}, {55, 47, 3}, {83, 83, 4}, {107, 66, 2}, {132, 31, 2},
            {147, 96, 3}, {166, 54, 5}, {190, 73, 2}, {227, 88, 4}, {259, 56, 3}, {294, 101, 2}};
        for (const auto& P : Lights)
        {
            Glow(P.X, P.Y, P.Z * 6, P.Z * 6, {48, 76, 0});
            Glow(P.X, P.Y, P.Z * 2, P.Z * 2, {95, 106, 2});
            Glow(P.X, P.Y, P.Z, P.Z, {182, 154, 90});
        }
    }

    void Campfire()
    {
        Sky({9, 13, 36}, {92, 60, 87});
        Glow(157, 84, 139, 75, {78, 30, 3});
        for (int32 X = 0; X < Width; X += 5)
        {
            const int32 Size = Seed.RandRange(14, 49);
            Pine(X, 93 - Size, Size, {35, 30, 53});
        }
        for (int32 X = 0; X < Width; X += 10)
        {
            const int32 Size = 22 + FMath::RoundToInt(FMath::Abs(X - 157) * (0.24f + 0.35f * Seed.FRand()));
            Pine(X, 100 - Size, Size + 4, {12, 16, 34});
        }
        for (int32 Y = 87; Y < Height; ++Y)
        {
            for (int32 X = 0; X < Width; ++X)
            {
                Dab(X, Y, {22, 16, 27}, (Y - 87) * 0.12f);
            }
        }
        Glow(164, 80, 104, 92, {114, 35, 0});
        Glow(162, 92, 121, 25, {69, 33, 4});
        Glow(162, 73, 46, 53, {135, 61, 7});
        for (int32 I = 0; I < 150; ++I)
        {
            const int32 X = Seed.RandRange(88, 230);
            const int32 Y = Seed.RandRange(92, 112);
            Glow(X, Y, Seed.RandRange(1, 5), 2, FVector3f(190, 70, 8) * Seed.FRand());
        }
        // Taper each tongue to its own wind-bent tip. Paint the pale interior last.
        const auto Flame = [&](int32 X, int32 Size, float Half, float Bend, const FVector3f& Tint)
        {
            for (int32 J = 0; J < Size; ++J)
            {
                const float T = static_cast<float>(J) / Size;
                const float Center = X + T * (T * Bend + 7.0f * FMath::Sin(T * 7.3f + X * 0.16f));
                const float Spread = Half * (1.0f - T) * (1.0f + 0.35f * FMath::Sin(T * 6.28f));
                for (int32 K = FMath::FloorToInt(Center - Spread); K <= FMath::CeilToInt(Center + Spread); ++K)
                {
                    Dab(K, 94 - J, Tint, Spread + 0.6f - FMath::Abs(K - Center));
                }
            }
        };
        Flame(143, 43, 14, -13, {246, 93, 21});
        Flame(180, 55, 15, 7, {250, 105, 16});
        Flame(163, 79, 23, -8, {255, 134, 21});
        Flame(155, 56, 15, -6, {255, 188, 47});
        Flame(173, 41, 13, 9, {255, 206, 74});
        Flame(162, 36, 14, 5, {255, 242, 153});
        Glow(164, 86, 37, 33, {45, 46, 37});

        for (int32 Log = 0; Log < 2; ++Log)
        {
            const int32 Side = Log == 0 ? -1 : 1;
            for (int32 J = 0; J < 13; ++J)
            {
                const float Grain = J < 2 ? 1.0f : 0.06f + Seed.FRand() * 0.26f;
                for (int32 K = 0; K < 84; ++K)
                {
                    const int32 X = 163 + Side * (K - 42);
                    const int32 Y = 76 + J + K / 4 + Log * 2;
                    At(X, Y) = FVector3f(35, 17, 22) + FVector3f(209, 79, 13) * Grain * (0.5f + Seed.FRand() * 0.5f);
                }
            }
            Glow(163 + Side * 41, 103 + Log * 2, 6, 6, {115, 51, 9});
        }
        for (int32 I = 0; I < 52; ++I)
        {
            const int32 X = Seed.RandRange(98, 222);
            const int32 Y = Seed.RandRange(10, 78);
            const int32 Length = Seed.RandRange(1, 4);
            Glow(X, Y, 3, Length + 2, {61, 20, 2});
            Glow(X, Y, 1, Length, {170, 102, 18});
        }
    }

    void DuskClouds()
    {
        Sky({38, 38, 71}, {205, 146, 151});
        Glow(142, 66, 171, 71, {82, 45, 24});
        Glow(140, 49, 65, 51, {45, 44, 23});
        for (int32 X = 0; X < Width; ++X)
        {
            const float Peak = 65.0f - 17.0f * FMath::Square((X - 146.0f) / 150.0f)
                - 8.0f * FMath::Cos(X * 0.055f) + 1.7f * FMath::Sin(X * 0.14f) + Seed.FRand();
            const float Wisps = 44.0f + 2.4f * FMath::Sin(X * 0.064f) - X * 0.024f;
            for (int32 Y = 20; Y < 90; ++Y)
            {
                const float Disc = FMath::Square(X - 140) + FMath::Square(Y - 49);
                Dab(X, Y, {255, 232, 199}, (146.0f - Disc) / 23.0f);
                Dab(X, Y, {247, 195, 183}, 0.44f / (1.0f + FMath::Square((Y - Wisps) / 1.8f)));
                Dab(X, Y, {103, 87, 126}, 0.75f * FMath::SmoothStep(Peak - 1.0f, Peak + 1.0f, static_cast<float>(Y)));
            }
            // Lift the lit edges out of successive bands of violet shadow.
            for (int32 I = 0; I < 5; ++I)
            {
                const float Drift = X + 89.0f * I;
                const float Crest = 68.0f + I * 13.0f + 5.1f * FMath::Sin(Drift * 0.033f)
                    + 2.4f * FMath::Cos(Drift * 0.072f) + 1.2f * FMath::Sin(Drift * 0.155f);
                const float Light = (1.0f - I * 0.17f) / (1.0f + FMath::Square((X - 140) / 112.0f));
                const FVector3f Rim = FVector3f(121, 110, 146) + FVector3f(112, 75, 32) * Light;
                const FVector3f Shade = FVector3f(92, 81, 117) - FVector3f(12, 11, 10) * I;
                for (int32 Y = FMath::FloorToInt(Crest) - 4; Y < (I == 4 ? Height : 102 + I * 13); ++Y)
                {
                    const float Layer = Y - Crest;
                    Dab(X, Y, FMath::Lerp(Rim, Shade, FMath::SmoothStep(-1.0f, 16.0f, Layer)),
                        FMath::SmoothStep(-4.0f, 2.0f, Layer));
                }
            }
        }
    }
};
}

TSharedPtr<FSlateDynamicImageBrush> MakeBrush(int32 Index)
{
    FLandscape Scene;
    FVector3f Footer;
    switch (Index)
    {
    case 0: Scene.MilkyWay(); Footer = FVector3f(13, 18, 34); break;
    case 1: Scene.PineRain(); Footer = FVector3f(9, 25, 28); break;
    case 2: Scene.MoonlitSea(); Footer = FVector3f(11, 19, 31); break;
    case 3: Scene.FireflyMeadow(); Footer = FVector3f(6, 25, 29); break;
    case 4: Scene.Campfire(); Footer = FVector3f(30, 17, 23); break;
    case 5: Scene.DuskClouds(); Footer = FVector3f(25, 22, 42); break;
    default: return nullptr;
    }

    TArray<uint8> Pixels;
    Pixels.SetNumUninitialized(Width * Height * 4);
    uint8* Pixel = Pixels.GetData();
    for (int32 Y = 0; Y < Height; ++Y)
    {
        const float Fade = FMath::SmoothStep(91.0f, 152.0f, static_cast<float>(Y));
        const float Dy = FMath::Max(0.0f, Radius - 0.5f - FMath::Min(Y, Height - 1 - Y));
        for (int32 X = 0; X < Width; ++X)
        {
            const float Dx = FMath::Max(0.0f, Radius - 0.5f - FMath::Min(X, Width - 1 - X));
            const float Coverage = FMath::Clamp(Radius + 0.5f - FMath::Sqrt(Dx * Dx + Dy * Dy), 0.0f, 1.0f);
            const float Grain = 2.6f * (Scene.Seed.FRand() - 0.5f);
            const FVector3f Color = FMath::Lerp(Scene.At(X, Y), Footer, Fade) + FVector3f(Grain);
            *Pixel++ = FMath::Clamp(FMath::RoundToInt(Color.Z), 0, 255);
            *Pixel++ = FMath::Clamp(FMath::RoundToInt(Color.Y), 0, 255);
            *Pixel++ = FMath::Clamp(FMath::RoundToInt(Color.X), 0, 255);
            *Pixel++ = FMath::RoundToInt(Coverage * 255.0f);
        }
    }
    const FName Resource(*FString::Printf(TEXT("PillowNightArt_%s"), *FGuid::NewGuid().ToString()));
    return FSlateDynamicImageBrush::CreateWithImageData(Resource, FVector2D(Width, Height), Pixels);
}
}

#include "ui/components/EngineBanner.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "app/Localization.h"
#include "ui/core/Anim.h"
#include "ui/core/Draw.h"
#include "ui/core/Layout.h"
#include "ui/theme/Theme.h"

namespace rs::ui {
namespace {

using theme::Hex;

// Both letters start at the same corner and have the same number of points, so
// one can bend into the other. 1 is the height of the letter, 0,0 its middle.
constexpr ImVec2 kSix[] = {
    {-0.172f, -0.500f}, {-0.211f, -0.464f}, {-0.224f, -0.420f}, {-0.219f, -0.387f}, {-0.198f, -0.350f},
    {-0.161f, -0.324f}, {-0.138f, -0.319f}, {-0.109f, -0.320f}, {-0.074f, -0.326f}, {-0.103f, -0.296f},
    {-0.113f, -0.269f}, {-0.119f, -0.093f}, {-0.115f, 0.171f}, {-0.091f, 0.234f}, {-0.063f, 0.257f}, {-0.029f, 0.269f},
    {0.009f, 0.269f}, {0.045f, 0.256f}, {0.084f, 0.214f}, {0.095f, 0.164f}, {0.097f, -0.142f}, {0.096f, -0.235f},
    {0.093f, -0.263f}, {0.070f, -0.310f}, {0.031f, -0.339f}, {0.090f, -0.325f}, {0.151f, -0.300f}, {0.205f, -0.358f},
    {0.236f, -0.383f}, {0.269f, -0.405f}, {0.304f, -0.423f}, {0.342f, -0.436f}, {0.382f, -0.445f}, {0.490f, -0.449f},
    {0.438f, -0.433f}, {0.398f, -0.415f}, {0.368f, -0.392f}, {0.344f, -0.366f}, {0.324f, -0.336f}, {0.310f, -0.303f},
    {0.300f, -0.268f}, {0.296f, -0.227f}, {0.294f, -0.180f}, {0.295f, 0.123f}, {0.301f, 0.155f}, {0.312f, 0.178f},
    {0.329f, 0.195f}, {0.350f, 0.207f}, {0.374f, 0.214f}, {0.399f, 0.216f}, {0.459f, 0.203f}, {0.423f, 0.260f},
    {0.369f, 0.331f}, {0.304f, 0.391f}, {0.255f, 0.424f}, {0.203f, 0.454f}, {0.145f, 0.378f}, {0.105f, 0.333f},
    {0.002f, 0.428f}, {-0.067f, 0.500f}, {-0.169f, 0.475f}, {-0.234f, 0.451f}, {-0.295f, 0.417f}, {-0.350f, 0.374f},
    {-0.375f, 0.349f}, {-0.426f, 0.292f}, {-0.394f, 0.288f}, {-0.343f, 0.264f}, {-0.317f, 0.218f}, {-0.312f, 0.185f},
    {-0.311f, -0.127f}, {-0.315f, -0.157f}, {-0.323f, -0.179f}, {-0.336f, -0.197f}, {-0.352f, -0.212f},
    {-0.372f, -0.223f}, {-0.394f, -0.229f}, {-0.416f, -0.230f}, {-0.439f, -0.226f}, {-0.463f, -0.215f},
    {-0.490f, -0.197f}, {-0.473f, -0.234f}, {-0.457f, -0.265f}, {-0.442f, -0.291f}, {-0.425f, -0.315f},
    {-0.407f, -0.338f}, {-0.388f, -0.360f}, {-0.346f, -0.401f}, {-0.324f, -0.420f}, {-0.300f, -0.437f},
    {-0.276f, -0.453f}, {-0.249f, -0.468f},
};
constexpr ImVec2 kThree[] = {
    {-0.012f, -0.500f}, {-0.074f, -0.451f}, {-0.111f, -0.397f}, {-0.119f, -0.355f}, {-0.117f, -0.314f},
    {-0.103f, -0.278f}, {-0.091f, -0.262f}, {-0.072f, -0.258f}, {-0.052f, -0.267f}, {-0.052f, -0.253f},
    {-0.052f, -0.239f}, {-0.051f, -0.060f}, {-0.049f, 0.235f}, {-0.030f, 0.263f}, {-0.011f, 0.275f}, {0.011f, 0.280f},
    {0.039f, 0.279f}, {0.070f, 0.269f}, {0.114f, 0.244f}, {0.139f, 0.223f}, {0.140f, -0.116f}, {0.134f, -0.212f},
    {0.129f, -0.238f}, {0.105f, -0.273f}, {0.080f, -0.296f}, {0.124f, -0.288f}, {0.178f, -0.274f}, {0.235f, -0.321f},
    {0.265f, -0.343f}, {0.296f, -0.363f}, {0.328f, -0.381f}, {0.362f, -0.395f}, {0.399f, -0.409f}, {0.497f, -0.445f},
    {0.461f, -0.416f}, {0.433f, -0.392f}, {0.414f, -0.372f}, {0.398f, -0.352f}, {0.383f, -0.331f}, {0.370f, -0.309f},
    {0.359f, -0.283f}, {0.353f, -0.245f}, {0.350f, -0.189f}, {0.355f, 0.229f}, {0.380f, 0.245f}, {0.409f, 0.243f},
    {0.439f, 0.235f}, {0.466f, 0.222f}, {0.492f, 0.205f}, {0.517f, 0.185f}, {0.576f, 0.132f}, {0.530f, 0.210f},
    {0.466f, 0.299f}, {0.392f, 0.379f}, {0.338f, 0.427f}, {0.278f, 0.470f}, {0.210f, 0.415f}, {0.166f, 0.379f},
    {0.092f, 0.450f}, {0.044f, 0.500f}, {-0.062f, 0.476f}, {-0.130f, 0.456f}, {-0.195f, 0.428f}, {-0.256f, 0.392f},
    {-0.283f, 0.369f}, {-0.337f, 0.312f}, {-0.316f, 0.318f}, {-0.279f, 0.319f}, {-0.256f, 0.292f}, {-0.256f, 0.259f},
    {-0.256f, -0.128f}, {-0.293f, -0.148f}, {-0.335f, -0.132f}, {-0.373f, -0.110f}, {-0.408f, -0.082f},
    {-0.441f, -0.050f}, {-0.471f, -0.015f}, {-0.499f, 0.021f}, {-0.525f, 0.059f}, {-0.551f, 0.101f}, {-0.576f, 0.145f},
    {-0.569f, 0.077f}, {-0.556f, 0.014f}, {-0.536f, -0.044f}, {-0.508f, -0.099f}, {-0.476f, -0.151f}, {-0.439f, -0.200f},
    {-0.355f, -0.291f}, {-0.309f, -0.332f}, {-0.261f, -0.370f}, {-0.210f, -0.404f}, {-0.154f, -0.435f},
};
constexpr int kPoints = static_cast<int>(std::size(kSix));
static_assert(std::size(kThree) == std::size(kSix));

// The red ball behind the Unreal Engine 3 letter.
constexpr ImVec2 kBall{0.047f, 0.014f};
constexpr float kBallRadius = 0.725f;
// The small number next to the logo, and how far it moves out of the ball's way.
constexpr ImVec2 kNumber{0.594f, -0.441f}, kNumberMove{0.47f, -0.06f};

// One round in seconds: 6 bends into 3, 3 stands still, bends back, and 6 stands
// still until the next round. The bend itself doesn't move before kStart or
// after kEnd, so a round ends exactly the way it begins.
constexpr float kRound = 10.0f, kWait = 0.3f, kStart = 1.0f, kEnd = 3.2f, kBack = 7.0f;
constexpr int kBreaths = 4;  // whole ones, so the glow goes around too

// Parts of images/unreal-engine/parts.png (512 x 512, 160 pixels per letter height).
struct Part { float x, y, w, h; };
constexpr float kPartsSize = 512.0f, kPartsUnit = 160.0f;
constexpr Part kBallPart{0, 0, 256, 256}, kBladesPart{0, 256, 320, 256}, kSixPart{256, 0, 96, 96}, kThreePart{352, 0, 96, 96},
               kSoftPart{256, 96, 128, 128}, kRingPart{384, 96, 128, 128}, kHaloPart{320, 256, 192, 192}, kPaintPart{452, 0, 32, 96};
// images/unreal-engine/glow.png: 12 steps of the bend, first the wide light, then the thin edge.
constexpr int kSteps = 12, kColumns = 6, kRows = 4;
constexpr float kGlowWidth = 3.0f, kGlowHeight = 2.625f;

float Ramp(float t, float from, float to) { return std::clamp((t - from) / (to - from), 0.0f, 1.0f); }
float Mix(float a, float b, float t) { return a + (b - a) * t; }
float Smooth(float t) { return anim::EaseInOutCubic(std::clamp(t, 0.0f, 1.0f)); }
// Goes a little too far, then settles.
float Spring(float t) { const float u = t - 1.0f; return 1.0f + 2.9f * u * u * u + 1.9f * u * u; }

struct Canvas {
    ImDrawList* dl;
    ImTextureID glow, parts;
    ImVec2 middle;
    float size;  // letter height in pixels

    ImVec2 At(float x, float y) const { return {middle.x + x * size, middle.y + y * size}; }
    void Put(const Part& part, ImVec2 center, ImVec2 half, ImU32 color, float turn = 0.0f) const {
        const float cs = std::cos(turn), sn = std::sin(turn);
        const auto corner = [&](float x, float y) { return ImVec2(center.x + x * cs - y * sn, center.y + x * sn + y * cs); };
        const ImVec2 a(part.x / kPartsSize, part.y / kPartsSize), b((part.x + part.w) / kPartsSize, (part.y + part.h) / kPartsSize);
        dl->AddImageQuad(parts, corner(-half.x, -half.y), corner(half.x, -half.y), corner(half.x, half.y), corner(-half.x, half.y),
                         a, {b.x, a.y}, b, {a.x, b.y}, color);
    }
    void PutSquare(const Part& part, ImVec2 center, float half, ImU32 color) const { Put(part, center, {half, half}, color); }
};

// The room behind the logo: purple and blue for Unreal Engine 6, red for 3.
void DrawRoom(const Canvas& canvas, const ImRect& bounds, float red) {
    constexpr float stops[] = {0.0f, 0.42f, 0.74f, 1.0f};
    constexpr unsigned cold[] = {0x0B0712, 0x12082A, 0x070819, 0x0A1A5E}, warm[] = {0x0C0808, 0x170707, 0x1C0505, 0x2B0606};
    const float radius = theme::M().radiusLg;
    ImDrawList* dl = canvas.dl;
    for (int i = 0; i < 3; ++i) {
        const ImVec2 from(std::round(bounds.Min.x + bounds.GetWidth() * stops[i]), bounds.Min.y);
        const ImVec2 to(std::round(bounds.Min.x + bounds.GetWidth() * stops[i + 1]), bounds.Max.y);
        const int first = dl->VtxBuffer.Size;
        dl->AddRectFilled(from, to, IM_COL32_WHITE, i == 1 ? 0.0f : radius, i == 0 ? ImDrawFlags_RoundCornersLeft : i == 2 ? ImDrawFlags_RoundCornersRight : 0);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, first, dl->VtxBuffer.Size, from, {to.x, from.y},
            theme::Mix(Hex(cold[i]), Hex(warm[i]), red), theme::Mix(Hex(cold[i + 1]), Hex(warm[i + 1]), red));
    }
    const float reach = canvas.size * 3.4f;
    const ImRect light(canvas.middle.x - reach, canvas.middle.y - reach, canvas.middle.x + reach, canvas.middle.y + reach);
    ImRect shown = light;
    shown.ClipWith(bounds);
    const auto uv = [&](float x, float y) {
        return ImVec2((kSoftPart.x + kSoftPart.w * (x - light.Min.x) / light.GetWidth()) / kPartsSize,
                      (kSoftPart.y + kSoftPart.h * (y - light.Min.y) / light.GetHeight()) / kPartsSize);
    };
    dl->AddImageRounded(canvas.parts, shown.Min, shown.Max, uv(shown.Min.x, shown.Min.y), uv(shown.Max.x, shown.Max.y),
                        theme::WithAlpha(theme::Mix(Hex(0x24159A), Hex(0x7A0B07), red), 0.52f), radius);
}

void DrawGlow(const Canvas& canvas, float bend, ImU32 wide, ImU32 edge, float strength) {
    strength = std::min(strength, 1.0f);
    if (strength <= 0.0f) return;
    const float step = bend * (kSteps - 1);
    const int low = std::min(static_cast<int>(step), kSteps - 2);
    const float part = step - static_cast<float>(low);
    const ImVec2 from = canvas.At(-kGlowWidth * 0.5f, -kGlowHeight * 0.5f), to = canvas.At(kGlowWidth * 0.5f, kGlowHeight * 0.5f);
    for (int layer = 0; layer < 2; ++layer)
        for (int i = 0; i < 2; ++i) {
            const float alpha = strength * (i ? part : 1.0f - part);
            if (alpha <= 0.0f) continue;
            const int cell = low + i;
            const ImVec2 uv(static_cast<float>(cell % kColumns) / kColumns, static_cast<float>(layer * 2 + cell / kColumns) / kRows);
            canvas.dl->AddImage(canvas.glow, from, to, uv, {uv.x + 1.0f / kColumns, uv.y + 1.0f / kRows},
                                theme::WithAlpha(layer ? edge : wide, alpha));
        }
}

void DrawLetter(const Canvas& canvas, float bend, float white) {
    ImVec2 points[kPoints];
    for (int i = 0; i < kPoints; ++i) {
        // The top bends first, and the rest follows.
        const float start = (kSix[i].y + 0.5f) * 0.3f, t = bend <= 0.0f ? 0.0f : bend >= 1.0f ? 1.0f : Smooth(Ramp(bend, start, start + 0.7f));
        points[i] = canvas.At(Mix(kSix[i].x, kThree[i].x, t), Mix(kSix[i].y, kThree[i].y, t));
    }
    // White that turns pink at the bottom, taken from a picture: colors on the
    // corners alone would show the triangles the letter is made of.
    const ImVec2 from((kPaintPart.x + 8.0f) / kPartsSize, (kPaintPart.y + 1.0f) / kPartsSize);
    const ImVec2 to((kPaintPart.x + kPaintPart.w - 8.0f) / kPartsSize, (kPaintPart.y + kPaintPart.h - 1.0f) / kPartsSize);
    const ImU32 color = theme::Mix(Hex(0x000000), Hex(0xFFFFFF), white);
    canvas.dl->PushTexture(canvas.parts);
    const int first = canvas.dl->VtxBuffer.Size;
    // ImGui's own soft edge breaks on corners this sharp, so fill it hard and
    // smooth the edge with a thin line.
    const ImDrawListFlags flags = canvas.dl->Flags;
    canvas.dl->Flags = flags & ~(ImDrawListFlags_AntiAliasedFill | ImDrawListFlags_AntiAliasedLinesUseTex);
    canvas.dl->AddConcavePolyFilled(points, kPoints, color);
    canvas.dl->AddPolyline(points, kPoints, color, 1.0f, ImDrawFlags_Closed);
    canvas.dl->Flags = flags;
    ImGui::ShadeVertsLinearUV(canvas.dl, first, canvas.dl->VtxBuffer.Size, canvas.At(-1.0f, -0.5f), canvas.At(1.0f, 0.5f), from, to, true);
    canvas.dl->PopTexture();
}

// 6 turns over to 3.
void DrawNumber(const Canvas& canvas, float turn) {
    const float side = std::cos(turn * IM_PI), away = Smooth(turn), half = kSixPart.w / kPartsUnit * 0.5f * canvas.size;
    canvas.Put(side >= 0.0f ? kSixPart : kThreePart, canvas.At(kNumber.x + kNumberMove.x * away, kNumber.y + kNumberMove.y * away),
               {half * std::max(std::fabs(side), 0.04f), half}, IM_COL32_WHITE);
}

void DrawLogo(const Canvas& canvas, float t, float breath, bool back) {
    const float bend = Ramp(t, 1.3f, 2.75f), pop = Spring(Ramp(t, 1.95f, 2.6f)), shown = Ramp(t, 1.95f, 2.1f);
    const float heat = 1.0f - Ramp(t, 2.3f, 3.0f), red = Ramp(t, 1.6f, 2.3f);
    const ImVec2 ball = canvas.At(kBall.x, kBall.y);
    if (shown > 0.0f) {
        const float radius = kBallRadius * canvas.size * std::max(pop, 0.0f);
        canvas.PutSquare(kHaloPart, ball, radius * 1.75f * 96.0f / 94.0f * (1.0f + 0.18f * heat), Hex(0xE81E0A, shown * (0.62f + 0.3f * heat)));
        const float blades = Ramp(t, 2.3f, 2.5f), grow = Mix(1.25f, 1.0f, anim::EaseOutCubic(Ramp(t, 2.3f, 2.9f)));
        const float turn = Mix(-1.5f, 0.0f, Spring(Ramp(t, 2.3f, 3.0f)));
        if (blades > 0.0f)
            canvas.Put(kBladesPart, ball, {kBladesPart.w / kPartsUnit * 0.5f * canvas.size * grow, kBladesPart.h / kPartsUnit * 0.5f * canvas.size * grow},
                       Hex(0xFFFFFF, blades), turn);
        canvas.PutSquare(kBallPart, ball, kBallPart.w / kPartsUnit * 0.5f * canvas.size * std::max(pop, 0.0f), Hex(0xFFFFFF, shown));
    }
    DrawGlow(canvas, bend, theme::Mix(Hex(0x7A45FF), Hex(0xFF2A10), red), theme::Mix(Hex(0xD3B2FF), Hex(0xFFD9C9), red),
             Mix(breath + 0.5f * Ramp(t, 1.0f, 1.5f), 0.0f, Ramp(t, 2.35f, 2.9f)));
    DrawLetter(canvas, bend, Smooth(Ramp(t, 1.6f, 2.2f)));
    DrawNumber(canvas, Ramp(t, 1.75f, 2.45f));
    // The wave and the flash when the ball lands. On the way back the wave closes
    // in and is gone before it reaches the ball.
    if (const float wave = Ramp(t, 2.35f, 3.15f); wave > 0.0f && wave < 1.0f)
        canvas.PutSquare(kRingPart, canvas.middle, Mix(0.71f, 3.37f, anim::EaseOutCubic(wave)) * canvas.size / 0.84f,
                         Hex(0xFF8C6E, 0.75f * std::pow(1.0f - wave, 1.8f) * (back ? Ramp(wave, 0.05f, 0.4f) : 1.0f)));
    if (const float flash = Ramp(t, 2.1f, 2.35f) * (1.0f - Ramp(t, 2.35f, 2.9f)); flash > 0.0f)
        canvas.PutSquare(kSoftPart, canvas.middle, 1.9f * canvas.size, Hex(0xFF785A, 0.42f * flash));
}

// The old text moves up and away, and the new one comes in from below.
void SwapText(ImDrawList* dl, type::Role role, ImVec2 at, const char* before, ImU32 beforeColor, const char* after, ImU32 afterColor, float t) {
    const float shift = type::LineHeight(role) * 0.45f, out = Smooth(Ramp(t, 0.0f, 0.6f)), in = Smooth(Ramp(t, 0.35f, 1.0f));
    if (out < 1.0f) draw::Text(dl, role, {at.x, at.y - shift * out}, theme::WithAlpha(beforeColor, 1.0f - out), before);
    if (in > 0.0f) draw::Text(dl, role, {at.x, at.y + shift * (1.0f - in)}, theme::WithAlpha(afterColor, in), after);
}

}  // namespace

void EngineBanner::Draw(const ImRect& box, const char* intro, PageContext& context) {
    using type::Role;
    const auto& m = theme::M();
    const float scale = theme::Active().scale();
    const ImRect bounds = Snap(box);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const auto glow = context.Image("images/unreal-engine/glow.png");
    const auto parts = context.Image("images/unreal-engine/parts.png");
    // A slow frame, like the first one, must not skip a part of it.
    const bool still = theme::Active().motion().reduced;
    time_ = still ? 0.0f : std::fmod(time_ + std::min(ImGui::GetIO().DeltaTime, 0.1f), kRound);
    const bool back = time_ >= kBack;
    const float t = still ? kEnd : back ? std::max(kStart, kEnd - (time_ - kBack)) : std::clamp(time_ - kWait, 0.0f, kEnd);
    const float breath = 0.9f + 0.1f * std::sin(time_ / kRound * kBreaths * 2.0f * IM_PI);

    Canvas canvas{dl, glow.id, parts.id, {}, bounds.GetHeight() * 0.467f};
    const float reach = canvas.size * 1.3f;  // what the logo needs on each side
    canvas.middle = {std::round(std::max(bounds.Min.x + bounds.GetWidth() * 0.79f, bounds.Max.x - reach - 90.0f * scale)), std::round(bounds.GetCenter().y)};
    const bool pictures = glow.valid() && parts.valid();
    if (pictures) {
        DrawRoom(canvas, bounds, Smooth(Ramp(t, 1.5f, 2.6f)));
        dl->PushClipRect(bounds.Min, bounds.Max, true);
        DrawLogo(canvas, t, breath, back);
        dl->PopClipRect();
    } else {
        draw::Rect(dl, bounds, Hex(0x160808), m.radiusLg);
    }
    draw::RectOutline(dl, bounds, Hex(0xFFFFFF, 0.10f), m.radiusLg, m.borderWidth);

    const float swap = pictures ? Ramp(t, 1.7f, 2.35f) : 1.0f;
    const float left = bounds.Min.x + m.x4l, width = std::max(60.0f, canvas.middle.x - reach - left);
    const float introHeight = draw::TextWrappedHeight(Role::Secondary, width, app::Tr(intro));
    const float lead = type::LineHeight(Role::BodyStrong), big = type::LineHeight(Role::Display);
    const bool roomy = bounds.GetHeight() >= lead + big + m.sm + introHeight + m.lg * 2.0f;
    float y = std::round(bounds.GetCenter().y - (lead + big + (roomy ? m.sm + introHeight : 0.0f)) * 0.5f);
    SwapText(dl, Role::BodyStrong, {left, y}, app::Tr("Inspired by"), Hex(0xBFA6FF), app::Tr("Runs on"), Hex(0xFF9C86), swap);
    y += lead;
    draw::Text(dl, Role::Display, {left, y}, Hex(0xFFFFFF), "Unreal Engine ");
    SwapText(dl, Role::Display, {left + draw::TextSize(Role::Display, "Unreal Engine ").x + 3.0f * scale, y}, "6", Hex(0xBFA6FF), "3", Hex(0xFF7A62), swap);
    y += big + m.sm;
    if (roomy) draw::TextWrapped(dl, Role::Secondary, {left, y}, width, Hex(0xC9C9D2), app::Tr(intro));
}

}  // namespace rs::ui

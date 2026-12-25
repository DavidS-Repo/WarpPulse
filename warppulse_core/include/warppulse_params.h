#pragma once
#include <cstdint>
namespace warppulse::wp {
namespace param_name {
inline constexpr const char* OutputWidth = "WarpPulse.Output.Width";
inline constexpr const char* OutputHeight = "WarpPulse.Output.Height";
inline constexpr const char* OutputSubrectBaseX = "WarpPulse.Output.Subrect.Base.X";
inline constexpr const char* OutputSubrectBaseY = "WarpPulse.Output.Subrect.Base.Y";
inline constexpr const char* OutputSubrectWidth = "WarpPulse.Output.Subrect.Width";
inline constexpr const char* OutputSubrectHeight = "WarpPulse.Output.Subrect.Height";
inline constexpr const char* HudlessColor = "WarpPulse.HudlessColor";
inline constexpr const char* HudlessSubrectBaseX = "WarpPulse.HudlessColor.Subrect.Base.X";
inline constexpr const char* HudlessSubrectBaseY = "WarpPulse.HudlessColor.Subrect.Base.Y";
inline constexpr const char* HudlessSubrectWidth = "WarpPulse.HudlessColor.Subrect.Width";
inline constexpr const char* HudlessSubrectHeight = "WarpPulse.HudlessColor.Subrect.Height";
inline constexpr const char* DepthSubrectBaseX = "WarpPulse.Depth.Subrect.Base.X";
inline constexpr const char* DepthSubrectBaseY = "WarpPulse.Depth.Subrect.Base.Y";
inline constexpr const char* DepthSubrectWidth = "WarpPulse.Depth.Subrect.Width";
inline constexpr const char* DepthSubrectHeight = "WarpPulse.Depth.Subrect.Height";
inline constexpr const char* Backbuffer = "WarpPulse.Backbuffer";
inline constexpr const char* BackbufferSubrectBaseX = "WarpPulse.Backbuffer.Subrect.Base.X";
inline constexpr const char* BackbufferSubrectBaseY = "WarpPulse.Backbuffer.Subrect.Base.Y";
inline constexpr const char* BackbufferSubrectWidth = "WarpPulse.Backbuffer.Subrect.Width";
inline constexpr const char* BackbufferSubrectHeight = "WarpPulse.Backbuffer.Subrect.Height";
inline constexpr const char* UIColorAlpha = "WarpPulse.UIColorAlpha";
inline constexpr const char* UISubrectBaseX = "WarpPulse.UIColorAlpha.Subrect.Base.X";
inline constexpr const char* UISubrectBaseY = "WarpPulse.UIColorAlpha.Subrect.Base.Y";
inline constexpr const char* UISubrectWidth = "WarpPulse.UIColorAlpha.Subrect.Width";
inline constexpr const char* UISubrectHeight = "WarpPulse.UIColorAlpha.Subrect.Height";
inline constexpr const char* MVSubrectBaseX = "WarpPulse.MV.Subrect.Base.X";
inline constexpr const char* MVSubrectBaseY = "WarpPulse.MV.Subrect.Base.Y";
inline constexpr const char* MVSubrectWidth = "WarpPulse.MV.Subrect.Width";
inline constexpr const char* MVSubrectHeight = "WarpPulse.MV.Subrect.Height";
inline constexpr const char* NoWarpMask = "WarpPulse.NoWarpMask";
inline constexpr const char* NoWarpSubrectBaseX = "WarpPulse.NoWarpMask.Subrect.Base.X";
inline constexpr const char* NoWarpSubrectBaseY = "WarpPulse.NoWarpMask.Subrect.Base.Y";
inline constexpr const char* NoWarpSubrectWidth = "WarpPulse.NoWarpMask.Subrect.Width";
inline constexpr const char* NoWarpSubrectHeight = "WarpPulse.NoWarpMask.Subrect.Height";
inline constexpr const char* EvalFlags = "WarpPulse.EvalFlags";
inline constexpr const char* DepthInverted = "WarpPulse.DepthInverted";
inline constexpr const char* IsRenderedFrame = "WarpPulse.IsRenderedFrame";
inline constexpr const char* FrameID = "WarpPulse.FrameID";
inline constexpr const char* UsePremultiplyUIAlpha = "WarpPulse.UsePremultiplyUIAlpha";
inline constexpr const char* MatrixBuffer = "WarpPulse.MatrixBuffer";
inline constexpr const char* WorldToViewMatrix = "WarpPulse.WorldToViewMatrix";
inline constexpr const char* ViewToClipMatrix = "WarpPulse.ViewToClipMatrix";
inline constexpr const char* PrevRenderedWorldToViewMatrix = "WarpPulse.PrevRenderedWorldToViewMatrix";
inline constexpr const char* PrevRenderedViewToClipMatrix = "WarpPulse.PrevRenderedViewToClipMatrix";
inline constexpr const char* JitterOffsetX = "Jitter.Offset.X";
inline constexpr const char* JitterOffsetY = "Jitter.Offset.Y";
inline constexpr const char* MotionVectors = "MotionVectors";
}
struct Subrect {
 int32_t baseX;
 int32_t baseY;
 int32_t width;
 int32_t height;
};
static_assert(sizeof(Subrect) == 16, "Subrect is 4 x int32");
enum WarpPulseEvalFlags : uint32_t {
 kEvalFlagAlreadyRendered = 1u << 0,
};
enum WPResult : uint32_t {
 kResultSuccess = 0x00000000,
 kResultFail01 = 0xBAD00001,
 kResultFail02 = 0xBAD00002,
 kResultFail04 = 0xBAD00004,
 kResultFail05 = 0xBAD00005,
 kResultFail07 = 0xBAD00007,
 kResultFail0D = 0xBAD0000D,
 kResultFail00 = 0xBAD00000,
};
}

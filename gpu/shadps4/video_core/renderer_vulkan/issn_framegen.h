// SPDX-License-Identifier: GPL-2.0-or-later
// issn-axy: FSR 3.1 frame generation (ISSN_FRAME_GEN=1). From two finished frames of the game it
// makes the one in between, and the presenter shows it before the game's frame: 60 FPS on the
// screen become 120. AMD's FSR 3.1.6 frame interpolation through FireBurn/FSR-Vulkan (MIT, native
// Vulkan, any GPU). After the Bloodborne port's FrameGenerator (Supermedo's bloodborne_pc,
// vk_frame_generation.cpp, GPL-2.0-or-later); the inputs here are Second Son's own.
//
// Inputs: the depth and motion vectors are copied where the game's T2x resolve is replaced
// (Capture, from the DLSS / FSR 4 / XeSS slot, so frame generation needs one of those as
// anti-aliasing); the colour is the presenter's finished frame (Generate). Frames without a
// capture (menus, movies) are shown as they are.

#pragma once

#include <memory>
#include <optional>
#include "common/types.h"
#include "video_core/renderer_vulkan/issn_fsr4.h"
#include "video_core/renderer_vulkan/vk_common.h"

namespace Vulkan {

class Instance;
class Scheduler;

namespace FrameGen {

/// Frame generation can run this session: the anti-aliasing is DLSS, FSR 4 or XeSS (the depth and
/// motion capture needs that slot). The presenter keeps twice the frames then.
bool Wanted();

/// On (ISSN_FRAME_GEN=1 at start, the in-game menu's switch live), Wanted, and not switched off
/// by a failure (the game's frames are then shown alone).
bool Active();

/// The in-game menu's switch (live); turning it on starts a new history.
void SetEnabled(bool on);
bool Enabled();

/// The rasterizer, where the resolve is replaced: this frame's depth (reversed Z, the depth
/// aspect is read) and motion vectors (screen UV, current minus previous), both in
/// TransferSrcOptimal layout, at the render size, and the frame's jitter in render pixels.
void Capture(const Instance& instance, Scheduler& scheduler, vk::CommandBuffer cmdbuf,
             const Fsr4Aa::Input& depth, const Fsr4Aa::Input& motion, float jitter_x,
             float jitter_y, bool reset = false);

/// This flip's share of the captures (the presenter, when it prepares the flip, on the GPU
/// thread in stream order): whether a capture arrived since the last flip, and its jitter. Taken
/// there, not where the passes are recorded: with SHADPS4_PRESENT_ASYNC the passes are recorded
/// later, after the next frame's capture may already have run, and frames went without
/// generation while others took the next frame's jitter (10-30 test: "game 48 + FG 38").
struct Ticket {
    bool captured = false;
    float jitter_x = 0.0f, jitter_y = 0.0f;
    bool reset = false;
};
Ticket TakeCapture();

/// The presenter, after a frame was composed into `frame` (General layout, `width` x `height`,
/// the swapchain's SDR format): writes the frame between the previous one and this into `out`
/// (same size and format; left in General layout). Without a capture for this frame, or on a
/// failure, `out` gets a copy of `frame` (shown twice, as without generation). True when a frame
/// was generated.
bool Generate(const Instance& instance, Scheduler& scheduler, vk::CommandBuffer cmdbuf,
              const Ticket& ticket, vk::Image frame, vk::Image out, u32 width, u32 height);

/// The HUD-free path (the HUD layer of vk_dlss_upscale.h is on while frame generation is): the
/// upscaler's scene image (`scene`, RGBA8 UNORM, `width` x `height`, ShaderReadOnlyOptimal and
/// left so) is interpolated alone. On success the presenter composites this frame's HUD over
/// `scene` into `composite` (an image of frame generation's own, RGBA16F) and runs the post pass
/// from it into the generated frame: the HUD stays sharp instead of being interpolated. Nothing
/// when no frame was generated (no capture, a failure): then Generate copies the finished frame.
struct SceneFrame {
    vk::ImageView scene;       ///< the generated scene, ShaderReadOnlyOptimal
    vk::Image composite_image; ///< for Dlss::CompositeJob::out_image
    vk::ImageView composite_view;
};
std::optional<SceneFrame> GenerateScene(const Instance& instance, Scheduler& scheduler,
                                        vk::CommandBuffer cmdbuf, const Ticket& ticket,
                                        vk::Image scene, u32 width, u32 height);

/// Frames really generated so far (not the copies of frames without a capture): the overlay
/// shows their rate next to the game's ("100 FPS (game 50 + FG 50)").
u64 GeneratedCount();

/// Frees the context and images (the device is idle).
void Shutdown();

} // namespace FrameGen
} // namespace Vulkan

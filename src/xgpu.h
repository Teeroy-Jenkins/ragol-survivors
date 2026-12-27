// Xbox GPU present (xgpu.c)
#pragma once
#include <stdint.h>
typedef uint32_t u32;
// After the video mode is set: starts pbkit and returns the frame texture (video mode size, 32-bit, pitch =
// width), or NULL when the GPU path is unavailable (the caller keeps the CPU page flip).
u32 *xgpu_init(void);
// Shows the texture at the next vblank and waits for it.
void xgpu_present(void);
// GPU drawing (rgpu.c): after xgpu_init succeeded. frame = the CPU frame surface (SCREEN_W x SCREEN_H XRGB, in
// contiguous memory, pitch 3456), drawn first as the GPU's "CPU layer". 1 = on (rg_active); rg_end then draws + shows the frame.
int xgpu_rt_init(const u32 *frame, int frame_pitch_bytes, int npages, int max_verts);

/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
#ifndef TR_OVERBRIGHT_H
#define TR_OVERBRIGHT_H

/*
Overbright, shared by every renderer (R-01).

The lightmaps are loaded r_mapOverBrightBits - bits darker than the map made
them (tr_bsp.c), so a light of 1.0 fits under 1 / 2^bits, and the last colour
step multiplies the screen back by 2^bits.  That step is one of:
  - the post gamma pass: QL colour correction, or the blit of the render FBO
    to the screen (opengl1 FBO_PostProcess, opengl2 RB_ColorCorrect, vulkan
    gamma pipeline).  It applies r_gamma and 2^bits in a shader;
  - the hardware gamma ramp, only in fullscreen;
  - nothing: then the bits must be 0, or the whole world is 2^bits too dark.

These are pure functions so tests/renderer_overbright_regression.c can check
the decision for every cvar combination without a window.
*/

/* The overbright bits a renderer really uses: r_overBrightBits, dropped to 0
   when nothing can multiply the screen back, clamped to what the colour depth
   holds. */
static ID_INLINE int R_OverbrightBits(int requested, int postGamma, int hardwareGamma, int fullscreen, int colorBits) {
    int bits = requested;

    if (!postGamma && (!hardwareGamma || !fullscreen)) {
        bits = 0;
    }

    if (colorBits > 16) {
        if (bits > 2) {
            bits = 2;
        }
    } else if (bits > 1) {
        bits = 1;
    }

    if (bits < 0) {
        bits = 0;
    }

    return bits;
}

/* What the last colour step multiplies the screen by: the inverse of the
   lightmap scale, so it must come from the effective bits, never from the
   raw r_overBrightBits cvar. */
static ID_INLINE float R_OverbrightScale(int effectiveBits) {
    return (float)(1 << effectiveBits);
}

/* tr.identityLight: what a stage that shows its texels as they are (the
   skybox, rgbGen identityLighting, vertex colours) is multiplied by, so that
   the last colour step's 2^bits brings it back to the texel.  A colour of 1.0
   instead ends 2^bits too bright (R-02: the opengl2 skybox). */
static ID_INLINE float R_OverbrightIdentityLight(int effectiveBits) {
    return 1.0f / R_OverbrightScale(effectiveBits);
}

/* opengl2 renders straight to the back buffer unless something asks for its
   render FBO.  Overbright asks for it when, without a post gamma pass, the
   bits would be dropped (windowed, or no hardware gamma).  opengl1 and vulkan
   always have their FBO (r_fbo 1 by default), so they never lose them. */
static ID_INLINE int R_OverbrightWantsFbo(int requested, int hardwareGamma, int fullscreen, int colorBits) {
    return R_OverbrightBits(requested, 0, hardwareGamma, fullscreen, colorBits) == 0 &&
           R_OverbrightBits(requested, 1, hardwareGamma, fullscreen, colorBits) > 0;
}

#endif

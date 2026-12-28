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
#ifndef TR_DSTALPHA_H
#define TR_DSTALPHA_H

/*
Destination alpha in shader blend functions, shared by the renderers (R-03).

The game window has no alpha channel (sdl_glimp.c asks for SDL_GL_ALPHA_SIZE
0), and Quake III / Quake Live shaders were made for a frame buffer like that:
there the destination alpha always reads as 1, so GL_DST_ALPHA is GL_ONE and
GL_ONE_MINUS_DST_ALPHA is GL_ZERO.  The renderers draw the scene into an
RGBA render FBO instead, where the alpha is whatever the earlier stages left
(a "blendfunc blend" stage writes src_a^2 + dst_a (1 - src_a)), so a stage
such as the lightmap of textures/base_support/support1shiny
(GL_DST_COLOR GL_ONE_MINUS_DST_ALPHA) adds part of the unlit colour back and
the surface comes out brighter than it does on the window.

Substituting the factor a frame buffer without alpha gives keeps every
shader looking the same with or without the FBO.  opengl2 has done this since
ioquake3 (r_ignoreDstAlpha, default 1); opengl1 does it always.

A pure function so tests/renderer_dstalpha_regression.c can check it.
*/

/* the blendfunc factor name to parse in place of name, for a shader drawn on
   a frame buffer whose alpha reads as 1 */
static inline const char* R_OpaqueTargetBlendName(const char* name) {
    if (!Q_stricmp(name, "GL_DST_ALPHA"))
        return "GL_ONE";
    if (!Q_stricmp(name, "GL_ONE_MINUS_DST_ALPHA"))
        return "GL_ZERO";
    return name;
}

#endif

/*
===========================================================================
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
===========================================================================
*/
#ifndef TR_TEXUNITS_H
#define TR_TEXUNITS_H

/*
Every texture unit of the renderer, one list a pass.  Units are chosen here
and nowhere else.

Two samplers of one program must not share a unit: a 2D and a shadow sampler
on the same one make every draw of the program fail on NVIDIA, and two of the
same type read the same texture.  The compiler checks each list, and
GLSL_CheckTextureUnits checks what every linked program really got.

Units 0 to 6 (NUM_TEXTURE_BUNDLES) are tracked by GL_BindMultiTexture.  The
units of an effect's own pass start at 7, and passes reuse each other's: each
binds what it reads before it draws.  That includes the main pass, so a texture
that it reads from unit 7 up is bound again before the draws that read it.

To add a sampler: take a unit that is free in its pass's list (the main pass
has 8, 9 and 14 left) and stay under 16 samplers a program, all GL 4.1 gives
to a stage.
*/

/* the lighting pass: lightall, generic, dlight, pshadow, and the ssr material pass, which reads some of them */
#define TEXUNITS_MAIN(X) \
    X(TB_DIFFUSEMAP, 0) \
    X(TB_LIGHTMAP, 1) \
    X(TB_NORMALMAP, 2) \
    X(TB_DELUXEMAP, 3) \
    X(TB_SPECULARMAP, 4) \
    X(TB_SHADOWMAP, 5) \
    X(TB_CUBEMAP, 6) \
    X(AO_TMU, 7)          /* ambient occlusion */ \
    X(WET_TMU, 10)        /* wetness mask, FX-42 */ \
    X(CS_TMU, 11)         /* contact shadows */ \
    X(SOFT_TMU, 12)       /* opaque depth for the soft sprites and beams; generic only */ \
    X(DSHADOW_TMU, 13)    /* atlas of the dynamic light shadows, a sampler2DShadow */ \
    X(SSGI_TMU, 15)       /* indirect light */

/* second names of the main pass's units, for the programs below that read other things there */
#define TEXUNITS_MAIN_ALIASES(X) \
    X(TB_COLORMAP, 0) \
    X(TB_LEVELSMAP, 1) \
    X(TB_SHADOWMAP3, 1) \
    X(TB_SHADOWMAP2, 3) \
    X(TB_SHADOWMAP4, 6) \
    X(NUM_TEXTURE_BUNDLES, 7)

/* full screen programs of tr_glsl.c, on the tracked units */
#define TEXUNITS_SHADOWMASK(X) /* the sun shadow mask */ \
    X(TB_COLORMAP, _) \
    X(TB_SHADOWMAP, _) \
    X(TB_SHADOWMAP2, _) \
    X(TB_SHADOWMAP3, _) \
    X(TB_SHADOWMAP4, _)
#define TEXUNITS_TONEMAP(X) /* tone mapping, film (its LUT) and the QL bloom */ \
    X(TB_COLORMAP, _) \
    X(TB_LEVELSMAP, _)
#define TEXUNITS_DEPTHPOST(X) /* dof, refraction, shock waves, plasma, heat haze, depth blur: colour, depth, water depth */ \
    X(TB_COLORMAP, _) \
    X(TB_LIGHTMAP, _) \
    X(TB_NORMALMAP, _)

/* smoke over lava (tr_heathaze.c): the depth, and a 3D noise that is unbound again after the draw */
#define TEXUNITS_LAVASMOKE(X) \
    X(LAVA_NOISE_TMU, 1)
#define TEXUNITS_LAVASMOKE_READS(X) \
    X(TB_COLORMAP, _) \
    TEXUNITS_LAVASMOKE(X)

/* ambient occlusion (tr_ao.c) */
#define TEXUNITS_AO(X) \
    X(AOTMU_DEPTH, 8) \
    X(AOTMU_INPUT, 9) \
    X(AOTMU_HISTORY, 10) \
    X(AOTMU_NOISE, 11)

/* contact shadows (tr_contactshadow.c); not CS_TMU: the main pass would read the depth left bound there while it draws into it */
#define TEXUNITS_CONTACTSHADOW(X) \
    X(CSTMU_INPUT, 12) \
    X(CSTMU_DEPTH, 14) \
    X(CSTMU_WORLDDEPTH, 15)

/* indirect light (tr_ssgi.c) */
#define TEXUNITS_SSGI(X) \
    X(SGTMU_DEPTH, 7) \
    X(SGTMU_GEO, 8) \
    X(SGTMU_LIGHT, 9) \
    X(SGTMU_INPUT, 10) \
    X(SGTMU_HISTORY, 11) \
    X(SGTMU_MOTION, 12)
/* the tone mapping's levels, read by the gather and the search for red-hot texels, which read no history: they share that unit */
#define TEXUNITS_SSGI_GATHER(X) \
    X(SGTMU_DEPTH, _) \
    X(SGTMU_GEO, _) \
    X(SGTMU_LIGHT, _) \
    X(SGTMU_INPUT, _) \
    X(SGTMU_LEVELS, _)

/* screen space reflections (tr_ssr.c) */
#define TEXUNITS_SSR(X) \
    X(SSRTMU_DEPTH, 7) \
    X(SSRTMU_NORMAL, 8) \
    X(SSRTMU_CUBE, 9) \
    X(SSRTMU_SCENE, 10) \
    X(SSRTMU_CURRENT, 11)

/* lens flares (tr_lensflare.c); they stay clear of 13, the dynamic light shadows' */
#define TEXUNITS_LENSFLARE(X) \
    X(LFTMU_SOURCE, 7) \
    X(LFTMU_HALO, 8) \
    X(LFTMU_ENERGY, 9) \
    X(LFTMU_DIRT, 10) \
    X(LFTMU_DEPTH, 11) \
    X(LFTMU_BLUR, 12)
/* the tone mapping's levels, read by the bright pass and the composite, which do not read the halo: they share its unit */
#define TEXUNITS_LENSFLARE_LEVELS(X) \
    X(LFTMU_SOURCE, _) \
    X(LFTMU_LEVELS, _) \
    X(LFTMU_ENERGY, _) \
    X(LFTMU_DIRT, _) \
    X(LFTMU_DEPTH, _)

/* volumetric light of the dynamic lights (tr_dlightvol.c) */
#define TEXUNITS_DLIGHTVOL(X) \
    X(DVTMU_DEPTH, 7) \
    X(DVTMU_SCATTER, 8)
#define TEXUNITS_DLIGHTVOL_READS(X) /* with the shadow atlas, on the main pass's unit */ \
    TEXUNITS_DLIGHTVOL(X) \
    X(DSHADOW_TMU, _)

/* sun shafts (tr_sunshafts.c); the shadow maps are sampler2DShadow */
#define TEXUNITS_SUNSHAFTS(X) \
    X(SSTMU_DEPTH, 7) \
    X(SSTMU_SHADOW1, 8) \
    X(SSTMU_SHADOW2, 9) \
    X(SSTMU_SHADOW3, 10) \
    X(SSTMU_SHADOW4, 11) \
    X(SSTMU_CURRENT, 12) \
    X(SSTMU_HISTORY, 13) \
    X(SSTMU_NOISE, 14)

/* temporal antialiasing (tr_taa.c) */
#define TEXUNITS_TAA(X) \
    X(TT_DEPTH, 7) \
    X(TT_CURRENT, 8) \
    X(TT_HISTORY, 9) \
    X(TT_VELOCITY, 10) \
    X(TT_PREVVELOCITY, 11)

/* beam effects (tr_beamfx.c) */
#define TEXUNITS_BEAMFX(X) \
    X(BEAMFX_TMU, 7)

/* lava surface (tr_lava.c); it also reads TB_DIFFUSEMAP */
#define TEXUNITS_LAVA(X) \
    X(LAVA_TMU_CRUST, 12) \
    X(LAVA_TMU_SIM, 13) \
    X(LAVA_TMU_DEPTH, 14)

/* blood and water (tr_fluid.c) */
#define TEXUNITS_FLUID(X) \
    X(FTMU_DATA, 7) \
    X(FTMU_DEPTH, 8) \
    X(FTMU_SCENE, 9) \
    X(FTMU_FLUID, 10) \
    X(FTMU_THICK, 11) \
    X(FTMU_GRID_AMBIENT, 12) \
    X(FTMU_GRID_DIRECTED, 13) \
    X(FTMU_GRID_DIR, 14) \
    X(FTMU_CUBE, 15) \
    X(FTMU_MASK, 16) \
    X(FTMU_MIST, 17) \
    X(FTMU_NOISE, 18) \
    X(FTMU_ORDER, 19)

/* smoke (tr_smoke.c); EDIT is for uploads, no program reads it; the shadow maps are sampler2DShadow */
#define TEXUNITS_SMOKE(X) \
    X(STMU_EDIT, 7) \
    X(STMU_DATA, 8) \
    X(STMU_GRID_AMBIENT, 9) \
    X(STMU_GRID_DIRECTED, 10) \
    X(STMU_GRID_DIR, 11) \
    X(STMU_SHADOW1, 12) \
    X(STMU_SHADOW2, 13) \
    X(STMU_SHADOW3, 14) \
    X(STMU_SHADOW4, 15) \
    X(STMU_MAP_A, 16) \
    X(STMU_MAP_B, 17) \
    X(STMU_DEPTH, 18) \
    X(STMU_SCALAR, 19) \
    X(STMU_VELOCITY, 20) \
    X(STMU_NOISE, 21) \
    X(STMU_OBSTACLE, 22) \
    X(STMU_COLOR, 23) \
    X(STMU_CURL, 24) \
    X(STMU_PRESSURE, 25) \
    X(STMU_LIGHTVOL, 26) \
    X(STMU_HISTORY, 27) \
    X(STMU_INFO, 28) \
    X(STMU_COARSE, 29) \
    X(STMU_OCCUPANCY, 30)

/* the names, as enums (the lists with _ for a unit only reuse names of other lists) */
#define TEXUNIT_ENUM(name, unit) name = unit,
enum { TEXUNITS_MAIN(TEXUNIT_ENUM) TEXUNITS_MAIN_ALIASES(TEXUNIT_ENUM) };
enum { TEXUNITS_LAVASMOKE(TEXUNIT_ENUM) };
enum { TEXUNITS_AO(TEXUNIT_ENUM) };
enum { TEXUNITS_CONTACTSHADOW(TEXUNIT_ENUM) };
enum { TEXUNITS_SSGI(TEXUNIT_ENUM) };
enum { TEXUNITS_SSR(TEXUNIT_ENUM) };
enum { TEXUNITS_LENSFLARE(TEXUNIT_ENUM) };
enum { TEXUNITS_DLIGHTVOL(TEXUNIT_ENUM) };
enum { TEXUNITS_SUNSHAFTS(TEXUNIT_ENUM) };
enum { TEXUNITS_TAA(TEXUNIT_ENUM) };
enum { TEXUNITS_BEAMFX(TEXUNIT_ENUM) };
enum { TEXUNITS_LAVA(TEXUNIT_ENUM) };
enum { TEXUNITS_FLUID(TEXUNIT_ENUM) };
enum { TEXUNITS_SMOKE(TEXUNIT_ENUM) };
enum { SGTMU_LEVELS = SGTMU_HISTORY };
enum { LFTMU_LEVELS = LFTMU_HALO };

/*
Compile time checks: the sum of one bit a unit equals their union only when no
unit comes twice.  A clash makes the array size negative, and the name of the
array says which list it is in.
*/
#define TEXUNIT_SUM(name, unit) +(1ull << (name))
#define TEXUNIT_OR(name, unit) | (1ull << (name))
#define TEXUNITS_DISTINCT(LIST) typedef char LIST##_share_a_unit[(0 LIST(TEXUNIT_SUM)) == (0 LIST(TEXUNIT_OR)) ? 1 : -1]
/* a pass's own units: also clear of the tracked ones, and under the 32 that any GL has */
#define TEXUNITS_PRIVATE(LIST) \
    TEXUNITS_DISTINCT(LIST); \
    typedef char LIST##_out_of_range[((0 LIST(TEXUNIT_OR)) & ~0xffffff80ull) == 0 ? 1 : -1]

TEXUNITS_DISTINCT(TEXUNITS_MAIN);
TEXUNITS_DISTINCT(TEXUNITS_SHADOWMASK);
TEXUNITS_DISTINCT(TEXUNITS_TONEMAP);
TEXUNITS_DISTINCT(TEXUNITS_DEPTHPOST);
TEXUNITS_DISTINCT(TEXUNITS_LAVASMOKE_READS);
TEXUNITS_DISTINCT(TEXUNITS_SSGI_GATHER);
TEXUNITS_DISTINCT(TEXUNITS_LENSFLARE_LEVELS);
TEXUNITS_DISTINCT(TEXUNITS_DLIGHTVOL_READS);
TEXUNITS_PRIVATE(TEXUNITS_AO);
TEXUNITS_PRIVATE(TEXUNITS_CONTACTSHADOW);
TEXUNITS_PRIVATE(TEXUNITS_SSGI);
TEXUNITS_PRIVATE(TEXUNITS_SSR);
TEXUNITS_PRIVATE(TEXUNITS_LENSFLARE);
TEXUNITS_PRIVATE(TEXUNITS_DLIGHTVOL);
TEXUNITS_PRIVATE(TEXUNITS_SUNSHAFTS);
TEXUNITS_PRIVATE(TEXUNITS_TAA);
TEXUNITS_PRIVATE(TEXUNITS_BEAMFX);
TEXUNITS_PRIVATE(TEXUNITS_LAVA);
TEXUNITS_PRIVATE(TEXUNITS_FLUID);
TEXUNITS_PRIVATE(TEXUNITS_SMOKE);

#endif

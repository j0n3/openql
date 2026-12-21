// Impact effects (FX-70). Textures from code/tools/gen_impact_assets.py.

// Bone splinters a rocket, grenade or rail knocks off a player
// (cg_impactDebrisFlesh, CG_GoreHitChunks): lit like the gore chunks.
impact/bone
{
	cull none
	{
		map gfx/impact/bone.png
		rgbGen lightingDiffuse
	}
}

// The damage decals (cg_damageDecals, cg_damagedecals.c). Two passes over
// the lit surface: dmgDark takes away (dst * (1 - D): cavities, the shadow
// side of the relief, soot), dmgLight adds back (dst * (1 + H): the lit side
// of the relief, bare metal), so a mark keeps the light of its place. The
// vertex colour scales and fades each pass. 8 x 8 tiles: a column per
// variant, a row per light direction (gen_impact_assets.py); every tile is
// neutral at its border.
impact/dmgDark
{
	nopicmip
	polygonOffset
	{
		clampmap gfx/impact/dmg_dark.png
		blendFunc GL_ZERO GL_ONE_MINUS_SRC_COLOR
		rgbGen vertex
	}
}

impact/dmgLight
{
	nopicmip
	polygonOffset
	{
		clampmap gfx/impact/dmg_light.png
		blendFunc GL_DST_COLOR GL_ONE
		rgbGen vertex
	}
}

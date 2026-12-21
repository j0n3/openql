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

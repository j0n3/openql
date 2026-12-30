lightningBolt1Faded
{
	nopicmip
	novlcollapse
	cull none
	{
		map gfx/misc/lightning3new.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		rgbgen wave sin 1 0.5 0 7.1
		alphagen entity
		tcmod scale 2 1
		tcMod scroll -5 0
	}
	{
		map gfx/misc/lightning3new.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		rgbgen wave sin 1 0.8 0 8.1
		alphagen entity
		tcmod scale -1.3 -1
		tcMod scroll -7.2 0
	}
}

lightningBolt2Faded
{
	nopicmip
	novlcollapse
	cull none
	{
		map gfx/misc/lightning2.jpg
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		tcMod scale 1.5 1
		tcMod scroll -1.8 0
	}
	{
		map gfx/misc/lightning2.jpg
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		tcMod scale -1.5 -1
		tcMod scroll -4 0
	}
}

lightningBolt3Faded
{
	nopicmip
	novlcollapse
	cull none
	{
		map gfx/misc/lightning3.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		rgbgen wave sin 1 0.5 0 7.1
		alphagen entity
		tcmod scale 2 1
		tcMod scroll -5 0
	}
	{
		map gfx/misc/lightning3.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		rgbgen wave sin 1 0.8 0 8.1
		alphagen entity
		tcmod scale -1.3 -1
		tcMod scroll -7.2 0
	}
}

lightningBolt4Faded
{
	nopicmip
	novlcollapse
	cull disable
	{
		map gfx/misc/lightning4.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		tcMod scale 4 1
		tcMod scroll -4 0
	}
}

lightningBolt5Faded
{
	nopicmip
	novlcollapse
	cull disable
	{
		map gfx/misc/lightning5.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		rgbgen wave sin 1 0.1 0 3
		alphagen entity
	}
}

// OSP styles 7-14. Keep the original stages and scale their additive light by entity alpha.

lightningBoltNewFaded
{
	novlcollapse
	nopicmip
	nomipmaps
	cull none
	{
		map gfx/misc/ioql-osp/lightning0.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		rgbgen wave sin 1 0.5 0 1.1
		tcmod scale 2 1
		tcMod scroll -5 0
	}
	{
		map gfx/misc/ioql-osp/lightning0.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		rgbgen wave sin 1 0.8 0 1.1
		tcmod scale -1.3 -1
		tcMod scroll -7.2 0
	}
}

lightningBoltFaded
{
	novlcollapse
	nopicmip
	nomipmaps
	cull none
	{
		map gfx/misc/ioql-osp/lightning1.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		tcMod scale 1 1
		tcMod scroll -2.5 0
	}
	{
		map gfx/misc/ioql-osp/lightning1.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		tcMod scale -1 -1
		tcMod scroll -6 0
	}
}

lightningBoltNew2Faded
{
	novlcollapse
	nopicmip
	nomipmaps
	cull none
	{
		map gfx/misc/ioql-osp/lightning2.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		tcMod scale 1.5 1
		tcMod scroll -1.8 0
	}
	{
		map gfx/misc/ioql-osp/lightning2.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		tcMod scale -1.5 -1
		tcMod scroll -4 0
	}
}

lightningBoltNew3Faded
{
	novlcollapse
	nopicmip
	nomipmaps
	cull none
	{
		map gfx/misc/ioql-osp/lightning3.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		rgbgen wave sin 1 0.5 0 7.1
		tcMod scroll -5 0
	}
	{
		map gfx/misc/ioql-osp/lightning3.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		rgbgen wave sin 1 0.8 0 8.1
		tcMod scroll -7.2 0
	}
}

lightningBoltNew4Faded
{
	novlcollapse
	nopicmip
	cull disable
	{
		map gfx/misc/ioql-osp/lightning4.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		tcMod scale 4 1
		tcMod scroll -4 0
	}
}

lightningBoltNew5Faded
{
	novlcollapse
	nopicmip
	cull disable
	{
		map gfx/misc/ioql-osp/lightning5.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		rgbgen wave sin 1 0.1 0 3
	}
}

lightningBoltNew6Faded
{
	novlcollapse
	nopicmip
	nomipmaps
	cull none
	{
		map gfx/misc/ioql-osp/lightning6.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		rgbgen wave sin 1 0.1 0 3
	}
	{
		map gfx/misc/ioql-osp/lightning6.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		rgbgen wave sin 1 0.1 0 3
	}
}

lightningBoltNew7Faded
{
	novlcollapse
	nopicmip
	nomipmaps
	cull none
	{
		map gfx/misc/ioql-osp/lightning7.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		rgbgen wave sin 1 0.1 0 3
	}
	{
		map gfx/misc/ioql-osp/lightning7.tga
		blendfunc GL_SRC_ALPHA GL_ONE
		alphagen entity
		rgbgen wave sin 1 0.1 0 3
	}
}

/*
===========================================================================
Copyright (C) 2026 OpenQL contributors

This file is part of OpenQL source code.

OpenQL source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenQL source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenQL source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

/*
FX-70: the shapes of the textured debris chips (cg_impactdebris.c).  Small
closed, convex, low poly chunks about one unit across (the chip's size
scales them), irregular so that no two look alike once turned.  Each is a
list of corners and of triangles (the convex hull of the corners, wound
counter clockwise seen from outside, though the drawing does not rely on it:
the chip shaders are two sided and each face is lit by its outward normal,
found from the chunk's centre).  Kept in a header so tests/impactfx_regression.c
can check them: closed (every edge shared by exactly two triangles), convex
and not degenerate.
*/
#ifndef CG_IMPACTMESH_H
#define CG_IMPACTMESH_H

#define DBR_MESH_MAX_VERTS 8
#define DBR_MESH_MAX_TRIS 12

typedef struct {
    const char* name;
    int numVerts, numTris;
    float v[DBR_MESH_MAX_VERTS][3];
    unsigned char t[DBR_MESH_MAX_TRIS][3];
} dbrMesh_t;

enum { DBR_MESH_WEDGE, DBR_MESH_NUGGET, DBR_MESH_SLAB, DBR_MESH_SHARD, DBR_MESH_SPLINTER, DBR_NUM_MESHES };

static const dbrMesh_t dbrMeshes[DBR_NUM_MESHES] = {
    // a broken wedge: a skewed triangular prism
    {"wedge", 6, 8,
     {{-0.95f, -0.55f, -0.30f}, {-0.80f, 0.60f, -0.34f}, {-0.70f, 0.05f, 0.42f},
      {0.90f, -0.45f, -0.28f}, {0.75f, 0.50f, -0.36f}, {0.55f, -0.05f, 0.30f}},
     {{0, 2, 1}, {0, 1, 4}, {0, 5, 2}, {0, 4, 3}, {0, 3, 5}, {1, 2, 4}, {2, 5, 4}, {3, 4, 5}}},
    // a lump: an uneven octahedron
    {"nugget", 6, 8,
     {{0.95f, 0.08f, -0.05f}, {-0.80f, -0.10f, 0.06f}, {0.06f, 0.85f, 0.10f},
      {-0.12f, -0.90f, -0.04f}, {0.10f, 0.04f, 0.62f}, {-0.05f, 0.12f, -0.55f}},
     {{0, 2, 4}, {0, 5, 2}, {0, 4, 3}, {0, 3, 5}, {1, 4, 2}, {1, 2, 5}, {1, 3, 4}, {1, 5, 3}}},
    // a flat flake: a skewed, flattened box
    {"slab", 8, 12,
     {{-0.90f, -0.70f, -0.20f}, {0.85f, -0.80f, -0.24f}, {0.95f, 0.65f, -0.18f}, {-0.75f, 0.80f, -0.22f},
      {-0.70f, -0.55f, 0.22f}, {0.70f, -0.62f, 0.18f}, {0.72f, 0.50f, 0.26f}, {-0.62f, 0.60f, 0.20f}},
     {{0, 3, 1}, {0, 1, 4}, {0, 7, 3}, {0, 4, 7}, {1, 3, 2}, {1, 2, 5},
      {1, 5, 4}, {2, 3, 6}, {2, 6, 5}, {3, 7, 6}, {4, 5, 6}, {4, 6, 7}}},
    // a sharp shard: a lopsided triangular bipyramid
    {"shard", 5, 6,
     {{-1.00f, -0.10f, 0.02f}, {0.30f, -0.70f, -0.08f}, {0.45f, 0.65f, 0.00f},
      {0.05f, 0.00f, 0.48f}, {-0.05f, 0.05f, -0.40f}},
     {{0, 1, 3}, {0, 4, 1}, {0, 3, 2}, {0, 2, 4}, {1, 2, 3}, {1, 4, 2}}},
    // a wood splinter: a long, thin, tapering prism
    {"splinter", 6, 8,
     {{-1.60f, -0.22f, -0.12f}, {-1.55f, 0.20f, -0.14f}, {-1.50f, 0.00f, 0.14f},
      {1.60f, -0.10f, -0.07f}, {1.55f, 0.09f, -0.08f}, {1.50f, 0.00f, 0.06f}},
     {{0, 2, 1}, {0, 1, 3}, {0, 5, 2}, {0, 3, 5}, {1, 2, 5}, {1, 4, 3}, {1, 5, 4}, {3, 4, 5}}},
};

#endif

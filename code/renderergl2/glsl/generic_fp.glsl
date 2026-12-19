uniform sampler2D u_DiffuseMap;

uniform int       u_AlphaTest;

#if defined(USE_AO)
// ambient occlusion (tr_ao.c): set on lightmap and light grid stages only
uniform sampler2D u_AoMap;
uniform vec4      u_AoParams;  // x 1 where it applies, z 1 multiple bounces
#endif

#if defined(USE_CONTACT_SHADOW)
// contact shadows (tr_contactshadow.c): set on lightmap and light grid stages only
uniform sampler2D u_ContactShadowMap;
uniform vec4      u_ContactShadowParams;  // x 1 where they apply, y share of the light taken as direct, z 1 a shadow decal (blob shadow), w 1 the occlusion took its share first (2 with multiple bounce)

// a shadow decal: what the main pass took of the contact shadow c; with r_ao
// it took min(occlusion, c), so beyond the occlusion only min(ao, c) / ao
float ContactBeyondOcclusion(float c)
{
  #if defined(USE_AO)
	if (u_ContactShadowParams.w > 0.5)
	{
		float v = texture2D(u_AoMap, gl_FragCoord.xy * r_FBufScale).r;
		if (u_ContactShadowParams.w > 1.5)
			v = max(v, ((v * 0.4838 - 1.2763) * v + 1.7924) * v);
		return min(v, c) / max(v, 0.001);
	}
  #endif
	return c;
}
#endif

#if defined(USE_SSGI)
// screen space indirect light (tr_ssgi.c), last frame's: set on stages lit by
// the lightmap, the vertices or the light grid only
uniform sampler2D u_SsgiMap;
uniform vec4      u_SsgiParams;     // x 1 where it applies, y 1 the texture is the light (lightmap), 0 the surface's colour
uniform mat4      u_SsgiReproject;  // window position and depth to last frame's uv
#endif

// soft sprites (tr_softsprites.c): a blended sprite fades where it meets the
// scene behind it instead of being cut along a line
uniform sampler2D u_SoftDepthMap;
uniform vec4      u_SoftParams;  // x 1 / fade distance (0 off), y 0 fade alpha, 1 colour and alpha, 2 colour to white, 3 debug, z how far an explosion may reach before its plane
uniform vec4      u_SoftBall;    // an explosion: xyz its centre, w its radius (0: a flat sprite)
uniform vec4      u_ViewInfo;    // x zFar / zNear, y zFar, zw 1 / depth texture size

// light tricks of the map (tr_beams.c): a cone or shaft of light drawn as a
// hollow mesh with an additive shader fades out towards its silhouette and
// along its length, a sheet, a glow card or a ray ribbon as it turns edge on,
// a flare sprite as the eye comes into it; all (with the soft params above)
// where they meet the walls and the floor
uniform vec4      u_BeamApex;    // xyz centre of the narrow end, w 1 / length (0 off)
uniform vec4      u_BeamAxis;    // xyz axis towards the wide end (a sheet: its normal; a ribbon: down), w 1 a volume, 2 a sheet, 3 a ribbon, 4 a sprite
uniform vec4      u_BeamShape;   // x radius at the apex (a ribbon: half its width; a sprite: its size), y at the wide end, z silhouette fade width, w fade along the length
uniform vec4      u_BeamParams;  // x dust, y time, z 1 debug (r_softBeams 3), w where a beam ends as a part of its length (0: no beam, it fades by depth alone)
uniform vec3      u_ViewOrigin;
varying vec3      var_Position;

varying vec2      var_DiffuseTex;

varying vec4      var_Color;

// how far down a beam a fragment is, 0 at the lamp, 1 at the far end
float BeamAlong()
{
	return dot(var_Position - u_BeamApex.xyz, u_BeamAxis.xyz) * u_BeamApex.w;
}

/*
Where a beam meets the scene, from the depth between its fragment and the
scene behind it.  A cone is a hollow shell: its far side is often a few units
off the wall its lamp hangs on, all the way down, and must not fade there.
So the range is a quarter of the beam's radius at the fragment, and nothing
fades at the lamp.  Where a beam ends on the floor BeamFade does it along the
axis, on the near and the far side alike, whatever is behind.
*/
float BeamDepthFade(float behind)
{
	float along = BeamAlong();
	float range = 0.25 * mix(u_BeamShape.x, u_BeamShape.y, clamp(along, 0.0, 1.0));
	float soft = clamp(behind / clamp(range, 2.0, max(1.0 / u_SoftParams.x, 2.0)), 0.0, 1.0);
	return mix(1.0, soft, smoothstep(0.05, 0.3, along));
}

float BeamHash(vec3 p)
{
	p = fract(p * 0.3183099 + vec3(0.71, 0.113, 0.419));
	p *= 17.0;
	return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float BeamNoise(vec3 x)
{
	vec3 i = floor(x);
	vec3 f = fract(x);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(mix(BeamHash(i),                   BeamHash(i + vec3(1.0, 0.0, 0.0)), f.x),
	               mix(BeamHash(i + vec3(0.0, 1.0, 0.0)), BeamHash(i + vec3(1.0, 1.0, 0.0)), f.x), f.y),
	           mix(mix(BeamHash(i + vec3(0.0, 0.0, 1.0)), BeamHash(i + vec3(1.0, 0.0, 1.0)), f.x),
	               mix(BeamHash(i + vec3(0.0, 1.0, 1.0)), BeamHash(i + vec3(1.0, 1.0, 1.0)), f.x), f.y), f.z);
}

/*
How much of a beam fragment is kept.  A volume of light looks brightest
through its middle and thins out to nothing at its edge, where the eye ray
only grazes it; the mesh has a hard edge there instead.  The eye ray of this
fragment passes the axis at some distance d, never more than the
fragment's own distance r from it: through a round beam the ray would cross
a chord of sqrt(1 - (d/r)^2) of its diameter, 1 through the middle and 0 at
the edge, whatever the number of sides and however the cone is seen.  The
fragment fades over the last part of that.  Looking along the axis there is
no edge to fade.  The middle keeps all of its brightness.
*/
float BeamFade()
{
	vec3 rel = var_Position - u_BeamApex.xyz;
	vec3 toFrag = var_Position - u_ViewOrigin;
	vec3 D = toFrag / max(length(toFrag), 0.001);
	float keep, along = 0.0;

	if (u_BeamAxis.w < 1.5)
	{
		vec3 ax = u_BeamAxis.xyz;
		vec3 w0 = u_ViewOrigin - u_BeamApex.xyz;
		float b = dot(D, ax);
		float s2 = max(1.0 - b * b, 1e-5);
		// the closest points of the eye ray and of the axis
		float t = (dot(ax, w0) - b * dot(D, w0)) / s2;
		float u = (b * dot(ax, w0) - dot(D, w0)) / s2;
		float d = length(w0 + u * D - t * ax);
		float r = length(rel - dot(rel, ax) * ax);
		float x = clamp(d / max(r, 1.0), 0.0, 1.0);
		float edge = sqrt(1.0 - x * x);

		keep = smoothstep(0.0, u_BeamShape.z, edge);
		keep = mix(1.0, keep, smoothstep(0.08, 0.3, sqrt(s2)));
		along = clamp(BeamAlong(), 0.0, 1.0);
	}
	else if (u_BeamAxis.w < 2.5)
	{
		// a flat sheet or a glow card: faded as it turns edge on
		keep = smoothstep(0.0, u_BeamShape.z, abs(dot(u_BeamAxis.xyz, D)));
	}
	else if (u_BeamAxis.w < 3.5)
	{
		// a ribbon turned to the eye about its axis: the chord through a
		// round shaft that far out from the middle of its width
		vec3 ax = u_BeamAxis.xyz;
		float x = clamp(length(rel - dot(rel, ax) * ax) / max(u_BeamShape.x, 1.0), 0.0, 1.0);
		keep = smoothstep(0.0, u_BeamShape.z, sqrt(1.0 - x * x));
		along = clamp(BeamAlong(), 0.0, 1.0);
	}
	else
	{
		// a sprite: faded out as the eye comes into it, so a halo does not
		// fill the view (the depth fade takes where it meets its lamp)
		keep = smoothstep(0.25, 1.5, length(toFrag) / max(u_BeamShape.x, 1.0));
	}

	// a beam fades out into the floor over the soft range, at most a quarter of its length
	if (u_BeamParams.w > 0.0 && u_SoftParams.x > 0.0)
		keep *= smoothstep(0.0, 1.0, (u_BeamParams.w - along) * max(u_SoftParams.x / u_BeamApex.w, 4.0));

	// the light thins out away from the lamp
	keep *= 1.0 - u_BeamShape.w * smoothstep(0.3, 1.0, along);

	// dust drifting through it, slowly: as much brighter as darker
	if (u_BeamParams.x > 0.0)
	{
		vec3 q = var_Position * (1.0 / 22.0) + vec3(0.0, 0.0, u_BeamParams.y * 0.06);
		float n = BeamNoise(q) * 0.65 + BeamNoise(q * 2.3 + vec3(7.1, 3.3, 1.7)) * 0.35;
		keep *= 1.0 + u_BeamParams.x * (n * 2.0 - 1.0);
	}
	return keep;
}

// how far the opaque scene is at a pixel this many pixels away
float SoftSceneZ(vec2 offset)
{
	return u_ViewInfo.y / mix(u_ViewInfo.x, 1.0, texture2D(u_SoftDepthMap, (gl_FragCoord.xy + offset) * u_ViewInfo.zw).r);
}

/*
An explosion may cover what stands a little before its plane only if that
surface looks at its centre: the floor it burns on, not the near side of a
wall, a pillar or a player it is behind.  The surface comes from the depth of
the nearest neighbours on each axis, so an edge does not bend it.
rayX, rayY: how the sprite's plane moves from a pixel to the next.
*/
float SoftBallFaces(float sceneZ, float fragZ, vec3 rayX, vec3 rayY)
{
	float r = SoftSceneZ(vec2(1.0, 0.0)), l = SoftSceneZ(vec2(-1.0, 0.0));
	float u = SoftSceneZ(vec2(0.0, 1.0)), d = SoftSceneZ(vec2(0.0, -1.0));
	vec3 ray = var_Position - u_ViewOrigin;
	vec3 ex = abs(r - sceneZ) < abs(l - sceneZ) ? (ray + rayX) * r - ray * sceneZ : ray * sceneZ - (ray - rayX) * l;
	vec3 ey = abs(u - sceneZ) < abs(d - sceneZ) ? (ray + rayY) * u - ray * sceneZ : ray * sceneZ - (ray - rayY) * d;
	vec3 n = cross(ex, ey);
	vec3 toBall = u_SoftBall.xyz - (u_ViewOrigin + ray * (sceneZ / fragZ));
	float side = dot(n, toBall) / max(length(n), 1e-6);
	return smoothstep(0.0, 8.0, dot(n, ray) < 0.0 ? side : -side);
}

void main()
{
	vec4 color  = texture2D(u_DiffuseMap, var_DiffuseTex);

	float alpha = color.a * var_Color.a;
	if (u_AlphaTest == 1)
	{
		if (alpha == 0.0)
			discard;
	}
	else if (u_AlphaTest == 2)
	{
		if (alpha >= 0.5)
			discard;
	}
	else if (u_AlphaTest == 3)
	{
		if (alpha < 0.5)
			discard;
	}

	gl_FragColor.rgb = color.rgb * var_Color.rgb;

	float occlusion = 1.0;
#if defined(USE_AO)
	if (u_AoParams.x > 0.5)
	{
		float v = texture2D(u_AoMap, gl_FragCoord.xy * r_FBufScale).r;
		// GTAO's multiple bounce fit for a mid grey: the albedo is in
		// another stage
		if (u_AoParams.z > 0.5)
			v = max(v, ((v * 0.4838 - 1.2763) * v + 1.7924) * v);
		occlusion = v;
	}
#endif
#if defined(USE_CONTACT_SHADOW)
	if (u_ContactShadowParams.x > 0.5)
	{
		// the direct share takes the darker of occlusion and contact shadow,
		// never both; the ambient share the occlusion alone
		float raw = texture2D(u_ContactShadowMap, gl_FragCoord.xy * r_FBufScale).r;
		if (u_ContactShadowParams.z > 0.5)
		{
			// a blob shadow, blended dst * (1 - src): the surface below
			// already took the contact shadow m, so take away only what the
			// blob would darken beyond it
			float m = mix(1.0, ContactBeyondOcclusion(raw), u_ContactShadowParams.y);
			gl_FragColor.rgb = vec3(1.0) - min(vec3(1.0), (vec3(1.0) - gl_FragColor.rgb) / max(m, 0.001));
		}
		else
			occlusion = mix(occlusion, min(occlusion, raw), u_ContactShadowParams.y);
	}
#endif
	gl_FragColor.rgb *= occlusion;
#if defined(USE_SSGI)
	if (u_SsgiParams.x > 0.5)
	{
		vec4 q = u_SsgiReproject * vec4(gl_FragCoord.xy * r_FBufScale, gl_FragCoord.z, 1.0);
		vec3 indirect = q.w > 0.0 ? texture2D(u_SsgiMap, q.xy / q.w).rgb : vec3(0.0);
		// added to the light: a lightmap stage takes it as it is, the
		// diffuse stage after multiplies it; a lit colour stage multiplies it here
		gl_FragColor.rgb += u_SsgiParams.y > 0.5 ? indirect : indirect * color.rgb;
	}
#endif
	float depthSoft = 1.0;
	if (u_SoftParams.x > 0.0)
	{
		float fragZ  = u_ViewInfo.y / mix(u_ViewInfo.x, 1.0, gl_FragCoord.z);
		float sceneZ = SoftSceneZ(vec2(0.0));
		float behind = sceneZ - fragZ;
		float perUnit = u_SoftParams.x;
		if (u_SoftBall.w > 0.0)
		{
			// a ball, not a card: its front is this much nearer than the
			// sprite, 0 at the rim.  It is whole down to the sprite's plane,
			// then fades out up to the front, where it sinks into the floor.
			// Drawn with no depth test: what hides it is found here
			vec3 rel = var_Position - u_SoftBall.xyz;
			float bulge = sqrt(max(u_SoftBall.w * u_SoftBall.w - dot(rel, rel), 0.0));
			float reach = min(bulge, u_SoftParams.z);
			vec3 rayX = dFdx(var_Position), rayY = dFdy(var_Position);
			float shown = behind < 0.0 ? SoftBallFaces(sceneZ, fragZ, rayX, rayY) : 1.0;
			behind += reach;
			if (behind <= 0.0 || shown <= 0.0)
				discard;
			behind *= shown;
			perUnit = 1.0 / max(1.0 / u_SoftParams.x - (bulge - reach), max(reach, 0.001));
		}
		// also off the near plane, which cuts a sprite the camera is in
		float soft = (u_BeamApex.w > 0.0 && u_BeamParams.w > 0.0 ? BeamDepthFade(behind) : clamp(behind * perUnit, 0.0, 1.0))
		           * clamp((fragZ - u_ViewInfo.y / u_ViewInfo.x) * u_SoftParams.x, 0.0, 1.0);
		soft = soft * soft * (3.0 - 2.0 * soft);
		depthSoft = soft;
		if (u_SoftParams.y < 0.5)
			alpha *= soft;
		else if (u_SoftParams.y < 1.5)
		{
			gl_FragColor.rgb *= soft;
			alpha *= soft;
		}
		else if (u_SoftParams.y < 2.5)
			gl_FragColor.rgb = mix(vec3(1.0), gl_FragColor.rgb, soft);
		else
		{
			// r_softSprites 2: what fades and what does not
			gl_FragColor.rgb = vec3(1.0 - soft, soft, 0.0);
			alpha = 1.0;
		}
	}
	if (u_BeamApex.w > 0.0)
	{
		float keep = BeamFade();
		gl_FragColor.rgb *= keep;
		alpha *= keep;
		// r_softBeams 3: green what is kept, red what the beam fade takes, blue what the depth fade takes
		if (u_BeamParams.z > 0.5)
			gl_FragColor = vec4(0.25 * (1.0 - keep), 0.25 * keep * depthSoft, 0.25 * (1.0 - depthSoft), 1.0);
	}
	gl_FragColor.a = alpha;
}

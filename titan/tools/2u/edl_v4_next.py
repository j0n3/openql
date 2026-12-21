"""Point the rough-v4 EDL drafts (edit/2u/*-v4.json) at the build-next comps and takes."""
import json
E = "/mnt/500ssd/showcase/edit/2u"
VO = "/home/j0n3/showcase/overflow-2u/kit-2u/vo/film"
OC = "${O}/comp"
NT = "${O}/takes"
CH = {
 "03-sprites": {"zoom": {"src": f"{OC}/03-sprites/03a3-softsprites_flicker3-next.mov", "out": 4.95, "hold": 0.6,
                         "game": {"src": f"{NT}/03-sprites/03a-softsprites-zoom/ss1-next.mkv", "in": 0}},
                "loupe": {"src": f"{OC}/03-sprites/03b3-softsprites_loupe3-next.mov"}},
 "04-grading": {"grid": {"src": f"{OC}/04-grading/04a3-lut_grid4x3-next.mov"}},
 "05-lights": {"hook": {"src": f"{NT}/05-lights/05a5-chase-lightfx-3s/on-next.mkv"},
               "flicker": {"src": f"{OC}/05-lights/05a5-lightfx_flicker3-next.mov",
                           "game": {"src": f"{NT}/05-lights/05a5-chase-lightfx-3s/on-next.mkv", "in": 1.0}},
               "freeze": {"src": f"{OC}/05-lights/05c6-volumetric_ramp3-next.mov"}},
 "06-smoke": {"grid": {"src": f"{OC}/06-smoke/06b4-smoke_grid3-next.mov"},
              "turb": {"src": f"{OC}/06-smoke/06c3-turbulence_flicker3-next.mov", "out": 5.0},
              "turbheat": {"src": f"{OC}/06-smoke/06c-turbulence_heat-next.mov"}},
 "07-screenspace": {"ao": {"src": f"{OC}/07-screenspace/07a3-ao_flicker3-next.mov"},
                    "heat": {"src": f"{OC}/07-screenspace/07a2-ao_heat-next.mov"},
                    "taa": {"src": f"{OC}/07-screenspace/07d3-taa_loupe3-next.mov"},
                    "ssgi": {"src": f"{OC}/07-screenspace/07e3-ssgi_flicker3-next.mov"},
                    "ssgiheat": {"src": f"{OC}/07-screenspace/07e-ssgi_heat-next.mov"}},
 "11-lava": {"grid": {"src": f"{OC}/11-lava/11b4-lava_grid3-next.mov"},
             "haze": {"src": f"{OC}/11-lava/11c4-heathaze_flicker3-next.mov", "out": 5.0},
             "caustics": {"src": f"{OC}/11-lava/11d3-caustics_flicker3-next.mov", "out": 5.0},
             "caustheat": {"src": f"{OC}/11-lava/11d3-caustics_heat-g2-next.mov"}},
}
NOTE = ("rough-v4: three-state comparisons STOCK -> OPENQL -> OPENQL + cvar. STOCK = tools/looks/stock.json "
        "(build-independent). OPENQL / subject takes on build-next (3e5b7943 lava fix + 2358b389 edge-chip net fix), "
        "com_seed 1; retribution lava (11b, 11c) reuses the b27665d3 seed takes (unchanged by the lava fix). "
        "Heat and debug views stay subject-only. Steps measured in review/checks/stock/steps/steps-next.md.")
for ch, edits in CH.items():
    p = f"{E}/{ch}-v4.json"
    d = json.load(open(p))
    d["voice_dir"] = VO
    d["notes"] = NOTE
    names = {c["name"]: c for c in d["clips"]}
    for name, kv in edits.items():
        names[name].update(kv)
    json.dump(d, open(p, "w"), indent=1)
    print("updated", p)

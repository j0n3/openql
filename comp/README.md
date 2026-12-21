# showcomp: compositing kit (2560x1440, 60 fps, ProRes 422 HQ)
Requires python3, Pillow, numpy, ffmpeg (with prores_ks, libx264). `python3 comp/showcomp.py --help`.
Samples: `python3 comp/examples/make_samples.py --src STILLS --out OUT`.
Counter in a corner over a bright clip: `counter --clip X --pos 2150,1060 --size 240 --dim 0 --scrim 0.6 --count-start 0.2 --count-dur 5`.

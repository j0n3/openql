"""The shooting range (O-32's aim events): reserved. O-32 builds the range here
(firing points, backstops, lanes with distance markers) and lists its
targets in its stations (the station file's "targets", g_oly_generic.c
spawns them).
"""
from .kit import *
from .park import PLOTS

PLOT = PLOTS["aim"]


def build(m):
    """The venue's geometry, inside PLOT; returns its stations ({event: station})."""
    return {}


def plan(rect, text):
    pass

"""The jump venue (O-30's movement jumps): reserved. O-30 builds here the
circle jump line, the ramp, the row of trampolines and the drop tower.
"""
from .kit import *
from .park import PLOTS

PLOT = PLOTS["jump"]


def build(m):
    """The venue's geometry, inside PLOT; returns its stations ({event: station})."""
    return {}


def plan(rect, text):
    pass

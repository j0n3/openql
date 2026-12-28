"""The park circuit (O-29's courses): reserved. O-29 builds here the bunny
hop curve, the slalom and the obstacle course (gates go in the station
file).
"""
from .kit import *
from .park import PLOTS

PLOT = PLOTS["course"]


def build(m):
    """The venue's geometry, inside PLOT; returns its stations ({event: station})."""
    return {}


def plan(rect, text):
    pass

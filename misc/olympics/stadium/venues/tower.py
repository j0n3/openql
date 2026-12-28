"""The climbing tower and rocket field (O-31's weapon events): reserved.
O-31 builds here the plasma climbing walls, the rocket and grenade jump
fields, the speed tunnel and the rocket and plasma circuit.
"""
from .kit import *
from .park import PLOTS

PLOT = PLOTS["weapon"]


def build(m):
    """The venue's geometry, inside PLOT; returns its stations ({event: station})."""
    return {}


def plan(rect, text):
    pass

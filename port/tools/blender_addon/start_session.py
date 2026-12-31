# Started by the SvR2011 Mod Maker ("Open Blender" / "Edit in Blender"): blender --python start_session.py
# Loads the companion add-on for this Blender session only. Nothing is installed or saved into Blender's settings.
import os
import sys

here = os.path.dirname(os.path.abspath(__file__))
if here not in sys.path:
    sys.path.insert(0, here)
import svr2011_companion

svr2011_companion.register()

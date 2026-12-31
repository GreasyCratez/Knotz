"""params.py - the parameter list for the skin, read from the plugin's own dump (build/params.json, written by the SDK build)."""
import json
import os

PATH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "params.json")
with open(PATH, encoding="utf-8") as f:
    DUMP = json.load(f)
PARAMS = DUMP["params"]
NAMES = [p["name"] for p in PARAMS]
CHOICES = {p["name"]: p["choices"] for p in PARAMS if p["kind"] == "choice"}
BOOLS = [p["name"] for p in PARAMS if p["kind"] == "bool"]
DEFAULTS = {p["name"]: p["default"] for p in PARAMS}
TEXTS = {p["name"]: p["display"] for p in PARAMS}
IDS = [p["id"] for p in PARAMS]

# Q-Link columns, top to bottom (BENT's are in bent_spec)
PEDAL = [["Record", "Overdub", "Replace", "Insert"], ["Multiply", "Stutter Paste", "Mute", "Restart"], ["Undo", "Clear", "Auto", "Engage"],
         ["Dry / Loop", "Decay", "Head Mix", "Quantise"]]
HEAD = [["Head Mix", "Head Pitch", "Stutter", "Reverse"], ["Head", "Drift", "Feed", "Glide"], ["Dry / Loop", "Low Cut", "High Cut", "Output"]]
HISTORY = [["Scroll", "Scroll Step", "Keep", "Undo"], ["Quantise", "Restart", "Mute", "Clear"]]

"""Where the camera stands when the cars are photographed (bake_fleet.py), for the game's four picture levels: metres from
the car's middle, metres above the ground. It is where the game's own camera stands, so a car has the perspective of the
road under it and sits flat on all four wheels (the owner's choice out of five versions, v3.16)."""
CAMERA = [(5.75, 2.25), (8.25, 2.25), (13.0, 2.25), (26.0, 2.25)]


def stand_back(length, height):
    """long and tall vehicles are looked at from farther back (the chase camera does the same)"""
    return max(length - 4.8, 0) / 2 + max(height - 1.5, 0) * 1.5

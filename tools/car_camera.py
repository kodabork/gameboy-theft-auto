"""Where the camera stands when the cars are photographed (bake_fleet.py), for the game's four picture levels: metres from
the car's middle, metres above the ground. The game's own stands at 3/4 of both: the same slope, so the cars sit flat on
the road, but less stretched (the owner chose halfway between the exact perspective and half of it, v3.16)."""
CAMERA = [(7.67, 3.0), (11.0, 3.0), (17.33, 3.0), (34.67, 3.0)]


def stand_back(length, height):
    """long and tall vehicles are looked at from farther back (the chase camera does the same)"""
    return max(length - 4.8, 0) / 2 + max(height - 1.5, 0) * 1.5

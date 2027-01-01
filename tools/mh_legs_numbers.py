# Where the pictures of mh_legs.py are kept (v3.17). Its own file: share_columns.py needs it without the MakeHuman files.
STEPS = 12                        # pictures a stride, legs
SWAYS = 6                         # and upper body
COUNT = (9 + 16) * STEPS + 2 * 9 + 6 * 9 * SWAYS


def number(n, bohdan, dee, block):
    """the picture number of n (game.c leg_picture()). There are no spare numbers left: these are the distant pictures of
    Roman, Dee and Marta, who are always drawn with their near ones (scene.s). Hers that aim hold the muzzle flash."""
    if n >= 318: return dee + 2 * block + block + 37 * ((n - 318) // 36) + (n - 318) % 36
    return (dee if n >= 180 else bohdan) + block + 37 * (n % 180 // 20) + n % 20

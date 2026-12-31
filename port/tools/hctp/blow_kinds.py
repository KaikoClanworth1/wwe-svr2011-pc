"""2011's blows by kind: which act of HCTP's or SYM's disc gives a blow of 2011 its amounts (hctp.txt's 'blow' lines).

One list for both converters (hctp_blows.py; SYM's converter imports it). Acts and kinds only, no amounts: those are read
from the maker's disc. Sorted by name and by hand, not by the motions, and nothing of it played. Only acts 2011 has a
record with an amount for are here (3000 to 3999); the others can't hurt.
A change here changes convert.py's BLOWS too (else every HCTP disc counts as a changed one).
"""
# kind -> the act whose record stands for it, the same number in both games. None: no line, 2011's own record stays (no
# like on the discs)
STANDS = {
    'jab': 3015,
    'punch': 3000,   # every blow of the arm: punches, chops, slaps, elbows, clotheslines; and kicks to the body
    'dropkick': 3211,
    'highkick': 3002,   # kicks to the head, big boots, spinning kicks
    'legkick': 3012,
    'runhead': 3372,   # running, at the head
    'runbody': 3381,   # running, at the body
    'dive': 3501,   # at a standing man, over or off the ropes
    'divelie': 3555,   # from the post on a man who lies
    'divegrab': 3507,   # a dive that takes hold of him
    'stomp': 3850,   # on a man who lies, with the foot or fist
    'drop': 3856,   # on a man who lies, with the body
    'own': None,
}
# kind -> 2011's acts
KINDS = {
    'jab': (
        3000, 3015, 3101, 3106, 3126, 3132),
    'punch': (
        3002, 3003, 3005, 3006, 3007, 3008, 3013, 3014, 3018, 3021, 3028, 3029, 3062, 3071, 3080, 3081, 3082, 3085, 3086, 3092, 3095, 3096,
        3099, 3109, 3110, 3111, 3112, 3114, 3115, 3119, 3128, 3129, 3130, 3131, 3205, 3206, 3209, 3217, 3221, 3226, 3230, 3246, 3269, 3279,
        3281, 3283, 3294, 3295, 3296, 3297, 3299),
    'dropkick': (
        3211, 3236, 3280, 3290),
    'highkick': (
        3004, 3083, 3207, 3210, 3213, 3235, 3271, 3272, 3284, 3286, 3298),
    'legkick': (
        3017, 3105, 3216, 3228),
    'runhead': (
        3301, 3304, 3307, 3310, 3319, 3320, 3321, 3322, 3323, 3324, 3326, 3362, 3367, 3371, 3372, 3377, 3378, 3379, 3380, 3382, 3387, 3391,
        3402, 3404, 3411, 3425, 3428, 3434, 3437, 3459, 3483, 3484, 3485, 3486, 3487, 3488, 3490, 3492, 3494),
    'runbody': (
        3306, 3308, 3313, 3366, 3381, 3407, 3409, 3422, 3430, 3431, 3435, 3446, 3454, 3455, 3456, 3457, 3458, 3480, 3481, 3482, 3493),
    'dive': (
        3501, 3502, 3508, 3509, 3511, 3522, 3523, 3526, 3527, 3528, 3529, 3530, 3531, 3532, 3534, 3535, 3536, 3538, 3539, 3540, 3541, 3700,
        3701, 3702, 3703, 3704, 3705, 3708, 3709, 3753, 3759, 3774, 3775, 3776, 3779, 3780, 3782, 3783, 3784, 3787, 3788, 3789, 3798, 3799,
        3806, 3812, 3813, 3814, 3815, 3816, 3818, 3820, 3821, 3822, 3823, 3849),
    'divelie': (
        3550, 3551, 3552, 3553, 3554, 3555, 3559, 3560, 3561, 3562, 3566, 3568, 3570, 3571, 3572, 3573, 3574, 3576, 3577, 3578, 3579, 3580,
        3583, 3585, 3586, 3588, 3590, 3591, 3594, 3595, 3596, 3610, 3611, 3614, 3621, 3624, 3650, 3651, 3652, 3653),
    'divegrab': (
        3505, 3506, 3507, 3510, 3520, 3521, 3524, 3525, 3781, 3785, 3786, 3817),
    'stomp': (
        3850, 3855, 3860, 3862, 3888, 3897, 3901),
    'drop': (
        3856, 3857, 3859, 3861, 3863, 3864, 3865, 3883, 3884, 3885, 3890, 3893, 3908, 3910, 3933, 3940, 3941, 3942, 3943, 3950),
    'own': (
        3264, 3327, 3412, 3453, 3491),
}
# the same number and the same name in that game: the act's own record, not its kind's
# (3021, 3099, 3228, 3246, 3502, 3523, 3560, 3572, 3577, 3583: the name differs in its number, the motions compared and the same move)
SAME = {
    'hctp': (
        3003, 3014, 3017, 3021, 3028, 3029, 3071, 3085, 3099, 3109, 3114, 3211, 3217, 3228, 3236, 3246, 3362, 3378, 3382, 3409, 3502, 3505,
        3507, 3508, 3521, 3523, 3560, 3572, 3577, 3583, 3585, 3700, 3701, 3702, 3703, 3705, 3709, 3753, 3850, 3856, 3890),
    'sym': (
        3003, 3014, 3017, 3021, 3028, 3029, 3071, 3085, 3099, 3109, 3114, 3211, 3217, 3228, 3236, 3246, 3362, 3378, 3382, 3409, 3502, 3505,
        3507, 3508, 3521, 3523, 3560, 3572, 3577, 3583, 3700, 3701, 3702, 3703, 3705, 3709, 3850, 3856, 3890),
}
# the same number, the name differs in the number at its end only: likely the same move, its motion not compared. Taken by
# its kind until it is (3008 and 3013: compared, other moves)
LIKE = {
    'hctp': (
        3008, 3013, 3015, 3372, 3381, 3407, 3704, 3708, 3884, 3885),
    'sym': (
        3008, 3013, 3015, 3372, 3381, 3407, 3704, 3708),
}


def sources(game):
    """[(2011's act, the disc's act that gives the amounts)] by number; game: 'hctp' or 'sym'"""
    out = {}
    for kind, acts in KINDS.items():
        for act in acts:
            if act in out:
                raise SystemExit('blow_kinds: act %d is there twice' % act)
            out[act] = act if act in SAME[game] else STANDS[kind]
    return [(a, s) for a, s in sorted(out.items()) if s is not None]


def lines(table, game):
    """hctp.txt's lines 'blow <act> <head> <body> <arms> <legs>', for above its first room line. table: the disc's own
    {act: (head, body, arms, legs)}. An act without usable amounts there stops the making: a line left out would give
    another online value without a word"""
    out = []
    for act, src in sources(game):
        v = table.get(src)
        if v is None or len(v) != 4 or not any(v) or not all(0 <= n <= 31 for n in v):
            raise SystemExit('blows: act %d (for 2011\'s %d) has no usable amounts on this disc: %s' % (src, act, v))
        out.append('blow %d %d %d %d %d' % ((act,) + tuple(v)))
    return out

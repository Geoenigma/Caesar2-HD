"""Rewrite the game-speed and scroll-speed tables in Caesar II's data\\C2_START.DAT.

The exe reads 10 game-speed then 10 scroll-speed values (milliseconds between
simulation / scroll steps) at startup. Index 0 is the 100% setting, index 9 is 10%.
The shipped file has 0 ms at 100%, which on a modern CPU means "unlimited":
an empty city runs a whole game year in about a third of a second.

Measured on Windows 11 (v1.01 exe): one game month = ~215 simulation steps, and the
game's clock (ftime) moves in 15.625 ms ticks, so each delay is effectively rounded up
to a whole number of ticks. Seconds per game month ~= 215 * ceil(ms / 15.625) * 15.625 / 1000.

Usage:  python -I tools\\tune_speed.py <path to C2_START.DAT>
        python -I tools\\tune_speed.py <file> --game 15,30,45,60,90,125,170,230,320,460
"""
import argparse

# 100% ... 10%.  Seconds per game month (measured/predicted):
# 3.4, 6.7, 10.1, 13.4, 20.2, 26.9, 37.0, 50.4, 70.6, 100.8
GAME = [15, 30, 45, 60, 90, 125, 170, 230, 320, 460]
# shipped: 0,20,40,60,80,100,120,140,160,180 -- only 100% (0 = every frame) is changed
SCROLL = [30, 40, 60, 80, 100, 120, 140, 160, 170, 180]


def rewrite(path, game, scroll):
    raw = open(path, 'rb').read().decode('latin-1')
    lines = raw.split('\r\n')
    for base, vals in ((0, game), (10, scroll)):
        for i, v in enumerate(vals):
            old = lines[base + i]
            comment = old[old.index('//'):] if '//' in old else ''
            lines[base + i] = f'{v:<29}{comment}'.rstrip() if comment else str(v)
    open(path, 'wb').write('\r\n'.join(lines).encode('latin-1'))


def ints(s):
    v = [int(x) for x in s.split(',')]
    if len(v) != 10:
        raise argparse.ArgumentTypeError('need 10 comma-separated values (100%..10%)')
    return v


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('dat')
    ap.add_argument('--game', type=ints, default=GAME)
    ap.add_argument('--scroll', type=ints, default=SCROLL)
    a = ap.parse_args()
    rewrite(a.dat, a.game, a.scroll)
    print('game speed ms  :', a.game)
    print('scroll speed ms:', a.scroll)

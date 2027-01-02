"""The Dam, a level for assault: up a canyon, across the top of a great dam, down to its turbines and into the reactor.

Five goals.  The attackers land in the west; a second way leads past each of the first goals.
"""

import math

import shapely
from shapely.geometry import Polygon

from level import DEFENDERS, FALL, GOAL, LAKE, POND, RIVER, SKY, WATER, Level, cut, rect

H = 1200
ROCK = dict(flat="FLOOR7_2", wall="DLCLIFF", riser="DLCLIFF", ceil=H, **SKY)
CONC = dict(flat="DLCONC", wall="DLCONC", riser="DLCONC")


def r2(x0, y0, x1, y1):
    return rect(min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1))


def along(pts, w):
    return [
        r2(min(a[0], b[0]) - w // 2, min(a[1], b[1]) - w // 2, max(a[0], b[0]) + w // 2, max(a[1], b[1]) + w // 2)
        for a, b in zip(pts, pts[1:])
    ]


def dam():
    m = Level()
    m.start = (400, 6600)
    m.goals = [(5600, 8400), (10500, 6400), (17100, 6400), (19700, 1750), (11300, 1400)]
    m.back = [(7000, 7000), (12700, 6400), (19900, 6900), (17000, 700), (10300, 2500)]
    yard = dict(flat="DLCONC", wall="DLCONC", riser="DLCONC", ceil=H, **SKY)
    base = {**yard, "ceil": 480}
    grid = {**yard, "ceil": 720}
    pipe = dict(flat="DLGRATE", wall="DLPIPE", top="CEIL5_1", light=128)
    # ---- the landing and the canyon, one outline of rock
    road = [(2400, 6600), (4200, 6600), (4200, 8400), (7000, 8400), (7000, 6400), (8000, 6400)]
    m.add(m.rough([cut(0, 5300, 2640, 7900, 400)], keep=[(2640, 6600, 800), (2100, 7800, 250)]), 0, **ROCK)
    m.add(
        m.rough(
            along(road, 860)
            + [
                cut(3500, 5900, 5000, 7300, 250),
                cut(4600, 7600, 6600, 9200, 240),
                cut(6300, 6900, 7700, 8000, 200),
                cut(7300, 5400, 9000, 7400, 300),
            ],
            amp=70,
            seed=4,
            keep=[(2400, 6600, 700), (9000, 6400, 500), (5600, 9100, 260), (5600, 7700, 260)],
        ),
        0,
        **ROCK
    )
    rims = [(110, 260), (300, 470), (620, 700)]
    m.rim(cut(0, 5300, 2640, 7900, 400), rims, "DLCLIFF", seed=31)
    m.rim(
        shapely.unary_union([Polygon(s) for s in along(road, 860)] + [Polygon(cut(7300, 5400, 9000, 7400, 300))]),
        rims[:2],
        "DLCLIFF",
        seed=41,
    )
    # the road itself, and a stream across it
    for s in along(road, 300):
        m.add(s, 0, **{**ROCK, "flat": "FLOOR5_4"})
    m.add(
        [(3260, 5300), (3480, 5300), (3400, 6300), (3500, 6900), (3340, 7500), (3120, 7500), (3240, 6900), (3150, 6300)],
        -24,
        **{**ROCK, "flat": "FLOOR7_1"}
    )
    m.add(m.rough([rect(3020, 5200, 3600, 6170)], 30, 200, 5), -24, **{**ROCK, "flat": "FLOOR7_1"})
    m.water(rect(2940, 5100, 3700, 7500), -8, -24, "DLWATER", 190, 176, like=POND)
    m.deck(rect(3100, 6450, 3560, 6750), -14, 0, "DLPLANK", side="DLTIMB")
    m.rail([(3100, 6450), (3560, 6450)], 0, "DLROPE")
    m.rail([(3100, 6750), (3560, 6750)], 0, "DLROPE")
    # the ship the attackers came with
    m.add(m.octa(700, 7100, 420), 12, **{**yard, "flat": "DLGRATE"})
    m.deck(rect(440, 7020, 960, 7180), 76, 190, "DLGRATE", under="CEIL3_5", side="SHAWN2")
    m.deck(cut(960, 7030, 1100, 7170, 40), 90, 160, "FLOOR0_6", side="COMPTALL")
    m.deck([(560, 6800), (700, 6760), (780, 7020), (560, 7020)], 120, 136, "FLOOR0_6", side="SHAWN2")
    m.deck([(560, 7400), (700, 7440), (780, 7180), (560, 7180)], 120, 136, "FLOOR0_6", side="SHAWN2")
    for x, y in ((520, 7040), (520, 7150), (880, 7040), (880, 7150)):
        m.add(rect(x, y, x + 12, y + 12), 76, **{**yard, "riser": "SHAWN2"})
    for x, y in ((420, 6820), (980, 6820), (420, 7380), (980, 7380)):
        m.put(86, x, y)
    # the wall across, with a gate, and a walk over it between two towers
    for y0, y1 in ((6180, 6528), (6784, 7060)):
        m.add(rect(2640, y0, 2800, y1), 232, **{**yard, "riser": "DLCONC"})
    m.add(cut(2560, 6330, 2880, 6528, 30), 300, **yard)
    m.add(cut(2560, 6784, 2880, 6980, 30), 300, **yard)
    m.shutter(2640, 6528, 2800, 6784, 232)
    for y in (6500, 6810):
        m.put(2028, 2540, y)
    # ---- the pipe beside the road: a second way, half of it under water pipes
    side = [(2100, 7800), (2100, 9500), (5600, 9500), (5600, 9000)]
    m.path(side, 230, 0, 176, **pipe)
    m.lamps([(2100, 9500), (5600, 9500)], 230, 0, 176, "DLGRATE", "DLPIPE", 700)
    m.tint(shapely.unary_union([Polygon(s) for s in along(side, 230)]), "#ffa040h")
    m.shut(2048, 8000, 2176, 8100)
    m.solid(rect(1980, 8000, 2048, 8100))
    m.solid(rect(2176, 8000, 2230, 8100))
    low = [(5600, 7800), (5600, 5200), (9900, 5200)]
    m.path(low, 230, 0, 176, **pipe)
    m.lamps([(5600, 7700), (5600, 5200), (9200, 5200)], 230, 0, 176, "DLGRATE", "DLPIPE", 700)
    m.tint(shapely.unary_union([Polygon(s) for s in along(low, 230)]), "#40a0ffh")
    # ---- a great pipeline over the canyon on concrete feet, with a walk beside it
    for y in (7900, 8740):
        m.add(rect(4960, y, 5100, y + 90), 300, **yard)
    m.deck(rect(4980, 7500, 5080, 9300), 300, 396, "DLPIPE", side="DLPIPE", light=180)
    for x in (6620, 7330):
        m.add(rect(x, 7300, x + 60, 7400), 250, **yard)
    m.deck(rect(6300, 7310, 7700, 7390), 250, 330, "DLPIPE", side="DLPIPE", light=180)
    m.boulders(
        (3750, 7000, 120),
        (4700, 6250, 150),
        (3800, 8900, 130),
        (6400, 9000, 140),
        (7450, 7900, 120),
        (7500, 5700, 150),
        (8600, 7150, 120),
        (8300, 5650, 100),
        (400, 5900, 130),
        (1900, 5650, 140),
        (2300, 7300, 110),
        (4750, 9000, 90),
        (5950, 7850, 100),
        (4560, 7350, 110),
    )
    for x, y in ((1400, 5600), (600, 7700), (3900, 6200), (6250, 8900), (7600, 7000), (8500, 5600)):
        m.put(54, x, y)
    for x, y in ((1500, 7600), (4700, 7000), (6700, 7100), (8700, 6900), (2000, 6900)):
        m.put(43, x, y)
    for i, (x, y) in enumerate(
        ((1450, 6050), (1800, 7200), (4500, 7900), (5300, 8750), (6150, 8100), (7350, 6850), (8350, 6750), (8100, 5900))
    ):
        m.stack(x, y, i)
    for x, y in (
        (4650, 8200),
        (4650, 8620),
        (6640, 8180),
        (7300, 8000),
        (6680, 6900),
        (7900, 6200),
        (7900, 6640),
        (3800, 6380),
        (3800, 6830),
    ):
        m.put(2028, x, y)
    # ---- the gatehouse: a house with a roof to stand on, two watchtowers
    m.gate(9000, 6230, 9200, 6570, 0, 224)
    m.add(cut(9200, 5000, 11800, 7800, 200), 0, **base)
    for y in (6150, 6570):
        m.add(rect(9140, y, 9300, y + 80), 300, **yard)
    m.deck(rect(9200, 6150, 9300, 6650), 240, 300, "DLGRATE", side="DLCONC")
    for x0, y0, x1, y1 in ((9200, 6880, 9960, 6912), (9200, 7600, 9960, 7632), (9928, 6912, 9960, 7120), (9928, 7320, 9960, 7600)):
        m.add(rect(x0, y0, x1, y1), 144, **{**yard, "riser": "STARGR1"})
    for x in (9360, 9620):
        m.add(rect(x, 6880, x + 160, 6912), 48, **{**yard, "riser": "STARGR1"})
    m.add(rect(9200, 6912, 9928, 7600), 0, H, 150, "FLOOR0_3", "F_SKY1", "STARGR1", "STARGR1")
    m.deck(rect(9200, 6880, 9960, 7632), 128, 144, "DLGRATE", under="CEIL3_5", side="STARGR1", light=150)
    m.tint(rect(9200, 6912, 9928, 7600), "#40c0ffg")
    for y in (6990, 7420):
        m.add(rect(9200, y, 9264, y + 128), 56, H, 200, "FLOOR0_6", "F_SKY1", "STARGR1", "COMPTALL")
    m.ringrail(rect(9200, 6880, 9960, 7632), 144, skip=(1,))
    m.rail([(9960, 6880), (9960, 7200)], 144)
    m.rail([(9960, 7330), (9960, 7632)], 144)
    m.steps(9960, 7200, 10260, 7330, "w", 0, 144, 9, rail="DLRAIL")
    for x, y in ((11300, 5450), (9650, 5450)):
        for a in (-90, 90):
            for b in (-90, 90):
                m.add(rect(x + a - 10, y + b - 10, x + a + 10, y + b + 10), 180, **{**yard, "riser": "DLGIRD"})
        m.deck(rect(x - 130, y - 130, x + 130, y + 130), 180, 196, "DLPLANK")
        m.ringrail(rect(x - 130, y - 130, x + 130, y + 130), 196, "DLRAIL", (2,))
        m.steps(x - 60, y + 130, x + 60, y + 490, "s", 0, 196, 12, rail="DLRAIL")
        m.put(86, x - 90, y - 60, 196)
    m.ring(10500, 6400, 0, 210)
    for i, (x, y) in enumerate(((9900, 6000), (10900, 7100), (11300, 6900), (10350, 7500), (10200, 5500), (11500, 6000))):
        m.stack(x, y, 20 + i)
    for x, y in ((10150, 6050), (10850, 6750), (11600, 6050), (11600, 6750), (9400, 6050), (9400, 6750)):
        m.put(86, x, y)
    # ---- the lake behind the dam: deep enough to swim, two intake towers in it
    m.add(
        m.rough([cut(12200, 6800, 18400, 9700, 300)], 70, 300, 9, [(x, 6800, 420) for x in range(12000, 18800, 300)]),
        -420,
        H,
        **{k: v for k, v in ROCK.items() if k != "ceil"}
    )
    m.water(rect(12000, 6790, 18700, 9900), 100, -420, "DLWATER", 190, 190, like=LAKE, to=250)
    m.rim(cut(12200, 6800, 18400, 9700, 300), [(140, 300), (420, 520), (800, 760)], "DLCLIFF", seed=51)
    for x in (14900, 15900):
        m.add(m.octa(x, 7700, 200), 168, **yard)
        m.add(m.octa(x, 7700, 110), 380, **{**yard, "riser": "DLWIND"})
        m.ringrail(m.octa(x, 7700, 196), 168, "DLRAIL2", (0,))
        m.bridge((x, 6790), (x, 7510), 130, 160, rail="DLRAIL2", truss=True)
        m.put(86, x - 150, 7640)
        m.put(86, x + 150, 7640)
    # ---- the dam.  From the gorge to the crest 780 units; inside, behind windows, a gallery; on top the road
    m.stairs(11800, 6100, 12200, 6700, "e", 0, 144, 9, ceil=H, flat="DLCONC", riser="STEP5", wall="DLCONC", **SKY)
    crest = dict(wall="DLCONC", riser="DLCONC", flat="DLCONC", ceil=H, **SKY)
    m.add(rect(12200, 6000, 18400, 6800), 144, **crest)
    m.add(rect(12300, 6140, 18300, 6560), -64, H, 140, "DLTILE", "F_SKY1", "DLCONC", "DLCONC")
    hole = [Polygon(rect(12300, 6140, 12740, 6300)), Polygon(rect(17860, 6140, 18300, 6300))]
    m.stairs(12300, 6140, 12720, 6300, "w", -64, 144, 13, ceil=H, flat="DLCONC", riser="STEP5", wall="DLCONC", **SKY)
    m.stairs(17880, 6140, 18300, 6300, "e", -64, 144, 13, ceil=H, flat="DLCONC", riser="STEP5", wall="DLCONC", **SKY)
    for a, b in ((12740, 12320), (17860, 18280)):
        m.rail([(b, 6300), (a, 6300), (a, 6140), (b, 6140)], 144, "DLRAIL2")
    m.deck(
        Polygon(rect(12300, 6000, 18300, 6560)).difference(shapely.unary_union(hole)),
        76,
        144,
        "DLCONC",
        under="CEIL5_1",
        side="DLCONC",
        light=136,
    )
    for x in range(12440, 18200, 240):
        m.add(rect(x, 6000, x + 144, 6140), -24, H, 190, "DLCONC", "F_SKY1", "DLCONC", "DLCONC")
    m.add(rect(16280, 6000, 16424, 6140), -64, H, 200, "DLGRATE", "F_SKY1", "DLCONC", "DLCONC")
    m.bridge((16352, 6010), (16352, 5300), 130, -80, truss=True)
    for x in range(12700, 18200, 480):
        m.add(rect(x - 20, 6520, x + 20, 6560), 76, H, 216, "DLCONC", "F_SKY1", "DLCONC", "DLGIRD")
        m.put(2028, x, 6500, -0)
    m.deck(rect(12300, 6440, 18300, 6500), 20, 60, "DLPIPE", side="DLPIPE")
    m.deck(rect(12300, 6510, 18300, 6550), -10, 20, "DLPIPE", side="DLPIPE")
    for x in (13000, 17900):
        m.add(rect(x, 6800, x + 160, 6850), 120, **crest)
        m.add(rect(x, 6850, x + 160, 6910), 96, **crest)
    # on the road: kerbs, lamps, rails for the crane
    m.add(rect(12200, 6770, 13000, 6800), 184, **{**crest, "riser": "DLKERB"})
    m.add(rect(13160, 6770, 14820, 6800), 184, **{**crest, "riser": "DLKERB"})
    m.add(rect(14980, 6770, 15820, 6800), 184, **{**crest, "riser": "DLKERB"})
    m.add(rect(15980, 6770, 17900, 6800), 184, **{**crest, "riser": "DLKERB"})
    m.add(rect(18060, 6770, 18400, 6800), 184, **{**crest, "riser": "DLKERB"})
    m.rail([(12300, 6004), (13700, 6004)], 144)
    m.rail([(14700, 6004), (16600, 6004)], 144)
    m.rail([(17600, 6004), (18300, 6004)], 144)
    for x in range(12600, 18300, 640):
        if not any(a - 150 < x < a + 1150 for a in (13700, 16600)):
            m.put(86, x, 6740, 0)
            m.put(86, x + 100, 6590)
    # two gate towers that the road goes through, with a room above
    for x in (13700, 16600):
        m.deck(cut(x, 5800, x + 1000, 6180, 150), -40, 168 - 24, "DLCONC", side="DLCONC")
        for a, b in ((x + 120, 6010), (x + 780, 6010), (x + 120, 6600), (x + 780, 6600)):
            m.add(cut(a, b, a + 100, b + 160, 24), 620, **{**crest, "riser": "DLCONC"})
        m.deck(rect(x + 90, 5980, x + 910, 6770), 330, 366, "DLTILE", under="CEIL3_5", side="DLCONC", light=150)
        m.deck(rect(x + 60, 5950, x + 940, 6790), 560, 600, "DLCONC", under="CEIL3_5", side="DLCONC", light=176)
        m.tint(rect(x + 220, 6010, x + 780, 6760), "#ffc070f")
        m.ringrail(rect(x + 90, 5980, x + 910, 6770), 366, "DLRAIL2", (3,))
        m.rail([(x + 90, 5980), (x + 90, 6330)], 366, "DLRAIL2")
        m.rail([(x + 90, 6470), (x + 90, 6770)], 366, "DLRAIL2")
        m.steps(x - 350, 6330, x + 90, 6470, "e", 144, 366, 14, rail="DLRAIL")
        m.put(2028, x + 500, 6100, 366 - 144)
        m.put(2028, x + 500, 6640, 366 - 144)
    # the crane on the crest
    for x, y in ((15000, 6060), (15000, 6560), (15560, 6060), (15560, 6560)):
        m.add(rect(x, y, x + 40, y + 40), 470, **{**crest, "riser": "DLTURB"})
    m.deck(rect(15000, 5700, 15040, 6700), 470, 510, side="DLTURB")
    m.deck(rect(15560, 5700, 15600, 6700), 470, 510, side="DLTURB")
    m.deck(rect(15040, 5900, 15560, 6000), 480, 520, side="DLTURB")
    m.deck(rect(15280, 5930, 15330, 5970), 250, 480, side="DLCHAIN")
    # ---- the gorge below, with the river; water jets from the dam; steel walks at -96
    # (outline keeps straight along the dam)
    gorge = m.rough(
        [cut(11900, 3000, 18100, 6000, 300)],
        80,
        300,
        12,
        [(x, 6000, 420) for x in range(11900, 18200, 300)] + [(12000, 4500, 260), (18100, 4300, 260)],
    )
    wet = {**ROCK, "flat": "FLOOR7_1", "light": 232}
    m.add(gorge, -640, **wet)
    m.water(rect(11600, 2800, 18400, 6000), -520, -640, "DLWATER", 190, 170, like=RIVER, to=180)
    for x in (12600, 13100, 14900, 15340, 15780, 17750):
        m.deck(rect(x, 5880, x + 190, 6000), -640, -150, "DLFOAM", side="DLFALL", light=200, kind=WATER, alpha=200, like=FALL)
        m.add(m.octa(x + 95, 5820, 150), -520, **{**wet, "flat": "DLFOAM", "riser": "DLFOAM"})
        m.deck(rect(x - 20, 5960, x + 210, 6000), -150, -120, "DLCONC", side="DLKERB")
    m.rim(cut(11900, 3000, 18100, 6000, 300), [(130, 60), (330, 240)], "DLCLIFF", seed=61)
    # rocks that carry the walks
    for x, y, r in ((12900, 5300, 170), (14900, 5250, 190), (17050, 5250, 200), (14900, 3900, 210), (13500, 3700, 150)):
        m.add(m.rough([m.octa(x, y, r)], 22, 90, x), -96, **wet)
    m.add(m.rough([rect(11850, 4250, 12360, 4760)], 20, 120, 3, [(11850, 4500, 260)]), -96, **wet)
    m.add(m.rough([rect(17650, 4050, 18150, 4560)], 20, 120, 4, [(18150, 4300, 280)]), -96, **wet)
    w = (
        [(12330, 4620), (12790, 5190)],
        [(13050, 5290), (14730, 5250)],
        [(15070, 5250), (16870, 5250)],
        [(17170, 5110), (17690, 4480)],
        [(14900, 5080), (14900, 4090)],
        [(14710, 3880), (13640, 3720)],
        [(13370, 3790), (12340, 4330)],
    )
    for a, b in w:
        m.bridge(a, b, 130, -96, truss=True)
    m.steps(16990, 5400, 17110, 5960, "n", -96, 144, 15, rail="DLRAIL")
    for x, y in ((12900, 5400), (14990, 5330), (17150, 5320), (14800, 3820), (13500, 3620), (12100, 4700), (17800, 4480)):
        m.put(86, x, y)
    # out of the river, on the south bank
    m.stairs(12340, 3330, 13750, 3520, "w", -640, -96, 23, ceil=H, flat="FLOOR7_1", riser="DLCLIFF", wall="DLCLIFF", **SKY)
    m.add(rect(11720, 3330, 12340, 4300), -96, **wet)
    m.stairs(10700, 4600, 10900, 5010, "n", -96, 0, 8, ceil=224, flat="DLCONC", riser="STEP5", wall="DLCONC", light=136)
    m.path([(10800, 4500), (12000, 4500)], 200, -96, 64, **pipe)
    # ---- the power station: the lobby
    hall = dict(flat="DLTILE", wall="STARG3", top="CEIL3_5", light=168)
    m.gate(18400, 6230, 18560, 6570, 144, 368)
    m.add(cut(18560, 5500, 20900, 7300, 200), 144, 460, **hall)
    m.gate(19550, 5340, 19850, 5500, 144, 336)
    for x in (18850, 19400, 20620):
        for y in (5830, 6990):
            m.add(m.octa(x, y, 44), 460, 461, **{**hall, "riser": "DLGIRD", "wall": "DLGIRD"})
    m.add(rect(18950, 6760, 19350, 6900), 192, 460, 210, "FLOOR0_6", "CEIL3_5", "STARG3", "COMPTALL")
    m.deck(rect(18560, 7080, 20900, 7300), 300, 316, "DLGRATE")
    m.rail([(18700, 7080), (20320, 7080)], 316)
    m.steps(20320, 6700, 20440, 7080, "n", 144, 316, 11, rail="DLRAIL")
    for x in (18800, 19700, 20600):
        m.add(rect(x - 60, 6150, x + 60, 6270), 144, 440, 255, "DLTILE", "TLITE6_1", "STARG3")
    # the turbines, after the hall at Hoover Dam: a row on each side, walks along the walls, a crane, tall windows
    tur = dict(flat="DLTILE", wall="DLCONC", top="CEIL3_5", light=172)
    m.add(rect(18700, 1000, 20700, 5340), 144, 620, **tur)
    for y in range(1100, 5200, 320):
        for x0, x1 in ((18660, 18700), (20700, 20740)):
            if x0 < 20000 or y > 1750:
                m.add(rect(x0, y, x1, y + 64), 144, 620, 250, "DLTILE", "CEIL3_5", "DLWIND")
    m.gate(18500, 1240, 18720, 1560, 144, 300)
    for y in (2500, 3300, 4100):
        for x in (19120, 20280):
            if (x, y) == (19120, 4100):
                y += 120
            m.add(m.octa(x, y, 250), 192, 620, 170, "DLGRATE", "CEIL3_5", "DLCONC", "DLTURB")
            m.ringrail(m.octa(x, y, 244), 192, "DLRAIL2", (2 if x < 19700 else 6,))
            m.add(m.octa(x, y, 150), 250, 620, 200, "DLGRATE", "CEIL3_5", "DLCONC", "DLTURB")
            m.add(m.octa(x, y, 70), 320, 620, 255, "TLITE6_1", "CEIL3_5", "DLCONC", "SHAWN2")
            m.put(2028, x - 200, y)
            m.put(2028, x + 200, y)
            x, y = x + (60 if x < 19700 else -60), y
            m.add(
                rect(19346 if x < 19700 else 20030, y - 50, 19370 if x < 19700 else 20054, y + 50),
                168,
                620,
                170,
                "DLGRATE",
                "CEIL3_5",
                "DLCONC",
                "STEP5",
            )
    for x0, x1, e in ((18700, 18850, 18850), (20550, 20700, 20550)):
        m.deck(rect(x0, 1700, x1, 5340), 330, 346, light=150)
        m.rail([(e, 1700), (e, 3620)], 346)
        m.rail([(e, 3780), (e, 5340)], 346)
    m.bridge((18850, 3700), (20550, 3700), 160, 346, truss=True)
    m.steps(20560, 1060, 20700, 1700, "n", 144, 346, 13, rail="DLRAIL")
    m.steps(18850, 5000, 19330, 5130, "w", 144, 346, 13, rail="DLRAIL")
    m.deck(rect(18700, 2800, 20700, 2860), 500, 560, side="DLTURB")
    m.deck(rect(18700, 3000, 20700, 3060), 500, 560, side="DLTURB")
    m.deck(rect(19600, 2800, 19800, 3060), 470, 500, side="DLGIRD")
    m.deck(rect(19690, 2920, 19706, 2936), 360, 470, side="DLCHAIN")
    for y in range(1400, 5300, 480):
        m.add(rect(19640, y, 19760, y + 120), 144, 600, 190, "DLTILE", "TLITE6_1", "DLCONC")
    m.tint(rect(18700, 1000, 20700, 5340), "#ffb060g")
    m.path([(18000, 4300), (18250, 4300)], 200, -96, 64, **pipe)
    m.stairs(18250, 4200, 18710, 4400, "e", -96, 144, 15, ceil=320, flat="DLCONC", riser="STEP5", wall="DLCONC", light=136)
    # ---- the transformers under the open sky
    m.add(cut(14700, -100, 18500, 2900, 260), 144, **grid)
    m.gate(18500, 1240, 18720, 1560, 144, 320)
    for x in (15300, 16300, 17300):
        for y in (300, 1900):
            m.add(rect(x, y, x + 420, y + 520), 168, **yard)
            m.add(rect(x + 40, y + 40, x + 380, y + 480), 290, **{**yard, "riser": "SUPPORT3", "flat": "FLOOR0_6"})
            for k in (110, 260, 410):
                m.add(m.octa(x + 210, y + k, 22), 390, **{**yard, "riser": "SHAWN2", "flat": "DLGRATE"})
                m.put(44, x + 210, y + k)
    for x in (14990, 16000, 17000, 18050):
        for y in (150, 2650):
            m.add(rect(x - 16, y - 16, x + 16, y + 16), 620, **{**yard, "riser": "DLGIRD"})
        m.deck(rect(x - 14, 150, x + 14, 2650), 590, 620, side="DLGIRD")
    for y in (500, 560, 620, 2100, 2160, 2220):
        m.deck(rect(14990, y, 18050, y + 4), 560, 564, "CEIL5_1", side="SHAWN2")
    for i, (x, y) in enumerate(((14900, 900), (16000, 1700), (17000, 900), (18100, 2100), (18050, 500))):
        m.stack(x, y, 50 + i, 144)
    for x in range(15000, 18400, 560):
        m.put(86, x, 1250)
        m.put(86, x, 1560)
    # ---- the reactor: a pool that glows, with the core on a rock of steel in the middle
    tech = dict(flat="DLTILE", wall="STARGR1", top="CEIL3_5", light=160)
    m.gate(14500, 1240, 14700, 1560, 144, 320)
    m.add(cut(13100, 500, 14500, 2300, 120), 144, 368, **tech)
    for y in (620, 1750):
        m.add(rect(13500, y, 14100, y + 130), 200, 368, 210, "FLOOR0_6", "CEIL3_5", "STARGR1", "COMPTALL")
    for y in (900, 1700):
        m.add(rect(13760, y, 13840, y + 80), 144, 352, 255, "DLTILE", "TLITE6_1", "STARGR1")
    m.gate(12900, 1240, 13100, 1560, 144, 320)
    m.add(cut(9800, 0, 12900, 2900, 420), 144, 760, **{**tech, "light": 150, "flat": "DLGRATE", "wall": "DLCONC", "riser": "DLCONC"})
    X, Y = 11300, 1400
    m.add(m.octa(X, Y, 900), -120, 760, 200, "DLCONC", "CEIL3_5", "DLCONC", "DLCONC")
    pool = m.water(m.octa(X, Y, 900), 96, -120, "NUKAGE1", 190, 230, like=POND)
    m.ringrail(m.octa(X, Y, 900), 144, "DLRAIL", (2, 4, 6, 0))
    for s in (1, -1):
        k = 373
        m.rail([(X + s * 900, Y - k), (X + s * 900, Y - 90)], 144)
        m.rail([(X + s * 900, Y + 90), (X + s * 900, Y + k)], 144)
        m.rail([(X - k, Y + s * 900), (X - 90, Y + s * 900)], 144)
        m.rail([(X + 90, Y + s * 900), (X + k, Y + s * 900)], 144)
    m.add(m.octa(X, Y, 330), 168, 760, 220, "DLGRATE", "CEIL3_5", "DLCONC", "DLGIRD")
    m.add(rect(X + 320, Y - 90, X + 900, Y + 90), 144, 760, 200, "DLGRATE", "CEIL3_5", "DLCONC", "DLGIRD")
    m.rail([(X + 330, Y - 90), (X + 900, Y - 90)], 144)
    m.rail([(X + 330, Y + 90), (X + 900, Y + 90)], 144)
    m.bridge((X - 320, Y), (X - 900, Y), 180, 144, truss=True)
    m.bridge((X, Y + 320), (X, Y + 900), 180, 144, truss=True)
    m.bridge((X, Y - 320), (X, Y - 900), 180, 144, truss=True)
    m.add(rect(X - 900, Y - 300, X - 850, Y - 120), 120, 760, 200, "DLGRATE", "CEIL3_5", "DLCONC", "DLGIRD")
    m.add(rect(X - 850, Y - 300, X - 800, Y - 120), 96, 760, 200, "DLGRATE", "CEIL3_5", "DLCONC", "DLGIRD")
    # the core hangs from the roof over the goal: three rings of light
    for z0, z1, r, s in (
        (330, 400, 120, "DLCORE"),
        (400, 440, 190, "DLGIRD"),
        (440, 520, 140, "DLCORE"),
        (520, 560, 220, "DLGIRD"),
        (560, 760, 150, "DLCORE"),
    ):
        m.deck(m.octa(X, Y, r), z0, z1, "DLCORE", side=s, light=250 if s == "DLCORE" else 200)
    # a walk around, high up, with four stairs' worth of view
    ring = shapely.Polygon(m.octa(X, Y, 1240), [m.octa(X, Y, 1080)])
    m.deck(ring, 400, 416, light=150)
    m.ringrail(m.octa(X, Y, 1080), 416)
    m.steps(11100, 2740, 11900, 2860, "w", 144, 416, 17, rail=None)
    m.deck(rect(10900, 2590, 11100, 2860), 400, 416)
    for a in range(8):
        x, y = X + 1300 * math.cos(a * math.pi / 4 + 0.39), Y + 1300 * math.sin(a * math.pi / 4 + 0.39)
        m.add(m.octa(round(x), round(y), 40), 760, 761, **{**tech, "riser": "DLGIRD", "wall": "DLGIRD"})
    for a in range(8):
        m.put(45, X + 1000 * math.cos(a * math.pi / 4 + 0.39), Y + 1000 * math.sin(a * math.pi / 4 + 0.39))
    m.tint(cut(9800, 0, 12900, 2900, 420), "#80ff80e")
    p = [(19300, 1010), (19300, -700), (10300, -700), (10300, 200)]
    m.path(p, 220, 144, 304, **pipe)
    m.lamps(p[1:3], 220, 144, 304, "DLGRATE", "DLPIPE", 800)
    m.tint(
        shapely.unary_union(
            [Polygon(s) for s in along(p[:3], 220)] + [rect(10190, -810, 10410, 0) and Polygon(rect(10190, -810, 10410, 0))]
        ),
        "#ff5030h",
    )
    for x in (13600, 16600):
        m.path([(x, -700), (x, 560 if x < 14000 else -60)], 180, 144, 304, **pipe)
    m.add(rect(19200, 980, 19400, 1040), 144, 304, **pipe)
    m.ring(5600, 8400, 0)
    m.ring(17100, 6400, 144)
    m.ring(19700, 1750, 144)
    things(m)
    return m


SHOTGUN, CHAINGUN, ROCKETS, CLIP, SHELLS, ROCKET, BULLETS, SHELL_BOX = 2001, 2002, 2003, 2007, 2008, 2010, 2048, 2049
STIM, MEDIKIT, GREEN, BLUE, BONUS, HELMET, BACKPACK, SOUL, ROCKET_BOX = 2011, 2012, 2018, 2019, 2014, 2015, 8, 2013, 2046


def things(m):
    """starts, goals, weapons and what else can be picked up"""
    x, y = m.start
    for kind, (dx, dy) in zip((1, 2, 3, 4), ((0, 0), (64, 0), (0, 64), (64, 64))):
        m.lay(kind, (x + dx, y + dy))
    for n, (goal, back) in enumerate(zip(m.goals, m.back)):
        m.lay(GOAL + n, goal)
        m.lay(DEFENDERS + n, back)
    # where players begin in a deathmatch: all over the level
    m.lay(
        11,
        (x - 64, y),
        (x, y - 64),
        (7000, 6900),
        (12700, 6300),
        (14300, 6300),
        (19900, 6800),
        (17000, 800),
        (10300, 2400),
        (11300, 5800),
        (12100, 4400),
        (19300, -300),
    )
    # the landing: everybody gets a better weapon while the gate is shut
    m.lay(SHOTGUN, (900, 6450), (900, 6750))
    m.lay(CHAINGUN, (1700, 6600))
    m.lay(SHELL_BOX, (1100, 6450), (1100, 6750))
    m.lay(BULLETS, (1700, 6520), (1700, 6680))
    m.lay(GREEN, (1350, 6600), (2050, 7500))
    m.lay(MEDIKIT, (2400, 6250), (2400, 6950))
    # where the defenders come back: the same for each goal, and something better for the later ones
    for (x, y), dx, dy, more in zip(m.back, (0, 0, 0, 100, 0), (-160, 160, -160, 0, -160), (GREEN, GREEN, HELMET, GREEN, BLUE)):
        m.lay(SHOTGUN, (x + dx - 50, y + dy), (x + dx + 50, y + dy))
        m.lay(SHELL_BOX, (x + dx - 90, y + dy + 50))
        m.lay(BULLETS, (x + dx + 90, y + dy + 50))
        m.lay(MEDIKIT, (x + dx - 90, y + dy - 50), (x + dx + 90, y + dy - 50))
        m.lay(more, (x + dx, y + dy + 60))
    # the canyon and the first goal
    m.lay(SHELLS, (3320, 6560), (3320, 6640), (4300, 7600), (6300, 8500))
    m.lay(STIM, (4200, 7300), (4300, 8500), (6950, 7700))
    m.lay(MEDIKIT, (5600, 8900), (7600, 6300))
    m.lay(BULLETS, (5300, 8250), (8400, 6300))
    # the pipes: shorter of breath, but with the rocket launcher
    m.lay(SHELLS, (2100, 9000), (5600, 7000), (8000, 5200))
    m.lay(STIM, (3500, 9500), (7000, 5200))
    m.lay(ROCKETS, (5600, 5300))
    m.lay(ROCKET, (5560, 5500), (5640, 5500))
    m.lay(BONUS, *[(x, 9500) for x in range(2700, 3200, 100)])
    # the gatehouse, its roof and the watchtowers
    m.lay(CHAINGUN, (9600, 7250, 144))
    m.lay(BULLETS, (9500, 7250, 144), (9700, 7250, 144))
    m.lay(ROCKET_BOX, (11300, 5450, 196))
    m.lay(HELMET, (9650, 5450, 196))
    m.lay(MEDIKIT, (11500, 6400), (10000, 5900))
    m.lay(SHELLS, (10200, 6900), (10900, 5900))
    # the top of the dam, the gate towers above it and the gallery in it
    for x in (13200, 15300, 16100):
        m.lay(SHELLS, (x, 6400, 144))
        m.lay(BULLETS, (x, 6480, 144))
        m.lay(STIM, (x + 60, 6440, 144))
    m.lay(ROCKETS, (14200, 6400, 366))
    m.lay(ROCKET, (14140, 6400, 366), (14260, 6400, 366))
    m.lay(MEDIKIT, (14200, 6200, 366), (17100, 6200, 366))
    m.lay(CHAINGUN, (17100, 6100, 366))
    m.lay(BACKPACK, (15400, 6350, -64))
    m.lay(SHELL_BOX, (14000, 6350, -64), (16800, 6350, -64))
    m.lay(MEDIKIT, (14700, 6350, -64), (16100, 6350, -64))
    # out on the lake, and down in the gorge
    m.lay(SOUL, (15900, 7560, 168))
    m.lay(GREEN, (14900, 7560, 168))
    m.lay(SHELLS, (11900, 4500, -96), (14900, 5250, -96))
    m.lay(MEDIKIT, (12900, 5300, -96), (17050, 5250, -96))
    m.lay(ROCKET_BOX, (14900, 3900, -96))
    m.lay(BULLETS, (13500, 3700, -96), (17900, 4300, -96))
    # the power station
    m.lay(CHAINGUN, (19700, 6550))
    m.lay(BULLETS, (19100, 6400), (20300, 6400))
    m.lay(MEDIKIT, (18800, 6700), (20600, 6000))
    m.lay(SHELLS, (19700, 5000), (19700, 4000), (19700, 2900))
    m.lay(STIM, (19700, 4500), (19700, 3400))
    m.lay(ROCKETS, (19700, 3700, 346))
    m.lay(ROCKET, (19600, 3700, 346), (19800, 3700, 346))
    m.lay(MEDIKIT, (19500, 2300), (19900, 2300))
    # the transformers
    m.lay(SHELL_BOX, (16000, 1400), (17600, 1400))
    m.lay(MEDIKIT, (15150, 1400), (16700, 1000))
    m.lay(HELMET, (16700, 1750))
    m.lay(CHAINGUN, (15100, 2300))
    # the service tunnel, and the reactor
    m.lay(STIM, (18000, -700), (14800, -700))
    m.lay(SHELLS, (17000, -700), (12000, -700))
    m.lay(BLUE, (13600, -400))
    m.lay(SHELL_BOX, (13300, 1400), (12300, 2500))
    m.lay(MEDIKIT, (13300, 900), (10300, 600))
    m.lay(ROCKETS, (11000, 2670, 400))
    m.lay(ROCKET_BOX, (11300, 240, 416))

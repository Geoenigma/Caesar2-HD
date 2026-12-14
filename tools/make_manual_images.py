#!/usr/bin/env python
"""Copy the pictures the HTML manual uses into Manual\\img with readable names.

    python -I make_manual_images.py <Caesar2Win folder>

Sources: AssetExport\\ (export_manual_assets.py) and BuildingExport\\ (export_buildings.py).
Run those two first.  Screenshots in Manual\\img\\shots are taken from the game and are
not touched here.
"""
import os
import shutil
import sys

ILLUS = {  # AssetExport/pictures/<key>.png -> img/illus/<value>.png (182x132 info pictures)
    "AAQUADU": "aqueduct", "AARENA": "arena", "ABARRAC": "barracks", "ABASILI": "basilica",
    "ABATHS": "baths", "ABTOWN": "border_town", "ACAMP": "work_camp", "ACIRCUS": "circus",
    "ACMAXIM": "circus_maximus", "ACOLISE": "colosseum", "AFARM": "farm", "AFORT": "fort",
    "AFORUM": "forum", "AFOUNTA": "fountain", "AGARDEN": "garden", "AGRAMMA": "grammaticus",
    "AHOSPIT": "hospital", "AHOUSE": "housing", "ALIBRAR": "library", "AMARKET": "market",
    "AMINE": "mine", "AODEUM": "odeum", "APLAZA": "plaza", "APORT": "port",
    "APREFEC": "prefecture", "APROADS": "province_road", "APWALLS": "province_wall",
    "AQUARRY": "quarry", "ARESERV": "reservoir", "ARHETOR": "rhetor", "AROAD": "road",
    "ASHIPYA": "shipyard", "ASHRINE": "shrine", "ATEMPLE": "temple", "ATHEATE": "theatre",
    "ATOWER": "tower", "ATOWN": "roman_town", "ATPOST": "trading_post", "ATRIBE": "tribe",
    "AWALL": "wall", "AWAREHO": "warehouse", "AWELL": "well",
}
EVENTS = ["FIRE", "SICK", "RIOTERS", "ROBBERY", "CONGRAT", "WARNING", "ARMYWARN",
          "BATTWON", "BATTLOST", "MESSAGE"]
ART = ["JCBUSTBW", "AUGCAMEO", "AUGFORU2", "AUGHOOD", "AUGPOINT", "CALIBUST", "CLAUDBST",
       "NEROBUST", "VESPBUST", "HADRBUST", "HANNBUST", "MARCBUST", "SULABUST", "DOMIBUST",
       "TRAJCOL", "PANTH2A", "COLOSS2", "TREVI2", "VESTA2", "MTHEATE2", "CIRCSKET",
       "FORTSKET", "ELEPHBAT", "GLADBATT", "PUNBOAT", "ROMEWALL", "INSULA", "LATRINES",
       "LIBRARY", "GARDEN2", "WAREHAUS", "CARABTH2", "TRAJMARK", "WOLFCOL1", "APPGATE",
       "AQUADUCT", "TETRAS", "TITUSTAT", "MARCSTAT", "NERVSTAT", "TIBCAMEO", "COMMBUST"]
SCREENS = {"lbm/FORUM": "forum_hall", "lbm/RATING": "ratings", "lbm/EMPIRE2": "empire",
           "lbm/C2TITLE": "title", "pictures/BACKGRND": "menu_background"}
BUILDINGS = {  # BuildingExport/zoom0/<dir>/<state>.png -> img/buildings/<name>.png
    "shrine": ("02_shrine_small_temple", "tier3"), "temple": ("03_temple_medium_temple", "tier3"),
    "basilica": ("04_basilica_large_temple", "tier3"),
    "forum_small": ("05_forum_aventine_small", "tier3"),
    "forum_medium": ("06_forum_janiculan_medium", "tier3"),
    "forum_large": ("07_forum_palatine_large", "tier3"),
    "prefecture": ("08_praefecture", "flag_frame0"), "barracks": ("09_barracks", "base"),
    "well": ("10_well", "tier3_grand_well"), "fountain": ("11_fountain", "tier3_grand_water"),
    "fountain_dry": ("11_fountain", "tier0_simple_dry"),
    "baths": ("12_baths", "tier3_water"), "market": ("13_market", "state3"),
    "grammaticus": ("14_grammaticus_school", "base"), "rhetor": ("15_rhetor_academy", "base"),
    "library": ("16_library", "base"), "hospital": ("17_hospital", "base"),
    "theatre": ("18_theater", "base"), "odeum": ("19_odeum", "base"), "arena": ("20_arena", "base"),
    "colosseum": ("21_coliseum", "base"), "circus": ("22_circus", "EW_odd_year_F"),
    "circus_maximus": ("23_circus_maximus", "EW_odd_year_F"),
    "industry": ("24_business_industry", "base"), "reservoir": ("25_reservoir", "stub_bc_water3"),
    "aqueduct": ("26_aqueduct", "base133_water2"), "wall": ("29_wall", "kind_0xca_sprite6"),
    "tower": ("30_tower", "sprite27"), "gate": ("31_gateway", "sprite23"),
    "plaza": ("32_plaza", "tier2"), "garden": ("33_garden", "variant3"),
}


def main(argv):
    root = argv[1] if len(argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ae, be = os.path.join(root, "AssetExport"), os.path.join(root, "BuildingExport")
    img = os.path.join(root, "Manual", "img")
    n = 0

    def cp(src, dst):
        nonlocal n
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copyfile(src, dst)
        n += 1

    for k, v in ILLUS.items():
        cp(os.path.join(ae, "pictures", k + ".png"), os.path.join(img, "illus", v + ".png"))
    for k in EVENTS:
        cp(os.path.join(ae, "pictures", k + ".png"), os.path.join(img, "events", k.lower() + ".png"))
    for k in ART:
        cp(os.path.join(ae, "pictures", k + ".png"), os.path.join(img, "art", k.lower() + ".png"))
    for k, v in SCREENS.items():
        cp(os.path.join(ae, k + ".png"), os.path.join(img, "screens", v + ".png"))
    for name, (d, state) in BUILDINGS.items():
        cp(os.path.join(be, "zoom0", d, state + ".png"), os.path.join(img, "buildings", name + ".png"))
    house = os.path.join(be, "zoom0", "01_house")
    for f in sorted(os.listdir(house)):
        cp(os.path.join(house, f), os.path.join(img, "houses", f))
    print("%d pictures copied into %s" % (n, img))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

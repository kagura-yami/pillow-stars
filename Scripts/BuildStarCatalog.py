"""Extract the stars needed by the winter sky from Astronexus HYG v4.1."""

import argparse
import csv
import math
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
GALACTIC_POLE_RA = math.radians(192.85948)
GALACTIC_POLE_DEC = math.radians(27.12825)
PLEIADES = {17499, 17531, 17573, 17608, 17664, 17702, 17847, 17851}


def galactic_latitude(ra, dec):
    return math.asin(
        math.sin(dec) * math.sin(GALACTIC_POLE_DEC)
        + math.cos(dec) * math.cos(GALACTIC_POLE_DEC) * math.cos(ra - GALACTIC_POLE_RA)
    )


def build_catalog(source, output):
    with source.open(encoding="utf-8-sig", newline="") as catalog:
        rows = []
        for star in csv.DictReader(catalog):
            if not star["hip"] or not star["mag"]:
                continue
            hip = int(star["hip"])
            magnitude = float(star["mag"])
            ra, dec = float(star["rarad"]), float(star["decrad"])
            in_milky_way = magnitude <= 6.25 and abs(galactic_latitude(ra, dec)) <= math.radians(12)
            if magnitude <= 5.05 or in_milky_way or hip in PLEIADES:
                rows.append((hip, f"{ra:.7f}", f"{dec:.7f}", f"{magnitude:.2f}"))

    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("w", encoding="ascii", newline="") as destination:
        writer = csv.writer(destination, lineterminator="\n")
        writer.writerow(("hip", "ra_radians", "dec_radians", "visual_magnitude"))
        writer.writerows(sorted(rows))
    print(f"Saved {len(rows)} stars to {output}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("catalog", type=Path, help="Path to hygdata_v41.csv")
    args = parser.parse_args()
    build_catalog(args.catalog, ROOT / "Content/Sky/BrightStars.csv")

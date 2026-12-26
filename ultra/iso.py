"""The ISO: the retail disc with the layer over it, without the trailer (files/Movie) and debugInfoS.MAP. Only
Nintendo's debug build reads a debug map, and that one is debugInfoM.MAP.

Run: iso.py <retail iso> <out.iso> <layer>   (ultra.sh build)
"""
import sys
from pathlib import Path

from geckokit.disc import Disc


def main():
    disc = Disc(sys.argv[1], sys.argv[3])
    disc.remove("files/debugInfoS.MAP")
    for path in list(disc.retail):
        if path.startswith("files/Movie/"):
            disc.remove(path)
    # The files a boot reads go at the outer edge, as on retail
    disc.save(sys.argv[2], Path(__file__).with_name("disc_order.txt"))


if __name__ == "__main__":
    main()

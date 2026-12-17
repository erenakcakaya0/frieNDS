from fontTools.ttLib import TTFont
from fontTools.merge import Merger
import os
src="font/package/files/m-plus-rounded-1c-%s-%d-normal.woff2"
for w,ad in ((500,"Medium"),(700,"Bold")):
    p=[]
    for s in ("latin","latin-ext","cyrillic","cyrillic-ext","greek"):
        if not os.path.exists(src%(s,w)): print("yok",s); continue
        f=TTFont(src%(s,w)); f.flavor=None; f.save(f"ttf/{s}{w}.ttf"); p.append(f"ttf/{s}{w}.ttf")
    m=Merger().merge(p)
    for n in m["name"].names:
        if n.nameID in(1,16): n.string="Rounded Mplus 1c "+("Medium" if w==500 else "Bold")
    m.save(f"ttf/{ad}.ttf"); c=m.getBestCmap(); print(ad,os.path.getsize(f"ttf/{ad}.ttf"),[x for x in "ğüşıöçĞŞİñßéêàœłżźćąęŁőžõãÁЖщыэяЁ•…✓★→‹›°×–" if ord(x) not in c])

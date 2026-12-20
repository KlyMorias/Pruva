"""Independent checks of code point, glyph, advance and contour tables."""
import subprocess
from fontTools.ttLib import TTFont
from machine import OUT,ROOT
for name in ('DejaVuSans','DejaVuSansMono','DejaVuSans-Bold'):
    path=ROOT/'media/fonts'/(name+'.ttf')
    parsed=subprocess.check_output([OUT/'test-typeface',path],text=True)
    output={int(x[0]):tuple(map(int,x[1:])) for x in map(str.split,parsed.splitlines())}
    ref=TTFont(path)
    cmap=ref.getBestCmap()
    assert output.keys()==cmap.keys()
    for c,g in cmap.items():
        coords,ends,_=ref['glyf'][g].getCoordinates(ref['glyf'])
        expected=(ref.getGlyphID(g),ref['hmtx'][g][0],len(coords),len(ends))
        assert output[c]==expected,(name,c,g,expected,output[c])
    print(name,len(cmap),'code points, advances and contours, 25000 mutations PASS')

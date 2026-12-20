from pathlib import Path

import numpy as np
from PIL import Image

for w,h in [(1,1),(1,4096),(4096,1),(73,81),(641,359),(1920,1080)]:
    y,x=np.ogrid[:h,:w]
    expected=np.stack([x+y*3,x*7+y+39,x^y],axis=-1).astype(np.uint8)
    for ext in ["png","bmp"]:
        file=Path(f".work/ink/plane-{w}-{h}.{ext}")
        with Image.open(file) as im:
            assert im.size==(w,h) and im.format==ext.upper()
            assert np.array_equal(expected,np.array(im.convert("RGB")))
print("Independent BMP/PNG decode matches every pixel in 12 images")

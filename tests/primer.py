"""Verify the exact handbook bytes embedded in the boot image."""
from machine import ROOT,WORK,OUT
from pypdf import PdfReader
from PIL import Image
import fitz,numpy as np
import subprocess
def main():
    primer=ROOT/'media/Pruva.pdf'
    pages=PdfReader(primer).pages
    assert len(pages)==9
    folder=WORK/'booklet'
    folder.mkdir(exist_ok=True,parents=True)
    for i,pg in enumerate(fitz.open(primer)):
        t=folder/'text.txt';f=folder/'page.rgb'
        r=subprocess.check_output([OUT/'test-render',primer,ROOT/'media/fonts/DejaVuSans.ttf',str(i),f,t],text=True)
        assert 'omitted=0' in r,r
        raw=np.fromfile(f,np.uint8).reshape(450,720,4)[:,:,2::-1]
        wanted=np.frombuffer(pg.get_pixmap().samples,np.uint8).reshape(450,720,3)
        delta=np.abs(raw.astype(np.int16)-wanted)
        Image.fromarray(raw).save(folder/f'{i}.png')
        p=''.join(pages[i].extract_text().split());q=''.join(t.read_text().split())
        print(i,round(delta.mean(),3),p==q,flush=True)
        assert p==q,(p[:140],q[:140])
        assert delta.mean()<5
    t.unlink();f.unlink()
if __name__=='__main__':main()

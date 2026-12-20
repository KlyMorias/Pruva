"""Render PDF data in Pruva and compare lettering, shapes and raster output."""
import subprocess,io
import fitz,numpy as np
from PIL import Image
from machine import ROOT,OUT,WORK

def fixtures(where):
    doc=fitz.open()
    p=doc.new_page(width=520,height=415)
    p.draw_circle((142,153),105,fill=(.13,.64,.9),color=None)
    p.draw_rect((126,62,464,211),fill=(.91,.21,.11),color=None,fill_opacity=.63)
    p.draw_line((50,121),(275,301),width=4,color=(.2,.1,.8))
    jpg=io.BytesIO();Image.open(ROOT/'media/Ufuk.png').convert('RGB').save(jpg,'JPEG',quality=93)
    p.insert_image((248,244,504,388),stream=jpg.getvalue())
    p.insert_font(fontname="DejaVu",fontfile=str(ROOT/'media/fonts/DejaVuSans.ttf'))
    p.insert_text((42,355),"Sarıyer, Şile ve İzmir",fontsize=16,fontname="DejaVu")
    p.set_rotation(90)
    doc.save(where/'art.pdf',deflate=True,use_objstms=1)
    doc.close()

def test(where,name,page=0,rotation=0,scale=1):
    path=where/(name+'.pdf')
    raw=where/(name+'.rgb');text=where/(name+'.txt')
    cmd=[OUT/'test-render',path,ROOT/'media/fonts/DejaVuSans.ttf',str(page),raw,text,str(rotation),str(scale)]
    desc=subprocess.check_output(cmd,text=True).strip()
    substitute=name=='other' or name=='revised' and page==4
    assert 'omitted='+str(int(substitute)) in desc,desc
    with fitz.open(path) as doc:
        p=doc[page]
        ref=p.get_pixmap(matrix=fitz.Matrix(scale,scale).prerotate(rotation))
        wanted=np.frombuffer(ref.samples,np.uint8).reshape(ref.height,ref.width,3)
        got=np.fromfile(raw,np.uint8).reshape(ref.height,ref.width,4)[:,:,2::-1]
        measured=np.abs(got.astype(np.int16)-wanted)
        actual=''.join(text.read_text().split())
        expected=''.join(p.get_text().split())
        print(name,desc,'angle',rotation,'mean delta',round(measured.mean(),3),flush=True)
        assert actual==expected,(name,actual[:90],expected[:90])
        assert measured.mean()< (6 if name in ('note','compressed','revised') else 3.2)
        if name=='picture':assert np.mean(measured[93:537,64:774])<.3
        if scale==1 and not page and not rotation:
            Image.fromarray(got).save(where/(name+'-render.png'))
    raw.unlink();text.unlink()

def main():
    folder=WORK/'pdf'
    fixtures(folder)
    for name in ('note','compressed','revised','empty','table','picture','other','art'):
        test(folder,name)
    for rot in (90,180,270):test(folder,'art',rotation=rot)
    test(folder,'note',3,scale=2);test(folder,'table',5,scale=2)
    test(folder,'revised',4)
    print('PASS PDF text, vectors, transparent fills, TrueType, fallback, Flate, DCT and rotation')
if __name__=='__main__':main()

"""Bounded object resolution, revisions, object streams and independent PDFs."""
import shutil,subprocess
from pathlib import Path
import fitz
from reportlab.pdfgen.canvas import Canvas
from machine import ROOT,WORK,OUT

def fixtures():
    folder=WORK/'pdf';folder.mkdir(exist_ok=True,parents=True)
    pdf=fitz.open(folder/'note.pdf')
    pdf.save(folder/'compressed.pdf',deflate=True,use_objstms=1)
    pdf.save(folder/'private.pdf',encryption=fitz.PDF_ENCRYPT_AES_256,owner_pw="fixture-owner",user_pw="fixture-reader")
    pdf.close()
    shutil.copyfile(folder/'note.pdf',folder/'revised.pdf')
    with fitz.open(folder/'revised.pdf') as pdf:
        p=pdf.new_page(width=405,height=632)
        p.insert_text((42,65),"Updated page")
        pdf.saveIncr()
    cv=Canvas(str(folder/'other.pdf'),pagesize=(519,751))
    cv.setFillColorRGB(0.1,0.35,0.45)
    cv.roundRect(38,570,443,130,23,fill=True,stroke=False)
    cv.setFont("Helvetica-Bold",27);cv.setFillColorRGB(1,1,1)
    cv.drawString(67,634,"Bosphorus")
    cv.setFillColorRGB(.02,.06,.13);cv.setFont("Helvetica",13)
    cv.drawString(43,522,"A heading and a compressed photograph.")
    cv.drawImage(str(ROOT/'media/Ufuk.png'),40,226,439,247)
    cv.showPage();cv.save()
    data=(folder/'note.pdf').read_bytes()
    split=data.rfind(b'startxref')
    (folder/'truncated.pdf').write_bytes(data[:split])
    (folder/'cycle.pdf').write_bytes(data.replace(b'/Kids [11 0 R',b'/Kids [02 0 R'))
    return folder
def main():
    folder=fixtures()
    for leaf,count in [('note',4),('compressed',4),('private',-2),('revised',5),('other',1),('cycle',-1),('truncated',-1)]:
        path=folder/(leaf+'.pdf')
        cmd=[OUT/'test-book',path,'600' if count>0 else '3']
        lines=subprocess.check_output(cmd,text=True).splitlines()
        if count<0:assert lines==[f'open {count} 0'],(leaf,lines)
        else:
            assert lines[0]==f'open 0 {count}',(leaf,lines)
            with fitz.open(path) as pdf:
                for p,line in zip(pdf,lines[1:],strict=True):
                    _,w,h,n=line.split()
                    assert (int(w),int(h))==(int(p.rect.width),int(p.rect.height))
                    assert int(n)==len(pdf.xref_stream(p.get_contents()[0]))
        print(leaf,lines[0],flush=True)
    print('PASS PDF page trees, revisions, compressed objects, locked files, cycle, truncation and mutations')
if __name__=='__main__':main()

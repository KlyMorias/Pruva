"""Independent text extraction, printing and image checks using MuPDF and Poppler."""
from machine import ROOT,WORK,OUT
import subprocess,fitz,numpy as np
def main():
    folder=WORK/'pdf'
    folder.mkdir(exist_ok=True,parents=True)
    subprocess.run([OUT/'test-publish',ROOT/'media/fonts/DejaVuSans.ttf',folder],check=True)
    for leaf in ('note','empty','table','picture','rich'):
        file=folder/(leaf+'.pdf')
        pdf=fitz.open(file)
        assert not pdf.is_repaired and not pdf.is_encrypted
        for p in pdf:
            pix=p.get_pixmap()
            assert pix.n==3 and min(pix.height,pix.width)==595
        text='\n'.join(p.get_text() for p in pdf)
        second=subprocess.check_output(['pdftotext','-layout',file,'-'],text=True)
        if leaf=='note':
            assert pdf.metadata['title']=='Martı (1) / Kıyı'
            for data in (text,second):
                assert data.count('Şişli, Çeşme ve İzmir kıyısı')==142
                assert data.count('115 ₺')==142 and 'Son satır' in data
            assert len(pdf)==4
        if leaf=='rich':
            assert len(pdf)==2 and 'Yeni sayfa' in pdf[1].get_text()
            for data in (text,second):
                assert 'İzmir’den notlar' in data and 'Vapur saati' in data
                assert data.count('Çiğli, İzmir ve Çeşme')==2
        if leaf=='table':
            assert len(pdf)>=4
            for data in (text,second):
                assert '213' in data and 'İkinci satır' in data and 'Tablo sonu' in data
        if leaf=='picture':
            image=fitz.Pixmap(pdf,pdf[0].get_images()[0][0])
            a=np.frombuffer(image.samples,dtype=np.uint8).reshape(271,465,3)
            y,x=np.mgrid[:271,:465]
            assert np.array_equal(a,np.stack([y,x,y+x],axis=2).astype(np.uint8))
        pdf.close()
    print('PDF publication PASS: title, Turkish text, page breaks, wide tables, formulas and lossless RGB')
if __name__=='__main__':main()

"""Generate independent real Office packages and verify guest-format output."""
import datetime
import subprocess
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile
from xml.etree import ElementTree as ET

import docx
import openpyxl
import xlsxwriter

ROOT=Path(__file__).resolve().parents[1]
WORK=ROOT/'.work/office'


def package(name,key,data):
    with ZipFile(WORK/name,'w',compression=ZIP_DEFLATED) as z:
        z.writestr(key,data.encode())


def fixtures():
    WORK.mkdir(exist_ok=True,parents=True)
    d=docx.Document()
    d.add_heading('Pruva & İzmir',0)
    p=d.add_paragraph('Çalışma <dosyası> ')
    p.add_run('kalın').bold=True
    p.add_run(' ve ')
    p.add_run('eğik').italic=True
    d.add_paragraph('İlk satır',style='List Bullet')
    t=d.add_table(rows=2,cols=2)
    for i,c in enumerate(t._cells):c.text=['Alan','Tutar','Yol','145,00'][i]
    d.save(WORK/'source.docx')
    for name,part in [('badxml','<t>Eksik</r>'),('entity','<!DOCTYPE bad>'),
                      ('nested','<a>'*72+'</a>'*72),('huge','<p><r><t>'+'x'*120000+'</t></r></p>')]:
        package(name+'.docx','word/document.xml',f'<document><body>{part}</body></document>')
    package('source.odt','content.xml','''<office:document-content xmlns:office="office" xmlns:style="style" xmlns:fo="fo" xmlns:text="text">
    <office:automatic-styles><style:style style:name="K"><style:text-properties fo:font-weight="bold"/></style:style></office:automatic-styles>
    <office:body><office:text><text:h>Önsöz</text:h><text:p><text:span text:style-name="K">Mavi</text:span><text:s text:c="2"/>kıyı &amp; ışık</text:p>
    </office:text></office:body></office:document-content>''')
    w=openpyxl.Workbook()
    s=w.active;s.title='İstanbul'
    s.append(['Ad','Tutar','Gün'])
    s.append(['Yıldız',10,datetime.datetime(2026,4,23,20,15)])
    s.append(['Işık',42,datetime.date(2024,2,29)])
    s.append(['Kıyı','=SUM(B2:B3)','=B3*2'])
    t=w.create_sheet('İzmir');t.append(['İlk','Örnek & test'])
    w.save(WORK/'source.xlsx')
    w.close()
    with xlsxwriter.Workbook(WORK/'shared.xlsx') as w:
        s=w.add_worksheet('Yer')
        s.write_row(0,0,['Ad','Tutar','Gün'])
        s.write_row(1,0,['Kuzey',20,'=B2+2'])
        s.write_formula('D3','=ROUND(B2,0)',None,20)
        w.add_worksheet('Üsküdar').write_string('A2','=Başlık')
    with ZipFile(WORK/'source.xlsx') as source,ZipFile(WORK/'external.xlsx','w',compression=ZIP_DEFLATED) as z:
        for key in source.namelist():
            data=source.read(key)
            if key=='xl/_rels/workbook.xml.rels':
                data=data.replace(b'/xl/worksheets/sheet1.xml',b'https://example.invalid/external.xml')
            z.writestr(key,data)
    package('source.ods','content.xml','''<body><spreadsheet><table name="Örnek"><table-row>
      <table-cell><p>Başlık</p></table-cell><table-cell formula="of:=SUM([.A2:.A3])" value="22"/></table-row>
      <table-row number-rows-repeated="2"><table-cell value="11"/><table-cell number-columns-repeated="16383"/></table-row>
      <table-row number-rows-repeated="1048573"><table-cell number-columns-repeated="16384"/></table-row>
      </table></spreadsheet></body>''')


def verify():
    for ext in ('xlsx','docx','ods','odt'):
        with ZipFile(WORK/('result.'+ext)) as z:
            assert z.testzip() is None
            for filename in z.namelist():
                if filename.endswith(('.xml','.rels')):ET.fromstring(z.read(filename))
            if ext.startswith('o'):
                part=z.infolist()[0]
                assert part.filename=='mimetype' and not part.compress_type
    with ZipFile(WORK/'result.ods') as z:
        root=ET.fromstring(z.read('content.xml'))
        widths=[next(iter(node.attrib.values())) for node in root.iter() if node.tag.endswith('}table-column-properties')]
        assert len(widths)==3 and widths[0].endswith('mm') and int(widths[0][:-2])>=45
    d=docx.Document(WORK/'result.docx')
    assert d.paragraphs[0].text=='Pruva & İzmir'
    assert d.paragraphs[1].runs[1].bold and d.paragraphs[1].runs[1].underline
    assert d.paragraphs[-1].text=='Çok  boşluk   & özel\nAlt satır\t✓'
    for cached in [False,True]:
        w=openpyxl.load_workbook(WORK/'result.xlsx',data_only=cached)
        s=w.active
        assert s.column_dimensions['A'].width>=20 and s.column_dimensions['B'].width<s.column_dimensions['A'].width
        assert s['A3'].value=='Işık' and s['B4'].value==(52 if cached else '=SUM(B2:B3)')
        assert s['B6'].value==(26 if cached else '=AVERAGE(B2:B3)')
        assert s['C5'].value=='=<test>' and s['C5'].data_type=='s'
        w.close()
    print('Independent DOCX and XLSX decode, ZIP CRC, XML and formula cache passed')


if __name__=='__main__':
    fixtures()
    subprocess.run([ROOT/'out/test-office'],cwd=WORK,check=True)
    verify()

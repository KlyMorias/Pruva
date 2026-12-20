/* Data exchange is always initiated by the user. External USB media
 * are read-only. Export is append-only on the running installation's
 * FAT16 share; it must never fall back to another disk. */
#include "backup_private.h"
#include "collection.h"
#include "store.h"
#include "sheet.h"
#include "bitmap.h"
#include "wave.h"
#include "avi.h"
#include "paper.h"
#include "pva_file.h"
#include "png.h"
#include "jpeg.h"
#include "input.h"
#include "io_private.h"
#include "filehash.h"
#include "agenda.h"

int exchange_kind(const char *s){
    if(name_suffix(s,".ics"))return NODE_ICAL;
    if(name_suffix(s,".docx")||name_suffix(s,".odt"))return NODE_WORD;
    if(name_suffix(s,".xlsx")||name_suffix(s,".ods"))return NODE_BOOK;
    if(name_suffix(s,".pdf"))return NODE_PDF;
    if(name_suffix(s,".avi"))return NODE_VIDEO;
    if(name_suffix(s,".zip"))return NODE_ARCHIVE;
    if(name_suffix(s,".csv")||name_suffix(s,".tsv"))return NODE_TABLE;
    if(name_suffix(s,".txt")||name_suffix(s,".md")||name_suffix(s,".log"))return NODE_NOTE;
    if(name_suffix(s,".bmp")||name_suffix(s,".png")||name_suffix(s,".jpg")||name_suffix(s,".jpeg"))return NODE_PICTURE;
    if(name_suffix(s,".pva"))return NODE_PROGRAM;
    if(name_suffix(s,".wav")||name_suffix(s,".mp3")||name_suffix(s,".flac")||name_suffix(s,".fla"))return NODE_AUDIO;
    if(name_suffix(s,".mid"))return NODE_SONG;
    return NODE_BINARY;
}
static bool clean_note(u8 *b,u32 *n){
    if(*n>65536)return false;
    b[*n]=0;
    const char *p=(const char*)b;
    if(*n>=3&&!memcmp(p,"\xef\xbb\xbf",3))p+=3;
    int k=0;
    while((const u8*)p<b+*n){
        u32 c=utf8_next(&p);
        if(c==0xfffd||!c||(c<32&&c!=9&&c!=10&&c!=13))return false;
        if(c==13){if(*p==10)p++;c=10;}
        k+=utf8_write((char*)b+k,c);
    }
    if(k>=32768)return false;
    *n=k;return true;
}
static bool melody(const u8 *s,u32 bytes){
    static const u8 hdr[]={'M','T','h','d',0,0,0,6,0,0,0,1,0,96,'M','T','r','k',0,0,0,139,0,255,81,3};
    if(bytes!=161||memcmp(s,hdr,sizeof hdr)||!(s[26]|s[27]|s[28]))return false;
    for(int j=0;j<16;j++){
        const u8 *p=s+29+j*8;
        if(p[0]||p[1]!=0x90||p[2]<60||p[2]>72||p[3]>=128||p[4]!=48||
           p[5]!=0x80||p[6]!=p[2]||p[7])return false;
    }
    return !memcmp(s+157,"\0\xff\x2f\0",4);
}
static StoreTxn writer;
static FatStream stream;
static FatItem incoming;
static int incoming_type;
static bool bad_audio,bad_video;
typedef struct {
    Drive *owner;
    DiskPlan plan;
    int id,slot,number,parts,fill;
    u32 revision,first,clusters,spc,length,pos;
    char name[FS_NAME],portable[FS_NAME],shortname[12];
    bool verify;
    FileHash hash;
    br_sha256_context copy;
} ShareWrite;
static ShareWrite outgoing;
static char published[FS_NAME];
const char *exchange_last_name(void){return published;}
static u16 fat[SHARE_FAT*256] ALIGN(512);
static u8 directory[32*512] ALIGN(512);
static u8 outgoing_data[FS_CHUNK] ALIGN(4096);
const char *exchange_outgoing(void){return outgoing.owner?outgoing.name:NULL;}
bool exchange_busy(void){return writer.owner!=NULL||outgoing.owner!=NULL||exchange_group_name()!=NULL;}
bool transfer_busy(void){return exchange_busy()||!store_idle();}
u32 exchange_percent(void){
    if(exchange_group_name())return collection_percent();
    ShareWrite *t=&outgoing;
    if(t->owner&&t->length){
        u64 progress=t->verify?t->hash.position:t->pos;
        return t->verify?(progress*50)/t->length:
            t->hash.complete?50+(progress*50)/t->length:(progress*100)/t->length;
    }
    return writer.file.area.chunks?writer.index*100/writer.file.area.chunks:0;
}
void exchange_cancel(void){
    collection_cancel();
    if(outgoing.owner){
        secure_erase(&outgoing,sizeof outgoing);
        secure_erase(outgoing_data,sizeof outgoing_data);
    }
    store_cancel(&writer);
    stream=(FatStream){0};incoming=(FatItem){0};
}
static bool read_chunk(void *p,u8 *buf,u32 n){
    if(!fat_stream_read(p,buf,n))return false;
    if(writer.index==0&&incoming_type==NODE_VIDEO&&!avi_header(buf,n)){
        bad_video=true;return false;
    }
    if(writer.index==0&&incoming_type==NODE_AUDIO&&audio_format(buf,n,writer.bytes)<0){
        bad_audio=true;return false;
    }
    return true;
}
static const char *publish(int type,const char *name,u32 n,const Extent *e,int *saved){
    int parent=(type==NODE_PICTURE||type==NODE_VIDEO)?FS_PICTURES:(type==NODE_SONG||type==NODE_AUDIO)?FS_MUSIC:FS_DOCS;
    char unique[FS_NAME];
    if(!fs_spare_name(parent,name,unique))return "Dosya için uygun bir ad seçilemedi.";
    int id=fs_create(parent,type,unique);
    if(id<0)return "Dosya sınırına ulaşıldı veya ad geçersiz.";
    if(!(e?fs_adopt(id,n,e):fs_publish_staged(id,n))){
        fs_trash(id);fs_remove(id);return "Kopyalanamadı. Disk alanını kontrol et.";
    }
    *saved=id;
    logf_("Exchange: imported type=%d bytes=%u\n",type,n);
    return NULL;
}
const char *exchange_continue(int *saved){
    *saved=-1;
    if(exchange_group_name())return collection_step(saved);
    if(!writer.owner)return "Etkin içe aktarım yok.";
    u64 start=millis();
    for(int i=0;i<8;i++){
        if(!store_advance(&writer,read_chunk,&stream)){
            exchange_cancel();
            if(bad_video)return "Geçerli bir AVI dosyası seç.";
            return bad_audio?"Ses başlığı geçersiz. MP3, FLAC veya PCM WAV seç.":"Aktarım kesildi. Bağlantıyı ve diski kontrol et.";
        }
        if(!stream.left){
            Extent e;
            if(!store_finish(&writer,&e))return "Diskteki kopya doğrulanamadı.";
            return publish(incoming_type,incoming.name,incoming.bytes,&e,saved);
        }
        if(millis()-start>=8)break;
    }
    return NULL;
}
static const char *intrinsic_format(int type,const char *name,const u8 *buf,u32 n){
    if(type==NODE_TABLE){
        static Sheet *test;
        if(!test)test=alloc(sizeof *test,64);
        bool ok=sheet_read(test,buf,n,name_suffix(name,".tsv")?'\t':0);
        secure_erase(test,sizeof *test);
        if(!ok)return "UTF-8 CSV veya TSV gerekli. En çok 26 sütun, 256 satır.";
    }
    bool png=type==NODE_PICTURE&&name_suffix(name,".png");
    if(png&&!png_decode(buf,n,NULL,0,0))return "PNG bozuk veya 4 MiB / 4 megapiksel sınırını aşıyor.";
    bool jpg=type==NODE_PICTURE&&(name_suffix(name,".jpg")||name_suffix(name,".jpeg"));
    if(jpg&&!jpeg_decode(buf,n,NULL,0,0,NULL))return "JPEG açılamadı. En çok 16 megapiksel ve 8 MiB destekleniyor.";
    if(type==NODE_PICTURE&&!png&&!jpg&&!bitmap_valid(buf,n))return "Sıkıştırılmamış 24 ya da 32 bit BMP gerekli.";
    if(type==NODE_SONG&&!melody(buf,n))return "Yalnızca Pruva’nın 16 adımlı melodileri açılabilir.";
    if(type==NODE_ICAL&&(!n||n>ICAL_MAX))return "Takvim dosyası boş veya 512 KiB sınırını aşıyor.";
    if((type==NODE_WORD||type==NODE_BOOK)&&(n<22||memcmp(buf,"PK\3\4",4)))
        return "Şifresiz DOCX, ODT, XLSX veya ODS paketi gerekli.";
    if(type==NODE_PDF&&!paper_header(buf,n))return "PDF başlığı geçerli değil.";
    if(type==NODE_VIDEO&&!avi_header(buf,n))return "Geçerli bir AVI dosyası seç.";
    if(type==NODE_AUDIO&&audio_format(buf,n,n)<0)return "MP3, FLAC veya 8/16 bit PCM WAV seç.";
    if(type==NODE_PROGRAM&&!pva_header(buf,n,NULL))return "Uygulama paketi geçersiz veya bu sürümle uyumsuz.";
    return NULL;
}
int exchange_detect(const char *name,const u8 *buf,u32 n){
    if(!buf||!name||n>FS_WHOLE)return NODE_BINARY;
    int type=exchange_kind(name);
    if(type==NODE_NOTE){
        if(n>=32768)return NODE_BINARY;
        const char *q=(const char*)buf;
        while((const u8*)q<buf+n){
            u32 c=utf8_next(&q);
            if(c==0xfffd||!c||(c<32&&c!=9&&c!=10&&c!=13))return NODE_BINARY;
        }
    }
    /* No recursive archive reads here. Only the user may inspect or
     * extract another archive. Nothing is launched by the importer. */
    return intrinsic_format(type,name,buf,n)?NODE_BINARY:type;
}
const char *exchange_begin(Fat *v,const FatItem *f,int *saved){
    *saved=-1;
    if(transfer_busy())return "Önce mevcut aktarımın tamamlanmasını bekle.";
    if(!f||f->directory||!valid_name(f->name))return "Dosya seç.";
    int type=exchange_kind(f->name);
    u32 n=f->bytes;
    if(n>FS_FILE_LIMIT)return "Tek dosya için üst sınır 512 MiB.";
    if(type==NODE_TABLE&&n>SHEET_MAX)return "Tablo için 288 KiB sınırı aşıldı.";
    if(type==NODE_PROGRAM&&n>PVA_INPUT)return "PVA uygulaması 640 KiB sınırını aşıyor.";
    if((type==NODE_NOTE&&n>65536)||((type==NODE_ARCHIVE||type==NODE_PDF||type==NODE_WORD||type==NODE_BOOK)&&n>FS_WHOLE))type=NODE_BINARY;
    if(stream_file(type)&&n>=FS_CHUNK&&fs_store_capacity()){
        if(!fat_stream_begin(&stream,v,f))return "Kaynak dosya geçersiz.";
        if(!store_begin(&writer,n,true))return "Boş alanı Ayarlar → Depolama → Alanı yönet ile kontrol et.";
        incoming=*f;incoming_type=type;bad_audio=bad_video=false;
        logf_("Exchange: copying type=%d bytes=%u\n",type,n);
        return NULL;
    }
    if(n>EXCHANGE_LIMIT)return fs_store_capacity()?"Bu biçim için üst sınır 8 MiB.":"8 MiB üzeri dosyalar için ek depolama gerekli.";
    u8 *buf=fs_staging(n);
    if(!buf)return "Pruva’da yeterli boş alan yok.";
    if(!fat_read(v,f,buf,EXCHANGE_LIMIT))return "Dosya okunamadı. Bağlantıyı ve diski kontrol et.";
    if(type==NODE_NOTE&&!clean_note(buf,&n))return "UTF-8 metni olmalı ve 32 KiB’tan kısa tutulmalı.";
    const char *error=intrinsic_format(type,f->name,buf,n);
    if(error)return error;
    return publish(type,f->name,n,NULL,saved);
}
const char *exchange_import(Fat *v,const FatItem *f,int *saved){
    const char *err=exchange_begin(v,f,saved);
    while(!err&&exchange_busy())err=exchange_continue(saved);
    return err;
}
static bool write_share(u32 pos,u32 count,const void *data){
    if(!volume||volume!=outgoing.owner||fs_failed||fs_locked)return false;
    DiskPlan plan=outgoing.plan;
    if(volume->sectors!=plan.sectors||disk_plan(volume).unit!=plan.unit)return false;
    u32 bound=plan.length;
    if(pos<plan.unit||pos>=bound||count>bound-pos||!count)return false;
    return volume_write(volume,plan.share+pos,count,data)&&disk_flush(volume)&&
           volume_verify(volume,plan.share+pos,count,data);
}
/* Keep every VFAT record and its short entry in a single sector.
 * When a sector ends early, fill its unused tail with deleted markers
 * before publishing the new name in the following sector. */
static int free_group(int count){
    int run=0;
    for(int i=1;i<512;i++){
        const u8 *e=directory+32*i;
        if(!(i&15))run=0;
        if((e[0]&&e[0]!=0xe5)||(!run&&e[-32]!=0xe5&&e[-21]==15)){run=0;continue;}
        if(++run==count)return i;
    }
    return -1;
}
static void st16(u8 *p,u16 n){memcpy(p,&n,2);}
static bool ready_share(void){
    if(!volume||!payload->installed||fs_failed||!disk_existing(volume,payload->uuid))return false;
    DiskPlan plan=disk_plan(volume);
    if(outgoing.owner&&(outgoing.owner!=volume||outgoing.plan.sectors!=plan.sectors||
       outgoing.plan.unit!=plan.unit))return false;
    u8 b[512];share_boot(b,payload->uuid,plan);
    return volume_verify(volume,plan.share,1,b);
}
static const char *failed="Yazma doğrulanamadı. Paylaşım bölümünü kontrol et.";
static const char *share_start(const char *name,const char *ext,u32 length,int id){
    if(transfer_busy())return "Önce mevcut aktarımın tamamlanmasını bekle.";
    const char *corrupt="Paylaşım bölümü tutarsız. İşlem durduruldu.";
    if(!ready_share())return "Kurulu diskte doğrulanmış bir PRUVAPAY bölümü gerekli.";
    DiskPlan plan=disk_plan(volume);
    u32 spc=plan.cluster;
    u32 limit=(plan.length-plan.front)/spc+2;
    if(limit>COUNT(fat))return corrupt;
    if(!disk_read(volume,plan.share+plan.unit,SHARE_FAT,fat)||
       !volume_verify(volume,plan.share+plan.unit+SHARE_FAT,SHARE_FAT,fat)||
       !disk_read(volume,plan.share+plan.dir,32,directory)||
       fat[0]!=0xfff8||fat[1]!=0xffff||memcmp(directory,"PRUVAPAY   \x08",12))return corrupt;
    int tail=512;
    for(int i=1;i<512;i++){
        u8 *e=directory+i*32;
        if(!e[0]){
            if(e[-32]!=0xe5&&e[-21]==15)return corrupt;
            for(int j=i*32;j<(int)sizeof directory;j++)if(directory[j])return corrupt;
            tail=i;
            break;
        }
        if(e[0]==0xe5)continue;
        if(e[11]==15||(e[11]&8))continue;
        u16 cl;memcpy(&cl,e+26,2);
        if(cl&&(cl<2||cl>=limit||!fat[cl]))return corrupt;
    }
    for(u32 i=2;i<limit;i++){
        u16 link=fat[i];
        if(link&&link<0xfff0&&(link<2||link>=limit||!fat[link]))return corrupt;
    }
    if(length>(limit-2)*spc*512u)return "Dosya paylaşım bölümüne sığmıyor.";
    char portable[FS_NAME],alias[13],shortname[12];
    int parts=fat_portable_name(directory,512,name,ext,portable);
    if(!parts)return "Paylaşım için uygun dosya adı bulunamadı.";
    int slot=free_group(parts+1);
    if(slot<0)return "Paylaşım klasöründe ad için yer kalmadı.";
    int number=1;
    do{
        FMT(shortname,"PRV%05d%s",number,ext);
        FMT(alias,"PRV%05d.%s",number++,ext);
    }while(fat_occupied(directory,512,alias)||(search_match(alias,portable)&&search_match(portable,alias)));
    u32 cluster_bytes=spc*512,clusters=(length+cluster_bytes-1)/cluster_bytes,first=0;
    if(clusters){
        u32 run=0;
        for(u32 i=2;i<limit;i++){
            run=fat[i]?0:run+1;
            if(run==clusters){first=i+1-run;break;}
        }
        if(!first)return "Paylaşım bölümünde yeterli bitişik boş yer yok.";
    }
    ShareWrite *t=&outgoing;
    *t=(ShareWrite){.id=id,.owner=volume,.plan=plan,.slot=slot,.number=number-1,.length=length,
        .parts=parts,.fill=tail<slot-parts?tail:0,
        .revision=id>=0?file_revision[id]:0,.first=first,.clusters=clusters,.spc=spc,.verify=fs_chunked(id)};
    COPY(t->name,name);COPY(t->shortname,shortname);COPY(t->portable,portable);
    if(t->verify&&!filehash_start(&t->hash,id)){
        exchange_cancel();return "Kaynak dosya doğrulanamadı.";
    }
    br_sha256_init(&t->copy);
    logf_("Exchange: exporting bytes=%u cluster=%u\n",length,cluster_bytes);
    return NULL;
}
const char *exchange_export_begin(int id){
    const Node *n=node(id);
    if(!n||id<FS_FIRST||fs_child(FS_TRASH,id)||
       !regular_file(n->type))return "Dosya bulunamadı.";
    const char *ext;
    if(n->type==NODE_PICTURE){
        u8 sig[8];
        if(!fs_read_at(id,0,sig,sizeof sig))return "Görüntü okunamadı.";
        ext=png_header(sig,sizeof sig)?"PNG":jpeg_header(sig,sizeof sig)?"JPG":"BMP";
    }else if(n->type==NODE_VIDEO)ext="AVI";
    else if(n->type==NODE_PDF)ext="PDF";
    else if(n->type==NODE_ICAL)ext="ICS";
    else if(n->type==NODE_WORD)ext=name_suffix(n->name,".odt")?"ODT":"DOC";
    else if(n->type==NODE_BOOK)ext=name_suffix(n->name,".ods")?"ODS":"XLS";
    else if(n->type==NODE_ARCHIVE)ext="ZIP";
    else if(n->type==NODE_TABLE)ext=name_suffix(n->name,".tsv")?"TSV":"CSV";
    else if(n->type==NODE_BINARY){
        ext=name_suffix(n->name,".pdf")?"PDF":name_suffix(n->name,".zip")?"ZIP":name_suffix(n->name,".jpg")?"JPG":
            name_suffix(n->name,".mp3")?"MP3":name_suffix(n->name,".mp4")?"MP4":name_suffix(n->name,".txt")?"TXT":"BIN";
    }else if(n->type==NODE_AUDIO){
        u8 header[42]={0};u32 len=min(sizeof header,n->len);
        if(!fs_read_at(id,0,header,len))return "Ses dosyası okunamadı.";
        ext=!memcmp(header,"fLaC",4)?"FLA":!memcmp(header,"RIFF",4)?"WAV":"MP3";
    }else ext=n->type==NODE_SONG?"MID":n->type==NODE_PROGRAM?"PVA":name_suffix(n->name,".csv")?"CSV":"TXT";
    return share_start(n->name,ext,n->len,id);
}
const char *share_backup_start(const char *name,u32 bytes){
    if(!name||!valid_name(name)||!bytes||bytes>PVB_LIMIT||bytes%FS_CHUNK)return "Yedek boyutu geçersiz.";
    return share_start(name,"PVB",bytes,-1);
}
/* During copy only unallocated data clusters are written. Metadata is
 * published once at the end, in the order data, both FATs, directory. */
static const char *export_publish(ShareWrite *t,char result[13]){
    DiskPlan plan=t->plan;
    int slot=t->slot;u32 first=t->first,clusters=t->clusters;
    if(clusters){
        if(t->hash.complete){
            u8 digest[32];br_sha256_out(&t->copy,digest);
            if(!secure_equal(digest,t->hash.digest,32))return "Kopyanın özeti doğrulanamadı.";
        }
        if(!ready_share()||!volume_verify(volume,plan.share+plan.unit,SHARE_FAT,fat)||
           !volume_verify(volume,plan.share+plan.unit+SHARE_FAT,SHARE_FAT,fat)||
           !volume_verify(volume,plan.share+plan.dir,32,directory))return failed;
        for(u32 i=0;i<clusters;i++)fat[first+i]=i+1<clusters?first+i+1:0xffff;
        u32 pos=first/256,count=(first+clusters-1)/256+1-pos;
        if(!write_share(plan.unit+pos,count,fat+pos*256)||
           !write_share(plan.unit+SHARE_FAT+pos,count,fat+pos*256))return failed;
    }
    if(!ready_share()||!volume_verify(volume,plan.share+plan.dir,32,directory))return failed;
    if(t->fill){
        for(int j=t->fill;j<slot-t->parts;j++)directory[32*j]=0xe5;
        if(!write_share(plan.dir+t->fill/16,1,directory+t->fill/16*512))return failed;
    }
    if(!fat_write_long(directory+(slot-t->parts)*32,t->parts,t->portable,t->shortname))return failed;
    u8 *e=directory+slot*32;
    memset(e,0,32);memcpy(e,t->shortname,11);e[11]=32;
    Date date=get_date(prefs.timezone);
    u16 day=((clamp(date.year,1980,2107)-1980)<<9)|(date.month<<5)|date.day;
    u16 time=(date.hour<<11)|(date.minute<<5)|(date.second/2);
    st16(e+14,time);st16(e+16,day);st16(e+18,day);st16(e+22,time);st16(e+24,day);
    st16(e+26,first);memcpy(e+28,&t->length,4);
    if(!write_share(plan.dir+slot/16,1,directory+slot/16*512))return failed;
    COPY(published,t->portable);
    fmt(result,13,"PRV%05d.%s",t->number,t->shortname+8);
    logf_("Exchange: exported %s bytes=%u\n",result,t->length);
    return NULL;
}
/* The backup producer hands us whole authenticated records. A cancelled
 * export leaves only unreferenced ciphertext in free clusters. */
const char *share_backup_append(const u8 *data){
    ShareWrite *t=&outgoing;
    if(!t->owner||t->id!=-1||!data||t->pos>=t->length||
       (!(t->pos%(16*FS_CHUNK))&&!ready_share()))return failed;
    u32 off=t->plan.front+(t->first-2)*t->spc+t->pos/512;
    if(!write_share(off,FS_CHUNK/512,data))return failed;
    t->pos+=FS_CHUNK;
    if(t->pos<t->length)return NULL;
    char alias[13];
    const char *error=export_publish(t,alias);
    exchange_cancel();
    return error;
}
static const char *export_continue(ShareWrite *t,char result[13]){
    int id=t->id;
    if(!node(id)||node(id)->len!=t->length||file_revision[id]!=t->revision||strcmp(t->name,node(id)->name)||fs_child(FS_TRASH,id))
        return "Kaynak değişti. Dosya eklenmedi.";
    if(!volume||volume!=t->owner||fs_failed||fs_locked)return failed;
    u64 start=millis();
    for(int i=0;i<8;i++){
        if(t->verify){
            filehash_step(&t->hash);
            if(t->hash.error)return "Kaynak dosyanın bütünlüğü doğrulanamadı.";
            t->verify=!t->hash.complete;
        }else if(t->pos<t->length){
            if(!(t->pos%(16*FS_CHUNK))&&!ready_share())return failed;
            u32 count=min(FS_CHUNK,t->length-t->pos),unit=t->spc*512;
            u32 padded=(count+unit-1)/unit*unit;
            if(!fs_read_at(id,t->pos,outgoing_data,count))return "Kaynak dosya okunamadı.";
            if(t->hash.complete)br_sha256_update(&t->copy,outgoing_data,count);
            memset(outgoing_data+count,0,padded-count);
            u32 off=t->plan.front+(t->first-2)*t->spc+t->pos/512;
            if(!write_share(off,padded/512,outgoing_data))return failed;
            t->pos+=count;
        }
        if(!t->verify&&t->pos==t->length)return export_publish(t,result);
        if(millis()-start>=8)break;
    }
    return NULL;
}
const char *exchange_export_step(char result[13]){
    result[0]=0;
    if(!outgoing.owner)return "Etkin dışa aktarım yok.";
    const char *error=export_continue(&outgoing,result);
    if(error||result[0])exchange_cancel();
    return error;
}
const char *exchange_export(int id,char result[13]){
    result[0]=0;
    const char *error=exchange_export_begin(id);
    while(!error&&exchange_outgoing())error=exchange_export_step(result);
    return error;
}

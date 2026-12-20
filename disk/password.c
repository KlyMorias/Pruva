/* Copy-on-write rotation. This does not require the existing encrypted
 * files to fit in memory. Each file is read with the current session key,
 * re-encrypted under a new key, and verified in its own free extent.
 * Copies remain shared. The original volume is usable until publication. */
#include "password.h"
#include "exchange.h"
#include "store.h"

typedef struct {
    State next;
    Drive *volume;
    u64 generation;
    VaultKey key;
    StoreTxn transaction;
    int id;
    u32 done,total;
    u8 bytes[FS_CHUNK];
} Rotation;
static Rotation *r;
PasswordProgress password;
static const char io_error[]="Disk okunamadı veya yazılan veri doğrulanamadı.";
static const char space[]="Yeniden şifreleme için yeterli bitişik boş alan bulunamadı.";

static void finish(int phase,const char *error){
    if(r){
        store_protect(NULL);store_cancel(&r->transaction);
        secure_erase(r,sizeof *r);page_release(r);r=NULL;
    }
    password.phase=phase;password.error=error;
}
bool password_cancel(void){
    if(password.phase==PW_COMMIT||password.phase==PW_RESTART)return false;
    finish(PW_IDLE,NULL);return true;
}
bool password_begin(const VaultKey *old,const VaultKey *next,bool confirmed){
    if(r||password.phase==PW_RESTART||!confirmed||!old||!next||!volume||fs_locked||
       !fs_encrypted||fs_failed||fs_dirty||exchange_busy()||!fs_unlock(old)||
       !memcmp(old->salt,next->salt,16)||secure_equal(old->bytes,next->bytes,32))return false;
    if(!disk_existing(volume,payload->uuid))return false;
    r=page_acquire(sizeof *r);
    if(!r){finish(PW_ABORTED,"Yeterli bellek yok.");return false;}
    memset(r,0,sizeof *r);
    r->volume=volume;r->generation=fs_generation;r->key=*next;
    r->next=state;r->id=FS_FIRST;
    memset(r->next.objects,0,sizeof r->next.objects);
    store_protect(r->next.objects);
    r->total=fs_store_used()/FS_CHUNK;
    password=(PasswordProgress){.phase=r->total?PW_COPY:PW_COMMIT};
    logf_("Password: staging records=%u\n",r->total);
    return true;
}
static bool supply(void *arg,u8 *data,u32 n){
    memcpy(data,arg,n);return true;
}
static void copy_block(void){
    StoreTxn *t=&r->transaction;
    if(!t->owner){
        int i=r->id;
        for(;i<FS_MAX;i++)if(fs_chunked(i)&&!r->next.objects[i].area.chunks)break;
        if(i==FS_MAX){
            if(r->done!=r->total){finish(PW_ABORTED,io_error);return;}
            password.phase=PW_COMMIT;return;
        }
        r->id=i;
        if(!store_begin(t,node(i)->len,false)){finish(PW_ABORTED,space);return;}
        t->replacement=&r->key;
    }
    int id=r->id;
    u32 start=t->index*FS_CHUNK,n=min(FS_CHUNK,t->bytes-start);
    if(!fs_read_at(id,start,r->bytes,n)||!store_advance(t,supply,r->bytes)){
        finish(PW_ABORTED,io_error);return;
    }
    r->done++;password.percent=r->done*100/r->total;
    if(t->index<t->file.area.chunks)return;
    Extent destination;
    if(!store_finish(t,&destination)||!secure_equal(destination.digest,state.objects[id].digest,32)){
        finish(PW_ABORTED,io_error);return;
    }
    for(int i=id;i<FS_MAX;i++)if(state.objects[i].area.lba==state.objects[id].area.lba)
        r->next.objects[i]=destination;
    r->id++;
}
void password_step(void){
    if(!r)return;
    if(volume!=r->volume||fs_generation!=r->generation||fs_locked||fs_dirty||fs_failed){
        finish(PW_ABORTED,"Oturum değişti. Parola yenilenmedi.");return;
    }
    if(password.phase==PW_COPY){
        u64 start=millis();
        for(int i=0;i<8&&password.phase==PW_COPY;i++){
            copy_block();
            if(millis()-start>=8)break;
        }
    }else if(password.phase==PW_COMMIT){
        int phase=fs_switch_password(&r->next,&r->key);
        finish(phase,phase==PW_DONE?NULL:phase==PW_MIRROR?
            "Yeni parola etkin. İkinci kopyayı yenilemek için disk bağlantısını kontrol edip kaydet.":
            phase==PW_RESTART?"Disk kaydı doğrulanamadı. Yeniden başlat ve yeni parolayı dene. Açılmazsa önceki parolayı kullan.":io_error);
        logf_("Password: finish phase=%d\n",phase);
    }
}

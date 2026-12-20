/* Strict dotted decimal with unambiguous octets. Manual IPv4 is for
 * unicast LANs with a conventional network and broadcast address. */
#include "ipv4.h"

static bool read_address(const char *s,u8 out[4]){
    for(int i=0;i<4;i++){
        unsigned int n=0,k=0;
        while(*s>='0'&&*s<='9'){
            if(k==3||(k&&n==0))return false;
            n=n*10+(*s++-'0');k++;
        }
        if(!k||n>255||*s!=(i<3?'.':0))return false;
        out[i]=n;
        if(i<3)s++;
    }
    return true;
}
static u32 be(const u8 *q){return (u32)q[0]<<24|(u32)q[1]<<16|(u32)q[2]<<8|q[3];}
static bool unicast(u32 ip){return (ip>>24)>0&&(ip>>24)!=127&&(ip>>24)<224;}
static bool host(u32 ip,u32 mask){
    return unicast(ip)&&(ip&~mask)!=0&&(ip&~mask)!=~mask;
}
const char *ipv4_validate(const EthernetConfig *cfg){
    if(!cfg||cfg->mode>ETH_OFF)return "Bağlantı türü geçersiz.";
    if(cfg->mode!=ETH_MANUAL)return NULL;
    u32 ip=be(cfg->octets[IP_LOCAL]),mask=be(cfg->octets[IP_MASK]);
    u32 router=be(cfg->octets[IP_ROUTER]),dns=be(cfg->octets[IP_RESOLVER]);
    if(!mask||~mask<3u||(~mask&(~mask+1u)))return "Ağ maskesi kesintisiz olmalı. Örneğin 255.255.255.0";
    if(!host(ip,mask))return "IPv4 adresi bu alt ağda bir aygıta atanamaz.";
    if(router&&(router==ip||!host(router,mask)||((ip^router)&mask)))
        return "Ağ geçidi aynı alt ağda farklı bir aygıt olmalı.";
    if(dns&&(!unicast(dns)||dns==ip||(!((ip^dns)&mask)&&!host(dns,mask))))
        return "Geçerli bir DNS sunucusu adresi gir.";
    return NULL;
}
const char *ipv4_parse(EthernetConfig *cfg,const char fields[IP_FIELDS][16]){
    static const char *const errors[]={"IPv4 adresini kontrol et.","Ağ maskesini kontrol et.",
                                       "Ağ geçidini kontrol et.","DNS adresini kontrol et."};
    EthernetConfig next={.mode=ETH_MANUAL};
    for(int i=0;i<IP_FIELDS;i++){
        if(i>=IP_ROUTER&&!fields[i][0])continue;
        if(!read_address(fields[i],next.octets[i]))return errors[i];
    }
    const char *reason=ipv4_validate(&next);
    if(!reason)*cfg=next;
    return reason;
}
void ipv4_strings(const EthernetConfig *cfg,char fields[IP_FIELDS][16]){
    for(int i=0;i<IP_FIELDS;i++){
        const u8 *q=cfg->octets[i];
        if(!be(q))fields[i][0]=0;
        else fmt(fields[i],16,"%u.%u.%u.%u",q[0],q[1],q[2],q[3]);
    }
}

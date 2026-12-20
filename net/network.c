#include "vault.h"
#include "network.h"
#include "http.h"
#include "fs.h"
#include "io.h"
#include "platform.h"
#include "lwip/init.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/etharp.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"

Network net;
static struct netif wired;
static u64 check_link;
static bool has_rng,configured;
static EthernetConfig active;
static u64 retry_dhcp;
static u32 seen[4];

bool net_entropy(void *dst,int bytes){return hardware_entropy(dst,bytes);}
u32 net_random(void){u32 n;return net_entropy(&n,sizeof(n))?n:random32();}
u32_t sys_now(void){return (u32)millis();}

static err_t send_frame(struct netif *dev,struct pbuf *p){
    (void)dev;
    u8 frame[1518];
    if(net.disabled||p->tot_len>sizeof(frame))return ERR_BUF;
    if(pbuf_copy_partial(p,frame,p->tot_len,0)!=p->tot_len)return ERR_BUF;
    if(!nic_transmit(frame,p->tot_len))return ERR_IF;
    net.tx+=p->tot_len;
    return ERR_OK;
}
static err_t setup(struct netif *dev){
    dev->name[0]='e';dev->name[1]='n';
    dev->mtu=1500;
    dev->hwaddr_len=6;
    memcpy(dev->hwaddr,net.mac,6);
    dev->output=etharp_output;
    dev->linkoutput=send_frame;
    dev->flags=NETIF_FLAG_BROADCAST|NETIF_FLAG_ETHARP|NETIF_FLAG_ETHERNET;
    return ERR_OK;
}
void network_init(void){
    u32 features[4];
    cpuid(1,0,features);has_rng=!!(features[2]&(1<<30));
    if(!nic_init()){logf_("Network: no supported adapter\n");return;}
    lwip_init();
    if(!netif_add(&wired,NULL,NULL,NULL,NULL,setup,ethernet_input))return;
    net.available=true;
    logf_("Network: %s / CPU RNG %d\n",net.device,has_rng);
    netif_set_default(&wired);
    network_poll();
}
/* The encrypted profile stays offline until the password has been checked.
 * A warm screen lock keeps the established session and lease intact. */
void network_refresh(void){configured=false;}
static void apply(const EthernetConfig *cfg){
    if(http_loading())http_cancel();
    if(netif_dhcp_data(&wired))dhcp_release_and_stop(&wired);
    netif_set_down(&wired);
    netif_set_link_down(&wired);
    netif_set_addr(&wired,IP4_ADDR_ANY4,IP4_ADDR_ANY4,IP4_ADDR_ANY4);
    for(int i=0;i<DNS_MAX_SERVERS;i++)dns_setserver(i,NULL);
    memset(seen,0,sizeof seen);
    net.ip[0]=net.gateway[0]=net.dns[0]=net.mask[0]=0;
    net.connected=false;net.revision++;
    active=*cfg;configured=true;
    net.disabled=cfg->mode==ETH_OFF;retry_dhcp=0;
    if(net.disabled){logf_("Network: disabled\n");return;}
    if(cfg->mode==ETH_MANUAL){
        ip4_addr_t a[IP_FIELDS];
        for(int i=0;i<IP_FIELDS;i++)memcpy(&a[i].addr,cfg->octets[i],4);
        netif_set_addr(&wired,a+IP_LOCAL,a+IP_MASK,a+IP_ROUTER);
        dns_setserver(0,a+IP_RESOLVER);
    }
    netif_set_up(&wired);
    if(net.link)netif_set_link_up(&wired);
    if(cfg->mode==ETH_DHCP&&dhcp_start(&wired)!=ERR_OK)retry_dhcp=millis()+3000;
}
static void report_status(void){
    bool up=!net.disabled&&net.link&&!ip4_addr_isany_val(*netif_ip4_addr(&wired));
    u32 actual[]={netif_ip4_addr(&wired)->addr,netif_ip4_netmask(&wired)->addr,
                  netif_ip4_gw(&wired)->addr,ip4_addr_get_u32(ip_2_ip4(dns_getserver(0)))};
    if(up==net.connected&&(!up||!memcmp(actual,seen,sizeof seen)))return;
    net.connected=up;net.revision++;
    if(up){
        memcpy(seen,actual,sizeof seen);
        ip4addr_ntoa_r(netif_ip4_addr(&wired),net.ip,sizeof(net.ip));
        ip4addr_ntoa_r(netif_ip4_netmask(&wired),net.mask,sizeof(net.mask));
        ip4addr_ntoa_r(netif_ip4_gw(&wired),net.gateway,sizeof(net.gateway));
        ipaddr_ntoa_r(dns_getserver(0),net.dns,sizeof(net.dns));
        logf_("Network: %s %s / gateway %s / DNS %s\n",
              active.mode==ETH_DHCP?"DHCP":"manual",net.ip,net.gateway,net.dns);
    }else{
        net.ip[0]=net.mask[0]=net.gateway[0]=net.dns[0]=0;
        logf_("Network: disconnected\n");
    }
}
void network_poll(void){
    if(!net.available)return;
    u64 now=millis();
    if(now>=check_link){
        check_link=now+250;
        bool link=nic_link();
        if(link!=net.link){
            net.link=link;net.revision++;
            if(configured&&!net.disabled){
                if(link)netif_set_link_up(&wired);
                else netif_set_link_down(&wired);
            }
        }
    }
    const EthernetConfig off={.mode=ETH_OFF};
    const EthernetConfig *cfg=fs_locked?&off:&prefs.ethernet;
    if(!configured||memcmp(cfg,&active,sizeof active))apply(cfg);
    if(retry_dhcp&&now>=retry_dhcp){
        retry_dhcp=dhcp_start(&wired)==ERR_OK?0:now+3000;
    }
    for(int i=0;i<40;i++){
        u8 frame[1518];
        int n=nic_receive(frame);
        if(!n)break;
        if(n<0||net.disabled)continue;
        net.rx+=n;
        struct pbuf *p=pbuf_alloc(PBUF_RAW,n,PBUF_POOL);
        if(p&&(pbuf_take(p,frame,n)!=ERR_OK||wired.input(p,&wired)!=ERR_OK))pbuf_free(p);
    }
    sys_check_timeouts();
    report_status();
}
bool web_connected(void){return net.connected;}

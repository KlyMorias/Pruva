/* Event-driven IPv4 client. No tasks, OS sockets, or listening services. */
#pragma once
#define NO_SYS 1
#define SYS_LIGHTWEIGHT_PROT 0
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#define MEM_ALIGNMENT 8
#define MEM_SIZE (256*1024)
#define MEMP_NUM_TCP_SEG 64
/* Six simultaneous tab requests plus closing connections. */
#define MEMP_NUM_TCP_PCB 10
#define PBUF_POOL_SIZE 48
#define IP_OPTIONS_ALLOWED 0
#define LWIP_DHCP 1
#define LWIP_DHCP_DOES_ACD_CHECK 0
#define LWIP_DNS 1
#define DNS_TABLE_SIZE 8
#define LWIP_TCP 1
#define LWIP_UDP 1
#define LWIP_ICMP 1
#define LWIP_ARP 1
#define LWIP_ETHERNET 1
#define LWIP_IPV4 1
#define LWIP_IPV6 0
#define IP_REASSEMBLY 0
#define IP_FRAG 0
#define TCP_MSS 1460
#define TCP_WND (32*TCP_MSS)
#define TCP_SND_BUF (16*TCP_MSS)
#define LWIP_STATS 0
#define LWIP_NETIF_HOSTNAME 0
#define LWIP_DHCP_GET_NTP_SRV 0
#define LWIP_DHCP_BOOTP_FILE 0
#define LWIP_RANDOMIZE_INITIAL_LOCAL_PORTS 1
#define LWIP_TCP_ISN(local_ip,local_port,remote_ip,remote_port) LWIP_RAND()

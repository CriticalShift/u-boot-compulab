// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2022 MediaTek Inc. All Rights Reserved.
 *
 * Author: Weijie Gao <weijie.gao@mediatek.com>
 */

#ifndef __UCM_TCP_H__
#define __UCM_TCP_H__

#include <stdbool.h>
#include <net.h>

#include <net/ucm_tcp.h>

#define UCM_TCP_MSS			1440

struct ucm_tcp_hdr {
	__be16 src;
	__be16 dst;
	__be32 seq;
	__be32 ack;
	__be16 flags;
	__be16 wnd;
	__be16 chksum;
	__be16 urg;
};

#define UCM_TCP_HDR_SIZE			(sizeof(struct ucm_tcp_hdr))

/* TCP flag bit */
#define UCM_TCP_FIN				BIT(0)
#define UCM_TCP_SYN				BIT(1)
#define UCM_TCP_RST				BIT(2)
#define UCM_TCP_PSH				BIT(3)
#define UCM_TCP_ACK				BIT(4)
#define UCM_TCP_URG				BIT(5)
#define UCM_TCP_FLAG_MASK			GENMASK(5, 0)

#define UCM_TCP_HDR_LEN_MASK		0x0f
#define UCM_TCP_HDR_LEN_SHIFT		12

/* TCP option kind */
#define UCM_TCP_OPT_EOL			0
#define UCM_TCP_OPT_NOP			1
#define UCM_TCP_OPT_MSS			2
#define UCM_TCP_OPT_WS			3

/* TCP RTT/RTO options */
#define UCM_TCP_RTT_G			200
#define UCM_TCP_RTT_K			4
#define UCM_TCP_RTT_ALPHA			3
#define UCM_TCP_RTT_BETA			2
#define UCM_TCP_RTT_INTERVAL		3000

/* TCP retransmission options */
#define UCM_TCP_REXMIT_MAX_SEG_DELAY	60000
#define UCM_TCP_REXMIT_MAX_CONN_DELAY	300000

/* TCP state */
enum ucm_tcp_state {
	INVALID_UCM_TCP_STATE = 0,
	LISTEN,
	SYN_SENT,
	SYN_RCVD,
	ESTABLISHED,
	FIN_WAIT_1,
	FIN_WAIT_2,
	CLOSE_WAIT,
	CLOSING,
	LAST_ACK,
	TIME_WAIT,
	CLOSED
};

/* Receive TCP packet */
bool ucm_receive_tcp(struct ip_hdr *ip, int len, struct ethernet_hdr *et);

/* Called periodically to check the TCP status & send packets */
void ucm_tcp_periodic_check(void);

#endif /* __UCM_TCP_H__ */

/*
 * msb250x_udc.h- Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
 *
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License version 2 for more details.
 *
 */

#ifndef __MSB250X_UDC_H
#define __MSB250X_UDC_H

#include <linux/kernel.h>
#include <asm/io.h>
#include <linux/usb/gadget.h>
#include "registers.h"

#define udc_readb(a)     readb((void *)(a))
#define udc_writeb(v, a) writeb((v), (void *)(a))

#define udc_readw(a)     readw((void *)(a))
#define udc_writew(v, a) writew((v), (void *)(a))

#define udc_writesb(v, a, l)                                 \
    (                                                        \
        {                                                    \
            prefetch((void *)(v));                           \
            writesb((volatile void *)(a), (void *)(v), (l)); \
        })

#define udc_writesw(v, a, l)                                \
    (                                                       \
        {                                                   \
            prefetch((void *)(v));                          \
            writesw((void __iomem *)(a), (void *)(v), (l)); \
        })

#define udc_readsb(v, a, l) readsb((const volatile void *)(a), (void *)(v), (l))
#define udc_readsw(v, a, l) readsw((const volatile void *)(a), (void *)(v), (l))

#define udc_writelw(v, a)                                            \
    do                                                               \
    {                                                                \
        udc_writew((v & 0xffff), (a));                               \
        udc_writew(((v >> 16) & 0xffff), ((volatile u32 *)(a) + 1)); \
    } while (0)
#define udc_readlw(a)          ((volatile u32)((udc_readw((a)) & 0xffff) | (udc_readw(((volatile u32 *)(a) + 1)) << 16)))
#define USB_ENDPOINT_MAXP_MASK 0x7FF

enum ep0_state
{
    EP0_IDLE,
    EP0_IN_DATA_PHASE,
    EP0_OUT_DATA_PHASE,
    EP0_STATUS_PHASE,
};

struct msb250x_ep
{
    struct list_head    queue;
    struct usb_gadget * gadget;
    struct msb250x_udc *udc;
    struct usb_ep       ep;
    unsigned short      fifo_size;
    u8                  autoNAK_cfg;
    u8                  halted : 1;
    u8                  already_seen : 1;
    u8                  setup_stage : 1;
    u8                  shortPkt : 1;
    u8                  zero : 1;
};

struct msb250x_request
{
    struct list_head   queue; /* ep's requests */
    struct usb_request req;
};

struct msb250x_udc
{
    spinlock_t                lock;
    struct msb250x_ep         mep[16];
    u8                        max_ep_num;
    u32                       dma_chanel_num;
    struct usb_gadget         gadget;
    struct usb_gadget_driver *driver;
    struct msb250x_request    fifo_req;
    struct platform_device *  pdev;
    u16                       devstatus;
    int                       address;
    enum ep0_state            ep0state;
    unsigned                  req_std : 1;
    unsigned                  delay_status : 1;
    unsigned                  req_pending : 1;
    unsigned                  soft_conn : 1;
    unsigned                  using_dma : 1;
    void *                    zlp_buf;
    struct clk *              clks;
    int                       num_clks;
    int                       irq;
    void __iomem *            utmi_base;
    void __iomem *            usb0_base;
    void __iomem *            otg_base;
    void __iomem *            chiptop_base;
    u32                       clk_src_utmi;
};

static inline struct msb250x_ep *to_msb250x_ep(struct usb_ep *ep)
{
    return container_of(ep, struct msb250x_ep, ep);
}

static inline struct msb250x_udc *to_msb250x_udc(struct usb_gadget *gadget)
{
    return container_of(gadget, struct msb250x_udc, gadget);
}

static inline struct msb250x_request *to_msb250x_req(struct usb_request *req)
{
    return container_of(req, struct msb250x_request, req);
}

static inline void msb250x_set_ep_halt(struct msb250x_ep *mep, int value)
{
    mep->halted = value;
}

int                     msb250x_udc_get_auto_nak_cfg(struct msb250x_udc *udc, u8 ep_num);
int                     msb250x_udc_release_auto_nak_cfg(struct msb250x_udc *udc, u8 cfg);
void                    msb250x_udc_enable_auto_nak(struct msb250x_udc *udc, u8 ep_num, u8 cfg);
void                    msb250x_udc_ok2rcv_for_packets(struct msb250x_udc *udc, u8 cfg, u16 pkt_num);
void                    msb250x_udc_allow_ack(struct msb250x_udc *udc, u8 cfg);
void                    msb250x_request_nuke(struct msb250x_udc *udc, struct msb250x_ep *ep, int status);
void                    msb250x_request_continue(struct msb250x_ep *ep);
void                    msb250x_request_done(struct msb250x_ep *ep, struct msb250x_request *req, int status);
struct msb250x_request *msb250x_request_handler(struct msb250x_ep *ep, struct msb250x_request *req);
int                     msb250x_udc_get_status(struct msb250x_udc *udc, struct usb_ctrlrequest *crq);
void                    msb250x_udc_deinit_otg(struct msb250x_udc *udc);
void                    msb250x_udc_deinit_utmi(struct msb250x_udc *udc);
void                    msb250x_udc_init_utmi(struct msb250x_udc *udc);
void                    msb250x_udc_init_usb0(struct msb250x_udc *udc);
void                    msb250x_udc_deinit_usb0(struct msb250x_udc *udc);

// void                    msb250x_udc_reset_otg(struct msb250x_udc *udc);
void msb250x_udc_init_otg(struct msb250x_udc *udc);

#endif /* __MSB250X_UDC_H */

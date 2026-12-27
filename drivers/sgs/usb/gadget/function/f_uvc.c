/*
 * f_uvc.c- Sgs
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

// SPDX-License-Identifier: GPL-2.0+
/*
 *	uvc_gadget.c  --  USB Video Class Gadget driver
 *
 *	Copyright (C) 2009-2010
 *	    Laurent Pinchart (laurent.pinchart@ideasonboard.com)
 */

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/kernel.h>
#include <linux/list.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/string.h>
#include <linux/usb/ch9.h>
#include <linux/usb/gadget.h>
// #include <linux/usb/g_uvc.h>
#include <linux/usb/video.h>
#include <linux/vmalloc.h>
#include <linux/wait.h>

#include <media/v4l2-dev.h>
#include <media/v4l2-event.h>
#include "f_uvc.h"
#include "u_uvc.h"
#include "uvc.h"
#include "uvc_configfs.h"
#include "uvc_v4l2.h"
#include "uvc_video.h"

static int interrupt_ep_enable = 1;
module_param(interrupt_ep_enable, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(interrupt_ep_enable, "you can choose: 0(disable), 1(enable)");

unsigned int uvc_gadget_trace_param;
module_param_named(trace, uvc_gadget_trace_param, uint, 0644);
MODULE_PARM_DESC(trace, "Trace level bitmask");

#define EXT_MULT_MASK 10000
/* --------------------------------------------------------------------------
 * Function descriptors
 */

/* string IDs are assigned dynamically */

#define UVC_STRING_CONTROL_IDX   0
#define UVC_STRING_STREAMING_IDX 1

static struct usb_string uvc_en_us_strings[] = {
    [UVC_STRING_CONTROL_IDX].s = "UVC Camera", [UVC_STRING_STREAMING_IDX].s = "Video Streaming", {}};

static struct usb_gadget_strings uvc_stringtab = {
    .language = 0x0409, /* en-us */
    .strings  = uvc_en_us_strings,
};

static struct usb_gadget_strings *uvc_function_strings[] = {
    &uvc_stringtab,
    NULL,
};

#define UVC_INTF_VIDEO_CONTROL   0
#define UVC_INTF_VIDEO_STREAMING 1

#define UVC_STATUS_MAX_PACKET_SIZE 16 /* 16 bytes status */

static struct usb_interface_assoc_descriptor uvc_iad = {
    .bLength           = sizeof(uvc_iad),
    .bDescriptorType   = USB_DT_INTERFACE_ASSOCIATION,
    .bFirstInterface   = 0,
    .bInterfaceCount   = 1 + MULTI_STREAM_NUM,
    .bFunctionClass    = USB_CLASS_VIDEO,
    .bFunctionSubClass = UVC_SC_VIDEO_INTERFACE_COLLECTION,
    .bFunctionProtocol = 0x00,
    .iFunction         = 0,
};

static struct usb_interface_descriptor uvc_control_intf = {
    .bLength           = USB_DT_INTERFACE_SIZE,
    .bDescriptorType   = USB_DT_INTERFACE,
    .bInterfaceNumber  = UVC_INTF_VIDEO_CONTROL,
    .bAlternateSetting = 0,
    /* .bNumEndpoints	= DYNAMIC */
    .bInterfaceClass    = USB_CLASS_VIDEO,
    .bInterfaceSubClass = UVC_SC_VIDEOCONTROL,
    .bInterfaceProtocol = 0x00,
    .iInterface         = 0,
};

static struct usb_endpoint_descriptor uvc_control_ep = {
    .bLength          = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType  = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes     = USB_ENDPOINT_XFER_INT,
    .wMaxPacketSize   = cpu_to_le16(UVC_STATUS_MAX_PACKET_SIZE),
    .bInterval        = 8,
};

static struct usb_ss_ep_comp_descriptor uvc_ss_control_comp = {
    .bLength         = sizeof(uvc_ss_control_comp),
    .bDescriptorType = USB_DT_SS_ENDPOINT_COMP,
    /* The following 3 values can be tweaked if necessary. */
    .bMaxBurst         = 0,
    .bmAttributes      = 0,
    .wBytesPerInterval = cpu_to_le16(UVC_STATUS_MAX_PACKET_SIZE),
};

static struct uvc_control_endpoint_descriptor uvc_control_cs_ep = {
    .bLength            = UVC_DT_CONTROL_ENDPOINT_SIZE,
    .bDescriptorType    = USB_DT_CS_ENDPOINT,
    .bDescriptorSubType = UVC_EP_INTERRUPT,
    .wMaxTransferSize   = cpu_to_le16(UVC_STATUS_MAX_PACKET_SIZE),
};

static struct usb_interface_descriptor uvc_bulk_streaming_intf_alt0 = {
    .bLength            = USB_DT_INTERFACE_SIZE,
    .bDescriptorType    = USB_DT_INTERFACE,
    .bInterfaceNumber   = UVC_INTF_VIDEO_STREAMING,
    .bAlternateSetting  = 0,
    .bNumEndpoints      = 1,
    .bInterfaceClass    = USB_CLASS_VIDEO,
    .bInterfaceSubClass = UVC_SC_VIDEOSTREAMING,
    .bInterfaceProtocol = 0x00,
    .iInterface         = 0,
};

static struct usb_endpoint_descriptor uvc_fs_bulk_streaming_ep = {
    .bLength          = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType  = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes     = USB_ENDPOINT_XFER_BULK,
    .wMaxPacketSize   = 64,
    .bInterval        = 0,
};

static struct usb_endpoint_descriptor uvc_hs_bulk_streaming_ep = {
    .bLength          = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType  = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes     = USB_ENDPOINT_XFER_BULK,
    .wMaxPacketSize   = 512,
    .bInterval        = 0,
};

static struct usb_endpoint_descriptor uvc_ss_bulk_streaming_ep = {
    .bLength          = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType  = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes     = USB_ENDPOINT_XFER_BULK,
    .wMaxPacketSize   = 1024,
    .bInterval        = 0,
};

static struct usb_ss_ep_comp_descriptor uvc_ss_bulk_streaming_comp = {
    .bLength         = sizeof(uvc_ss_bulk_streaming_comp),
    .bDescriptorType = USB_DT_SS_ENDPOINT_COMP,
    /* The following 3 values can be tweaked if necessary. */
    .bMaxBurst         = 0,
    .bmAttributes      = 0,
    .wBytesPerInterval = cpu_to_le16(1024),
};

static const struct usb_descriptor_header *const uvc_fs_bulk_streaming[] = {
    (struct usb_descriptor_header *)&uvc_fs_bulk_streaming_ep,
    NULL,
};

static const struct usb_descriptor_header *const uvc_hs_bulk_streaming[] = {
    (struct usb_descriptor_header *)&uvc_hs_bulk_streaming_ep,
    NULL,
};

static const struct usb_descriptor_header *const uvc_ss_bulk_streaming[] = {
    (struct usb_descriptor_header *)&uvc_ss_bulk_streaming_ep,
    (struct usb_descriptor_header *)&uvc_ss_bulk_streaming_comp,
    NULL,
};

static struct usb_interface_descriptor uvc_streaming_intf_alt0 = {
    .bLength            = USB_DT_INTERFACE_SIZE,
    .bDescriptorType    = USB_DT_INTERFACE,
    .bInterfaceNumber   = UVC_INTF_VIDEO_STREAMING,
    .bAlternateSetting  = 0,
    .bNumEndpoints      = 0,
    .bInterfaceClass    = USB_CLASS_VIDEO,
    .bInterfaceSubClass = UVC_SC_VIDEOSTREAMING,
    .bInterfaceProtocol = 0x00,
    .iInterface         = 0,
};

static struct usb_interface_descriptor uvc_streaming_intf_alt1 = {
    .bLength            = USB_DT_INTERFACE_SIZE,
    .bDescriptorType    = USB_DT_INTERFACE,
    .bInterfaceNumber   = UVC_INTF_VIDEO_STREAMING,
    .bAlternateSetting  = 1,
    .bNumEndpoints      = 1,
    .bInterfaceClass    = USB_CLASS_VIDEO,
    .bInterfaceSubClass = UVC_SC_VIDEOSTREAMING,
    .bInterfaceProtocol = 0x00,
    .iInterface         = 0,
};

static struct usb_endpoint_descriptor uvc_fs_streaming_ep = {
    .bLength          = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType  = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes     = USB_ENDPOINT_SYNC_ASYNC | USB_ENDPOINT_XFER_ISOC,
    /* The wMaxPacketSize and bInterval values will be initialized from
     * module parameters.
     */
};

static struct usb_endpoint_descriptor uvc_hs_streaming_ep = {
    .bLength          = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType  = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes     = USB_ENDPOINT_SYNC_ASYNC | USB_ENDPOINT_XFER_ISOC,
    /* The wMaxPacketSize and bInterval values will be initialized from
     * module parameters.
     */
};

static struct usb_endpoint_descriptor uvc_ss_streaming_ep = {
    .bLength         = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType = USB_DT_ENDPOINT,

    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes     = USB_ENDPOINT_SYNC_ASYNC | USB_ENDPOINT_XFER_ISOC,
    /* The wMaxPacketSize and bInterval values will be initialized from
     * module parameters.
     */
};

static struct usb_ss_ep_comp_descriptor uvc_ss_streaming_comp = {
    .bLength = sizeof(uvc_ss_streaming_comp), .bDescriptorType = USB_DT_SS_ENDPOINT_COMP,
    /* The bMaxBurst, bmAttributes and wBytesPerInterval values will be
     * initialized from module parameters.
     */
};

struct uvc_streaming_desc_comp
{
    struct usb_interface_descriptor  intf;
    struct usb_endpoint_descriptor   fs_endp;
    struct usb_endpoint_descriptor   hs_endp;
    struct usb_endpoint_descriptor   ss_endp;
    struct usb_ss_ep_comp_descriptor ss_endp_comp;
};

struct uvc_streaming_desc_comp uvc_ss_streaming_comp_descs[40] = {0};
struct uvc_streaming_desc_comp uvc_hs_streaming_comp_descs[40] = {0};
struct uvc_streaming_desc_comp uvc_fs_streaming_comp_descs[40] = {0};

/* alt: maxpkt, mult, burst, if burst = 0, mult must be 0*/
struct ss_comp_desc_config ss_comp_config[] = {
    {64, 1, 1},    {192, 1, 1},   {384, 1, 1},   {512, 1, 1},   {640, 1, 1},   {800, 1, 1},
    {944, 1, 1},   {1024, 1, 1},  {1024, 1, 3},  {1024, 3, 2},  {1024, 3, 3},  {1024, 3, 4},
    {1024, 3, 5},  {1024, 3, 6},  {1024, 3, 7},  {1024, 3, 9},  {1024, 3, 10}, {1024, 3, 11},
    {1024, 3, 12}, {1024, 3, 13}, {1024, 3, 14}, {1024, 3, 15},
};

struct hs_comp_desc_config hs_comp_config[] = {{64, 1},   {192, 1}, {384, 1}, {512, 1},  {640, 1}, {800, 1}, {944, 1},
                                               {1024, 1}, {640, 2}, {992, 2}, {1024, 2}, {896, 3}, {1024, 3}};

unsigned int fs_comp_config[] = {64, 192, 384, 512, 640, 800, 896, 992, 944, 1023};

#define MAX_STREAMING_DESC 100

static const struct usb_descriptor_header *uvc_fs_streaming[MAX_STREAMING_DESC] = {
    (struct usb_descriptor_header *)&uvc_streaming_intf_alt1,
    (struct usb_descriptor_header *)&uvc_fs_streaming_ep,
    NULL,
};

static const struct usb_descriptor_header *uvc_hs_streaming[MAX_STREAMING_DESC] = {
    (struct usb_descriptor_header *)&uvc_streaming_intf_alt1,
    (struct usb_descriptor_header *)&uvc_hs_streaming_ep,
    NULL,
};

static const struct usb_descriptor_header *uvc_ss_streaming[MAX_STREAMING_DESC] = {
    (struct usb_descriptor_header *)&uvc_streaming_intf_alt1,
    (struct usb_descriptor_header *)&uvc_ss_streaming_ep,
    (struct usb_descriptor_header *)&uvc_ss_streaming_comp,
    NULL,
};

/* --------------------------------------------------------------------------
 * Control requests
 */
bool uvc_function_req_match(struct usb_function *f, const struct usb_ctrlrequest *ctrl, bool config0)
{
    if (config0)
        return false;

    /* access condition(user define) */
    if ((ctrl->bRequestType & USB_RECIP_MASK) == USB_RECIP_DEVICE)
        return true;
    else
        return false;
}

static void uvc_function_ep0_complete(struct usb_ep *ep, struct usb_request *req)
{
    struct uvc_device *uvc = req->context;
    struct v4l2_event  v4l2_event;
    struct uvc_event * uvc_event = (void *)&v4l2_event.u.data;

#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
    if (uvc->event_setup_out)
    {
        uvc->event_setup_out = 0;

        memset(&v4l2_event, 0, sizeof(v4l2_event));
        v4l2_event.type        = UVC_EVENT_DATA;
        uvc_event->data.length = req->actual;
        memcpy(&uvc_event->data.data, req->buf, req->actual);
        v4l2_event_queue(&uvc->vdev, &v4l2_event);
    }
#else
    struct uvc_streaming *stream;

    if (uvc->event_setup_out)
    {
        uvc->event_setup_out = 0;

        memset(&v4l2_event, 0, sizeof(v4l2_event));
        v4l2_event.type        = UVC_EVENT_DATA;
        uvc_event->data.length = req->actual;
        memcpy(&uvc_event->data.data, req->buf, req->actual);
        list_for_each_entry(stream, &uvc->streams, list)
        {
            if (stream->event_setup_out)
            {
                stream->event_setup_out = 0;
                v4l2_event_queue(&stream->vdev, &v4l2_event);
            }
        }
    }
#endif
}

static int uvc_function_setup(struct usb_function *f, const struct usb_ctrlrequest *ctrl)
{
    struct uvc_device *uvc  = to_uvc(f);
    struct f_uvc_opts *opts = fi_to_f_uvc_opts(f->fi);
    struct v4l2_event  v4l2_event;
    struct uvc_event * uvc_event = (void *)&v4l2_event.u.data;
#ifdef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
    struct uvc_streaming *stream;
    int                   first_stream_intf = 0;
#endif

    uvc_trace(UVC_TRACE_CONTROL, "setup request %02x %02x value %04x index %04x %04x\n", ctrl->bRequestType,
              ctrl->bRequest, le16_to_cpu(ctrl->wValue), le16_to_cpu(ctrl->wIndex), le16_to_cpu(ctrl->wLength));

    if ((ctrl->bRequestType & USB_TYPE_MASK) != USB_TYPE_CLASS)
    {
        uvcg_info(f, "invalid request type\n");
        return -EINVAL;
    }

    /* Stall too big requests. */
    if (le16_to_cpu(ctrl->wLength) > UVC_MAX_REQUEST_SIZE)
        return -EINVAL;

    /* Tell the complete callback to generate an event for the next request
     * that will be enqueued by UVCIOC_SEND_RESPONSE.
     */
    uvc->event_setup_out = !(ctrl->bRequestType & USB_DIR_IN);
    uvc->event_length    = le16_to_cpu(ctrl->wLength);

    memset(&v4l2_event, 0, sizeof(v4l2_event));
    v4l2_event.type = UVC_EVENT_SETUP;
    memcpy(&uvc_event->req, ctrl, sizeof(uvc_event->req));
#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
    /* for bulk device, stream on/off all trigger by UVC_VS_COMMIT_CONTROL */
    if ((le16_to_cpu(ctrl->wValue) >> 8) == UVC_VS_COMMIT_CONTROL && ctrl->bRequest == UVC_SET_CUR
        && (le16_to_cpu(ctrl->wIndex) & 0xff) == uvc->streaming_intf && opts->bulk_streaming_ep)
    {
        uvcg_info(f, "reset UVC\n");
        if (uvc->state == UVC_STATE_STREAMING)
            uvcg_queue_cancel(&uvc->video.queue, 1);
        usb_ep_disable(uvc->video.ep);
        config_ep_by_speed(f->config->cdev->gadget, &(uvc->func), uvc->video.ep);
        usb_ep_enable(uvc->video.ep);
    }
    v4l2_event_queue(&uvc->vdev, &v4l2_event);
#else
    list_for_each_entry(stream, &uvc->streams, list)
    {
        if (!first_stream_intf)
        {
            first_stream_intf = stream->streaming_intf;
        }

        /* for bulk device, stream on/off all trigger by UVC_VS_COMMIT_CONTROL */
        if ((le16_to_cpu(ctrl->wValue) >> 8) == UVC_VS_COMMIT_CONTROL && ctrl->bRequest == UVC_SET_CUR
            && (le16_to_cpu(ctrl->wIndex) & 0xff) == stream->streaming_intf && opts->bulk_streaming_ep)
        {
            uvcg_info(f, "reset UVC\n");
            if (stream->state == UVC_STATE_STREAMING)
                uvcg_queue_cancel(&stream->video.queue, 1);
            usb_ep_disable(stream->video.ep);
            config_ep_by_speed(f->config->cdev->gadget, &(uvc->func), stream->video.ep);
            usb_ep_enable(stream->video.ep);
        }

        if (stream->streaming_intf == (le16_to_cpu(ctrl->wIndex) & 0xff))
        {
            stream->event_setup_out = uvc->event_setup_out;
            v4l2_event_queue(&stream->vdev, &v4l2_event);
        }
        else if (0 == (le16_to_cpu(ctrl->wIndex) & 0xff) && first_stream_intf == stream->streaming_intf)
        {
            /*only the first stream can get ep0 setup */
            stream->event_setup_out = uvc->event_setup_out;
            v4l2_event_queue(&stream->vdev, &v4l2_event);
        }
    }
#endif

    if (ctrl->bRequest == UVC_SET_CUR)
        return USB_GADGET_DELAYED_STATUS;

    return 0;
}

void uvc_function_setup_continue(struct uvc_device *uvc)
{
    struct usb_composite_dev *cdev = uvc->func.config->cdev;

    usb_composite_setup_continue(cdev);
}

static int uvc_function_get_alt(struct usb_function *f, unsigned interface)
{
    struct uvc_device *uvc = to_uvc(f);

#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
    uvcg_info(f, "%s(%u)\n", __func__, interface);

    if (interface == uvc->control_intf)
        return 0;
    else if (interface != uvc->streaming_intf)
        return -EINVAL;
    else
        return uvc->video.altsetting;
#else
    struct uvc_streaming *stream;

    uvcg_info(f, "%s(%u)\n", __func__, interface);

    if (interface == uvc->control_intf)
        return 0;
    list_for_each_entry(stream, &uvc->streams, list)
    {
        if (interface != stream->streaming_intf)
            continue;
        else
            return stream->video.altsetting;
    }
    return -EINVAL;
#endif
}

#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
static int uvc_function_set_alt(struct usb_function *f, unsigned interface, unsigned alt)
{
    struct uvc_device *       uvc  = to_uvc(f);
    struct usb_composite_dev *cdev = f->config->cdev;
    struct v4l2_event         v4l2_event;
    struct uvc_event *        uvc_event = (void *)&v4l2_event.u.data;
    int                       ret;
    struct f_uvc_opts *       opts = fi_to_f_uvc_opts(f->fi);
    uvcg_info(f, "%s(%u, %u)\n", __func__, interface, alt);

    if (interface == uvc->control_intf)
    {
        if (alt)
            return -EINVAL;

        uvcg_info(f, "reset UVC Control\n");

        if (interrupt_ep_enable)
        {
            usb_ep_disable(uvc->control_ep);

            if (!uvc->control_ep->desc)
                if (config_ep_by_speed(cdev->gadget, f, uvc->control_ep))
                    return -EINVAL;

            usb_ep_enable(uvc->control_ep);
        }

        if (uvc->state == UVC_STATE_DISCONNECTED)
        {
            memset(&v4l2_event, 0, sizeof(v4l2_event));
            v4l2_event.type  = UVC_EVENT_CONNECT;
            uvc_event->speed = cdev->gadget->speed;
            v4l2_event_queue(&uvc->vdev, &v4l2_event);

            uvc->state = UVC_STATE_CONNECTED;
        }

        return 0;
    }

    if (interface != uvc->streaming_intf)
        return -EINVAL;

    if (alt > ARRAY_SIZE(uvc_hs_streaming_comp_descs))
        return -EINVAL;

    uvc->video.altsetting = alt;

    if (opts->bulk_streaming_ep)
        return alt ? -EINVAL : 0;

    switch (alt)
    {
        case 0:
#if 0
		if (uvc->state != UVC_STATE_STREAMING)
			return 0;
#endif
            if (uvc->video.ep)
                usb_ep_disable(uvc->video.ep);

            memset(&v4l2_event, 0, sizeof(v4l2_event));
            v4l2_event.type = UVC_EVENT_STREAMOFF;
            v4l2_event_queue(&uvc->vdev, &v4l2_event);

            uvc->state = UVC_STATE_CONNECTED;
            return 0;

        case 1:
        default:
            if (uvc->state != UVC_STATE_CONNECTED)
                return 0;

            if (!uvc->video.ep)
                return -EINVAL;

            uvcg_info(f, "reset UVC\n");
            usb_ep_disable(uvc->video.ep);

            switch (f->config->cdev->gadget->speed)
            {
                case USB_SPEED_SUPER_PLUS:
                case USB_SPEED_SUPER:
                    memcpy(&uvc->video.ep_desc, &uvc_ss_streaming_comp_descs[alt - 1].ss_endp,
                           sizeof(uvc->video.ep_desc));
                    memcpy(&uvc->video.ep_comp_desc, &uvc_ss_streaming_comp_descs[alt - 1].ss_endp_comp,
                           sizeof(uvc->video.ep_comp_desc));
                    uvc->video.ep_desc.bInterval        = opts->streaming_interval;
                    uvc->video.ep_desc.bEndpointAddress = uvc->video.ep->address;
                    ret = config_ep_by_endp_desc(f->config->cdev->gadget, &uvc->video.ep_desc, &uvc->video.ep_comp_desc,
                                                 uvc->video.ep);
                    break;
                case USB_SPEED_HIGH:
                    memcpy(&uvc->video.ep_desc, &uvc_hs_streaming_comp_descs[alt - 1].hs_endp,
                           sizeof(uvc->video.ep_desc));
                    uvc->video.ep_desc.bInterval        = opts->streaming_interval;
                    uvc->video.ep_desc.bEndpointAddress = uvc->video.ep->address;
                    ret = config_ep_by_endp_desc(f->config->cdev->gadget, &uvc->video.ep_desc, NULL, uvc->video.ep);
                    break;
                default:
                    memcpy(&uvc->video.ep_desc, &uvc_fs_streaming_comp_descs[alt - 1].fs_endp,
                           sizeof(uvc->video.ep_desc));
                    uvc->video.ep_desc.bInterval        = opts->streaming_interval;
                    uvc->video.ep_desc.bEndpointAddress = uvc->video.ep->address;
                    ret = config_ep_by_endp_desc(f->config->cdev->gadget, &uvc->video.ep_desc, NULL, uvc->video.ep);
                    break;
            }
            if (ret)
                return ret;
            usb_ep_enable(uvc->video.ep);

            memset(&v4l2_event, 0, sizeof(v4l2_event));
            v4l2_event.type = UVC_EVENT_STREAMON;
            v4l2_event_queue(&uvc->vdev, &v4l2_event);
            return USB_GADGET_DELAYED_STATUS;
    }
}
#else
static int uvc_function_set_alt(struct usb_function *f, unsigned interface, unsigned alt)
{
    struct uvc_device *uvc = to_uvc(f);
    struct usb_composite_dev *cdev = f->config->cdev;
    struct v4l2_event v4l2_event;
    struct uvc_event *uvc_event = (void *)&v4l2_event.u.data;
    struct uvc_streaming *stream;
    int ret, index;
    struct f_uvc_opts *opts = fi_to_f_uvc_opts(f->fi);

    uvcg_info(f, "%s(%u, %u)\n", __func__, interface, alt);

    if (interface == uvc->control_intf)
    {
        if (alt)
            return -EINVAL;

        uvcg_info(f, "reset UVC Control\n");

        if (interrupt_ep_enable)
        {
            usb_ep_disable(uvc->control_ep);

            if (!uvc->control_ep->desc)
                if (config_ep_by_speed(cdev->gadget, f, uvc->control_ep))
                    return -EINVAL;

            usb_ep_enable(uvc->control_ep);
        }

        list_for_each_entry(stream, &uvc->streams, list)
        {
            if (stream->state == UVC_STATE_DISCONNECTED)
            {
                memset(&v4l2_event, 0, sizeof(v4l2_event));
                v4l2_event.type = UVC_EVENT_CONNECT;
                uvc_event->speed = cdev->gadget->speed;
                v4l2_event_queue(&stream->vdev, &v4l2_event);

                stream->state = UVC_STATE_CONNECTED;
            }
        }

        return 0;
    }

    index = 0;
    list_for_each_entry(stream, &uvc->streams, list)
    {
        index++;

        if (interface != stream->streaming_intf)
            continue;

        if (opts->bulk_streaming_ep)
        {
            return alt ? -EINVAL : 0;
        }
        else
        {
            stream->video.altsetting = alt;

            switch (alt)
            {
                case 0:
#if 0
				if (stream->state != UVC_STATE_STREAMING)
					return 0;
#endif
                    if (stream->video.ep)
                        usb_ep_disable(stream->video.ep);

                    memset(&v4l2_event, 0, sizeof(v4l2_event));
                    v4l2_event.type = UVC_EVENT_STREAMOFF;
                    v4l2_event_queue(&stream->vdev, &v4l2_event);

                    stream->state = UVC_STATE_CONNECTED;
                    return 0;

                case 1:
                default:
                    if (stream->state != UVC_STATE_CONNECTED)
                        return 0;

                    if (!stream->video.ep)
                        return -EINVAL;

                    uvcg_info(f, "reset UVC\n");
                    usb_ep_disable(stream->video.ep);

                    switch (f->config->cdev->gadget->speed)
                    {
                        case USB_SPEED_SUPER_PLUS:
                        case USB_SPEED_SUPER:
                            memcpy(&stream->video.ep_desc, &uvc_ss_streaming_comp_descs[alt - 1].ss_endp,
                                   sizeof(stream->video.ep_desc));
                            memcpy(&stream->video.ep_comp_desc, &uvc_ss_streaming_comp_descs[alt - 1].ss_endp_comp,
                                   sizeof(stream->video.ep_comp_desc));
                            stream->video.ep_desc.bInterval = opts->streaming_interval[index - 1];
                            stream->video.ep_desc.bEndpointAddress = stream->video.ep->address;
                            ret = config_ep_by_endp_desc(f->config->cdev->gadget, &stream->video.ep_desc,
                                                         &stream->video.ep_comp_desc, stream->video.ep);
                            break;
                        case USB_SPEED_HIGH:
                            memcpy(&stream->video.ep_desc, &uvc_hs_streaming_comp_descs[alt - 1].hs_endp,
                                   sizeof(stream->video.ep_desc));
                            stream->video.ep_desc.bInterval = opts->streaming_interval[index - 1];
                            stream->video.ep_desc.bEndpointAddress = stream->video.ep->address;
                            ret = config_ep_by_endp_desc(f->config->cdev->gadget, &stream->video.ep_desc, NULL,
                                                         stream->video.ep);
                            break;
                        default:
                            memcpy(&stream->video.ep_desc, &uvc_fs_streaming_comp_descs[alt - 1].fs_endp,
                                   sizeof(stream->video.ep_desc));
                            stream->video.ep_desc.bInterval = opts->streaming_interval[index - 1];
                            stream->video.ep_desc.bEndpointAddress = stream->video.ep->address;
                            ret = config_ep_by_endp_desc(f->config->cdev->gadget, &stream->video.ep_desc, NULL,
                                                         stream->video.ep);
                            break;
                    }
                    if (ret)
                        return ret;
                    usb_ep_enable(stream->video.ep);

                    memset(&v4l2_event, 0, sizeof(v4l2_event));
                    v4l2_event.type = UVC_EVENT_STREAMON;
                    v4l2_event_queue(&stream->vdev, &v4l2_event);
                    // uvcg_info(f, "%s %d(%u, %u)\n", __func__, __LINE__, interface, alt);
                    return USB_GADGET_DELAYED_STATUS;
            }
        }
    }
    return -EINVAL;
}
#endif
static void uvc_function_suspend(struct usb_function *f)
{
    struct uvc_device *uvc = to_uvc(f);
    uvc_function_set_alt(f, uvc->streaming_intf, 0);
}

static void uvc_function_disable(struct usb_function *f)
{
    struct uvc_device *uvc = to_uvc(f);
    struct v4l2_event  v4l2_event;

#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
    uvcg_info(f, "%s()\n", __func__);

    memset(&v4l2_event, 0, sizeof(v4l2_event));
    v4l2_event.type = UVC_EVENT_DISCONNECT;
    v4l2_event_queue(&uvc->vdev, &v4l2_event);

    uvc->state = UVC_STATE_DISCONNECTED;

    usb_ep_disable(uvc->video.ep);
#else
    struct uvc_streaming *stream;

    uvcg_info(f, "%s()\n", __func__);

    memset(&v4l2_event, 0, sizeof(v4l2_event));
    v4l2_event.type = UVC_EVENT_DISCONNECT;

    list_for_each_entry(stream, &uvc->streams, list)
    {
        v4l2_event_queue(&stream->vdev, &v4l2_event);

        stream->state = UVC_STATE_DISCONNECTED;
        if (stream->func_connected)
            stream->func_connected = 0;
        usb_ep_disable(stream->video.ep);
    }
#endif

    if (interrupt_ep_enable)
        usb_ep_disable(uvc->control_ep);
}

/* --------------------------------------------------------------------------
 * Connection / disconnection
 */

void uvc_function_connect(struct uvc_device *uvc)
{
    int ret;
#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
    ret = usb_function_activate(&uvc->func);
    if (ret < 0)
        uvcg_info(&uvc->func, "UVC connect failed with %d\n", ret);
#else
    struct uvc_streaming *stream;
    unsigned int n_active = 0;

    if (uvc->func.config->cdev->deactivations == 0)
    {
        uvcg_info(&uvc->func, "May be other stream has connected done\n");
        return;
    }

    if (uvc->nstreams)
    {
        list_for_each_entry(stream, &uvc->streams, list)
        {
            if (stream->func_connected)
                n_active++;
        }

        if (uvc->nstreams == n_active)
        {
            ret = usb_function_activate(&uvc->func);
            if (ret < 0)
                uvcg_info(&uvc->func, "UVC connect failed with %d\n", ret);
        }
    }
#endif
}

void uvc_function_disconnect(struct uvc_device *uvc)
{
    int ret;

#ifdef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
    if (uvc->func.config->cdev->deactivations)
    {
        uvcg_info(&uvc->func, "May be other stream has disconnected done\n");
        return;
    }
#endif

    ret = usb_function_deactivate(&uvc->func);
    if (ret < 0)
        uvcg_info(&uvc->func, "UVC disconnect failed with %d\n", ret);
}

/* --------------------------------------------------------------------------
 * USB probe and disconnect
 */

static ssize_t function_name_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    struct uvc_device *uvc = dev_get_drvdata(dev);

    return sprintf(buf, "%s\n", uvc->func.fi->group.cg_item.ci_name);
}

static DEVICE_ATTR_RO(function_name);

#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
static int uvc_register_video(struct uvc_device *uvc)
{
    struct usb_composite_dev *cdev = uvc->func.config->cdev;
    int                       ret;

    /* TODO reference counting. */
    memset(&uvc->vdev, 0, sizeof(uvc->vdev));
    uvc->vdev.v4l2_dev      = &uvc->v4l2_dev;
    uvc->vdev.v4l2_dev->dev = &cdev->gadget->dev;
    uvc->vdev.fops          = &uvc_v4l2_fops;
    uvc->vdev.ioctl_ops     = &uvc_v4l2_ioctl_ops;
    uvc->vdev.release       = video_device_release_empty;
    uvc->vdev.vfl_dir       = VFL_DIR_TX;
    uvc->vdev.lock          = &uvc->video.mutex;
    uvc->vdev.device_caps   = V4L2_CAP_VIDEO_OUTPUT | V4L2_CAP_STREAMING;
    strlcpy(uvc->vdev.name, cdev->gadget->name, sizeof(uvc->vdev.name));

    video_set_drvdata(&uvc->vdev, uvc);

    ret = video_register_device(&uvc->vdev, VFL_TYPE_GRABBER, -1);
    if (ret < 0)
        return ret;

    ret = device_create_file(&uvc->vdev.dev, &dev_attr_function_name);
    if (ret < 0)
    {
        video_unregister_device(&uvc->vdev);
        return ret;
    }

    return 0;
}
#else
static int uvc_register_video(struct uvc_device *uvc, struct uvc_streaming *stream)
{
    struct usb_composite_dev *cdev = uvc->func.config->cdev;
    int ret;

    /* TODO reference counting. */
    memset(&stream->vdev, 0, sizeof(stream->vdev));
    stream->vdev.v4l2_dev = &stream->v4l2_dev;
    stream->vdev.v4l2_dev->dev = &cdev->gadget->dev;
    stream->vdev.fops = &uvc_v4l2_fops;
    stream->vdev.ioctl_ops = &uvc_v4l2_ioctl_ops;
    stream->vdev.release = video_device_release_empty;
    stream->vdev.vfl_dir = VFL_DIR_TX;
    stream->vdev.lock = &stream->video.mutex;
    stream->vdev.device_caps = V4L2_CAP_VIDEO_OUTPUT | V4L2_CAP_STREAMING;
    strlcpy(stream->vdev.name, cdev->gadget->name, sizeof(stream->vdev.name));

    stream->dev = uvc;
    video_set_drvdata(&stream->vdev, stream);

    ret = video_register_device(&stream->vdev, VFL_TYPE_GRABBER, -1);
    if (ret < 0)
        return ret;

    ret = device_create_file(&stream->vdev.dev, &dev_attr_function_name);
    if (ret < 0)
    {
        video_unregister_device(&stream->vdev);
        return ret;
    }

    return 0;
}
#endif

#define UVC_COPY_DESCRIPTOR(mem, dst, desc) \
    do                                      \
    {                                       \
        memcpy(mem, desc, (desc)->bLength); \
        *(dst)++ = mem;                     \
        mem += (desc)->bLength;             \
    } while (0);

#define UVC_COPY_DESCRIPTORS(mem, dst, src)               \
    do                                                    \
    {                                                     \
        const struct usb_descriptor_header *const *__src; \
        for (__src = src; *__src; ++__src)                \
        {                                                 \
            memcpy(mem, *__src, (*__src)->bLength);       \
            *dst++ = mem;                                 \
            mem += (*__src)->bLength;                     \
        }                                                 \
    } while (0)

#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
static struct usb_descriptor_header **uvc_copy_descriptors(struct uvc_device *uvc, enum usb_device_speed speed)
{
    struct uvc_input_header_descriptor *       uvc_streaming_header;
    struct uvc_header_descriptor *             uvc_control_header;
    const struct uvc_descriptor_header *const *uvc_control_desc;
    const struct uvc_descriptor_header *const *uvc_streaming_cls;
    const struct usb_descriptor_header *const *uvc_streaming_std;
    const struct usb_descriptor_header *const *src;
    struct usb_descriptor_header **            dst;
    struct usb_descriptor_header **            hdr;
    unsigned int                               control_size;
    unsigned int                               streaming_size;
    unsigned int                               n_desc;
    unsigned int                               bytes;
    void *                                     mem;

    struct usb_interface_descriptor *streaming_intf_alt0;
    struct f_uvc_opts *              opts = fi_to_f_uvc_opts(uvc->func.fi);

    switch (speed)
    {
        case USB_SPEED_SUPER:
            uvc_control_desc  = uvc->desc.ss_control;
            uvc_streaming_cls = uvc->desc.ss_streaming;
            uvc_streaming_std = (opts->bulk_streaming_ep) ? uvc_ss_bulk_streaming : uvc_ss_streaming;
            break;

        case USB_SPEED_HIGH:
            uvc_control_desc  = uvc->desc.fs_control;
            uvc_streaming_cls = uvc->desc.hs_streaming;
            uvc_streaming_std = (opts->bulk_streaming_ep) ? uvc_hs_bulk_streaming : uvc_hs_streaming;
            break;

        case USB_SPEED_FULL:
        default:
            uvc_control_desc  = uvc->desc.fs_control;
            uvc_streaming_cls = uvc->desc.fs_streaming;
            uvc_streaming_std = (opts->bulk_streaming_ep) ? uvc_fs_bulk_streaming : uvc_fs_streaming;
            break;
    }

    if (!uvc_control_desc || !uvc_streaming_cls)
        return ERR_PTR(-ENODEV);

    /* Descriptors layout
     *
     * uvc_iad
     * uvc_control_intf
     * Class-specific UVC control descriptors
     * uvc_control_ep
     * uvc_control_cs_ep
     * uvc_ss_control_comp (for SS only)
     * uvc_streaming_intf_alt0
     * Class-specific UVC streaming descriptors
     * uvc_{fs|hs}_streaming
     */

    if (opts->bulk_streaming_ep)
        streaming_intf_alt0 = &uvc_bulk_streaming_intf_alt0;
    else
        streaming_intf_alt0 = &uvc_streaming_intf_alt0;

    /* Count descriptors and compute their size. */
    control_size   = 0;
    streaming_size = 0;

    if (interrupt_ep_enable)
    {
        bytes = uvc_iad.bLength + uvc_control_intf.bLength + uvc_control_ep.bLength + uvc_control_cs_ep.bLength
                + streaming_intf_alt0->bLength;

        if (speed == USB_SPEED_SUPER)
        {
            bytes += uvc_ss_control_comp.bLength;
            n_desc = 6;
        }
        else
        {
            n_desc = 5;
        }
    }
    else
    {
        bytes  = uvc_iad.bLength + uvc_control_intf.bLength + streaming_intf_alt0->bLength;
        n_desc = 3;
    }

    for (src = (const struct usb_descriptor_header **)uvc_control_desc; *src; ++src)
    {
        control_size += (*src)->bLength;
        bytes += (*src)->bLength;
        n_desc++;
    }
    for (src = (const struct usb_descriptor_header **)uvc_streaming_cls; *src; ++src)
    {
        streaming_size += (*src)->bLength;
        bytes += (*src)->bLength;
        n_desc++;
    }
    for (src = uvc_streaming_std; *src; ++src)
    {
        bytes += (*src)->bLength;
        n_desc++;
    }

    mem = kmalloc((n_desc + 1) * sizeof(*src) + bytes, GFP_KERNEL);
    if (mem == NULL)
        return NULL;

    hdr = mem;
    dst = mem;
    mem += (n_desc + 1) * sizeof(*src);

    /* Copy the descriptors. */
    UVC_COPY_DESCRIPTOR(mem, dst, &uvc_iad);
    UVC_COPY_DESCRIPTOR(mem, dst, &uvc_control_intf);

    uvc_control_header = mem;
    UVC_COPY_DESCRIPTORS(mem, dst, (const struct usb_descriptor_header **)uvc_control_desc);
    uvc_control_header->wTotalLength     = cpu_to_le16(control_size);
    uvc_control_header->bInCollection    = 1;
    uvc_control_header->baInterfaceNr[0] = uvc->streaming_intf;

    if (interrupt_ep_enable)
    {
        UVC_COPY_DESCRIPTOR(mem, dst, &uvc_control_ep);
        if (speed == USB_SPEED_SUPER)
            UVC_COPY_DESCRIPTOR(mem, dst, &uvc_ss_control_comp);
        UVC_COPY_DESCRIPTOR(mem, dst, &uvc_control_cs_ep);
    }

    UVC_COPY_DESCRIPTOR(mem, dst, streaming_intf_alt0);

    uvc_streaming_header = mem;
    UVC_COPY_DESCRIPTORS(mem, dst, (const struct usb_descriptor_header **)uvc_streaming_cls);
    uvc_streaming_header->wTotalLength     = cpu_to_le16(streaming_size);
    uvc_streaming_header->bEndpointAddress = uvc->video.ep->address;

    UVC_COPY_DESCRIPTORS(mem, dst, uvc_streaming_std);

    *dst = NULL;
    return hdr;
}
#else
static struct usb_descriptor_header **uvc_copy_descriptors(struct uvc_device *uvc, enum usb_device_speed speed)
{
    struct uvc_input_header_descriptor *uvc_streaming_header;
    struct uvc_header_descriptor *uvc_control_header;
    const struct uvc_descriptor_header *const *uvc_control_desc;
    const struct uvc_descriptor_header *const *uvc_streaming_cls;
    const struct usb_descriptor_header *const *uvc_streaming_std;
    const struct usb_descriptor_header *const *src;
    struct usb_descriptor_header **dst;
    struct usb_descriptor_header **hdr;
    unsigned int control_size;
    unsigned int n_desc = 0;
    unsigned int bytes = 0;
    unsigned int index;
    struct uvc_streaming *stream;
    void *mem;

    struct usb_interface_descriptor *streaming_intf_alt0;
    struct f_uvc_opts *opts = fi_to_f_uvc_opts(uvc->func.fi);

    switch (speed)
    {
        case USB_SPEED_SUPER:
            uvc_control_desc = uvc->desc.ss_control;
            uvc_streaming_cls = uvc->desc.ss_streaming;
            break;

        case USB_SPEED_HIGH:
            uvc_control_desc = uvc->desc.fs_control;
            uvc_streaming_cls = uvc->desc.hs_streaming;
            break;

        case USB_SPEED_FULL:
        default:
            uvc_control_desc = uvc->desc.fs_control;
            uvc_streaming_cls = uvc->desc.fs_streaming;
            break;
    }

    if (!uvc_control_desc || !uvc_streaming_cls)
        return ERR_PTR(-ENODEV);

    /* Descriptors layout
     *
     * uvc_iad
     * uvc_control_intf
     * Class-specific UVC control descriptors
     * uvc_control_ep
     * uvc_control_cs_ep
     * uvc_ss_control_comp (for SS only)
     * uvc_streaming_intf_alt0
     * Class-specific UVC streaming descriptors
     * uvc_{fs|hs}_streaming
     */

    if (opts->bulk_streaming_ep)
        streaming_intf_alt0 = &uvc_bulk_streaming_intf_alt0;
    else
        streaming_intf_alt0 = &uvc_streaming_intf_alt0;

    /* Count descriptors and compute their size. */
    control_size = 0;
    // streaming_size = 0;

    if (interrupt_ep_enable)
    {
        bytes = uvc_iad.bLength + uvc_control_intf.bLength + uvc_control_ep.bLength + uvc_control_cs_ep.bLength
                + streaming_intf_alt0->bLength * uvc->nstreams;

        if (speed == USB_SPEED_SUPER)
        {
            bytes += uvc_ss_control_comp.bLength;
            n_desc = 5 + uvc->nstreams;
        }
        else
        {
            n_desc = 4 + uvc->nstreams;
        }
    }
    else
    {
        bytes = uvc_iad.bLength + uvc_control_intf.bLength + streaming_intf_alt0->bLength * uvc->nstreams;
        n_desc = 2 + uvc->nstreams;
    }
    uvcg_info(&uvc->func, "(%d)n_desc:%d bytes:%d\n", __LINE__, n_desc, bytes);

    for (src = (const struct usb_descriptor_header **)uvc_control_desc; *src; ++src)
    {
        control_size += (*src)->bLength;
        bytes += (*src)->bLength;
        n_desc++;
    }

    index = 0;
    list_for_each_entry(stream, &uvc->streams, list)
    {
        int i = index;
        const struct uvc_descriptor_header *const *offset = uvc_streaming_cls;
        while (i-- > 0)
        {
            /* skip current stream's input header and find next */
            offset++;
            while (*offset == NULL || (*offset)->bDescriptorSubType != UVC_VS_INPUT_HEADER)
            {
                offset++;
            }
        }

        for (src = (const struct usb_descriptor_header **)offset; *src; ++src)
        {
            //*streaming_size += (*src)->bLength;
            switch (speed)
            {
                case USB_SPEED_SUPER:
                    stream->ss_streaming_size += (*src)->bLength;
                    break;
                case USB_SPEED_HIGH:
                    stream->hs_streaming_size += (*src)->bLength;
                    break;
                case USB_SPEED_FULL:
                default:
                    stream->fs_streaming_size += (*src)->bLength;
                    break;
            }
            bytes += (*src)->bLength;
            n_desc++;
        }

        switch (speed)
        {
            case USB_SPEED_SUPER:
                uvc_streaming_std = (const struct usb_descriptor_header *const *)stream->ss_streaming_buf;
                break;
            case USB_SPEED_HIGH:
                uvc_streaming_std = (const struct usb_descriptor_header *const *)stream->hs_streaming_buf;
                break;
            case USB_SPEED_FULL:
            default:
                uvc_streaming_std = (const struct usb_descriptor_header *const *)stream->fs_streaming_buf;
                break;
        }

        for (src = uvc_streaming_std; *src; ++src)
        {
            bytes += (*src)->bLength;
            n_desc++;
        }

        index++;
    }

    mem = kmalloc((n_desc + 1) * sizeof(*src) + bytes, GFP_KERNEL);
    if (mem == NULL)
        return NULL;

    hdr = mem;
    dst = mem;
    mem += (n_desc + 1) * sizeof(*src);

    /* Copy the descriptors. */
    UVC_COPY_DESCRIPTOR(mem, dst, &uvc_iad);
    UVC_COPY_DESCRIPTOR(mem, dst, &uvc_control_intf);

    uvc_control_header = mem;
    UVC_COPY_DESCRIPTORS(mem, dst, (const struct usb_descriptor_header **)uvc_control_desc);
    uvc_control_header->wTotalLength = cpu_to_le16(control_size);
    uvc_control_header->bInCollection = uvc->nstreams;
    index = 0;
    list_for_each_entry(stream, &uvc->streams, list)
    {
        uvc_control_header->baInterfaceNr[index++] = stream->streaming_intf;
    }

    if (interrupt_ep_enable)
    {
        UVC_COPY_DESCRIPTOR(mem, dst, &uvc_control_ep);
        if (speed == USB_SPEED_SUPER)
            UVC_COPY_DESCRIPTOR(mem, dst, &uvc_ss_control_comp);
        UVC_COPY_DESCRIPTOR(mem, dst, &uvc_control_cs_ep);
    }

    index = 0;
    list_for_each_entry(stream, &uvc->streams, list)
    {
        int i = index;
        const struct uvc_descriptor_header *const *offset = uvc_streaming_cls;
        while (i-- > 0)
        {
            /* skip current stream's input header and find next */
            offset++;
            while (*offset == NULL || (*offset)->bDescriptorSubType != UVC_VS_INPUT_HEADER)
            {
                offset++;
            }
        }

        if (opts->bulk_streaming_ep)
        {
            uvc_bulk_streaming_intf_alt0.iInterface = stream->iInterface;
            uvc_bulk_streaming_intf_alt0.bInterfaceNumber = stream->streaming_intf;
        }
        else
        {
            uvc_streaming_intf_alt0.iInterface = stream->iInterface;
            uvc_streaming_intf_alt0.bInterfaceNumber = stream->streaming_intf;
        }
        UVC_COPY_DESCRIPTOR(mem, dst, streaming_intf_alt0);

        uvc_streaming_header = mem;

        UVC_COPY_DESCRIPTORS(mem, dst, (const struct usb_descriptor_header **)offset);

        switch (speed)
        {
            case USB_SPEED_SUPER:
                uvc_streaming_header->wTotalLength = cpu_to_le16(stream->ss_streaming_size);
                break;
            case USB_SPEED_HIGH:
                uvc_streaming_header->wTotalLength = cpu_to_le16(stream->hs_streaming_size);
                break;
            case USB_SPEED_FULL:
            default:
                uvc_streaming_header->wTotalLength = cpu_to_le16(stream->fs_streaming_size);
                break;
        }
        uvc_streaming_header->bEndpointAddress = stream->video.ep->address;

        switch (speed)
        {
            case USB_SPEED_SUPER:
                uvc_streaming_std = (const struct usb_descriptor_header *const *)stream->ss_streaming_buf;
                break;
            case USB_SPEED_HIGH:
                uvc_streaming_std = (const struct usb_descriptor_header *const *)stream->hs_streaming_buf;
                break;
            case USB_SPEED_FULL:
            default:
                uvc_streaming_std = (const struct usb_descriptor_header *const *)stream->fs_streaming_buf;
                break;
        }
        UVC_COPY_DESCRIPTORS(mem, dst, uvc_streaming_std);

        index++;
    }
    *dst = NULL;
    return hdr;
}
#endif

static inline int config_streaming_desc(struct usb_interface_descriptor *intf, struct usb_endpoint_descriptor *fs_desc,
                                        struct usb_endpoint_descriptor *  hs_desc,
                                        struct usb_endpoint_descriptor *  ss_desc,
                                        struct usb_ss_ep_comp_descriptor *ss_comp_desc)
{
    int                            i;
    int                            alt;
    unsigned int                   comp_config_size;
    struct usb_descriptor_header **fs;
    struct usb_descriptor_header **hs;
    struct usb_descriptor_header **ss;

    fs = (struct usb_descriptor_header **)uvc_fs_streaming;
    hs = (struct usb_descriptor_header **)uvc_hs_streaming;
    ss = (struct usb_descriptor_header **)uvc_ss_streaming;

    if (fs_desc)
    {
        alt              = 1;
        comp_config_size = sizeof(fs_comp_config) / sizeof(unsigned int);
        for (i = 0; i < comp_config_size; i++)
        {
            if (fs_comp_config[i] > (usb_endpoint_maxp(fs_desc) & 0x3ff))
                continue;
            /* alt inclue intf, ep */
            uvc_fs_streaming_comp_descs[alt - 1].intf.bLength            = USB_DT_INTERFACE_SIZE;
            uvc_fs_streaming_comp_descs[alt - 1].intf.bDescriptorType    = USB_DT_INTERFACE;
            uvc_fs_streaming_comp_descs[alt - 1].intf.bInterfaceNumber   = intf->bInterfaceNumber;
            uvc_fs_streaming_comp_descs[alt - 1].intf.bAlternateSetting  = alt;
            uvc_fs_streaming_comp_descs[alt - 1].intf.bNumEndpoints      = 1;
            uvc_fs_streaming_comp_descs[alt - 1].intf.bInterfaceClass    = USB_CLASS_VIDEO;
            uvc_fs_streaming_comp_descs[alt - 1].intf.bInterfaceSubClass = UVC_SC_VIDEOSTREAMING;
            uvc_fs_streaming_comp_descs[alt - 1].intf.bInterfaceProtocol = 0x0;
            uvc_fs_streaming_comp_descs[alt - 1].intf.iInterface         = intf->iInterface;

            uvc_fs_streaming_comp_descs[alt - 1].fs_endp.bLength          = USB_DT_ENDPOINT_SIZE;
            uvc_fs_streaming_comp_descs[alt - 1].fs_endp.bDescriptorType  = USB_DT_ENDPOINT;
            uvc_fs_streaming_comp_descs[alt - 1].fs_endp.bEndpointAddress = fs_desc->bEndpointAddress;
            uvc_fs_streaming_comp_descs[alt - 1].fs_endp.bmAttributes =
                USB_ENDPOINT_SYNC_ASYNC | USB_ENDPOINT_XFER_ISOC;
            uvc_fs_streaming_comp_descs[alt - 1].fs_endp.wMaxPacketSize = fs_comp_config[i];
            uvc_fs_streaming_comp_descs[alt - 1].fs_endp.bInterval      = fs_desc->bInterval;
            *fs++ = (struct usb_descriptor_header *)&uvc_fs_streaming_comp_descs[alt - 1].intf;
            *fs++ = (struct usb_descriptor_header *)&uvc_fs_streaming_comp_descs[alt - 1].fs_endp;
            alt++;
        }
        *fs++ = NULL;
    }

    if (hs_desc)
    {
        alt              = 1;
        comp_config_size = sizeof(hs_comp_config) / sizeof(struct hs_comp_desc_config);
        for (i = 0; i < comp_config_size; i++)
        {
            if (hs_comp_config[i].maxpkt > usb_endpoint_maxp(hs_desc)
                || hs_comp_config[i].mult > usb_endpoint_maxp_mult(hs_desc))
                continue;

            uvc_hs_streaming_comp_descs[alt - 1].intf.bLength            = USB_DT_INTERFACE_SIZE;
            uvc_hs_streaming_comp_descs[alt - 1].intf.bDescriptorType    = USB_DT_INTERFACE;
            uvc_hs_streaming_comp_descs[alt - 1].intf.bInterfaceNumber   = intf->bInterfaceNumber;
            uvc_hs_streaming_comp_descs[alt - 1].intf.bAlternateSetting  = alt;
            uvc_hs_streaming_comp_descs[alt - 1].intf.bNumEndpoints      = 1;
            uvc_hs_streaming_comp_descs[alt - 1].intf.bInterfaceClass    = USB_CLASS_VIDEO;
            uvc_hs_streaming_comp_descs[alt - 1].intf.bInterfaceSubClass = UVC_SC_VIDEOSTREAMING;
            uvc_hs_streaming_comp_descs[alt - 1].intf.bInterfaceProtocol = 0x0;
            uvc_hs_streaming_comp_descs[alt - 1].intf.iInterface         = intf->iInterface;

            uvc_hs_streaming_comp_descs[alt - 1].hs_endp.bLength          = USB_DT_ENDPOINT_SIZE;
            uvc_hs_streaming_comp_descs[alt - 1].hs_endp.bDescriptorType  = USB_DT_ENDPOINT;
            uvc_hs_streaming_comp_descs[alt - 1].hs_endp.bEndpointAddress = hs_desc->bEndpointAddress;
            uvc_hs_streaming_comp_descs[alt - 1].hs_endp.bmAttributes =
                USB_ENDPOINT_SYNC_ASYNC | USB_ENDPOINT_XFER_ISOC;
            uvc_hs_streaming_comp_descs[alt - 1].hs_endp.wMaxPacketSize =
                hs_comp_config[i].maxpkt | ((hs_comp_config[i].mult - 1) << 11);
            uvc_hs_streaming_comp_descs[alt - 1].hs_endp.bInterval = hs_desc->bInterval;

            *hs++ = (struct usb_descriptor_header *)&uvc_hs_streaming_comp_descs[alt - 1].intf;
            *hs++ = (struct usb_descriptor_header *)&uvc_hs_streaming_comp_descs[alt - 1].hs_endp;
            alt++;
        }
        *hs++ = NULL;
    }

    if (ss_desc && ss_comp_desc)
    {
        alt              = 1;
        comp_config_size = sizeof(ss_comp_config) / sizeof(struct ss_comp_desc_config);
        for (i = 0; i < comp_config_size; i++)
        {
            if (ss_comp_config[i].maxpkt > usb_endpoint_maxp(ss_desc)
                || ss_comp_config[i].mult > (ss_comp_desc->bmAttributes & 0x03) + 1
                || ss_comp_config[i].burst > ss_comp_desc->bMaxBurst + 1)
                continue;

            uvc_ss_streaming_comp_descs[alt - 1].intf.bLength            = USB_DT_INTERFACE_SIZE;
            uvc_ss_streaming_comp_descs[alt - 1].intf.bDescriptorType    = USB_DT_INTERFACE;
            uvc_ss_streaming_comp_descs[alt - 1].intf.bInterfaceNumber   = intf->bInterfaceNumber;
            uvc_ss_streaming_comp_descs[alt - 1].intf.bAlternateSetting  = alt;
            uvc_ss_streaming_comp_descs[alt - 1].intf.bNumEndpoints      = 1;
            uvc_ss_streaming_comp_descs[alt - 1].intf.bInterfaceClass    = USB_CLASS_VIDEO;
            uvc_ss_streaming_comp_descs[alt - 1].intf.bInterfaceSubClass = UVC_SC_VIDEOSTREAMING;
            uvc_ss_streaming_comp_descs[alt - 1].intf.bInterfaceProtocol = 0x0;
            uvc_ss_streaming_comp_descs[alt - 1].intf.iInterface         = intf->iInterface;

            uvc_ss_streaming_comp_descs[alt - 1].ss_endp.bLength          = USB_DT_ENDPOINT_SIZE;
            uvc_ss_streaming_comp_descs[alt - 1].ss_endp.bDescriptorType  = USB_DT_ENDPOINT;
            uvc_ss_streaming_comp_descs[alt - 1].ss_endp.bEndpointAddress = ss_desc->bEndpointAddress;
            uvc_ss_streaming_comp_descs[alt - 1].ss_endp.bmAttributes =
                USB_ENDPOINT_SYNC_ASYNC | USB_ENDPOINT_XFER_ISOC;
            uvc_ss_streaming_comp_descs[alt - 1].ss_endp.wMaxPacketSize = ss_comp_config[i].maxpkt;
            uvc_ss_streaming_comp_descs[alt - 1].ss_endp.bInterval      = ss_desc->bInterval;

            uvc_ss_streaming_comp_descs[alt - 1].ss_endp_comp.bLength = sizeof(struct usb_ss_ep_comp_descriptor);
            uvc_ss_streaming_comp_descs[alt - 1].ss_endp_comp.bDescriptorType = USB_DT_SS_ENDPOINT_COMP;
            uvc_ss_streaming_comp_descs[alt - 1].ss_endp_comp.bMaxBurst       = ss_comp_config[i].burst - 1;
            uvc_ss_streaming_comp_descs[alt - 1].ss_endp_comp.bmAttributes    = ss_comp_config[i].mult - 1;
            uvc_ss_streaming_comp_descs[alt - 1].ss_endp_comp.wBytesPerInterval =
                ss_comp_config[i].burst * ss_comp_config[i].mult * ss_comp_config[i].maxpkt;

            *ss++ = (struct usb_descriptor_header *)&uvc_ss_streaming_comp_descs[alt - 1].intf;
            *ss++ = (struct usb_descriptor_header *)&uvc_ss_streaming_comp_descs[alt - 1].ss_endp;
            *ss++ = (struct usb_descriptor_header *)&uvc_ss_streaming_comp_descs[alt - 1].ss_endp_comp;
            alt++;
        }
        *ss++ = NULL;
    }

    return 0;
}

#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
static int uvc_function_bind(struct usb_configuration *c, struct usb_function *f)
{
    struct usb_composite_dev *cdev = c->cdev;
    struct uvc_device *       uvc  = to_uvc(f);
    struct usb_string *       us;
    unsigned int              max_packet_mult;
    unsigned int              max_packet_size;
    struct usb_ep *           ep;
    struct f_uvc_opts *       opts;
    int                       ret = -EINVAL;

    uvcg_info(f, "%s()\n", __func__);

    opts = fi_to_f_uvc_opts(f->fi);
    /* Sanity check the streaming endpoint module parameters.
     */
    if (opts->bulk_streaming_ep)
    {
        opts->streaming_maxpacket = clamp(opts->streaming_maxpacket, 1U, 1024U);
        opts->streaming_maxburst  = min(opts->streaming_maxburst, 15U);
    }
    else
    {
        opts->streaming_interval = clamp(opts->streaming_interval, 1U, 16U);
        if (!(opts->streaming_maxpacket / EXT_MULT_MASK))
            opts->streaming_maxpacket = clamp(opts->streaming_maxpacket, 1U, 3072U);
        opts->streaming_maxburst = min(opts->streaming_maxburst, 15U);
    }

    /* For SS, wMaxPacketSize has to be 1024 if bMaxBurst is not 0 */
    if (opts->streaming_maxburst && (opts->streaming_maxpacket % 1024) != 0)
    {
        opts->streaming_maxpacket = roundup(opts->streaming_maxpacket, 1024);
        uvcg_info(f, "overriding streaming_maxpacket to %d\n", opts->streaming_maxpacket);
    }

    /* Fill in the FS/HS/SS Video Streaming specific descriptors from the
     * module parameters.
     *
     * NOTE: We assume that the user knows what they are doing and won't
     * give parameters that their UDC doesn't support.
     */
    if (opts->streaming_maxpacket <= 1024)
    {
        max_packet_mult = 1;
        max_packet_size = opts->streaming_maxpacket;
    }
    else if (opts->streaming_maxpacket <= 2048)
    {
        max_packet_mult = 2;
        max_packet_size = opts->streaming_maxpacket / 2;
    }
    else if (opts->streaming_maxpacket <= 3072)
    {
        max_packet_mult = 3;
        max_packet_size = opts->streaming_maxpacket / 3;
    }
    else
    {
        /* streaming_maxpacket = mult * EXT_MULT_MASK + maxpacket */
        max_packet_mult = opts->streaming_maxpacket / EXT_MULT_MASK;
        max_packet_size = opts->streaming_maxpacket % EXT_MULT_MASK % 1024;
    }

    if (opts->bulk_streaming_ep)
    {
        uvc_fs_bulk_streaming_ep.wMaxPacketSize = min(opts->streaming_maxpacket, 64U);

        uvc_hs_bulk_streaming_ep.wMaxPacketSize = min(opts->streaming_maxpacket, 512U);

        uvc_ss_bulk_streaming_ep.wMaxPacketSize      = cpu_to_le16(max_packet_size);
        uvc_ss_bulk_streaming_comp.bMaxBurst         = opts->streaming_maxburst;
        uvc_ss_bulk_streaming_comp.wBytesPerInterval = 0;
    }
    else
    {
        uvc_fs_streaming_ep.wMaxPacketSize = cpu_to_le16(min(max_packet_size, 1023U));
        uvc_fs_streaming_ep.bInterval      = opts->streaming_interval;

        uvc_hs_streaming_ep.wMaxPacketSize = cpu_to_le16(max_packet_size | ((max_packet_mult - 1) << 11));

        /* A high-bandwidth endpoint must specify a bInterval value of 1 */
        if (max_packet_mult > 1)
            uvc_hs_streaming_ep.bInterval = 1;
        else
            uvc_hs_streaming_ep.bInterval = opts->streaming_interval;

        uvc_ss_streaming_ep.wMaxPacketSize = cpu_to_le16(max_packet_size);
        uvc_ss_streaming_ep.bInterval      = opts->streaming_interval;
        uvc_ss_streaming_comp.bmAttributes = max_packet_mult - 1;
        uvc_ss_streaming_comp.bMaxBurst    = opts->streaming_maxburst;
        uvc_ss_streaming_comp.wBytesPerInterval =
            cpu_to_le16(max_packet_size * max_packet_mult * (opts->streaming_maxburst + 1));
    }

    if (interrupt_ep_enable)
    {
        /* Allocate endpoints. */
        ep = usb_ep_autoconfig(cdev->gadget, &uvc_control_ep);
        if (!ep)
        {
            uvcg_info(f, "Unable to allocate control EP\n");
            goto error;
        }

        uvc->control_ep                = ep;
        uvc_control_intf.bNumEndpoints = 1;
    }
    else
    {
        uvc->control_ep                = NULL;
        uvc_control_intf.bNumEndpoints = 0;
    }

    if (opts->bulk_streaming_ep)
    {
        if (gadget_is_superspeed(c->cdev->gadget))
        {
            ep = usb_ep_autoconfig_ss(cdev->gadget, &uvc_ss_bulk_streaming_ep, &uvc_ss_bulk_streaming_comp);
        }
        else
        {
            ep = usb_ep_autoconfig(cdev->gadget, &uvc_fs_bulk_streaming_ep);
        }
    }
    else
    {
        if (gadget_is_superspeed(c->cdev->gadget))
            ep = usb_ep_autoconfig_ss(cdev->gadget, &uvc_ss_streaming_ep, &uvc_ss_streaming_comp);
        else if (gadget_is_dualspeed(cdev->gadget))
            ep = usb_ep_autoconfig(cdev->gadget, &uvc_hs_streaming_ep);
        else
            ep = usb_ep_autoconfig(cdev->gadget, &uvc_fs_streaming_ep);
    }

    if (!ep)
    {
        uvcg_info(f, "Unable to allocate streaming EP\n");
        goto error;
    }
    uvc->video.ep = ep;

    if (opts->bulk_streaming_ep)
    {
        uvc_fs_bulk_streaming_ep.bEndpointAddress = uvc->video.ep->address;
        uvc_hs_bulk_streaming_ep.bEndpointAddress = uvc->video.ep->address;
        uvc_ss_bulk_streaming_ep.bEndpointAddress = uvc->video.ep->address;
    }
    else
    {
        uvc_fs_streaming_ep.bEndpointAddress = uvc->video.ep->address;
        uvc_hs_streaming_ep.bEndpointAddress = uvc->video.ep->address;
        uvc_ss_streaming_ep.bEndpointAddress = uvc->video.ep->address;
    }

    uvc_en_us_strings[UVC_STRING_CONTROL_IDX].s = opts->streaming_name;

    us = usb_gstrings_attach(cdev, uvc_function_strings, ARRAY_SIZE(uvc_en_us_strings));
    if (IS_ERR(us))
    {
        ret = PTR_ERR(us);
        goto error;
    }
    uvc_iad.iFunction           = us[UVC_STRING_CONTROL_IDX].id;
    uvc_control_intf.iInterface = us[UVC_STRING_CONTROL_IDX].id;
    ret                         = us[UVC_STRING_STREAMING_IDX].id;
    if (opts->bulk_streaming_ep)
        uvc_bulk_streaming_intf_alt0.iInterface = ret;
    else
    {
        uvc_streaming_intf_alt0.iInterface = ret;
        uvc_streaming_intf_alt1.iInterface = ret;
    }

    /* Allocate interface IDs. */
    ret = usb_interface_id(c, f);
    if (ret < 0)
        goto error;
    uvc_iad.bFirstInterface           = ret;
    uvc_control_intf.bInterfaceNumber = ret;
    uvc->control_intf                 = ret;
    opts->control_interface           = ret;

    ret = usb_interface_id(c, f);
    if (ret < 0)
        goto error;

    if (opts->bulk_streaming_ep)
        uvc_bulk_streaming_intf_alt0.bInterfaceNumber = ret;
    else
    {
        uvc_streaming_intf_alt0.bInterfaceNumber = ret;
        uvc_streaming_intf_alt1.bInterfaceNumber = ret;
    }
    uvc->streaming_intf       = ret;
    opts->streaming_interface = ret;

    /* dynamic setting of uvc_fs/hs/ss_streaming */
    if (!opts->bulk_streaming_ep)
        config_streaming_desc(&uvc_streaming_intf_alt1, &uvc_fs_streaming_ep, &uvc_hs_streaming_ep,
                              &uvc_ss_streaming_ep, &uvc_ss_streaming_comp);

    /* Copy descriptors */
    f->fs_descriptors = uvc_copy_descriptors(uvc, USB_SPEED_FULL);
    if (IS_ERR(f->fs_descriptors))
    {
        ret               = PTR_ERR(f->fs_descriptors);
        f->fs_descriptors = NULL;
        goto error;
    }
    if (gadget_is_dualspeed(cdev->gadget))
    {
        f->hs_descriptors = uvc_copy_descriptors(uvc, USB_SPEED_HIGH);
        if (IS_ERR(f->hs_descriptors))
        {
            ret               = PTR_ERR(f->hs_descriptors);
            f->hs_descriptors = NULL;
            goto error;
        }
    }
    if (gadget_is_superspeed(c->cdev->gadget))
    {
        f->ss_descriptors = uvc_copy_descriptors(uvc, USB_SPEED_SUPER);
        if (IS_ERR(f->ss_descriptors))
        {
            ret               = PTR_ERR(f->ss_descriptors);
            f->ss_descriptors = NULL;
            goto error;
        }
    }

    /* Preallocate control endpoint request. */
    uvc->control_req = usb_ep_alloc_request(cdev->gadget->ep0, GFP_KERNEL);
    uvc->control_buf = kmalloc(UVC_MAX_REQUEST_SIZE, GFP_KERNEL);
    if (uvc->control_req == NULL || uvc->control_buf == NULL)
    {
        ret = -ENOMEM;
        goto error;
    }

    uvc->control_req->buf      = uvc->control_buf;
    uvc->control_req->complete = uvc_function_ep0_complete;
    uvc->control_req->context  = uvc;

    if (v4l2_device_register(&cdev->gadget->dev, &uvc->v4l2_dev))
    {
        uvcg_err(f, "failed to register V4L2 device\n");
        goto error;
    }

    /* Initialise video. */
    ret = uvcg_video_init(&uvc->video, uvc);
    if (ret < 0)
        goto v4l2_error;

    /* Register a V4L2 device. */
    ret = uvc_register_video(uvc);
    if (ret < 0)
    {
        uvcg_err(f, "failed to register video device\n");
        goto v4l2_error;
    }

    return 0;

v4l2_error:
    v4l2_device_unregister(&uvc->v4l2_dev);
error:
    if (uvc->control_req)
        usb_ep_free_request(cdev->gadget->ep0, uvc->control_req);
    kfree(uvc->control_buf);

    usb_free_all_descriptors(f);
    return ret;
}
#else
static int uvc_function_bind(struct usb_configuration *c, struct usb_function *f)
{
    struct usb_composite_dev *cdev = c->cdev;
    struct uvc_device *uvc = to_uvc(f);
    struct usb_string *us;
    unsigned int max_packet_mult;
    unsigned int max_packet_size;
    struct usb_ep *ep;
    struct f_uvc_opts *opts;
    const struct uvc_descriptor_header *const *uvc_control_desc;
    const struct uvc_descriptor_header *const *tmp;
    struct uvc_streaming *stream;
    struct list_head *p, *n;
    int ret = -EINVAL, index;

    uvcg_info(f, "%s()\n", __func__);

    opts = fi_to_f_uvc_opts(f->fi);

    if (interrupt_ep_enable)
    {
        /* Allocate endpoints. */
        ep = usb_ep_autoconfig(cdev->gadget, &uvc_control_ep);
        if (!ep)
        {
            uvcg_info(f, "Unable to allocate control EP\n");
            goto error;
        }

        uvc->control_ep = ep;
        uvc_control_intf.bNumEndpoints = 1;
    }
    else
    {
        uvc->control_ep = NULL;
        uvc_control_intf.bNumEndpoints = 0;
    }

    us = usb_gstrings_attach(cdev, uvc_function_strings, ARRAY_SIZE(uvc_en_us_strings));
    if (IS_ERR(us))
    {
        ret = PTR_ERR(us);
        goto error;
    }
    uvc_iad.iFunction = us[UVC_STRING_CONTROL_IDX].id;
    uvc_control_intf.iInterface = us[UVC_STRING_CONTROL_IDX].id;

    /* Allocate interface IDs. */
    ret = usb_interface_id(c, f);
    if (ret < 0)
        goto error;
    uvc_iad.bFirstInterface = ret;
    uvc_control_intf.bInterfaceNumber = ret;
    uvc->control_intf = ret;

    if (gadget_is_superspeed(c->cdev->gadget))
    {
        uvc_control_desc = uvc->desc.ss_control;
    }
    else
    {
        uvc_control_desc = uvc->desc.fs_control;
    }

    for (tmp = uvc_control_desc, index = 0; *tmp; tmp++)
    {
        if ((*tmp)->bDescriptorType == USB_DT_CS_INTERFACE && (*tmp)->bDescriptorSubType == UVC_VC_OUTPUT_TERMINAL)
        {
            stream = kzalloc(sizeof *stream, GFP_KERNEL);
            if (stream == NULL)
            {
                ret = -ENOMEM;
                goto error;
            }

            index++;
            /* Sanity check the streaming endpoint module parameters.
             */
            if (opts->bulk_streaming_ep)
            {
                opts->streaming_maxpacket[index - 1] = clamp(opts->streaming_maxpacket[index - 1], 1U, 1024U);
                opts->streaming_maxburst[index - 1] = min(opts->streaming_maxburst[index - 1], 15U);
            }
            else
            {
                opts->streaming_interval[index - 1] = clamp(opts->streaming_interval[index - 1], 1U, 16U);
                if (!(opts->streaming_maxpacket[index - 1] / EXT_MULT_MASK))
                {
                    opts->streaming_maxpacket[index - 1] = clamp(opts->streaming_maxpacket[index - 1], 1U, 3072U);
                }
                opts->streaming_maxburst[index - 1] = min(opts->streaming_maxburst[index - 1], 15U);
            }

            /* For SS, wMaxPacketSize has to be 1024 if bMaxBurst is not 0 */
            if (opts->streaming_maxburst[index - 1] && (opts->streaming_maxpacket[index - 1] % 1024) != 0)
            {
                opts->streaming_maxpacket[index - 1] = roundup(opts->streaming_maxpacket[index - 1], 1024);
                uvcg_info(f, "overriding streaming_maxpacket to %d\n", opts->streaming_maxpacket[index - 1]);
            }

            /* Fill in the FS/HS/SS Video Streaming specific descriptors from the
             * module parameters.
             *
             * NOTE: We assume that the user knows what they are doing and won't
             * give parameters that their UDC doesn't support.
             */
            if (opts->streaming_maxpacket[index - 1] <= 1024)
            {
                max_packet_mult = 1;
                max_packet_size = opts->streaming_maxpacket[index - 1];
            }
            else if (opts->streaming_maxpacket[index - 1] <= 2048)
            {
                max_packet_mult = 2;
                max_packet_size = opts->streaming_maxpacket[index - 1] / 2;
            }
            else if (opts->streaming_maxpacket[index - 1] <= 3072)
            {
                max_packet_mult = 3;
                max_packet_size = opts->streaming_maxpacket[index - 1] / 3;
            }
            else
            {
                max_packet_mult = opts->streaming_maxpacket[index - 1] / EXT_MULT_MASK;
                max_packet_size = opts->streaming_maxpacket[index - 1] % EXT_MULT_MASK % 1024;
            }
            if (opts->bulk_streaming_ep)
            {
                uvc_fs_bulk_streaming_ep.wMaxPacketSize = min(opts->streaming_maxpacket[index - 1], 64U);
                uvc_hs_bulk_streaming_ep.wMaxPacketSize = min(opts->streaming_maxpacket[index - 1], 512U);
                uvc_ss_bulk_streaming_ep.wMaxPacketSize = cpu_to_le16(max_packet_size);
                uvc_ss_bulk_streaming_comp.bMaxBurst = opts->streaming_maxburst[index - 1];
                uvc_ss_bulk_streaming_comp.wBytesPerInterval =
                    max_packet_size * (opts->streaming_maxburst[index - 1] + 1);
            }
            else
            {
                uvc_fs_streaming_ep.wMaxPacketSize = cpu_to_le16(min(max_packet_size, 1023U));
                uvc_fs_streaming_ep.bInterval = opts->streaming_interval[index - 1];

                uvc_hs_streaming_ep.wMaxPacketSize = cpu_to_le16(max_packet_size | ((max_packet_mult - 1) << 11));
                uvc_hs_streaming_ep.bInterval = opts->streaming_interval[index - 1];

                uvc_ss_streaming_ep.wMaxPacketSize = cpu_to_le16(max_packet_size);
                uvc_ss_streaming_ep.bInterval = opts->streaming_interval[index - 1];
                uvc_ss_streaming_comp.bmAttributes = max_packet_mult - 1;
                uvc_ss_streaming_comp.bMaxBurst = opts->streaming_maxburst[index - 1];
                uvc_ss_streaming_comp.wBytesPerInterval =
                    cpu_to_le16(max_packet_size * max_packet_mult * (opts->streaming_maxburst[index - 1] + 1));
#if 1
                uvcg_info(&uvc->func, "maxpacket:0x%04x burst:%d interval:%d\n", opts->streaming_maxpacket[index - 1],
                          opts->streaming_maxburst[index - 1], opts->streaming_interval[index - 1]);
#endif
            }

            stream->dev = uvc;
            stream->bTerminalID = ((struct uvc_output_terminal_descriptor *)(*tmp))->bTerminalID;
            if (opts->bulk_streaming_ep)
            {
                if (gadget_is_superspeed(c->cdev->gadget))
                {
                    ep = usb_ep_autoconfig_ss(cdev->gadget, &uvc_ss_bulk_streaming_ep, &uvc_ss_bulk_streaming_comp);
                }
                else if (gadget_is_dualspeed(cdev->gadget))
                {
                    ep = usb_ep_autoconfig(cdev->gadget, &uvc_hs_bulk_streaming_ep);
                }
                else
                {
                    ep = usb_ep_autoconfig(cdev->gadget, &uvc_fs_bulk_streaming_ep);
                }
            }
            else
            {
                if (gadget_is_superspeed(c->cdev->gadget))
                {
                    ep = usb_ep_autoconfig_ss(cdev->gadget, &uvc_ss_streaming_ep, &uvc_ss_streaming_comp);
                }
                else if (gadget_is_dualspeed(cdev->gadget))
                {
                    ep = usb_ep_autoconfig(cdev->gadget, &uvc_hs_streaming_ep);
                }
                else
                {
                    ep = usb_ep_autoconfig(cdev->gadget, &uvc_fs_streaming_ep);
                }
            }

            if (!ep)
            {
                uvcg_info(f, "Unable to allocate streaming EP\n");
                goto error;
            }

            stream->video.ep = ep;
            stream->iInterface = us[UVC_STRING_STREAMING_IDX].id;
            ret = usb_interface_id(c, f);
            if (ret < 0)
                goto error;
            stream->streaming_intf = ret;
            uvc->nstreams++;
            uvcg_info(f, "add stream ID:%d total:%d\n", stream->streaming_intf, uvc->nstreams);
            list_add_tail(&stream->list, &uvc->streams);

            if (!opts->bulk_streaming_ep)
            {
                uvc_streaming_intf_alt1.iInterface = stream->iInterface;
                uvc_streaming_intf_alt1.bInterfaceNumber = stream->streaming_intf;
            }

            if (opts->bulk_streaming_ep)
            {
                uvc_fs_bulk_streaming_ep.bEndpointAddress = stream->video.ep->address;
                uvc_hs_bulk_streaming_ep.bEndpointAddress = stream->video.ep->address;
                uvc_ss_bulk_streaming_ep.bEndpointAddress = stream->video.ep->address;
            }
            else
            {
                uvc_fs_streaming_ep.bEndpointAddress = stream->video.ep->address;
                uvc_hs_streaming_ep.bEndpointAddress = stream->video.ep->address;
                uvc_ss_streaming_ep.bEndpointAddress = stream->video.ep->address;
            }

            if (!opts->bulk_streaming_ep)
            {
                config_streaming_desc(&uvc_streaming_intf_alt1, &uvc_fs_streaming_ep, &uvc_hs_streaming_ep,
                                      &uvc_ss_streaming_ep, &uvc_ss_streaming_comp);
            }

            {
                const struct usb_descriptor_header *const *src;
                struct usb_descriptor_header **dst;
                struct usb_descriptor_header **hdr;
                unsigned int n_desc = 0;
                unsigned int bytes = 0;

                for (src = (opts->bulk_streaming_ep) ? uvc_fs_bulk_streaming : uvc_fs_streaming; *src; ++src)
                {
                    n_desc++;
                    bytes += (*src)->bLength;
                }

                stream->fs_streaming_buf = kmalloc((n_desc + 1) * sizeof(*src) + bytes, GFP_KERNEL);
                if (stream->fs_streaming_buf == NULL)
                    goto error;
                memset(stream->fs_streaming_buf, 0, (n_desc + 1) * sizeof(*src) + bytes);

                hdr = stream->fs_streaming_buf;
                dst = stream->fs_streaming_buf;
                stream->fs_streaming_buf += (n_desc + 1) * sizeof(*src);

                if (opts->bulk_streaming_ep)
                {
                    UVC_COPY_DESCRIPTORS(stream->fs_streaming_buf, dst,
                                         (const struct usb_descriptor_header **)uvc_fs_bulk_streaming);
                }
                else
                {
                    UVC_COPY_DESCRIPTORS(stream->fs_streaming_buf, dst,
                                         (const struct usb_descriptor_header **)uvc_fs_streaming);
                }

                stream->fs_streaming_buf = hdr;
            }

            if (gadget_is_dualspeed(cdev->gadget))
            {
                const struct usb_descriptor_header *const *src;
                struct usb_descriptor_header **dst;
                struct usb_descriptor_header **hdr;
                unsigned int n_desc = 0;
                unsigned int bytes = 0;

                for (src = (opts->bulk_streaming_ep) ? uvc_hs_bulk_streaming : uvc_hs_streaming; *src; ++src)
                {
                    n_desc++;
                    bytes += (*src)->bLength;
                }

                stream->hs_streaming_buf = kmalloc((n_desc + 1) * sizeof(*src) + bytes, GFP_KERNEL);
                if (stream->hs_streaming_buf == NULL)
                    goto error;
                memset(stream->hs_streaming_buf, 0, (n_desc + 1) * sizeof(*src) + bytes);

                hdr = stream->hs_streaming_buf;
                dst = stream->hs_streaming_buf;
                stream->hs_streaming_buf += (n_desc + 1) * sizeof(*src);

                if (opts->bulk_streaming_ep)
                {
                    UVC_COPY_DESCRIPTORS(stream->hs_streaming_buf, dst,
                                         (const struct usb_descriptor_header **)uvc_hs_bulk_streaming);
                }
                else
                {
                    UVC_COPY_DESCRIPTORS(stream->hs_streaming_buf, dst,
                                         (const struct usb_descriptor_header **)uvc_hs_streaming);
                }

                stream->hs_streaming_buf = hdr;
            }

            if (gadget_is_superspeed(c->cdev->gadget))
            {
                const struct usb_descriptor_header *const *src;
                struct usb_descriptor_header **dst;
                struct usb_descriptor_header **hdr;
                unsigned int n_desc = 0;
                unsigned int bytes = 0;

                for (src = (opts->bulk_streaming_ep) ? uvc_ss_bulk_streaming : uvc_ss_streaming; *src; ++src)
                {
                    n_desc++;
                    bytes += (*src)->bLength;
                }

                stream->ss_streaming_buf = kmalloc((n_desc + 1) * sizeof(*src) + bytes, GFP_KERNEL);
                if (stream->ss_streaming_buf == NULL)
                    goto error;
                memset(stream->ss_streaming_buf, 0, (n_desc + 1) * sizeof(*src) + bytes);

                hdr = stream->ss_streaming_buf;
                dst = stream->ss_streaming_buf;
                stream->ss_streaming_buf += (n_desc + 1) * sizeof(*src);

                if (opts->bulk_streaming_ep)
                {
                    UVC_COPY_DESCRIPTORS(stream->ss_streaming_buf, dst,
                                         (const struct usb_descriptor_header **)uvc_ss_bulk_streaming);
                }
                else
                {
                    UVC_COPY_DESCRIPTORS(stream->ss_streaming_buf, dst,
                                         (const struct usb_descriptor_header **)uvc_ss_streaming);
                }

                stream->ss_streaming_buf = hdr;
            }
        }
    }

    /* Copy descriptors */
    f->fs_descriptors = uvc_copy_descriptors(uvc, USB_SPEED_FULL);
    if (IS_ERR(f->fs_descriptors))
    {
        ret = PTR_ERR(f->fs_descriptors);
        f->fs_descriptors = NULL;
        goto error;
    }
    if (gadget_is_dualspeed(cdev->gadget))
    {
        f->hs_descriptors = uvc_copy_descriptors(uvc, USB_SPEED_HIGH);
        if (IS_ERR(f->hs_descriptors))
        {
            ret = PTR_ERR(f->hs_descriptors);
            f->hs_descriptors = NULL;
            goto error;
        }
    }
    if (gadget_is_superspeed(c->cdev->gadget))
    {
        f->ss_descriptors = uvc_copy_descriptors(uvc, USB_SPEED_SUPER);
        if (IS_ERR(f->ss_descriptors))
        {
            ret = PTR_ERR(f->ss_descriptors);
            f->ss_descriptors = NULL;
            goto error;
        }
    }

    /* Preallocate control endpoint request. */
    uvc->control_req = usb_ep_alloc_request(cdev->gadget->ep0, GFP_KERNEL);
    uvc->control_buf = kmalloc(UVC_MAX_REQUEST_SIZE, GFP_KERNEL);
    if (uvc->control_req == NULL || uvc->control_buf == NULL)
    {
        ret = -ENOMEM;
        goto error;
    }

    uvc->control_req->buf = uvc->control_buf;
    uvc->control_req->complete = uvc_function_ep0_complete;
    uvc->control_req->context = uvc;

    list_for_each_entry(stream, &uvc->streams, list)
    {
        if (v4l2_device_register(&cdev->gadget->dev, &stream->v4l2_dev))
        {
            uvcg_err(f, "failed to register V4L2 device\n");
            goto error;
        }

        /* Initialise video. */
        ret = uvcg_video_init(&stream->video, uvc);
        if (ret < 0)
            goto error;

        /* Register a V4L2 device. */
        ret = uvc_register_video(uvc, stream);
        if (ret < 0)
        {
            uvcg_err(f, "failed to register video device\n");
            goto error;
        }
    }
    return 0;

error:
    list_for_each_safe(p, n, &uvc->streams)
    {
        stream = list_entry(p, struct uvc_streaming, list);
        v4l2_device_unregister(&stream->v4l2_dev);

        kfree(stream->fs_streaming_buf);
        if (gadget_is_dualspeed(cdev->gadget))
            kfree(stream->hs_streaming_buf);
        if (gadget_is_superspeed(cdev->gadget))
            kfree(stream->ss_streaming_buf);

        kfree(stream);
    }

    if (uvc->control_req)
        usb_ep_free_request(cdev->gadget->ep0, uvc->control_req);
    kfree(uvc->control_buf);

    usb_free_all_descriptors(f);
    return ret;
}
#endif

/* --------------------------------------------------------------------------
 * USB gadget function
 */

static void uvc_free_inst(struct usb_function_instance *f)
{
    struct f_uvc_opts *opts = fi_to_f_uvc_opts(f);

    mutex_destroy(&opts->lock);
#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
    kfree(opts->streaming_name);
#endif
    kfree(opts);
}

static struct usb_function_instance *uvc_alloc_inst(void)
{
    struct f_uvc_opts *                    opts;
    struct uvc_camera_terminal_descriptor *cd;
    struct UVC_EXTENSION_UNIT_DESCRIPTOR(1, 2) * xd1;
    struct UVC_EXTENSION_UNIT_DESCRIPTOR(1, 2) * xd2;
#ifdef CONFIG_USB_CONFIGFS_WINDOWS_HELLO
    struct UVC_EXTENSION_UNIT_DESCRIPTOR(1, 2) * xd3;
    u8 guid_xu3[16] = UVC_EU3_GUID;
#endif
    struct uvc_processing_unit_descriptor *pd;
    struct uvc_output_terminal_descriptor *od;
    struct uvc_color_matching_descriptor * md;
    struct uvc_descriptor_header **        ctl_cls;
    u8                                     guid_xu1[16] = UVC_EU1_GUID;
    u8                                     guid_xu2[16] = UVC_EU2_GUID;
    int                                    ret;

    opts = kzalloc(sizeof(*opts), GFP_KERNEL);
    if (!opts)
        return ERR_PTR(-ENOMEM);
    opts->func_inst.free_func_inst = uvc_free_inst;
    mutex_init(&opts->lock);

    cd                           = &opts->uvc_camera_terminal;
    cd->bLength                  = UVC_DT_CAMERA_TERMINAL_SIZE(3);
    cd->bDescriptorType          = USB_DT_CS_INTERFACE;
    cd->bDescriptorSubType       = UVC_VC_INPUT_TERMINAL;
    cd->bTerminalID              = UVC_IT_ID;
    cd->wTerminalType            = cpu_to_le16(0x0201);
    cd->bAssocTerminal           = 0;
    cd->iTerminal                = 0;
    cd->wObjectiveFocalLengthMin = cpu_to_le16(0);
    cd->wObjectiveFocalLengthMax = cpu_to_le16(0);
    cd->wOcularFocalLength       = cpu_to_le16(0);
    cd->bControlSize             = 3;
    cd->bmControls[0]            = 0;
    cd->bmControls[1]            = 0;
    cd->bmControls[2]            = 0;

    xd1                     = &opts->uvc_extension1;
    xd1->bLength            = UVC_DT_EXTENSION_UNIT_SIZE(1, 2);
    xd1->bDescriptorType    = USB_DT_CS_INTERFACE;
    xd1->bDescriptorSubType = UVC_VC_EXTENSION_UNIT;
    xd1->bUnitID            = UVC_EU1_ID;
    memcpy(xd1->guidExtensionCode, guid_xu1, 16);
    xd1->bNumControls  = 0x0E;
    xd1->bNrInPins     = 0x01;
    xd1->baSourceID[0] = UVC_PU_ID;
    xd1->bControlSize  = 0x02;
    xd1->bmControls[0] = 0xFF;
    xd1->bmControls[1] = 0x6F;
    xd1->iExtension    = 0x00;

    xd2                     = &opts->uvc_extension2;
    xd2->bLength            = UVC_DT_EXTENSION_UNIT_SIZE(1, 2);
    xd2->bDescriptorType    = USB_DT_CS_INTERFACE;
    xd2->bDescriptorSubType = UVC_VC_EXTENSION_UNIT;
    xd2->bUnitID            = UVC_EU2_ID;
    memcpy(xd2->guidExtensionCode, guid_xu2, 16);
    xd2->bNumControls  = 0x06;
    xd2->bNrInPins     = 0x01;
    xd2->baSourceID[0] = UVC_EU1_ID;
    xd2->bControlSize  = 0x02;
    xd2->bmControls[0] = 0x3F;
    xd2->bmControls[1] = 0x00;
    xd2->iExtension    = 0x00;

#ifdef CONFIG_USB_CONFIGFS_WINDOWS_HELLO
    xd3                     = &opts->uvc_extension3;
    xd3->bLength            = UVC_DT_EXTENSION_UNIT_SIZE(1, 2);
    xd3->bDescriptorType    = USB_DT_CS_INTERFACE;
    xd3->bDescriptorSubType = UVC_VC_EXTENSION_UNIT;
    xd3->bUnitID            = UVC_EU3_ID;
    memcpy(xd3->guidExtensionCode, guid_xu3, 16);
    xd3->bNumControls  = 0x02;
    xd3->bNrInPins     = 0x01;
    xd3->baSourceID[0] = UVC_EU2_ID;
    xd3->bControlSize  = 0x02;
    xd3->bmControls[0] = 0x20;
    xd3->bmControls[1] = 0x01;
    xd3->iExtension    = 0x00;
#endif

    pd                     = &opts->uvc_processing;
    pd->bDescriptorType    = USB_DT_CS_INTERFACE;
    pd->bDescriptorSubType = UVC_VC_PROCESSING_UNIT;
    pd->bUnitID            = UVC_PU_ID;
    pd->bSourceID          = UVC_IT_ID;
    pd->wMaxMultiplier     = cpu_to_le16(16 * 1024);
    pd->bmControls[0]      = 1;
    pd->bmControls[1]      = 0;
#if (USB_VIDEO_CLASS_VERSION == 0x150)
    pd->bLength       = UVC_DT_PROCESSING_UNIT_SIZE(3);
    pd->bControlSize  = 3;
    pd->bmControls[2] = 0;
#else
    pd->bLength = UVC_DT_PROCESSING_UNIT_SIZE(2);
    pd->bControlSize = 2;

#endif
    pd->iProcessing = 0;

    od                     = &opts->uvc_output_terminal;
    od->bLength            = UVC_DT_OUTPUT_TERMINAL_SIZE;
    od->bDescriptorType    = USB_DT_CS_INTERFACE;
    od->bDescriptorSubType = UVC_VC_OUTPUT_TERMINAL;
    od->bTerminalID        = UVC_OT_ID;
    od->wTerminalType      = cpu_to_le16(0x0101);
    od->bAssocTerminal     = 0;
    od->bSourceID          = UVC_EU2_ID;
    od->iTerminal          = 0;

    md                           = &opts->uvc_color_matching;
    md->bLength                  = UVC_DT_COLOR_MATCHING_SIZE;
    md->bDescriptorType          = USB_DT_CS_INTERFACE;
    md->bDescriptorSubType       = UVC_VS_COLORFORMAT;
    md->bColorPrimaries          = 1;
    md->bTransferCharacteristics = 1;
    md->bMatrixCoefficients      = 4;

    /* Prepare fs control class descriptors for configfs-based gadgets */
    ctl_cls    = opts->uvc_fs_control_cls;
    ctl_cls[0] = NULL; /* assigned elsewhere by configfs */
    ctl_cls[1] = (struct uvc_descriptor_header *)cd;
    ctl_cls[2] = (struct uvc_descriptor_header *)pd;
    ctl_cls[3] = (struct uvc_descriptor_header *)xd1;
    ctl_cls[4] = (struct uvc_descriptor_header *)xd2;
#ifdef CONFIG_USB_CONFIGFS_WINDOWS_HELLO
    ctl_cls[5] = (struct uvc_descriptor_header *)xd3;
    ctl_cls[6] = (struct uvc_descriptor_header *)od;
    ctl_cls[7] = NULL; /* NULL-terminate */
#else
    ctl_cls[5] = (struct uvc_descriptor_header *)od;
    ctl_cls[6] = NULL; /* NULL-terminate */
#endif
    opts->fs_control = (const struct uvc_descriptor_header *const *)ctl_cls;

    /* Prepare hs control class descriptors for configfs-based gadgets */
    ctl_cls    = opts->uvc_ss_control_cls;
    ctl_cls[0] = NULL; /* assigned elsewhere by configfs */
    ctl_cls[1] = (struct uvc_descriptor_header *)cd;
    ctl_cls[2] = (struct uvc_descriptor_header *)pd;
    ctl_cls[3] = (struct uvc_descriptor_header *)xd1;
    ctl_cls[4] = (struct uvc_descriptor_header *)xd2;
#ifdef CONFIG_USB_CONFIGFS_WINDOWS_HELLO
    ctl_cls[5] = (struct uvc_descriptor_header *)xd3;
    ctl_cls[6] = (struct uvc_descriptor_header *)od;
    ctl_cls[7] = NULL; /* NULL-terminate */
#else
    ctl_cls[5] = (struct uvc_descriptor_header *)od;
    ctl_cls[6] = NULL; /* NULL-terminate */
#endif
    opts->ss_control = (const struct uvc_descriptor_header *const *)ctl_cls;

#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
    opts->streaming_interval  = 1;
    opts->streaming_maxpacket = 3072;
    opts->streaming_maxburst  = 13;
    opts->bulk_streaming_ep   = 0;

    opts->streaming_name = kzalloc(32, GFP_KERNEL);
    if (!opts->streaming_name)
        return ERR_PTR(-ENOMEM);
    memcpy(opts->streaming_name, "UVC Camera", strlen("UVC Camera"));
#endif

    ret = uvcg_attach_configfs(opts);
    if (ret < 0)
    {
        kfree(opts);
        return ERR_PTR(ret);
    }

    return &opts->func_inst;
}

static void uvc_free(struct usb_function *f)
{
    struct uvc_device *uvc  = to_uvc(f);
    struct f_uvc_opts *opts = container_of(f->fi, struct f_uvc_opts, func_inst);
    --opts->refcnt;
    kfree(uvc);
}

static void uvc_function_unbind(struct usb_configuration *c, struct usb_function *f)
{
    struct usb_composite_dev *cdev = c->cdev;
    struct uvc_device *       uvc  = to_uvc(f);

#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
    uvcg_info(f, "%s()\n", __func__);

    device_remove_file(&uvc->vdev.dev, &dev_attr_function_name);
    video_unregister_device(&uvc->vdev);
    v4l2_device_unregister(&uvc->v4l2_dev);

    /* reset kref counting */
    memset(&uvc->vdev, 0x0, sizeof(uvc->vdev));
#else
    struct uvc_streaming *stream;
    struct list_head *p, *n;

    uvcg_info(f, "%s\n", __func__);

    list_for_each_safe(p, n, &uvc->streams)
    {
        stream = list_entry(p, struct uvc_streaming, list);

        device_remove_file(&stream->vdev.dev, &dev_attr_function_name);
        video_unregister_device(&stream->vdev);
        v4l2_device_unregister(&stream->v4l2_dev);

        /* reset kref counting */
        memset(&stream->vdev, 0x0, sizeof(stream->vdev));

        kfree(stream->fs_streaming_buf);
        if (gadget_is_dualspeed(cdev->gadget))
            kfree(stream->hs_streaming_buf);
        if (gadget_is_superspeed(cdev->gadget))
            kfree(stream->ss_streaming_buf);
        kfree(stream);
    }
#endif

    usb_ep_free_request(cdev->gadget->ep0, uvc->control_req);
    kfree(uvc->control_buf);

    usb_free_all_descriptors(f);
}

static struct usb_function *uvc_alloc(struct usb_function_instance *fi)
{
    struct uvc_device *            uvc;
    struct f_uvc_opts *            opts;
    struct uvc_descriptor_header **strm_cls;
#ifdef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
    struct uvc_streaming *stream;
#endif

    uvc = kzalloc(sizeof(*uvc), GFP_KERNEL);
    if (uvc == NULL)
        return ERR_PTR(-ENOMEM);

#ifndef CONFIG_SGS_GADGET_UVC_MULTI_STREAM
    mutex_init(&uvc->video.mutex);
    uvc->state = UVC_STATE_DISCONNECTED;
#else
    INIT_LIST_HEAD(&uvc->streams);
    list_for_each_entry(stream, &uvc->streams, list)
    {
        mutex_init(&stream->video.mutex);
        stream->state = UVC_STATE_DISCONNECTED;
    }
#endif
    opts = fi_to_f_uvc_opts(fi);

    mutex_lock(&opts->lock);
    if (opts->uvc_fs_streaming_cls)
    {
        strm_cls           = opts->uvc_fs_streaming_cls;
        opts->fs_streaming = (const struct uvc_descriptor_header *const *)strm_cls;
    }
    if (opts->uvc_hs_streaming_cls)
    {
        strm_cls           = opts->uvc_hs_streaming_cls;
        opts->hs_streaming = (const struct uvc_descriptor_header *const *)strm_cls;
    }
    if (opts->uvc_ss_streaming_cls)
    {
        strm_cls           = opts->uvc_ss_streaming_cls;
        opts->ss_streaming = (const struct uvc_descriptor_header *const *)strm_cls;
    }

    uvc->desc.fs_control   = opts->fs_control;
    uvc->desc.ss_control   = opts->ss_control;
    uvc->desc.fs_streaming = opts->fs_streaming;
    uvc->desc.hs_streaming = opts->hs_streaming;
    uvc->desc.ss_streaming = opts->ss_streaming;
    ++opts->refcnt;
    mutex_unlock(&opts->lock);

    /* Register the function. */
    uvc->func.name             = "uvc";
    uvc->func.bind             = uvc_function_bind;
    uvc->func.unbind           = uvc_function_unbind;
    uvc->func.req_match        = uvc_function_req_match;
    uvc->func.get_alt          = uvc_function_get_alt;
    uvc->func.set_alt          = uvc_function_set_alt;
    uvc->func.disable          = uvc_function_disable;
    uvc->func.setup            = uvc_function_setup;
    uvc->func.suspend          = uvc_function_suspend;
    uvc->func.free_func        = uvc_free;
    uvc->func.bind_deactivated = true;

    return &uvc->func;
}

DECLARE_USB_FUNCTION_INIT(uvc, uvc_alloc_inst, uvc_alloc);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Laurent Pinchart");

/**
 * USB HID keyboard for VBand straight-key mode.
 * SysTick produces key transitions; the USB interrupt sends them in order.
 */
#include "usbd_vband.h"
#include "usbd_core.h"
#include "usbd_ctlreq.h"
#include "usbd_ioreq.h"
#include "port.h"

#define HID_EP       0x81U
#define HID_REPORT_SIZE 8U
#define QUEUE_SIZE   128U

static const uint8_t s_report_desc[] = {
    0x05, 0x01,       /* Generic Desktop */
    0x09, 0x06,       /* Keyboard */
    0xA1, 0x01,
    0x05, 0x07,       /* Keyboard/keypad usage page */
    0x19, 0xE0, 0x29, 0xE7,
    0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x08,
    0x81, 0x02,       /* modifier bits */
    0x95, 0x01, 0x75, 0x08, 0x81, 0x01, /* reserved */
    0x05, 0x08, 0x19, 0x01, 0x29, 0x05,
    0x95, 0x05, 0x75, 0x01, 0x91, 0x02, /* keyboard LEDs */
    0x95, 0x01, 0x75, 0x03, 0x91, 0x01,
    0x05, 0x07,
    0x95, 0x06, 0x75, 0x08,
    0x15, 0x00, 0x25, 0x65,
    0x19, 0x00, 0x29, 0x65,
    0x81, 0x00,       /* key array */
    0xC0
};

static uint8_t s_config_desc[] = {
    9, USB_DESC_TYPE_CONFIGURATION, 34, 0, 1, 1, 4, 0x80, USBD_MAX_POWER,
    9, USB_DESC_TYPE_INTERFACE, 0, 0, 1, 0x03, 0x01, 0x01, 5,
    9, 0x21, 0x11, 0x01, 0, 1, 0x22, sizeof(s_report_desc), 0,
    7, USB_DESC_TYPE_ENDPOINT, HID_EP, USBD_EP_TYPE_INTR, HID_REPORT_SIZE, 0, 1
};
static uint8_t s_qualifier[] = {
    10, USB_DESC_TYPE_DEVICE_QUALIFIER, 0, 2, 0, 0, 0, USB_MAX_EP0_SIZE, 1, 0
};
static uint8_t s_report[HID_REPORT_SIZE];
static uint8_t s_protocol = 1, s_idle, s_alt, s_leds;
static volatile uint8_t s_queue[QUEUE_SIZE];
static volatile uint8_t s_head, s_tail;
static volatile bool s_capture, s_last, s_fault;
static volatile bool s_shutdown, s_release_complete;
static bool s_transmitting_release;
static bool s_busy, s_open, s_fault_release_sent;

void usbd_vband_reset(void)
{
    port_irq_lock();
    s_capture = false;
    s_head = s_tail = 0;
    s_last = s_fault = false;
    s_shutdown = s_release_complete = false;
    port_irq_unlock();
}

void usbd_vband_key(bool down)
{
    if (!s_capture || s_fault || down == s_last)
        return;
    uint8_t next = (uint8_t)((s_head + 1U) % QUEUE_SIZE);
    if (next == s_tail)
    {
        s_fault = true;
        return;
    }
    s_queue[s_head] = down ? 1U : 0U;
    s_head = next;
    s_last = down;
}

bool usbd_vband_error(void) { return s_fault; }

void usbd_vband_release(void)
{
    port_irq_lock();
    s_capture = false;
    s_shutdown = true;
    s_release_complete = false;
    port_irq_unlock();
}

bool usbd_vband_released(void) { return s_release_complete; }

static uint8_t hid_init(USBD_HandleTypeDef *dev, uint8_t cfg)
{
    (void)cfg;
    if (USBD_LL_OpenEP(dev, HID_EP, USBD_EP_TYPE_INTR, HID_REPORT_SIZE) != USBD_OK)
    {
        s_fault = true;
        return USBD_FAIL;
    }
    dev->ep_in[HID_EP & 0x0FU].is_used = 1U;
    port_irq_lock();
    s_head = s_tail = 0;
    s_last = false;
    s_busy = s_fault_release_sent = false;
    s_transmitting_release = false;
    s_report[0] = 0;
    s_capture = true;
    s_open = true;
    port_irq_unlock();
    return USBD_OK;
}

static uint8_t hid_deinit(USBD_HandleTypeDef *dev, uint8_t cfg)
{
    (void)cfg;
    port_irq_lock();
    s_capture = false;
    port_irq_unlock();
    if (s_open)
    {
        (void)USBD_LL_CloseEP(dev, HID_EP);
        dev->ep_in[HID_EP & 0x0FU].is_used = 0U;
        s_open = false;
    }
    s_busy = false;
    return USBD_OK;
}

static uint8_t hid_setup(USBD_HandleTypeDef *dev, USBD_SetupReqTypedef *req)
{
    uint8_t *data = NULL;
    uint16_t len = 0;
    if ((req->bmRequest & USB_REQ_TYPE_MASK) == USB_REQ_TYPE_CLASS)
    {
        switch (req->bRequest)
        {
        case 0x01: data = s_report; len = sizeof(s_report); break; /* GET_REPORT */
        case 0x02: data = &s_idle; len = 1; break;
        case 0x03: data = &s_protocol; len = 1; break;
        case 0x09: /* SET_REPORT: keyboard LEDs */
            if ((req->wValue >> 8) == 2U && req->wLength == 1U)
                return (uint8_t)USBD_CtlPrepareRx(dev, &s_leds, 1);
            USBD_CtlError(dev, req);
            return USBD_FAIL;
        case 0x0A: s_idle = (uint8_t)(req->wValue >> 8); return USBD_OK;
        case 0x0B: s_protocol = (uint8_t)req->wValue; return USBD_OK;
        default: USBD_CtlError(dev, req); return USBD_FAIL;
        }
    }
    else if ((req->bmRequest & USB_REQ_TYPE_MASK) == USB_REQ_TYPE_STANDARD)
    {
        switch (req->bRequest)
        {
        case USB_REQ_GET_DESCRIPTOR:
            if ((req->wValue >> 8) == 0x22U)
            {
                data = (uint8_t *)s_report_desc;
                len = sizeof(s_report_desc);
            }
            else if ((req->wValue >> 8) == 0x21U)
            {
                data = &s_config_desc[18];
                len = 9;
            }
            break;
        case USB_REQ_GET_INTERFACE: data = &s_alt; len = 1; break;
        case USB_REQ_SET_INTERFACE:
            if (req->wValue == 0U) return USBD_OK;
            break;
        case USB_REQ_GET_STATUS:
        {
            static uint8_t status[2];
            data = status;
            len = sizeof(status);
            break;
        }
        default: break;
        }
    }
    if (data == NULL)
    {
        USBD_CtlError(dev, req);
        return USBD_FAIL;
    }
    if (len > req->wLength) len = req->wLength;
    return (uint8_t)USBD_CtlSendData(dev, data, len);
}

static void hid_send_next(USBD_HandleTypeDef *dev)
{
    if (s_busy)
        return;
    bool shutdown = s_shutdown;
    bool fault = s_fault;
    if (shutdown)
    {
        if (s_release_complete) return;
        s_report[0] = 0;
    }
    else if (!s_capture)
        return;
    else if (fault)
    {
        if (s_fault_release_sent) return;
        s_report[0] = 0;
    }
    else
    {
        if (s_tail == s_head) return;
        s_report[0] = s_queue[s_tail]; /* left control modifier */
    }
    if (USBD_LL_Transmit(dev, HID_EP, s_report, sizeof(s_report)) == USBD_OK)
    {
        s_busy = true;
        s_transmitting_release = shutdown;
        if (!shutdown)
        {
            if (fault) s_fault_release_sent = true;
            else s_tail = (uint8_t)((s_tail + 1U) % QUEUE_SIZE);
        }
    }
    else
        s_fault = true;
}

static uint8_t hid_in(USBD_HandleTypeDef *dev, uint8_t ep)
{
    if (ep == (HID_EP & 0x0FU))
    {
        s_busy = false;
        if (s_transmitting_release)
        {
            s_transmitting_release = false;
            s_release_complete = true;
        }
        hid_send_next(dev);
    }
    return USBD_OK;
}

static uint8_t hid_sof(USBD_HandleTypeDef *dev)
{
    hid_send_next(dev);
    return USBD_OK;
}

static uint8_t *hid_config(uint16_t *len) { *len = sizeof(s_config_desc); return s_config_desc; }
static uint8_t *hid_qualifier(uint16_t *len) { *len = sizeof(s_qualifier); return s_qualifier; }

USBD_ClassTypeDef USBD_VBand = {
    hid_init, hid_deinit, hid_setup, NULL, NULL, hid_in, NULL, hid_sof,
    NULL, NULL, hid_config, hid_config, hid_config, hid_qualifier
};

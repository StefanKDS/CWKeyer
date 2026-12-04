#include "usbd_vband.h"
#include <stdio.h>
#include <string.h>

static int fails, count;
static uint8_t sent[256][8], *control_data;
static uint16_t control_len;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

void port_irq_lock(void) {}
void port_irq_unlock(void) {}
USBD_StatusTypeDef USBD_LL_OpenEP(USBD_HandleTypeDef *d, uint8_t ep, uint8_t type, uint16_t size)
{ (void)d; CHECK(ep == 0x81 && type == 3 && size == 8, "keyboard endpoint"); return USBD_OK; }
USBD_StatusTypeDef USBD_LL_CloseEP(USBD_HandleTypeDef *d, uint8_t ep)
{ (void)d; (void)ep; return USBD_OK; }
USBD_StatusTypeDef USBD_LL_Transmit(USBD_HandleTypeDef *d, uint8_t ep, uint8_t *data, uint32_t len)
{
    (void)d; (void)ep;
    CHECK(len == 8 && count < 256, "report length");
    if (count < 256) memcpy(sent[count++], data, 8);
    return USBD_OK;
}
USBD_StatusTypeDef USBD_CtlSendData(USBD_HandleTypeDef *d, uint8_t *data, uint16_t len)
{ (void)d; control_data = data; control_len = len; return USBD_OK; }
USBD_StatusTypeDef USBD_CtlPrepareRx(USBD_HandleTypeDef *d, uint8_t *data, uint16_t len)
{ (void)d; control_data = data; control_len = len; return USBD_OK; }
void USBD_CtlError(USBD_HandleTypeDef *d, USBD_SetupReqTypedef *r) { (void)d; (void)r; }

int main(void)
{
    USBD_HandleTypeDef dev = {0};
    uint16_t len;
    uint8_t *cfg = USBD_VBand.GetFSConfigDescriptor(&len);
    CHECK(len == 34 && cfg[14] == 3 && cfg[15] == 1 && cfg[16] == 1, "boot keyboard descriptor");
    USBD_SetupReqTypedef req = {0x81, USB_REQ_GET_DESCRIPTOR, 0x2200, 0, 255};
    CHECK(USBD_VBand.Setup(&dev, &req) == USBD_OK && control_len > 30 && control_data[3] == 6,
          "keyboard report descriptor");
    req = (USBD_SetupReqTypedef){0x21, 0x09, 0x0200, 0, 1};
    CHECK(USBD_VBand.Setup(&dev, &req) == USBD_OK && control_len == 1, "LED output report");

    usbd_vband_reset();
    CHECK(USBD_VBand.Init(&dev, 1) == USBD_OK, "initialization");
    usbd_vband_key(true);
    usbd_vband_key(true);
    usbd_vband_key(false);
    usbd_vband_key(true);
    USBD_VBand.SOF(&dev);
    USBD_VBand.SOF(&dev);
    CHECK(count == 1 && sent[0][0] == 1, "busy endpoint preserves transitions");
    USBD_VBand.DataIn(&dev, 1);
    USBD_VBand.DataIn(&dev, 1);
    USBD_VBand.DataIn(&dev, 1);
    CHECK(count == 3 && sent[1][0] == 0 && sent[2][0] == 1, "ordered press and release");
    CHECK(sent[0][1] == 0 && sent[0][7] == 0, "keyboard report shape");

    usbd_vband_key(false);
    USBD_VBand.SOF(&dev);
    CHECK(count == 4 && sent[3][0] == 0, "queued release sent");
    for (int i = 0; i < 128; i++) usbd_vband_key((i & 1) == 0 ? true : false);
    CHECK(usbd_vband_error(), "queue overflow is reported");
    USBD_VBand.SOF(&dev);
    CHECK(count == 4, "overflow waits for the in-flight report");
    USBD_VBand.DataIn(&dev, 1);
    CHECK(count == 5 && sent[4][0] == 0, "overflow releases control");
    USBD_VBand.DataIn(&dev, 1);
    USBD_VBand.SOF(&dev);
    CHECK(count == 5, "overflow does not send stale transitions");
    USBD_VBand.DeInit(&dev, 1);
    usbd_vband_reset();
    CHECK(!usbd_vband_error(), "error cleared on restart");
    USBD_VBand.Init(&dev, 1);
    usbd_vband_key(true);
    USBD_VBand.SOF(&dev);
    CHECK(count == 6 && sent[5][0] == 1, "press before shutdown");
    usbd_vband_release();
    usbd_vband_key(true);
    CHECK(!usbd_vband_released(), "shutdown waits for completion");
    USBD_VBand.DataIn(&dev, 1);
    CHECK(count == 7 && sent[6][0] == 0 && !usbd_vband_released(), "shutdown sends release");
    USBD_VBand.DataIn(&dev, 1);
    CHECK(usbd_vband_released(), "shutdown confirms release delivery");
    USBD_VBand.DeInit(&dev, 1);
    return fails ? 1 : 0;
}

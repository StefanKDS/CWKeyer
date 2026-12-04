#ifndef TEST_USBD_DEF_H
#define TEST_USBD_DEF_H
#include <stdint.h>
#include <stddef.h>

#define USBD_MAX_POWER 0xFAU
#define USB_DESC_TYPE_CONFIGURATION 2U
#define USB_DESC_TYPE_INTERFACE 4U
#define USB_DESC_TYPE_ENDPOINT 5U
#define USB_DESC_TYPE_DEVICE_QUALIFIER 6U
#define USB_MAX_EP0_SIZE 64U
#define USBD_EP_TYPE_INTR 3U
#define USB_REQ_TYPE_MASK 0x60U
#define USB_REQ_TYPE_STANDARD 0U
#define USB_REQ_TYPE_CLASS 0x20U
#define USB_REQ_GET_STATUS 0U
#define USB_REQ_GET_DESCRIPTOR 6U
#define USB_REQ_GET_INTERFACE 10U
#define USB_REQ_SET_INTERFACE 11U

typedef enum { USBD_OK, USBD_BUSY, USBD_EMEM, USBD_FAIL } USBD_StatusTypeDef;
typedef struct { uint8_t bmRequest, bRequest; uint16_t wValue, wIndex, wLength; } USBD_SetupReqTypedef;
typedef struct { uint8_t is_used; } USBD_EndpointTypeDef;
typedef struct _USBD_HandleTypeDef { USBD_EndpointTypeDef ep_in[16]; } USBD_HandleTypeDef;
typedef struct {
    uint8_t (*Init)(USBD_HandleTypeDef *, uint8_t);
    uint8_t (*DeInit)(USBD_HandleTypeDef *, uint8_t);
    uint8_t (*Setup)(USBD_HandleTypeDef *, USBD_SetupReqTypedef *);
    uint8_t (*EP0_TxSent)(USBD_HandleTypeDef *);
    uint8_t (*EP0_RxReady)(USBD_HandleTypeDef *);
    uint8_t (*DataIn)(USBD_HandleTypeDef *, uint8_t);
    uint8_t (*DataOut)(USBD_HandleTypeDef *, uint8_t);
    uint8_t (*SOF)(USBD_HandleTypeDef *);
    uint8_t (*IsoINIncomplete)(USBD_HandleTypeDef *, uint8_t);
    uint8_t (*IsoOUTIncomplete)(USBD_HandleTypeDef *, uint8_t);
    uint8_t *(*GetHSConfigDescriptor)(uint16_t *);
    uint8_t *(*GetFSConfigDescriptor)(uint16_t *);
    uint8_t *(*GetOtherSpeedConfigDescriptor)(uint16_t *);
    uint8_t *(*GetDeviceQualifierDescriptor)(uint16_t *);
} USBD_ClassTypeDef;

USBD_StatusTypeDef USBD_LL_OpenEP(USBD_HandleTypeDef *, uint8_t, uint8_t, uint16_t);
USBD_StatusTypeDef USBD_LL_CloseEP(USBD_HandleTypeDef *, uint8_t);
USBD_StatusTypeDef USBD_LL_Transmit(USBD_HandleTypeDef *, uint8_t, uint8_t *, uint32_t);
USBD_StatusTypeDef USBD_CtlSendData(USBD_HandleTypeDef *, uint8_t *, uint16_t);
USBD_StatusTypeDef USBD_CtlPrepareRx(USBD_HandleTypeDef *, uint8_t *, uint16_t);
void USBD_CtlError(USBD_HandleTypeDef *, USBD_SetupReqTypedef *);
#endif

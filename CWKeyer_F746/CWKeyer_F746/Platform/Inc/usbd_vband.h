#ifndef USBD_VBAND_H
#define USBD_VBAND_H

#include "usbd_def.h"
#include <stdbool.h>

extern USBD_ClassTypeDef USBD_VBand;
void usbd_vband_reset(void);
void usbd_vband_key(bool down);
bool usbd_vband_error(void);
void usbd_vband_release(void);
bool usbd_vband_released(void);

#endif

/**
 * @file    usb_device.c
 */
#include "usb_device.h"
#include "usbd_core.h"
#include "usbd_desc.h"
#include "usbd_msc.h"
#include "usbd_vband.h"

extern USBD_StorageTypeDef USBD_SD_fops;   /* usbd_storage.c */

USBD_HandleTypeDef hUsbDeviceFS;
static bool s_ok;
static volatile bool s_on;
static volatile bool s_vband;
static bool s_hid_class;

void usb_device_clock_config(void)
{
    /* USB FS needs exactly 48 MHz. PLLQ gives 50 MHz at 200 MHz SYSCLK,
       therefore CK48 is taken from PLLSAI-P: 1 MHz * 192 / 4 = 48 MHz.
       PLLSAI-R (LCD pixel clock) is kept. SDMMC1 also uses CK48. */
    RCC_PeriphCLKInitTypeDef clk;
    HAL_RCCEx_GetPeriphCLKConfig(&clk);
    clk.PeriphClockSelection = RCC_PERIPHCLK_CLK48;
    clk.Clk48ClockSelection  = RCC_CLK48SOURCE_PLLSAIP;
    clk.PLLSAI.PLLSAIN       = 192;
    clk.PLLSAI.PLLSAIP       = RCC_PLLSAIP_DIV4;
    HAL_RCCEx_PeriphCLKConfig(&clk);
}

static bool prepare_class(bool hid)
{
    if (s_ok && s_hid_class == hid)
        return true;
    if (s_ok)
    {
        HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
        s_ok = false;
        if (USBD_DeInit(&hUsbDeviceFS) != USBD_OK)
            return false;
    }
    if (USBD_Init(&hUsbDeviceFS, &FS_Desc, DEVICE_FS) != USBD_OK)
        return false;
    if (USBD_RegisterClass(&hUsbDeviceFS, hid ? &USBD_VBand : USBD_MSC_CLASS) != USBD_OK ||
        (!hid && USBD_MSC_RegisterStorage(&hUsbDeviceFS, &USBD_SD_fops) != USBD_OK))
    {
        (void)USBD_DeInit(&hUsbDeviceFS);
        return false;
    }
    s_hid_class = hid;
    s_ok = true;                 /* not started: no pull-up, PC sees only a power sink */
    return true;
}

bool usb_device_init(void)
{
    return prepare_class(false);
}

void usb_device_enable(bool on)
{
    if (on == s_on)
        return;
    if (on)
    {
        if (s_vband || !prepare_class(false))
            return;
        s_on = true;             /* app stops using the card before the PC can access it */
        if (USBD_Start(&hUsbDeviceFS) != USBD_OK)
            s_on = false;
    }
    else
    {
        USBD_Stop(&hUsbDeviceFS);   /* removes the pull-up: PC sees the drive unplugged */
        s_on = false;
    }
}

bool usb_device_vband_enable(bool on)
{
    if (on == s_vband)
        return true;
    if (on)
    {
        if (s_on || !prepare_class(true))
            return false;
        usbd_vband_reset();
        s_vband = true;
        if (USBD_Start(&hUsbDeviceFS) != USBD_OK)
        {
            s_vband = false;
            (void)USBD_Stop(&hUsbDeviceFS);
            return false;
        }
    }
    else
    {
        s_vband = false;
        bool released = true;
        if (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED)
        {
            usbd_vband_release();
            uint32_t start = HAL_GetTick();
            while (!usbd_vband_released() && HAL_GetTick() - start < 30U) { }
            released = usbd_vband_released();
        }
        HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
        USBD_StatusTypeDef result = USBD_Stop(&hUsbDeviceFS);
        HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
        if (result != USBD_OK || !released)
            return false;
    }
    return true;
}

bool usb_device_vband_active(void) { return s_vband; }
bool usb_device_vband_connected(void)
{
    return s_vband && hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED;
}
bool usb_device_vband_error(void) { return s_vband && usbd_vband_error(); }
void usb_device_vband_key(bool down)
{
    if (s_vband)
        usbd_vband_key(down);
}

bool usb_device_active(void)
{
    return s_on;
}

bool usb_device_configured(void)
{
    return s_on && hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED;
}

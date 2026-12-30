#include "tusb.h"
#include "board.h"
#include "board_config.h"
#include "power_protocol.h"

#ifdef HID_LOADER
#define PRODUCT_ID BOARD_BOOT_PID
#define PRODUCT_NAME "AI V1 HID Updater"
enum { ITF_HID, ITF_COUNT };
#else
#define PRODUCT_ID BOARD_USB_PID
#define PRODUCT_NAME "CH32 Serial + Power"
enum { ITF_CDC, ITF_CDC_DATA, ITF_HID, ITF_COUNT };
#endif
enum { STR_LANG, STR_MAKER, STR_PRODUCT, STR_SERIAL, STR_CDC, STR_HID };

static const tusb_desc_device_t device_desc = {
    .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
#ifndef HID_LOADER
    .bDeviceClass = 0xEF, .bDeviceSubClass = 2, .bDeviceProtocol = 1,
#endif
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = BOARD_USB_VID, .idProduct = PRODUCT_ID, .bcdDevice = 0x0100,
    .iManufacturer = STR_MAKER, .iProduct = STR_PRODUCT, .iSerialNumber = STR_SERIAL,
    .bNumConfigurations = 1
};

static const uint8_t hid_report_desc[] = {
    TUD_HID_REPORT_DESC_GENERIC_INOUT(POWER_REPORT_SIZE)
};

#define CONFIG_SIZE (TUD_CONFIG_DESC_LEN + CFG_TUD_CDC * TUD_CDC_DESC_LEN + TUD_HID_INOUT_DESC_LEN)
static const uint8_t config_desc[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_COUNT, 0, CONFIG_SIZE, 0, BOARD_USB_MAX_MA),
#ifndef HID_LOADER
    TUD_CDC_DESCRIPTOR(ITF_CDC, STR_CDC, 0x81, 16, 0x02, 0x82, 64),
#endif
    TUD_HID_INOUT_DESCRIPTOR(ITF_HID, STR_HID, HID_ITF_PROTOCOL_NONE,
                            sizeof(hid_report_desc), 0x03, 0x83, POWER_REPORT_SIZE, 1)
};
_Static_assert(sizeof(config_desc) == CONFIG_SIZE, "USB configuration length mismatch");
_Static_assert(CFG_TUD_HID_EP_BUFSIZE == POWER_REPORT_SIZE, "HID packet size mismatch");
_Static_assert(64 + 2 * CFG_TUD_ENDPOINT0_SIZE + 16 + 2 * 64 + 2 * POWER_REPORT_SIZE <= 512,
               "USBD packet memory overflow");

const uint8_t *tud_descriptor_device_cb(void) { return (const uint8_t *)&device_desc; }
const uint8_t *tud_descriptor_configuration_cb(uint8_t index) { return index ? NULL : config_desc; }
const uint8_t *tud_hid_descriptor_report_cb(uint8_t index) { return index ? NULL : hid_report_desc; }

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void)langid;
    static const char *const names[] = {
        [STR_MAKER] = "BM", [STR_PRODUCT] = PRODUCT_NAME,
        [STR_CDC] = "Serial Port", [STR_HID] = "Power Control"
    };
    static uint16_t text[32];
    unsigned n = 0;
    if (index == STR_LANG) {
        text[++n] = 0x0409;
    } else if (index == STR_SERIAL) {
        uint8_t id[12];
        board_unique_id(id);
        for (unsigned i = 0; i < sizeof(id); ++i) {
            text[++n] = "0123456789ABCDEF"[id[i] >> 4];
            text[++n] = "0123456789ABCDEF"[id[i] & 15];
        }
    } else {
        if (index >= TU_ARRAY_SIZE(names) || !names[index]) return NULL;
        const char *p = names[index];
        while (*p && n < TU_ARRAY_SIZE(text) - 1) text[++n] = (uint8_t)*p++;
    }
    text[0] = (TUSB_DESC_STRING << 8) | (2 * n + 2);
    return text;
}

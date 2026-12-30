#pragma once
#include <stdbool.h>
#include <stdint.h>

#define APP_OFFSET 0x3000U
#define APP_SLOT_SIZE 20480U
#define APP_LIMIT (APP_SLOT_SIZE - 16U)
#define APP_COMMIT 0x31505041U

enum { BEGIN = 1, DATA = 2, FINISH = 3 };
enum { OK, FORMAT, RANGE, FLASH_ERROR, BAD_CRC };

/* Backend addresses are slot-relative. No host-provided absolute address. */
const uint8_t *app_view(void);
bool app_erase(void);
bool app_write(uint32_t offset, const uint8_t *data, unsigned size);
bool image_valid(void);
void update_report(const uint8_t *req, unsigned len, uint8_t reply[64]);

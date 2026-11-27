/** @file io_hal.c
 *  @brief Mapping the HAL to a driver, with a write-on-change cache
 */

/****************************************************************************

The HAL keeps a shadow copy of every register it writes. Writes only reach
the I2C bus when the resulting register value differs from the shadow, so
polling tasks (traffic lights) do not generate bus traffic when nothing
changed. The shadow is seeded once per register by reading the device.

Registers 0x00 .. 0x15 of the MCP23017 are cacheable. Reads are not cached
and always go to the device.

 ****************************************************************************/
#include <stdbool.h>
#include "io_hal.h"
#include "mcp23017.h"

#define CACHE_REGISTER_COUNT 0x16 /* registers 0x00 .. 0x15 */

static uint8_t shadow[CACHE_REGISTER_COUNT];
static bool shadow_valid[CACHE_REGISTER_COUNT];

/****************************************************************************
 * Function : cache_seed()
 *
 * Seeds the shadow for one register by reading the device once.
 * Returns false when the register has no cache entry.
 ****************************************************************************/
static bool cache_seed(uint8_t const reg)
{
    if (reg >= CACHE_REGISTER_COUNT)
    {
        return false;
    }
    if (!shadow_valid[reg])
    {
        mcp23017_register_read(reg, &shadow[reg], 1);
        shadow_valid[reg] = true;
    }
    return true;
}

/****************************************************************************
 * Function : cached_register_write_byte()
 *
 * Writes a byte to the device only when it differs from the shadow.
 ****************************************************************************/
static void cached_register_write_byte(uint8_t const reg, uint8_t const value)
{
    if (!cache_seed(reg))
    {
        mcp23017_register_write_byte(reg, value);
        return;
    }
    if (value != shadow[reg])
    {
        mcp23017_register_write_byte(reg, value);
        shadow[reg] = value;
    }
}

/****************************************************************************
 * Function : cached_register_set_level()
 *
 * Read-modify-write against the shadow; writes only on change.
 ****************************************************************************/
static void cached_register_set_level(uint8_t const reg, uint8_t const bitmask, uint8_t const level)
{
    uint8_t value;

    if (!cache_seed(reg))
    {
        return;
    }

    value = shadow[reg];

    for (int i = 0; i < 8; i++)
    {
        if (1 << i & bitmask)
        {
            if (level)
            {
                value |= 1 << i;
            }
            else
            {
                value &= ~(1 << i);
            }
        }
    }

    if (value != shadow[reg])
    {
        mcp23017_register_write_byte(reg, value);
        shadow[reg] = value;
    }
}

/****************************************************************************
 * Map the HAL to driver
 ****************************************************************************/
hal_io_t io =
{
    .init = mcp23017_init,
    .register_read = mcp23017_register_read,
    .register_write_byte = cached_register_write_byte,
    .register_set_level = cached_register_set_level
};

/****************************************************************************
 * Function : get_io_handle()
 ****************************************************************************/
void get_io_handle(hal_io_t *ret_handle)
{
    *ret_handle = io;
}

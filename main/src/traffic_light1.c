/** @file traffic_light1.c
 *  @brief Traffic light 1.
 */

/****************************************************************************

The task waits for road events from the controller and renders the road
state to the expander. No polling; the HAL write-on-change cache remains
as a safety net.

 ****************************************************************************/
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "types.h"
#include "events.h"
#include "io_hal.h"

static const char *TAG = "traffic light 1";

TaskHandle_t xHandleTrafficLight = NULL;

/****************************************************************************
 * Function : traffic_light()
 ****************************************************************************/
void traffic_light(void *arg)
{
    hal_io_t io_handle;

    get_io_handle(&io_handle);

    while (true)
    {
        uint32_t event = ulTaskNotifyTake( pdTRUE, portMAX_DELAY);

        switch (event)
        {
        case EVENT_ROAD_STOP:
            io_handle.register_set_level(0x12,
                1 << 0 | 1 << 1 | 1 << 2, 0); // turn LED off
            io_handle.register_set_level(0x12, 1 << 2, 1); // red
            break;
        case EVENT_ROAD_PREPARE:
            io_handle.register_set_level(0x12, 1 << 1, 1); // red and yellow
            break;
        case EVENT_ROAD_GO:
            io_handle.register_set_level(0x12,
                1 << 0 | 1 << 1 | 1 << 2, 0); // turn LED off
            io_handle.register_set_level(0x12, 1 << 0, 1); // green
            break;
        case EVENT_ROAD_SLOW:
            io_handle.register_set_level(0x12,
                1 << 0 | 1 << 1 | 1 << 2, 0); // turn LED off
            io_handle.register_set_level(0x12, 1 << 1, 1); // yellow
            break;
        }
    }
}

/****************************************************************************
 * Function : launch_traffic_light()
 ****************************************************************************/
int launch_traffic_light()
{
    esp_err_t ret = xTaskCreate( traffic_light, "Traffic light", 2048, NULL, 1, &xHandleTrafficLight );
    configASSERT( xHandleTrafficLight );

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Task creation failed: %s", esp_err_to_name(ret));
    }

    return 0;
}

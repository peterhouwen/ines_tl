/** @file traffic_light2.c
 *  @brief Traffic light 2.
 */

/****************************************************************************

The task waits for crosswalk events from the controller and renders the
crosswalk state to the expander. In HURRY the green LED blinks until the
next event arrives (the controller sends HALT after 2 s). No polling of
shared state; the HAL write-on-change cache remains as a safety net.

 ****************************************************************************/
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "types.h"
#include "events.h"
#include "io_hal.h"

static const char *TAG = "traffic light 2";

#define HURRY_BLINK_PERIOD_MS 250

TaskHandle_t xHandleTrafficLight2 = NULL;

/****************************************************************************
 * Function : traffic_light2()
 ****************************************************************************/
void traffic_light2(void *arg)
{
    hal_io_t io_handle;
    t_event state = EVENT_CROSSWALK_NONE;
    uint32_t event;

    get_io_handle(&io_handle);

    while (true)
    {
        switch (state)
        {
        case EVENT_CROSSWALK_HALT:
            io_handle.register_set_level(0x13,
                1 << 0 | 1 << 1 | 1 << 2, 0); // turn LED off
            io_handle.register_set_level(0x13, 1 << 2, 1); // red
            event = ulTaskNotifyTake( pdTRUE, portMAX_DELAY);
            break;

        case EVENT_CROSSWALK_WALK:
            io_handle.register_set_level(0x13,
                1 << 0 | 1 << 1 | 1 << 2, 0); // turn LED off
            io_handle.register_set_level(0x13, 1 << 0, 1); // green
            event = ulTaskNotifyTake( pdTRUE, portMAX_DELAY);
            break;

        case EVENT_CROSSWALK_HURRY:
            io_handle.register_set_level(0x13, 1 << 0, 0); // off
            vTaskDelay(HURRY_BLINK_PERIOD_MS / portTICK_PERIOD_MS);
            io_handle.register_set_level(0x13, 1 << 0, 1); // green
            /* blink again after the timeout, or handle the next event */
            event = ulTaskNotifyTake( pdTRUE, pdMS_TO_TICKS(HURRY_BLINK_PERIOD_MS));
            break;

        default: /* initial state and unknown events */
            event = ulTaskNotifyTake( pdTRUE, portMAX_DELAY);
            break;
        }

        /* a timeout returns 0: stay in the current state and try again */
        if (event != 0)
        {
            state = (t_event)event;
        }
    }
}

/****************************************************************************
 * Function : launch_traffic_light2()
 ****************************************************************************/
int launch_traffic_light2()
{
    esp_err_t ret = xTaskCreate( traffic_light2, "Traffic light2", 2048, NULL, 1, &xHandleTrafficLight2 );
    configASSERT( xHandleTrafficLight2 );

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Task creation failed: %s", esp_err_to_name(ret));
    }

    return 0;
}

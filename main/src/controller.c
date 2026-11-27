/** @file controller.c
 *  @brief Traffic light controller.
 */

/****************************************************************************

The controller walks a phase table and sends events to the traffic light
and display tasks on every state change. A phase with wait_for_button
blocks on the pedestrian button notification after its duration. External
behaviour (state sequence and timings) is identical to the previous
delay-chain implementation.

 ****************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "types.h"
#include "events.h"
#include "externals.h"

static const char *TAG = "controller";

volatile bool button_pressed = false;

TaskHandle_t xHandleController = NULL;
extern TaskHandle_t xHandleButton;

/****************************************************************************
 * Typedefs
 *
 * One phase of the sequence: events to send (EVENT_x_NONE = state
 * unchanged), duration in ms, and whether to wait for a pedestrian
 * button press after the duration.
 ****************************************************************************/
typedef struct
{
    t_event road_event;
    t_event crosswalk_event;
    uint32_t duration_ms;
    bool wait_for_button;
} phase_t;

static const phase_t phases[] =
{
    { EVENT_ROAD_PREPARE,      EVENT_CROSSWALK_NONE,  1000, false },
    { EVENT_ROAD_GO,           EVENT_CROSSWALK_NONE,  5000, true  },
    { EVENT_ROAD_SLOW,         EVENT_CROSSWALK_NONE,  2000, false },
    { EVENT_ROAD_STOP,         EVENT_CROSSWALK_NONE,  500,  false },
    { EVENT_ROAD_NONE,         EVENT_CROSSWALK_WALK,  3000, false },
    { EVENT_ROAD_NONE,         EVENT_CROSSWALK_HURRY, 2000, false },
    { EVENT_ROAD_NONE,         EVENT_CROSSWALK_HALT,  500,  false },
};

/****************************************************************************
 * Function : send_phase()
 *
 * Sends the events of one phase to the tasks involved.
 ****************************************************************************/
static void send_phase(const phase_t *phase)
{
    if (phase->road_event != EVENT_ROAD_NONE)
    {
        send_event(xHandleTrafficLight, phase->road_event);
        send_event(xHandleDisplay, phase->road_event);
        ESP_LOGI(TAG, "road event %d", (int)phase->road_event);
    }
    if (phase->crosswalk_event != EVENT_CROSSWALK_NONE)
    {
        send_event(xHandleTrafficLight2, phase->crosswalk_event);
        send_event(xHandleDisplay, phase->crosswalk_event);
        ESP_LOGI(TAG, "crosswalk event %d", (int)phase->crosswalk_event);
    }
}

/****************************************************************************
 * Function : controller()
 ****************************************************************************/
void controller(void *arg)
{
    ESP_LOGI(TAG, "controller");

    /* initial state */
    send_event(xHandleTrafficLight, EVENT_ROAD_STOP);
    send_event(xHandleTrafficLight2, EVENT_CROSSWALK_HALT);
    send_event(xHandleDisplay, EVENT_ROAD_STOP | EVENT_CROSSWALK_HALT);
    vTaskDelay(5000 / portTICK_PERIOD_MS);

    while (true)
    {
        for (size_t i = 0; i < sizeof(phases) / sizeof(phases[0]); i++)
        {
            send_phase(&phases[i]);

            if (phases[i].duration_ms > 0)
            {
                vTaskDelay(phases[i].duration_ms / portTICK_PERIOD_MS);
            }

            if (phases[i].wait_for_button)
            {
                ulTaskNotifyTake( pdTRUE, portMAX_DELAY);
                button_pressed = false;
                ESP_LOGI(TAG, "Enable crosswalk");
            }
        }

        ESP_LOGI(TAG, "Notify button");
        xTaskNotifyGive(xHandleButton);
    }
}

/****************************************************************************
 * Function : launch_controller()
 ****************************************************************************/
int launch_controller()
{
    esp_err_t ret = xTaskCreate( controller, "Controller", 2048, NULL, 1, &xHandleController );
    configASSERT( xHandleController );

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Task creation failed: %s", esp_err_to_name(ret));
    }

    return 0;
}

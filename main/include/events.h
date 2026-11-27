/** @file events.h
 *  @brief Events and task handles for the traffic light messaging
 *
 *  The controller sends events to the traffic light and display tasks via
 *  task notifications. Events are bitmasks: road events occupy bits 0..3
 *  (shifted by the t_state_machine_A value), crosswalk events occupy
 *  bits 8..10 (shifted by the t_state_machine_B value). Notifications are
 *  sent with eSetBits, so one notification can carry a road and a
 *  crosswalk event at the same time without overwriting each other.
 */
#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "types.h"

#define EVENT_ROAD_MASK      0x000F
#define EVENT_CROSSWALK_MASK 0x0700

typedef enum
{
    EVENT_ROAD_NONE       = 0,
    EVENT_ROAD_STOP       = 1 << STOP,
    EVENT_ROAD_PREPARE    = 1 << PREPARE,
    EVENT_ROAD_GO         = 1 << GO,
    EVENT_ROAD_SLOW       = 1 << SLOW,
    EVENT_CROSSWALK_NONE  = 0,
    EVENT_CROSSWALK_HALT  = 1 << (8 + HALT),
    EVENT_CROSSWALK_WALK  = 1 << (8 + WALK),
    EVENT_CROSSWALK_HURRY = 1 << (8 + HURRY),
} t_event;

/****************************************************************************
 * Task handles of the event receivers, filled in by their launch functions
 ****************************************************************************/
extern TaskHandle_t xHandleTrafficLight;
extern TaskHandle_t xHandleTrafficLight2;
extern TaskHandle_t xHandleDisplay;

/****************************************************************************
 * Function : send_event()
 *
 * Sends an event to a task. eSetBits accumulates events until the
 * receiver takes the notification.
 ****************************************************************************/
static inline void send_event(TaskHandle_t handle, t_event event)
{
    xTaskNotify(handle, (uint32_t)event, eSetBits);
}

/***End of File**************************************************************/

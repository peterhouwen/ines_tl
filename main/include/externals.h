/** @file externals.h
 *  @brief Shared variables
 *
 *  This is the header file for the variables shared between tasks.
 *  button_pressed is set by the button ISR and cleared by the controller
 *  when it starts the crossing; the display shows it as CALL.
 */
#pragma once

#include <stdbool.h>
#include "types.h"


/****************************************************************************
 * External variables
 ****************************************************************************/
extern volatile bool button_pressed;


/***End of File**************************************************************/

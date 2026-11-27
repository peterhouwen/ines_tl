/** @file externals.h
 *  @brief External variables
 * 
 *  This is the header file for the external variables.
 */
#pragma once

#include <stdbool.h>
#include "types.h"


/****************************************************************************
 * Typedefs
 ****************************************************************************/


/****************************************************************************
 * External variables
 ****************************************************************************/
extern volatile t_state_machine_A road;
extern volatile t_state_machine_B crosswalk;
extern volatile bool button_pressed;

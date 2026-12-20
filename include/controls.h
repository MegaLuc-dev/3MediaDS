#ifndef CONTROLS_H
#define CONTROLS_H

#include "app_state.h"

#define DEFAULT_LONG_PRESS_MS 450

void controls_init_defaults(ControlsConfig* cfg);
void controls_update(AppState* app, float dt);

void controls_set_pocket_mode(AppState* app, bool enabled);
void controls_apply_backlight_hook(AppState* app, bool power_off);

const char* controls_action_name(MusicAction action);
const char* controls_action_short_name(MusicAction action);
const char* controls_trigger_name(TriggerId trig);

void controls_cycle_binding(ControlsConfig* cfg, TriggerId trig, bool is_long, int dir);

#endif /* CONTROLS_H */

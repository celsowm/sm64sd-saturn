#pragma once
#include <saturn/scene.h>
void sky_init(const sat_camera3d_t *view);
void sky_update(const sat_camera3d_t *view);
void sky_shutdown(void);

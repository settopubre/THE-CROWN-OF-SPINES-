#include "engine_abi.h"
#include "vector3d.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define HALF_FOV (M_PI / 8.0)

struct Camera {
    Vec3 target;
    Vec3 position;
    float azimuth, polar;
    float distance;
    float min_polar, max_polar;
    float min_distance, max_distance;
    int background_index;
    int dirty;
    
    /* Transition state */
    int transition_active;
    float transition_timer;
    float transition_duration;
    float start_distance;
    float target_distance;
};

static void update_orbit(Camera* cam) {
    double az = cam->azimuth, el = cam->polar, d = cam->distance;
    cam->position = vec3_add(cam->target, vec3_create(d * sin(az) * cos(el),
                                                    d * sin(el), d * cos(az) * cos(el)));
    cam->dirty = 0;
}

Camera* camera_create_orbit(float distance) {
    Camera* cam = (Camera*)calloc(1, sizeof(Camera));
    if (!cam) return NULL;
    cam->min_distance = 0.5f; cam->max_distance = 100.0f;
    cam->distance = distance > 0 ? distance : 15.0f;
    cam->target = vec3_create(0.0, 0.0, 0.0);
    cam->azimuth = 0.0f; cam->polar = (float)(45.0 * M_PI / 180.0);
    cam->max_polar = (float)(89.0 * M_PI / 180.0);
    cam->min_polar = -cam->max_polar;
    update_orbit(cam);
    return cam;
}

void camera_destroy(Camera* cam) { free(cam); }

void camera_switch_mode(Camera* cam, int target_mode, float transition_time) {
    if (!cam || target_mode < 1 || target_mode > 7) return;
    
    cam->transition_active = 1;
    cam->transition_timer = 0.0f;
    cam->transition_duration = transition_time;
    
    cam->start_distance = cam->distance;
    
    /* Pre-calculate target values */
    switch (target_mode) {
        case 1: cam->target_distance = 0.5f; break;
        case 2: cam->target_distance = 8.0f; break;
        case 3: cam->target_distance = 8.0f; break;
        case 4: cam->target_distance = 10.0f; break;
        case 5: cam->target_distance = 5.0f; break;
        case 6: cam->target_distance = 12.0f; break;
        case 7: cam->target_distance = 15.0f; break;
        default: cam->target_distance = 5.0f;
    }
}

static float _cubic_ease(float t) { return t * t * (3.0f - 2.0f * t); }

void camera_update(Camera* cam, float delta_time) {
    if (!cam) return;
    
    if (cam->transition_active) {
        cam->transition_timer += fmaxf(delta_time, 0.0f);
        float t = cam->transition_duration > 0 ? cam->transition_timer / cam->transition_duration : 1.0f;
        if (t >= 1.0f) {
            t = 1.0f;
            cam->transition_active = 0;
        }
        
        float ease = _cubic_ease(t);
        
        cam->distance = cam->start_distance + (cam->target_distance - cam->start_distance) * ease;
        cam->dirty = 1;
    }
    if (cam->dirty) update_orbit(cam);
}

void camera_mouse_drag(Camera* cam, float dx, float dy) {
    if (!cam || cam->transition_active) return;
    cam->azimuth = remainderf(cam->azimuth + dx * 0.01f, (float)(2 * M_PI));
    cam->polar += dy * 0.01f;
    if (cam->polar < cam->min_polar) cam->polar = cam->min_polar;
    if (cam->polar > cam->max_polar) cam->polar = cam->max_polar;
    cam->dirty = 1;
}

void camera_mouse_scroll(Camera* cam, float delta) {
    if (!cam || cam->transition_active) return;
    cam->distance *= powf(0.88f, delta);
    if (cam->distance < cam->min_distance) cam->distance = cam->min_distance;
    if (cam->distance > cam->max_distance) cam->distance = cam->max_distance;
    cam->dirty = 1;
}

Mat4 camera_get_view_matrix(const Camera* cam) {
    if (!cam) return mat4_identity();
    Vec3 offset = vec3_sub(cam->position, cam->target);
    Vec3 up = hypot(offset.x, offset.z) < 1e-9 ? vec3_create(0, 0, 1) : vec3_create(0, 1, 0);
    return mat4_lookat(cam->position, cam->target, up);
}

Mat4 camera_get_projection_matrix(const Camera* cam, float aspect) {
    (void)cam; /* Explicitly silence unused-parameter warning */
    return mat4_perspective(2 * HALF_FOV, aspect > 0 ? aspect : 1.0, 0.05, 1000.0);
}

void camera_frame(Camera* cam, float radius, float aspect) {
    if (!cam || radius <= 0 || aspect <= 0) return;
    double half_fov = atan(tan(HALF_FOV) * fmin(aspect, 1.0));
    float distance = (float)(1.12 * radius / sin(half_fov));
    cam->min_distance = radius * 0.2f;
    cam->max_distance = fmaxf(radius * 60.0f, distance);
    camera_set_distance(cam, distance);
}

void camera_set_target(Camera* cam, Vec3 target) {
    if (cam) {
        cam->target = target;
        cam->dirty = 1;
    }
}

void camera_set_distance(Camera* cam, float distance) { 
    if (cam && isfinite(distance) && distance > 0) {
        cam->distance = distance;
        cam->dirty = 1;
    } 
}

void camera_set_position(Camera* cam, Vec3 pos) { 
    if (cam) {
        Vec3 offset = vec3_sub(pos, cam->target);
        double distance = vec3_length(offset);
        if (!(distance > 0) || !isfinite(distance)) return;
        cam->azimuth = (float)atan2(offset.x, offset.z);
        cam->polar = (float)atan2(offset.y, hypot(offset.x, offset.z));
        cam->distance = (float)distance;
        cam->position = pos;
        cam->transition_active = 0;
        cam->dirty = 0;
    } 
}

int camera_get_background_index(const Camera* cam) { 
    return cam ? cam->background_index : 0; 
}

void camera_cycle_background(Camera* cam) { 
    if (cam) {
        cam->background_index = (cam->background_index + 1) % 3; 
    }
}

#include "wlr-layer-shell.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <string.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <wayland-client.h>
#include <wayland-egl.h>

int width = 1366, height = 768;

typedef struct {
  struct wl_display *display;
  struct wl_registry *registry;
  struct wl_compositor *compositor;
  struct wl_surface *sur;
  struct wl_shm *shm;
  struct zwlr_layer_shell_v1 *zwlr_layer_shell_v1;

  // egl releated vars
  EGLDisplay egl_display;
  EGLConfig egl_config;
  EGLint new_conf;
  EGLContext egl_context;
  EGLSurface egl_surface;
} state;

void buffer_release(void *data, struct wl_buffer *wl_buffer) {
  wl_buffer_destroy(wl_buffer);
}
struct wl_buffer_listener wl_buffer_listener = {.release = buffer_release};

void registry_global(void *data, struct wl_registry *wl_registry, uint32_t name,
                     const char *interface, uint32_t v) {
  state *state = data;
  if (strcmp(interface, wl_compositor_interface.name) == 0) {
    state->compositor =
        wl_registry_bind(state->registry, name, &wl_compositor_interface, 4);
  } else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0) {
    state->zwlr_layer_shell_v1 = wl_registry_bind(
        state->registry, name, &zwlr_layer_shell_v1_interface, 1);
  }
}
void registry_global_remove(void *data, struct wl_registry *wl_registry,
                            uint32_t name) {}
struct wl_registry_listener lisnr = {.global = registry_global,
                                     .global_remove = registry_global_remove};
void draw_frame(state *state) {
  eglMakeCurrent(state->egl_display, state->egl_surface, state->egl_surface,
                 state->egl_context);
  glViewport(0, 0, width, height);
  glClearColor(1.0f, 1.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  glFlush();
  eglSwapBuffers(state->egl_display, state->egl_surface);
  wl_surface_damage(state->sur, 0, 0, width, height);
  wl_surface_commit(state->sur);
}

static void zwlr_layer_surface_configure(
    void *data, struct zwlr_layer_surface_v1 *zwlr_layer_surface_v1,
    uint32_t serial, uint32_t w, uint32_t h) {
  width = w;
  height = h;
  zwlr_layer_surface_v1_ack_configure(zwlr_layer_surface_v1, serial);

  draw_frame(data);
}

struct zwlr_layer_surface_v1_listener zwlr_layer_shell_v1_listener = {
    .configure = zwlr_layer_surface_configure};

int main() {
  state state = {};
  state.display = wl_display_connect(NULL);

  if (state.display == NULL) {
    printf("no display");
  }
  printf("connected.\n");
  state.registry = wl_display_get_registry(state.display);
  wl_registry_add_listener(state.registry, &lisnr, &state);
  wl_display_roundtrip(state.display);
  state.sur = wl_compositor_create_surface(state.compositor);
  struct zwlr_layer_surface_v1 *zwlr_layer_surface_v1 =
      zwlr_layer_shell_v1_get_layer_surface(
          state.zwlr_layer_shell_v1, state.sur, 0,
          ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND, "bg");
  zwlr_layer_surface_v1_set_exclusive_zone(zwlr_layer_surface_v1, -1);
  zwlr_layer_surface_v1_set_anchor(zwlr_layer_surface_v1,
                                   ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
                                       ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT |
                                       ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
                                       ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM);
  zwlr_layer_surface_v1_add_listener(zwlr_layer_surface_v1,
                                     &zwlr_layer_shell_v1_listener, &state);
  wl_surface_commit(state.sur);
  wl_display_roundtrip(state.display);
  // egl stuff
  state.egl_display =
      eglGetPlatformDisplay(EGL_PLATFORM_WAYLAND_KHR, state.display, 0);
  if (state.egl_display == EGL_NO_DISPLAY) {
    printf("No display error");
  }
  eglInitialize(state.egl_display, 0, 0);
  eglBindAPI(EGL_OPENGL_ES_API);
  EGLint arribs[] = {EGL_SURFACE_TYPE,
                     EGL_WINDOW_BIT,
                     EGL_RENDERABLE_TYPE,
                     EGL_OPENGL_ES_BIT,
                     EGL_RED_SIZE,
                     8,
                     EGL_GREEN_SIZE,
                     8,
                     EGL_BLUE_SIZE,
                     8,
                     EGL_ALPHA_SIZE,
                     8,
                     EGL_NONE};
  eglChooseConfig(state.egl_display, arribs, &state.egl_config, 1,
                  &state.new_conf);
  if (state.new_conf == 0) {
    printf("No config.");
  }
  EGLint ctx_attri[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
  struct wl_egl_window *egl_window =
      wl_egl_window_create(state.sur, width, height);
  if (egl_window == 0) {
    printf("No window");
  }
  state.egl_context = eglCreateContext(state.egl_display, state.egl_config,
                                       EGL_NO_CONTEXT, ctx_attri);
  if (state.egl_context == EGL_NO_CONTEXT) {
    printf("No context.");
  }
  state.egl_surface = eglCreatePlatformWindowSurface(
      state.egl_display, state.egl_config, egl_window, 0);
  if (state.egl_surface == EGL_NO_SURFACE) {
    printf("No surface.");
  }
  eglMakeCurrent(state.egl_display, state.egl_surface, state.egl_surface,
                 state.egl_context);
  while (wl_display_dispatch(state.display)) {
    /* This space deliberately left blank */
  }
  return 0;
}

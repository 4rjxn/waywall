#include "wlr-layer-shell.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <mpv/client.h>
#include <mpv/render.h>
#include <mpv/render_gl.h>
#include <stdio.h>
#include <string.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <wayland-client.h>
#include <wayland-egl.h>

typedef struct {
  int width;
  int height;
  struct wl_display *display;
  struct wl_registry *registry;
  struct wl_compositor *compositor;
  struct wl_surface *sur;
  struct wl_shm *shm;
  struct wl_egl_window *egl_window;
  struct zwlr_layer_shell_v1 *zwlr_layer_shell_v1;

  // egl releated vars
  EGLDisplay egl_display;
  EGLConfig egl_config;
  EGLint new_conf;
  EGLContext egl_context;
  EGLSurface egl_surface;

  // mpv
  mpv_handle *mpv;
  mpv_render_context *mpv_render;
} state;

static void *get_proc_address(void *ctx, const char *name) {
  return (void *)eglGetProcAddress(name);
}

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
  printf("return");
  if (!state->mpv_render) {
    printf("return");
    return;
  }
  eglMakeCurrent(state->egl_display, state->egl_surface, state->egl_surface,
                 state->egl_context);
  glViewport(0, 0, state->width, state->height);
  glClearColor(1.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  glFlush();
  mpv_opengl_fbo fbo = {
      .fbo = 0,
      .h = state->height,
      .w = state->width,
  };
  int flip_y = 0;
  mpv_render_param render_params[] = {{MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
                                      {MPV_RENDER_PARAM_FLIP_Y, &flip_y},
                                      {0}};
  int err = mpv_render_context_render(state->mpv_render, render_params);
  if (err < 0) {
    printf("mpv render failed.\n");
  }

  // glClearColor(1.0f, 1.0f, 0.0f, 1.0f);
  // glClear(GL_COLOR_BUFFER_BIT);
  // glFlush();
  eglSwapBuffers(state->egl_display, state->egl_surface);
  wl_surface_damage(state->sur, 0, 0, state->width, state->height);
  wl_surface_commit(state->sur);
}

static void zwlr_layer_surface_configure(
    void *data, struct zwlr_layer_surface_v1 *zwlr_layer_surface_v1,
    uint32_t serial, uint32_t w, uint32_t h) {
  state *state = data;
  state->width = w ? w : 1920;
  state->height = h ? h : 1080;
  zwlr_layer_surface_v1_ack_configure(zwlr_layer_surface_v1, serial);
  if (state->egl_surface != EGL_NO_SURFACE) {
    eglDestroySurface(state->egl_display, state->egl_surface);
  }
  state->egl_surface = eglCreatePlatformWindowSurface(
      state->egl_display, state->egl_config, state->egl_window, 0);
  if (state->egl_surface == EGL_NO_SURFACE) {
    printf("No surface.");
  }

  draw_frame(data);
}

struct zwlr_layer_surface_v1_listener zwlr_layer_shell_v1_listener = {
    .configure = zwlr_layer_surface_configure};

static void mpv_update(void *ctx) {
  struct client_state *state = ctx;
  fprintf(stderr, "UPDATE CALLBACK FIRED! New frame or redraw needed → calling "
                  "draw_video\n");
  draw_frame(ctx);
}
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
  state.egl_window = wl_egl_window_create(state.sur, state.width, state.height);
  if (state.egl_window == 0) {
    printf("No window");
  }
  state.egl_context = eglCreateContext(state.egl_display, state.egl_config,
                                       EGL_NO_CONTEXT, ctx_attri);
  if (state.egl_context == EGL_NO_CONTEXT) {
    printf("No context.");
  }
  state.egl_surface = eglCreatePlatformWindowSurface(
      state.egl_display, state.egl_config, state.egl_window, 0);
  if (state.egl_surface == EGL_NO_SURFACE) {
    printf("No surface.");
  }
  eglMakeCurrent(state.egl_display, state.egl_surface, state.egl_surface,
                 state.egl_context);
  state.mpv = mpv_create();
  if (!state.mpv) {
    printf("Mpv failed.\n");
  }
  mpv_set_option_string(state.mpv, "hwdec",
                        "auto"); // or "auto-safe" if unsure
  mpv_set_option_string(state.mpv, "vo", "null");
  mpv_set_option_string(state.mpv, "gpu-context",
                        "wayland"); // Tell mpv we're on Wayland
  mpv_set_option_string(state.mpv, "opengl-es", "yes"); // Explicit GLES
  mpv_set_option_string(state.mpv, "loop", "inf");
  mpv_set_option_string(state.mpv, "msg-level",
                        "all=info,vo/gpu=debug,vd=debug");
  if (mpv_initialize(state.mpv) < 0) {
    printf("Mpv init error.");
  }
  printf("Mpv init error.");
  const char *cmd[] = {"loadfile",
                       "/home/arjun/Projects/way_client/livpaper.mp4", NULL};
  if (mpv_command_async(state.mpv, 0, cmd)) {
    printf("load rror");
  }
  mpv_opengl_init_params gl_init_params = {
      .get_proc_address = get_proc_address,
      .get_proc_address_ctx = 0,
  };
  mpv_render_param params[] = {
      {MPV_RENDER_PARAM_API_TYPE, MPV_RENDER_API_TYPE_OPENGL},
      {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl_init_params},
      {0}};

  if (mpv_render_context_create(&state.mpv_render, state.mpv, params)) {
    printf("Mpv context error.");
  }
  mpv_render_context_set_update_callback(state.mpv_render, mpv_update, &state);

  while (wl_display_dispatch(state.display)) {
    /* This space deliberately left blank */
  }
  return 0;
}

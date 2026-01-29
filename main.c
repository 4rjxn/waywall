#include "wlr-layer-shell.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <wayland-client.h>
#include <wayland-egl.h>

int width = 1366, height = 768;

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

static void rName(char *buf) {
  buf[0] = '/';
  for (int i = 1; i <= 6; i++) {
    buf[i] = (rand() & 23 + 97);
  }
  buf[7] = 0;
}

static int create_shm_file(void) {
  int retries = 100;
  do {
    char name[8];
    rName(name);
    --retries;
    int fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd >= 0) {
      shm_unlink(name);
      return fd;
    }
  } while (retries > 0 && errno == EEXIST);
  return -1;
}

int allocate_shm_file(size_t size) {
  int fd = create_shm_file();
  if (fd < 0)
    return -1;
  int ret;
  do {
    ret = ftruncate(fd, size);
  } while (ret < 0 && errno == EINTR);
  if (ret < 0) {
    close(fd);
    return -1;
  }
  return fd;
}

void buffer_release(void *data, struct wl_buffer *wl_buffer) {
  wl_buffer_destroy(wl_buffer);
}
struct wl_buffer_listener wl_buffer_listener = {.release = buffer_release};

void registry_global(void *data, struct wl_registry *wl_registry, uint32_t name,
                     const char *interface, uint32_t v) {
  if (strcmp(interface, wl_compositor_interface.name) == 0) {
    compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 4);
  } else if (strcmp(interface, wl_shm_interface.name) == 0) {
    shm = wl_registry_bind(wl_registry, name, &wl_shm_interface, 1);
  } else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0) {
    zwlr_layer_shell_v1 =
        wl_registry_bind(registry, name, &zwlr_layer_shell_v1_interface, 1);
  }
}
void registry_global_remove(void *data, struct wl_registry *wl_registry,
                            uint32_t name) {}
struct wl_registry_listener lisnr = {.global = registry_global,
                                     .global_remove = registry_global_remove};
void draw_frame() {
  eglMakeCurrent(egl_display, egl_surface, egl_surface, egl_context);
  glViewport(0, 0, width, height);
  glClearColor(1.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  eglSwapBuffers(egl_display, egl_surface);
  wl_surface_damage(sur, 0, 0, width, height);
  wl_surface_commit(sur);
}

static void zwlr_layer_surface_configure(
    void *data, struct zwlr_layer_surface_v1 *zwlr_layer_surface_v1,
    uint32_t serial, uint32_t w, uint32_t h) {
  // width = w;
  // height = h;
  zwlr_layer_surface_v1_ack_configure(zwlr_layer_surface_v1, serial);

  draw_frame();
}

struct zwlr_layer_surface_v1_listener zwlr_layer_shell_v1_listener = {
    .configure = zwlr_layer_surface_configure};

int main() {
  display = wl_display_connect(NULL);

  if (display == NULL) {
    printf("no display");
  }
  printf("connected.\n");
  registry = wl_display_get_registry(display);
  wl_registry_add_listener(registry, &lisnr, 0);
  wl_display_roundtrip(display);
  sur = wl_compositor_create_surface(compositor);
  struct zwlr_layer_surface_v1 *zwlr_layer_surface_v1 =
      zwlr_layer_shell_v1_get_layer_surface(
          zwlr_layer_shell_v1, sur, 0, ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND,
          "bg");
  zwlr_layer_surface_v1_set_exclusive_zone(zwlr_layer_surface_v1, -1);
  zwlr_layer_surface_v1_set_anchor(zwlr_layer_surface_v1,
                                   ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
                                       ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT |
                                       ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
                                       ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM);
  zwlr_layer_surface_v1_add_listener(zwlr_layer_surface_v1,
                                     &zwlr_layer_shell_v1_listener, 0);
  wl_surface_commit(sur);
  wl_display_roundtrip(display);
  // egl stuff
  egl_display = eglGetPlatformDisplay(EGL_PLATFORM_WAYLAND_KHR, display, 0);
  eglInitialize(egl_display, 0, 0);
  eglBindAPI(EGL_OPENGL_ES_API);
  EGLint arribs[] = {EGL_SURFACE_TYPE,    EGL_WINDOW_BIT,
                     EGL_RENDERABLE_TYPE, EGL_OPENGL_ES_BIT,
                     EGL_RED_SIZE,        8,
                     EGL_GREEN_SIZE,      8,
                     EGL_BLUE_SIZE,       8,
                     EGL_ALPHA_SIZE,      8};
  eglChooseConfig(egl_display, arribs, &egl_config, 1, &new_conf);
  EGLint ctx_attri[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
  egl_context =
      eglCreateContext(egl_display, egl_config, EGL_NO_CONTEXT, ctx_attri);
  egl_surface = eglCreatePlatformWindowSurface(egl_display, egl_config, sur, 0);
  draw_frame();
  while (wl_display_dispatch(display)) {
    /* This space deliberately left blank */
  }
  return 0;
}

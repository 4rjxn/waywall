#include "wlr-layer-shell.h"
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

int width = 1366, height = 768;

struct wl_display *display;
struct wl_registry *registry;
struct wl_compositor *compositor;
struct wl_surface *sur;
struct wl_shm *shm;
struct zwlr_layer_shell_v1 *zwlr_layer_shell_v1;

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
static struct wl_buffer *draw_frame() {
  int stride = width * 4;
  int size = stride * height;

  int fd = allocate_shm_file(size);
  if (fd == -1) {
    return NULL;
  }

  uint32_t *data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (data == MAP_FAILED) {
    close(fd);
    return NULL;
  }

  struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
  struct wl_buffer *buffer = wl_shm_pool_create_buffer(
      pool, 0, width, height, stride, WL_SHM_FORMAT_XRGB8888);
  wl_shm_pool_destroy(pool);
  close(fd);

  /* Draw checkerboxed background */
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      data[y * width + x] = 0xFFFFFFFF;
      // if ((x + y / 8 * 8) % 16 < 8)
      //   data[y * width + x] = 0xFF666666;
      // else
      //   data[y * width + x] = 0xFFEEEEEE;
    }
  }

  munmap(data, size);
  wl_buffer_add_listener(buffer, &wl_buffer_listener, NULL);
  return buffer;
}

static void zwlr_layer_surface_configure(
    void *data, struct zwlr_layer_surface_v1 *zwlr_layer_surface_v1,
    uint32_t serial, uint32_t w, uint32_t h) {
  width = w;
  height = h;
  zwlr_layer_surface_v1_ack_configure(zwlr_layer_surface_v1, serial);

  struct wl_buffer *buffer = draw_frame();
  wl_surface_attach(sur, buffer, 0, 0);
  wl_surface_commit(sur);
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
  zwlr_layer_surface_v1_add_listener(zwlr_layer_surface_v1,
                                     &zwlr_layer_shell_v1_listener, 0);
  zwlr_layer_surface_v1_set_exclusive_zone(zwlr_layer_surface_v1, -1);
  zwlr_layer_surface_v1_set_anchor(zwlr_layer_surface_v1,
                                   ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
                                       ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT |
                                       ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
                                       ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM);
  wl_surface_commit(sur);
  while (wl_display_dispatch(display)) {
    /* This space deliberately left blank */
  }
  return 0;
}

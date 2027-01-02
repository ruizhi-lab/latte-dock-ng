#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wayland-client.h>
#include "fake-input-client-protocol.h"

static struct org_kde_kwin_fake_input *fake = NULL;
static struct wl_display *display = NULL;

static void registry_handler(void *data, struct wl_registry *registry, uint32_t id,
                             const char *interface, uint32_t version)
{
    (void)data; (void)version;
    if (strcmp(interface, org_kde_kwin_fake_input_interface.name) == 0) {
        fake = wl_registry_bind(registry, id, &org_kde_kwin_fake_input_interface, 3);
    }
}
static void registry_remove(void *data, struct wl_registry *registry, uint32_t id)
{
    (void)data; (void)registry; (void)id;
}
static const struct wl_registry_listener registry_listener = {registry_handler, registry_remove};

static void move_abs(double x, double y)
{
    org_kde_kwin_fake_input_pointer_motion_absolute(fake, wl_fixed_from_double(x), wl_fixed_from_double(y));
    wl_display_roundtrip(display);
}

static void button(uint32_t btn, uint32_t pressed)
{
    org_kde_kwin_fake_input_button(fake, btn, pressed);
    wl_display_roundtrip(display);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: inputsimfakepointer <wayland_socket_path> [move x y | click x y btn | drag x0 y0 x1 y1 | wheel x y delta]\n");
        return 2;
    }
    display = wl_display_connect(argv[1]);
    if (!display) {
        fprintf(stderr, "cannot connect wayland socket %s\n", argv[1]);
        return 1;
    }
    struct wl_registry *reg = wl_display_get_registry(display);
    wl_registry_add_listener(reg, &registry_listener, NULL);
    wl_display_roundtrip(display);
    if (!fake) {
        fprintf(stderr, "no fake_input global on this compositor\n");
        return 3;
    }
    org_kde_kwin_fake_input_authenticate(fake, "LatteInputSimulation", "isolated nested KWin input contract test");
    wl_display_roundtrip(display);

    if (argc >= 5 && strcmp(argv[2], "move") == 0) {
        move_abs(atof(argv[3]), atof(argv[4]));
    } else if (argc >= 6 && strcmp(argv[2], "click") == 0) {
        move_abs(atof(argv[3]), atof(argv[4]));
        usleep(60000);
        button(atoi(argv[5]), 1);
        usleep(70000);
        button(atoi(argv[5]), 0);
    } else if (argc >= 7 && strcmp(argv[2], "drag") == 0) {
        const double x0 = atof(argv[3]), y0 = atof(argv[4]), x1 = atof(argv[5]), y1 = atof(argv[6]);
        move_abs(x0, y0);
        usleep(80000);
        button(272, 1);
        usleep(120000);
        for (int i = 1; i <= 30; ++i) {
            move_abs(x0 + (x1 - x0) * i / 30, y0 + (y1 - y0) * i / 30);
            usleep(20000);
        }
        usleep(100000);
        button(272, 0);
    } else if (argc >= 6 && strcmp(argv[2], "wheel") == 0) {
        move_abs(atof(argv[3]), atof(argv[4]));
        usleep(60000);
        org_kde_kwin_fake_input_axis(fake, 0, wl_fixed_from_double(atof(argv[5])));
        wl_display_roundtrip(display);
    } else if (argc >= 3 && strcmp(argv[2], "server") == 0) {
        printf("READY\n");
        fflush(stdout);
        char line[256];
        while (fgets(line, sizeof(line), stdin)) {
            char cmd[32];
            double a = 0, b = 0;
            int btn = 0;
            if (sscanf(line, "%31s", cmd) != 1) continue;
            if (strcmp(cmd, "quit") == 0) break;
            if (strcmp(cmd, "move") == 0 && sscanf(line + 4, "%lf %lf", &a, &b) == 2) {
                move_abs(a, b);
            } else if (strcmp(cmd, "press") == 0 && sscanf(line + 5, "%d", &btn) == 1) {
                button((uint32_t)btn, 1);
            } else if (strcmp(cmd, "release") == 0 && sscanf(line + 7, "%d", &btn) == 1) {
                button((uint32_t)btn, 0);
            } else if (strcmp(cmd, "wheel") == 0 && sscanf(line + 5, "%lf", &a) == 1) {
                org_kde_kwin_fake_input_axis(fake, 0, wl_fixed_from_double(a));
                wl_display_roundtrip(display);
            }
            printf("OK\n");
            fflush(stdout);
            if (wl_display_get_error(display) != 0) {
                return 4;
            }
        }
    }

    if (fake) {
        org_kde_kwin_fake_input_destroy(fake);
    }
    wl_display_disconnect(display);
    return 0;
}

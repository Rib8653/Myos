/* Bounce: balls bouncing around a window. Click to add a ball, press Space
 * to pause, C to clear. Shows a window, animation and mouse input. */
#include "ribos.h"

#define W 420
#define H 300
#define MAX_BALLS 40

typedef struct { int x, y, dx, dy, r; uint32_t color; } ball_t;
static ball_t balls[MAX_BALLS];
static int nballs;

static void add_ball(int x, int y)
{
    if (nballs == MAX_BALLS)
        return;
    static const uint32_t colors[] = { RED, GREEN, BLUE, YELLOW, RGB(230, 120, 30), RGB(160, 60, 200) };
    ball_t *b = &balls[nballs++];
    b->x = x * 16;
    b->y = y * 16;
    b->dx = (int)(random32() % 120) - 60;
    b->dy = (int)(random32() % 120) - 60;
    b->r = 8 + (int)(random32() % 14);
    b->color = colors[random32() % 6];
}

static void step(void)
{
    for (int i = 0; i < nballs; i++) {
        ball_t *b = &balls[i];
        b->dy += 3;                                     /* gravity */
        b->x += b->dx;
        b->y += b->dy;
        if (b->x < b->r * 16) { b->x = b->r * 16; b->dx = -b->dx; }
        if (b->x > (W - b->r) * 16) { b->x = (W - b->r) * 16; b->dx = -b->dx; }
        if (b->y < b->r * 16) { b->y = b->r * 16; b->dy = -b->dy; }
        if (b->y > (H - 24 - b->r) * 16) { b->y = (H - 24 - b->r) * 16; b->dy = -b->dy * 9 / 10; }
    }
}

static void draw(window *w, bool paused)
{
    for (int y = 0; y < H - 24; y++)
        fill_rect(w, 0, y, W, 1, RGB(200 - y / 4, 220 - y / 6, 255));
    for (int i = 0; i < nballs; i++) {
        ball_t *b = &balls[i];
        fill_circle(w, b->x / 16 + 3, b->y / 16 + 3, b->r, RGB(150, 160, 190));
        fill_circle(w, b->x / 16, b->y / 16, b->r, b->color);
        fill_circle(w, b->x / 16 - b->r / 3, b->y / 16 - b->r / 3, b->r / 4, WHITE);
    }
    fill_rect(w, 0, H - 24, W, 24, SILVER);
    char status[80];
    snprintf(status, sizeof status, "%d ball%s  -  click: add   space: %s   C: clear", nballs, nballs == 1 ? "" : "s",
             paused ? "go" : "pause");
    draw_text(w, 8, H - 20, status, BLACK);
    window_show(w);
}

int main(void)
{
    window *w = window_open("Bounce", W, H);
    if (!w)
        return 1;
    for (int i = 0; i < 3; i++)
        add_ball(60 + i * 120, 60);
    bool paused = false;
    unsigned next = time_ms();
    for (;;) {
        ribos_event_t e;
        int wait = (int)(next - time_ms());
        if (wait < 0)
            wait = 0;
        if (wait_event(&e, paused ? -1 : wait)) {
            if (e.type == RIBOS_EV_CLOSE || (e.type == RIBOS_EV_KEY && e.key == RIBOS_KEY_ESC))
                break;
            if (e.type == RIBOS_EV_MOUSE_DOWN)
                add_ball(e.x, e.y);
            if (e.type == RIBOS_EV_KEY && e.key == ' ')
                paused = !paused;
            if (e.type == RIBOS_EV_KEY && (e.key == 'c' || e.key == 'C'))
                nballs = 0;
            draw(w, paused);
            continue;
        }
        next += 33;                                     /* about 30 frames a second */
        step();
        draw(w, paused);
    }
    window_close(w);
    return 0;
}

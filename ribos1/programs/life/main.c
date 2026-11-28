/* Life: John Conway's Game of Life. Click cells to switch them on or off,
 * Space starts and stops, N takes one step, R fills the board at random and
 * C clears it. */
#include "ribos.h"

#define COLS 64
#define ROWS 40
#define CELL 8
#define BAR 24

static uint8_t grid[ROWS][COLS], next_grid[ROWS][COLS];
static int generation;

static int neighbours(int r, int c)
{
    int n = 0;
    for (int dr = -1; dr <= 1; dr++)
        for (int dc = -1; dc <= 1; dc++)
            if (dr || dc)
                n += grid[(r + dr + ROWS) % ROWS][(c + dc + COLS) % COLS];
    return n;
}

static void step(void)
{
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            int n = neighbours(r, c);
            next_grid[r][c] = n == 3 || (n == 2 && grid[r][c]);
        }
    memcpy(grid, next_grid, sizeof grid);
    generation++;
}

static void randomize(void)
{
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            grid[r][c] = random32() % 4 == 0;
    generation = 0;
}

static void draw(window *w, bool running)
{
    int alive = 0;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            alive += grid[r][c];
            uint32_t color = grid[r][c] ? RGB(20, 120, 40) : RGB(235, 245, 235);
            fill_rect(w, c * CELL, r * CELL, CELL - 1, CELL - 1, color);
            fill_rect(w, c * CELL + CELL - 1, r * CELL, 1, CELL, RGB(210, 225, 210));
            fill_rect(w, c * CELL, r * CELL + CELL - 1, CELL, 1, RGB(210, 225, 210));
        }
    fill_rect(w, 0, ROWS * CELL, COLS * CELL, BAR, SILVER);
    char status[100];
    snprintf(status, sizeof status, "Generation %d, %d alive   %s  N R C", generation, alive,
             running ? "[space: stop]" : "[space: run]");
    draw_text(w, 6, ROWS * CELL + 4, status, BLACK);
    window_show(w);
}

int main(void)
{
    window *w = window_open("Life", COLS * CELL, ROWS * CELL + BAR);
    if (!w)
        return 1;
    /* a glider gun to start with */
    static const char *const gun[] = {
        "........................O...........",
        "......................O.O...........",
        "............OO......OO............OO",
        "...........O...O....OO............OO",
        "OO........O.....O...OO..............",
        "OO........O...O.OO....O.O...........",
        "..........O.....O.......O...........",
        "...........O...O....................",
        "............OO......................",
    };
    for (int r = 0; r < 9; r++)
        for (int c = 0; gun[r][c]; c++)
            grid[r + 2][c + 2] = gun[r][c] == 'O';
    bool running = true;
    draw(w, running);
    for (;;) {
        ribos_event_t e;
        if (wait_event(&e, running ? 80 : -1)) {
            if (e.type == RIBOS_EV_CLOSE || (e.type == RIBOS_EV_KEY && e.key == RIBOS_KEY_ESC))
                break;
            if (e.type == RIBOS_EV_MOUSE_DOWN && e.y < ROWS * CELL) {
                int r = e.y / CELL, c = e.x / CELL;
                grid[r][c] ^= 1;
            }
            if (e.type == RIBOS_EV_KEY) {
                switch (tolower(e.key)) {
                case ' ': running = !running; break;
                case 'n': step(); break;
                case 'r': randomize(); break;
                case 'c': memset(grid, 0, sizeof grid); generation = 0; break;
                }
            }
        } else {
            step();
        }
        draw(w, running);
    }
    window_close(w);
    return 0;
}

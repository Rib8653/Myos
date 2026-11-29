/* RibOS - Help: a list of topics and the text of the one chosen. */
#include "apps.h"

static const struct { const char *title; const char *text; } topics[] = {
    { "Welcome to RibOS 10",
      "RibOS is a small operating system written from scratch: its own kernel, memory manager, drivers, "
      "network stack and windowing system, for arm64 and x86 computers.\n\n"
      "RibOS 10 brings a flat look with a dark taskbar and a search box; a Start menu with tiles; a lock "
      "screen; a new Setup; drivers the kernel loads from .sys files; and Windows programs made for x64 "
      "PCs as well as for ARM64.\n\n"
      "Choose a topic on the left to find out more." },
    { "What is new in RibOS 10",
      "The look: flat windows with a thin border; close turns red under the pointer. Drag a window's edge "
      "from just outside it to change its size. The taskbar is dark, with a line under each running "
      "program.\n\n"
      "Start: the rail on the left has your account, Documents, Pictures, Settings and Power (Sign out, Shut "
      "down). The middle lists programs, with All apps; the tiles on the right open favourites. Type in the "
      "search box on the taskbar to find a program, a sample or a document; Enter opens the first.\n\n"
      "Signing in: RibOS starts on a lock screen with the time. Press a key or click, then type your "
      "password.\n\n"
      "Setup: install RibOS from the CD in the RibOS Setup window. After the restart it asks for your time "
      "zone, your name and password, a picture and the PC's name.\n\n"
      "Drivers: the kernel loads the drivers in C:\\Windows\\System32\\drivers (.sys files, PE files like "
      "Windows drivers) when it starts. The network card's driver is one: type DRIVERQUERY in the Command "
      "Prompt to see them.\n\n"
      "x64 programs: Windows programs made for x64 PCs run too, through RibOS's x64 interpreter (ribx64.dll), "
      "more slowly than ARM64 ones. Try Start > All apps > Windows Samples (x64). Type WINVER or SYSTEMINFO "
      "for two of RibOS's own Windows programs.\n\n"
      "Snap and Peek from RibOS 7 are still here. Aero: window frames and the taskbar are frosted glass. Drag a window to the top of the screen to "
      "fill the screen, or to the left or right edge to fill half of it (Snap). Rest the pointer on a "
      "program's taskbar button to see its window; rest it on the strip at the far right of the taskbar to "
      "see through all the windows (Peek), and click the strip to show the desktop.\n\n"
      "The Start menu: type to search for a program or a recent document, and press Enter to open the first "
      "one found.\n\n"
      "Internet Explorer opens web pages over HTTP and HTTPS. HTTPS pages are encrypted, but RibOS does not "
      "check the site's certificate, so it cannot tell you who you are really talking to. Files that are "
      "not pages are saved in Documents\\Downloads.\n\n"
      "Windows programs: RibOS loads Windows programs (.exe) made for ARM64, with its own DLLs in "
      "C:\\Windows\\System32 (kernel32, user32, gdi32, msvcrt, advapi32, ws2_32, comctl32, comdlg32, winmm). "
      "Try the ones in Start > All Programs > Windows Samples, or REGEDIT. Programs made for 32-bit x86 PCs "
      "cannot run.\n\n"
      "Processors: RibOS uses every processor the computer has (up to 8) to run programs at the same time. "
      "System Information shows how many are running.\n\n"
      "More programs: Settings, Calendar, Media Player (with an Intel HD Audio sound card), Blocks, Sudoku "
      "and the App Catalog, which lists every program and pins them to the taskbar. Notepad opens each "
      "document in a tab: Ctrl+N for a new one, Ctrl+W to close it." },
    { "The Start button and the taskbar",
      "Click Start, in the bottom left corner, to open the Start menu. Programs lists everything you can run; "
      "Documents lists the files you opened lately; Settings opens Control Panel; Find looks for files; "
      "Run starts a program or opens a file by name; Shut Down ends your session.\n\n"
      "Every open window has a button on the taskbar. Click a button to switch to that window, or to "
      "minimize it if it is already in front. Right-click a button for the window's menu, or an empty part "
      "of the taskbar to cascade or tile your windows.\n\n"
      "The clock sits at the right; rest the pointer on it to see the date, and double-click it to change "
      "the time zone. The little computers next to it show whether the network is connected." },
    { "Working with windows",
      "Drag a window by its title bar to move it, or drag its border to change its size.\n\n"
      "The three buttons at the right of the title bar minimize the window to the taskbar, maximize it to "
      "fill the screen (or restore it), and close it. Double-clicking a title bar also maximizes and "
      "restores.\n\n"
      "Click the small icon at the left of a title bar, or press Alt+Space, for the window's menu." },
    { "Files, folders and the Trash",
      "File names can be long and can have spaces, like \"Letter to Sam.txt\". Folders keep files "
      "together; Documents is a good place for your own.\n\n"
      "Deleting a file sends it to the Trash on the desktop, where it waits until you empty the Trash. "
      "Open the Trash to bring something back: select it and choose Restore.\n\n"
      "Things you keep in the Desktop folder appear on the desktop itself. Right-click the desktop to make "
      "a new folder or text document there." },
    { "Explorer",
      "Double-click Computer on the desktop to see your disk, then the folders on it. Double-click a folder "
      "to open it, or Backspace to go back up.\n\n"
      "Explorer (on Start > Programs) shows all your folders in a tree on the left. The View menu and the "
      "buttons on the toolbar switch between large icons, small icons, a list and details.\n\n"
      "Select several items with Ctrl+click or Shift+click. Cut, Copy and Paste move and copy them between "
      "folders; F2 renames, Delete sends to the Trash, and right-click shows what you can do with an item." },
    { "Changing settings",
      "Open Control Panel from Start > Settings.\n\n"
      "Display changes the desktop pattern or wallpaper, the screen saver and the colours of windows. You "
      "can also right-click the desktop and choose Properties.\n\n"
      "Mouse swaps the buttons for left-handed use and sets how fast to double-click. Date/Time shows a "
      "calendar and sets your time zone. Taskbar shows or hides the clock.\n\n"
      "Settings are saved in RIBOS.INI." },
    { "Keyboard shortcuts",
      "Logo key (Command on a Mac), or Ctrl+Esc: open the Start menu.\n"
      "Alt+Tab: switch between windows (hold Alt, press Tab again to move on).\n"
      "Alt+F4: close the window, or shut down from the desktop.\n"
      "Alt+Space: the window's menu.\n"
      "F10, or Alt and a letter: the menu bar.\n"
      "F2: rename.   Delete: send to the Trash.   F5: refresh.\n"
      "Ctrl+X, Ctrl+C, Ctrl+V: cut, copy and paste files in Explorer.\n"
      "Menu key: the right-click menu." },
    { "The Command Prompt",
      "The Command Prompt (Start > Programs) takes typed commands. Type HELP for the full list.\n\n"
      "DIR lists files, CD changes folder, MD makes one and RD removes one. TYPE shows a text file, and "
      "COPY, REN and DEL work on files. Put names with spaces in quotes.\n\n"
      "Network commands: IPCONFIG, PING and NSLOOKUP. START opens a program or a file." },
    { "Networking",
      "RibOS finds a wired network card when it starts and asks the network for an address (DHCP). The "
      "Network program shows the address and can ping other computers; so can PING in the Command "
      "Prompt." },
    { "Keeping your files",
      "RibOS keeps files in memory. To keep them when you turn the computer off, give it a disk formatted "
      "for RibFS: in the Command Prompt type FORMAT once. After that every change is saved to the disk "
      "straight away.\n\n"
      "In UTM, add an empty disk to the virtual machine (VirtIO, a few megabytes is plenty)." },
    { "Games",
      "Start > Programs > Accessories > Games has three games.\n\n"
      "Patience: build the four foundations from Ace to King. Drag cards between piles, and double-click a "
      "card to send it up to a foundation.\n\n"
      "Mines: uncover every square that doesn't hide a mine. The numbers tell you how many mines touch a "
      "square; right-click to plant a flag.\n\n"
      "Reversi: trap the computer's discs between yours to turn them over." },
};
#define NTOPICS ((int)ARRAY_SIZE(topics))
#define LIST_W 210

typedef struct { int sel, scroll; } help_t;

static int text_lines(const char *text, int width, int *starts, int *lens, int max)
{
    int n = 0, pos = 0, len = strlen(text);
    while (pos < len && n < max) {
        int end = pos, space = -1;
        while (end < len && text[end] != '\n' && gfx_text_width_n(text + pos, end - pos + 1) <= width) {
            if (text[end] == ' ')
                space = end;
            end++;
        }
        if (end < len && text[end] != '\n' && space > pos)
            end = space;
        starts[n] = pos;
        lens[n] = end - pos;
        n++;
        pos = end;
        if (pos < len && (text[pos] == '\n' || text[pos] == ' '))
            pos++;
    }
    return n;
}

static void paint(window_t *w)
{
    help_t *h = w->data;
    gfx_fill(0, 0, w->cw, w->ch, theme.face);
    ui_sunken(4, 4, LIST_W, w->ch - 8, theme.window);
    for (int i = 0; i < NTOPICS; i++) {
        int y = 8 + i * 20;
        bool on = i == h->sel;
        icon_draw_small(on ? ICON_README : ICON_HELP, 10, y + 1);
        gfx_set_view(w->cx + 28, w->cy + y, LIST_W - 30, 20);
        int tw = gfx_text_width(topics[i].title);
        if (on)
            gfx_fill(0, 0, MIN(tw + 4, LIST_W - 30), 18, theme.highlight);
        gfx_text(2, 1, topics[i].title, on ? theme.highlight_text : theme.window_text, COL_NONE);
        gfx_set_view(w->cx, w->cy, w->cw, w->ch);
    }
    int tx = LIST_W + 10, tw = w->cw - tx - 4;
    ui_sunken(tx, 4, tw, w->ch - 8, 0xFFFFF0);
    gfx_set_view(w->cx + tx + 2, w->cy + 6, tw - 4, w->ch - 12);
    gfx_text_bold(10, 6, topics[h->sel].title, COL_NAVY);
    gfx_hline(10, 26, tw - 24, COL_NAVY);
    static int starts[200], lens[200];
    int n = text_lines(topics[h->sel].text, tw - 28, starts, lens, 200);
    for (int i = 0; i < n; i++)
        gfx_text_n(10, 34 + i * 17, topics[h->sel].text + starts[i], lens[i], COL_BLACK, COL_NONE);
    gfx_set_view(w->cx, w->cy, w->cw, w->ch);
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    help_t *h = w->data;
    (void)buttons;
    if (ev != EV_DOWN && ev != EV_DBLCLICK)
        return;
    if (x < LIST_W + 4) {
        int i = (y - 8) / 20;
        if (i >= 0 && i < NTOPICS) {
            h->sel = i;
            wm_invalidate();
        }
    }
}

static void key(window_t *w, int k, int mods)
{
    help_t *h = w->data;
    (void)mods;
    if (k == KEY_UP && h->sel > 0) h->sel--;
    if (k == KEY_DOWN && h->sel < NTOPICS - 1) h->sel++;
    if (k == KEY_ESC) wm_close(w);
    wm_invalidate();
}

static void destroy(window_t *w) { kfree(w->data); }

window_t *help_launch(const char *arg)
{
    window_t *w = wm_create("RibOS Help", ICON_HELP);
    if (!w)
        return NULL;
    help_t *h = kzalloc(sizeof *h);
    w->data = h;
    if (arg)
        for (int i = 0; i < NTOPICS; i++)
            if (!strcasecmp(arg, topics[i].title))
                h->sel = i;
    w->bg = COL_FACE;
    w->min_w = 480;
    w->min_h = 260;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_destroy = destroy;
    wm_set_client_size(w, 640, 400);
    wm_center(w);
    return w;
}

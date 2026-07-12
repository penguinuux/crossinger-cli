#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <conio.h>
#else
#include <unistd.h>
#include <termios.h>
#include <sys/select.h>
#include <errno.h>
#include <signal.h>
#include <pwd.h>
#include <sys/types.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/shape.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/Xinerama.h>
#endif

// Definição dos tipos de crosshairs
typedef enum {
    CROSS_CLASSIC = 1,
    CROSS_DOT = 2,
    CROSS_CIRCLE = 3,
    CROSS_T_SHAPE = 4
} CrosshairType;

typedef enum {
    MODE_HOLD = 0,
    MODE_TOGGLE = 1
} ToggleMode;

typedef struct {
    int button;         // 0 = Nenhum, 1 = Esquerdo, 2 = Meio, 3 = Direito
    int shift;          // 0 ou 1
    int ctrl;           // 0 ou 1
    int alt;            // 0 ou 1
} MouseShortcut;

// Configuração do crosshair
typedef struct {
    CrosshairType type;
    unsigned long color;
    int color_idx;
    int size;
    int gap;
    int thickness;
    int draw_dot;
    int x_offset;
    int y_offset;
    int monitor_idx;
    ToggleMode toggle_mode;
    MouseShortcut shortcut;
    int crosshair_hidden;
} CrosshairConfig;

// Estrutura unificada de Monitores
typedef struct {
    int x;
    int y;
    int w;
    int h;
} SystemMonitor;

#define MAX_MONITORS 16
SystemMonitor sys_monitors[MAX_MONITORS];
int sys_monitor_count = 0;

// Lista de cores em ARGB (para Linux e Windows)
#ifdef _WIN32
COLORREF win32_colors[] = {
    RGB(0, 255, 0),     // Verde
    RGB(255, 0, 0),     // Vermelho
    RGB(0, 0, 255),     // Azul
    RGB(255, 255, 0),   // Amarelo
    RGB(0, 255, 255),   // Ciano
    RGB(255, 0, 255),   // Magenta
    RGB(255, 255, 255), // Branco
    RGB(1, 1, 1)        // Preto (Usamos 1,1,1 porque o 0,0,0 é a chave de transparência)
};
#else
unsigned long x11_colors[] = {
    0xFF00FF00, // Verde
    0xFFFF0000, // Vermelho
    0xFF0000FF, // Azul
    0xFFFFFF00, // Amarelo
    0xFF00FFFF, // Ciano
    0xFFFF00FF, // Magenta
    0xFFFFFFFF, // Branco
    0xFF000000  // Preto
};
#endif

const char* color_names[] = {
    "Verde",
    "Vermelho",
    "Azul",
    "Amarelo",
    "Ciano",
    "Magenta",
    "Branco",
    "Preto"
};

#ifdef _WIN32
#define NUM_COLORS (sizeof(win32_colors) / sizeof(win32_colors[0]))
#else
#define NUM_COLORS (sizeof(x11_colors) / sizeof(x11_colors[0]))
#endif

// Estados Globais
#ifdef _WIN32
HWND hwnd_overlay = NULL;
CrosshairConfig *global_config_ptr = NULL;
int global_win_w = 200;
int global_win_h = 200;
#else
struct termios orig_termios;
int terminal_mode_changed = 0;
Display *global_display = NULL;
Window global_window = 0;
GC global_gc;
XineramaScreenInfo *global_screens = NULL;
int x11_use_32bit = 0;
int x11_screen_w = 0;
int x11_screen_h = 0;
#endif

// Códigos unificados para teclas direcionais
#define KEY_UP    1000
#define KEY_DOWN  1001
#define KEY_RIGHT 1002
#define KEY_LEFT  1003
#define KEY_REDRAW 1004

// Protótipos
void cleanup_system();

#ifdef _WIN32
// Callback para listar os monitores no Windows
BOOL CALLBACK MonitorEnumProc(HMONITOR hMonitor, HDC hdcMonitor, LPRECT lprcMonitor, LPARAM dwData) {
    (void)hMonitor;
    (void)hdcMonitor;
    (void)dwData;
    if (sys_monitor_count < MAX_MONITORS) {
        sys_monitors[sys_monitor_count].x = lprcMonitor->left;
        sys_monitors[sys_monitor_count].y = lprcMonitor->top;
        sys_monitors[sys_monitor_count].w = lprcMonitor->right - lprcMonitor->left;
        sys_monitors[sys_monitor_count].h = lprcMonitor->bottom - lprcMonitor->top;
        sys_monitor_count++;
    }
    return TRUE;
}

// Window Procedure para lidar com desenho da janela no Windows
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            
            // Fundo transparente (chave de cor é preto: RGB(0,0,0))
            HBRUSH hbg = CreateSolidBrush(RGB(0, 0, 0));
            FillRect(hdc, &ps.rcPaint, hbg);
            DeleteObject(hbg);

            if (global_config_ptr) {
                CrosshairConfig *cfg = global_config_ptr;
                COLORREF color = win32_colors[cfg->color_idx];

                HPEN hpen = CreatePen(PS_SOLID, cfg->thickness, color);
                HPEN oldPen = (HPEN)SelectObject(hdc, hpen);
                HBRUSH hbrush = CreateSolidBrush(color);
                HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, hbrush);

                int cx = global_win_w / 2;
                int cy = global_win_h / 2;

                switch (cfg->type) {
                    case CROSS_CLASSIC:
                        MoveToEx(hdc, cx - cfg->gap - cfg->size, cy, NULL);
                        LineTo(hdc, cx - cfg->gap, cy);
                        MoveToEx(hdc, cx + cfg->gap, cy, NULL);
                        LineTo(hdc, cx + cfg->gap + cfg->size, cy);
                        MoveToEx(hdc, cx, cy - cfg->gap - cfg->size, NULL);
                        LineTo(hdc, cx, cy - cfg->gap);
                        MoveToEx(hdc, cx, cy + cfg->gap, NULL);
                        LineTo(hdc, cx, cy + cfg->gap + cfg->size);
                        if (cfg->draw_dot) {
                            int r = cfg->thickness / 2 + 1;
                            Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
                        }
                        break;

                    case CROSS_DOT: {
                        int r = cfg->size / 2;
                        if (r < 1) r = 1;
                        Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
                        break;
                    }

                    case CROSS_CIRCLE:
                        SelectObject(hdc, GetStockObject(NULL_BRUSH)); // Sem preenchimento interno
                        Ellipse(hdc, cx - cfg->size, cy - cfg->size, cx + cfg->size, cy + cfg->size);
                        SelectObject(hdc, hbrush); // Restaura pincel preenchido

                        if (cfg->draw_dot) {
                            int r = cfg->thickness / 2 + 1;
                            Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
                        }
                        break;

                    case CROSS_T_SHAPE:
                        MoveToEx(hdc, cx - cfg->gap - cfg->size, cy, NULL);
                        LineTo(hdc, cx - cfg->gap, cy);
                        MoveToEx(hdc, cx + cfg->gap, cy, NULL);
                        LineTo(hdc, cx + cfg->gap + cfg->size, cy);
                        MoveToEx(hdc, cx, cy + cfg->gap, NULL);
                        LineTo(hdc, cx, cy + cfg->gap + cfg->size);
                        if (cfg->draw_dot) {
                            int r = cfg->thickness / 2 + 1;
                            Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
                        }
                        break;
                }

                SelectObject(hdc, oldPen);
                DeleteObject(hpen);
                SelectObject(hdc, oldBrush);
                DeleteObject(hbrush);
            }

            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}
#else
// Lógica de restauração do terminal no Linux
void restore_terminal() {
    if (terminal_mode_changed) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
        terminal_mode_changed = 0;
    }
    printf("\033[?25h");
    fflush(stdout);
}

// Configura o terminal para modo raw para ler teclas instantaneamente no Linux
void enable_raw_mode() {
    if (tcgetattr(STDIN_FILENO, &orig_termios) == -1) return;
    
    struct termios raw = orig_termios;
    raw.c_lflag &= ~(ECHO | ICANON);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) return;
    terminal_mode_changed = 1;
    printf("\033[?25l");
    fflush(stdout);
}

// Conexão robusta ao X11 lidando com sudo e tmux no Linux
Display* connect_x11_robustly() {
    char *display_env = getenv("DISPLAY");
    if (!display_env || strlen(display_env) == 0) {
        setenv("DISPLAY", ":0", 1);
    }

    Display *display = XOpenDisplay(NULL);
    
    if (!display) {
        char *sudo_user = getenv("SUDO_USER");
        if (sudo_user && strlen(sudo_user) > 0) {
            struct passwd *pw = getpwnam(sudo_user);
            if (pw) {
                char xauth_path[1024];
                snprintf(xauth_path, sizeof(xauth_path), "%s/.Xauthority", pw->pw_dir);
                if (access(xauth_path, R_OK) == 0) {
                    setenv("XAUTHORITY", xauth_path, 1);
                    display = XOpenDisplay(NULL);
                }
            }
        }
    }

    if (!display) {
        char *display_env_now = getenv("DISPLAY");
        if (display_env_now && strcmp(display_env_now, ":0") == 0) {
            setenv("DISPLAY", ":1", 1);
            display = XOpenDisplay(NULL);
        }
    }

    return display;
}

// Imprime ajuda detalhada para diagnóstico de problemas de conexão X11 no Linux
void print_x11_error_diagnostics() {
    fprintf(stderr, "\n\033[1;31mErro: Não foi possível conectar ao servidor X11.\033[0m\n");
    fprintf(stderr, "Isso geralmente ocorre por problemas de permissão (XAuthority) ou DISPLAY incorreto.\n\n");
    fprintf(stderr, "\033[1mComo resolver:\033[0m\n");
    fprintf(stderr, "  1. \033[1;32mNão use sudo\033[0m: Esta aplicação NÃO precisa de privilégios de root para funcionar. Tente executar apenas:\n");
    fprintf(stderr, "     \033[1;33m./crossinger\033[0m\n\n");
    fprintf(stderr, "  2. \033[1;32mSe precisar rodar com sudo\033[0m: Use a flag \033[1;33m-E\033[0m para preservar suas variáveis de ambiente:\n");
    fprintf(stderr, "     \033[1;33msudo -E ./crossinger\033[0m\n\n");
    fprintf(stderr, "  3. \033[1;32mNo TMUX / SSH\033[0m: Certifique-se de que a variável DISPLAY está correta e que você autorizou conexões locais. Rode no seu terminal principal (fora do sudo/tmux):\n");
    fprintf(stderr, "     \033[1;33mxhost +local:\033[0m\n");
    fprintf(stderr, "     E então verifique o valor da variável de ambiente no seu terminal gráfico:\n");
    fprintf(stderr, "     \033[1;33mecho $DISPLAY\033[0m (geralmente :0 ou :1)\n");
    fprintf(stderr, "     E exporte para a sua sessão do tmux atual:\n");
    fprintf(stderr, "     \033[1;33mexport DISPLAY=:0\033[0m\n\n");
}

// Desenha o cursor selecionado na janela X11 no Linux
void draw_linux_crosshair(Display *display, Window window, GC gc, int win_w, int win_h, CrosshairConfig *cfg) {
    XClearWindow(display, window);

    XGCValues values;
    values.line_width = cfg->thickness;
    values.line_style = LineSolid;
    XChangeGC(display, gc, GCLineWidth | GCLineStyle, &values);

    XSetForeground(display, gc, cfg->color);

    int cx = win_w / 2;
    int cy = win_h / 2;

    switch (cfg->type) {
        case CROSS_CLASSIC:
            XDrawLine(display, window, gc, cx - cfg->gap - cfg->size, cy, cx - cfg->gap, cy);
            XDrawLine(display, window, gc, cx + cfg->gap, cy, cx + cfg->gap + cfg->size, cy);
            XDrawLine(display, window, gc, cx, cy - cfg->gap - cfg->size, cx, cy - cfg->gap);
            XDrawLine(display, window, gc, cx, cy + cfg->gap, cx, cy + cfg->gap + cfg->size);
            if (cfg->draw_dot) {
                int r = cfg->thickness / 2 + 1;
                XFillArc(display, window, gc, cx - r, cy - r, r * 2, r * 2, 0, 360 * 64);
            }
            break;

        case CROSS_DOT: {
            int r = cfg->size / 2;
            if (r < 1) r = 1;
            XFillArc(display, window, gc, cx - r, cy - r, r * 2, r * 2, 0, 360 * 64);
            break;
        }

        case CROSS_CIRCLE:
            XDrawArc(display, window, gc, cx - cfg->size, cy - cfg->size, cfg->size * 2, cfg->size * 2, 0, 360 * 64);
            if (cfg->draw_dot) {
                int r = cfg->thickness / 2 + 1;
                XFillArc(display, window, gc, cx - r, cy - r, r * 2, r * 2, 0, 360 * 64);
            }
            break;

        case CROSS_T_SHAPE:
            XDrawLine(display, window, gc, cx - cfg->gap - cfg->size, cy, cx - cfg->gap, cy);
            XDrawLine(display, window, gc, cx + cfg->gap, cy, cx + cfg->gap + cfg->size, cy);
            XDrawLine(display, window, gc, cx, cy + cfg->gap, cx, cy + cfg->gap + cfg->size);
            if (cfg->draw_dot) {
                int r = cfg->thickness / 2 + 1;
                XFillArc(display, window, gc, cx - r, cy - r, r * 2, r * 2, 0, 360 * 64);
            }
            break;
    }
    XFlush(display);
}

// Handler de sinais no Linux
void handle_linux_signal(int sig) {
    (void)sig;
    exit(0);
}
#endif

// Inicializa o sistema de entrada e janelas de forma unificada
int init_system(int win_width, int win_height, int *start_x, int *start_y, int monitor_idx) {
#ifdef _WIN32
    sys_monitor_count = 0;
    EnumDisplayMonitors(NULL, NULL, MonitorEnumProc, 0);

    if (sys_monitor_count == 0) {
        sys_monitors[0].x = 0;
        sys_monitors[0].y = 0;
        sys_monitors[0].w = GetSystemMetrics(SM_CXSCREEN);
        sys_monitors[0].h = GetSystemMetrics(SM_CYSCREEN);
        sys_monitor_count = 1;
    }

    if (monitor_idx >= sys_monitor_count) monitor_idx = 0;
    int mx = sys_monitors[monitor_idx].x;
    int my = sys_monitors[monitor_idx].y;
    int mw = sys_monitors[monitor_idx].w;
    int mh = sys_monitors[monitor_idx].h;

    *start_x = mx + (mw - win_width) / 2;
    *start_y = my + (mh - win_height) / 2;

    WNDCLASSEX wc = {0};
    wc.cbSize = sizeof(WNDCLASSEX);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.lpszClassName = "CrossingerOverlay";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassEx(&wc);

    hwnd_overlay = CreateWindowEx(
        WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_NOACTIVATE,
        "CrossingerOverlay", "Crossinger",
        WS_POPUP,
        *start_x, *start_y, win_width, win_height,
        NULL, NULL, GetModuleHandle(NULL), NULL
    );

    if (!hwnd_overlay) return 0;

    SetLayeredWindowAttributes(hwnd_overlay, RGB(0, 0, 0), 0, LWA_COLORKEY);
    ShowWindow(hwnd_overlay, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd_overlay);

    // Oculta cursor do console Windows
    HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_CURSOR_INFO cursorInfo;
    GetConsoleCursorInfo(hConsole, &cursorInfo);
    cursorInfo.bVisible = FALSE;
    SetConsoleCursorInfo(hConsole, &cursorInfo);

    return 1;
#else
    Display *display = connect_x11_robustly();
    if (!display) {
        print_x11_error_diagnostics();
        return 0;
    }

    global_display = display;

    int screen = DefaultScreen(display);
    XVisualInfo vinfo;
    Visual *visual;
    int depth;
    Colormap colormap;

    if (XMatchVisualInfo(display, screen, 32, TrueColor, &vinfo)) {
        visual = vinfo.visual;
        depth = vinfo.depth;
        colormap = XCreateColormap(display, RootWindow(display, screen), visual, AllocNone);
        x11_use_32bit = 1;
    } else {
        visual = DefaultVisual(display, screen);
        depth = DefaultDepth(display, screen);
        colormap = DefaultColormap(display, screen);
        x11_use_32bit = 0;
    }

    // Detecta monitores via Xinerama
    int x11_num_monitors = 0;
    int event_base, error_base;
    if (XineramaQueryExtension(display, &event_base, &error_base) && XineramaIsActive(display)) {
        global_screens = XineramaQueryScreens(display, &x11_num_monitors);
        sys_monitor_count = x11_num_monitors;
        for (int i = 0; i < x11_num_monitors && i < MAX_MONITORS; i++) {
            sys_monitors[i].x = global_screens[i].x_org;
            sys_monitors[i].y = global_screens[i].y_org;
            sys_monitors[i].w = global_screens[i].width;
            sys_monitors[i].h = global_screens[i].height;
        }
    }

    x11_screen_w = DisplayWidth(display, screen);
    x11_screen_h = DisplayHeight(display, screen);

    if (sys_monitor_count == 0) {
        sys_monitors[0].x = 0;
        sys_monitors[0].y = 0;
        sys_monitors[0].w = x11_screen_w;
        sys_monitors[0].h = x11_screen_h;
        sys_monitor_count = 1;
    }

    if (monitor_idx >= sys_monitor_count) monitor_idx = 0;
    int mx = sys_monitors[monitor_idx].x;
    int my = sys_monitors[monitor_idx].y;
    int mw = sys_monitors[monitor_idx].w;
    int mh = sys_monitors[monitor_idx].h;

    *start_x = mx + (mw - win_width) / 2;
    *start_y = my + (mh - win_height) / 2;

    XSetWindowAttributes attrs;
    attrs.colormap = colormap;
    attrs.background_pixel = 0;
    attrs.border_pixel = 0;
    attrs.override_redirect = True;

    Window window = XCreateWindow(
        display, RootWindow(display, screen),
        *start_x, *start_y, win_width, win_height,
        0, depth, InputOutput, visual,
        CWColormap | CWBackPixel | CWBorderPixel | CWOverrideRedirect, &attrs
    );

    global_window = window;

    XserverRegion xregion = XFixesCreateRegion(display, NULL, 0);
    XFixesSetWindowShapeRegion(display, window, ShapeInput, 0, 0, xregion);
    XFixesDestroyRegion(display, xregion);

    Atom wm_state = XInternAtom(display, "_NET_WM_STATE", False);
    Atom state_above = XInternAtom(display, "_NET_WM_STATE_ABOVE", False);
    XChangeProperty(display, window, wm_state, XA_ATOM, 32, PropModeReplace, (unsigned char *)&state_above, 1);

    Atom wm_type = XInternAtom(display, "_NET_WM_WINDOW_TYPE", False);
    Atom type_utility = XInternAtom(display, "_NET_WM_WINDOW_TYPE_UTILITY", False);
    XChangeProperty(display, window, wm_type, XA_ATOM, 32, PropModeReplace, (unsigned char *)&type_utility, 1);

    XMapWindow(display, window);
    XClearWindow(display, window);
    global_gc = XCreateGC(display, window, 0, NULL);

    atexit(cleanup_system);
    signal(SIGINT, handle_linux_signal);
    signal(SIGTERM, handle_linux_signal);

    enable_raw_mode();
    return 1;
#endif
}

// Redesenha o cursor na tela
void trigger_redraw(CrosshairConfig *cfg, int win_w, int win_h) {
#ifdef _WIN32
    global_config_ptr = cfg;
    global_win_w = win_w;
    global_win_h = win_h;
    // Força a repintura da janela do Windows
    InvalidateRect(hwnd_overlay, NULL, TRUE);
    UpdateWindow(hwnd_overlay);
#else
    draw_linux_crosshair(global_display, global_window, global_gc, win_w, win_h, cfg);
#endif
}

// Move a janela do overlay de mira de acordo com o SO
void move_overlay_window(int x, int y, int w, int h) {
#ifdef _WIN32
    MoveWindow(hwnd_overlay, x, y, w, h, TRUE);
#else
    (void)w;
    (void)h;
    XMoveWindow(global_display, global_window, x, y);
#endif
}

#ifdef _WIN32
MouseShortcut get_win32_mouse_state() {
    MouseShortcut current = {0, 0, 0, 0};
    
    current.shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) ? 1 : 0;
    current.ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) ? 1 : 0;
    current.alt = (GetAsyncKeyState(VK_MENU) & 0x8000) ? 1 : 0;

    if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) current.button = 1;
    else if (GetAsyncKeyState(VK_MBUTTON) & 0x8000) current.button = 2;
    else if (GetAsyncKeyState(VK_RBUTTON) & 0x8000) current.button = 3;

    return current;
}
#else
MouseShortcut get_x11_mouse_state(Display *display) {
    Window root, child;
    int root_x, root_y, win_x, win_y;
    unsigned int mask = 0;
    MouseShortcut current = {0, 0, 0, 0};

    if (display && XQueryPointer(display, DefaultRootWindow(display),
                      &root, &child, &root_x, &root_y,
                      &win_x, &win_y, &mask)) {
        current.shift = (mask & ShiftMask) ? 1 : 0;
        current.ctrl = (mask & ControlMask) ? 1 : 0;
        current.alt = (mask & Mod1Mask) ? 1 : 0;
        
        if (mask & Button1Mask) current.button = 1;
        else if (mask & Button2Mask) current.button = 2;
        else if (mask & Button3Mask) current.button = 3;
    }
    return current;
}
#endif

MouseShortcut get_current_mouse_state() {
#ifdef _WIN32
    return get_win32_mouse_state();
#else
    return get_x11_mouse_state(global_display);
#endif
}

int is_shortcut_active(MouseShortcut current, MouseShortcut config) {
    if (config.button == 0) return 0;
    return (current.button == config.button &&
            current.shift == config.shift &&
            current.ctrl == config.ctrl &&
            current.alt == config.alt);
}

void format_shortcut(const MouseShortcut *s, char *buf, size_t buf_len) {
    if (s->button == 0) {
        snprintf(buf, buf_len, "Nenhum");
        return;
    }
    
    char parts[4][32];
    int part_count = 0;
    
    if (s->ctrl) {
        strcpy(parts[part_count++], "Ctrl");
    }
    if (s->shift) {
        strcpy(parts[part_count++], "Shift");
    }
    if (s->alt) {
        strcpy(parts[part_count++], "Alt");
    }
    
    switch (s->button) {
        case 1: strcpy(parts[part_count++], "Botão Esquerdo"); break;
        case 2: strcpy(parts[part_count++], "Botão Meio"); break;
        case 3: strcpy(parts[part_count++], "Botão Direito"); break;
        default: snprintf(parts[part_count++], 32, "Botão %d", s->button); break;
    }
    
    buf[0] = '\0';
    for (int i = 0; i < part_count; i++) {
        strcat(buf, parts[i]);
        if (i < part_count - 1) {
            strcat(buf, " + ");
        }
    }
}

void hide_overlay() {
#ifdef _WIN32
    if (hwnd_overlay) {
        ShowWindow(hwnd_overlay, SW_HIDE);
    }
#else
    if (global_display && global_window) {
        XUnmapWindow(global_display, global_window);
        XFlush(global_display);
    }
#endif
}

void show_overlay() {
#ifdef _WIN32
    if (hwnd_overlay) {
        ShowWindow(hwnd_overlay, SW_SHOWNOACTIVATE);
    }
#else
    if (global_display && global_window) {
        XMapWindow(global_display, global_window);
        XFlush(global_display);
    }
#endif
}

// Declaração antecipada de wait_for_input para ser usada no capture_shortcut
int wait_for_input(int *out_key);

void capture_shortcut(CrosshairConfig *cfg) {
    printf("\n\033[1;33mAguardando clique do mouse (segure modificadores Shift/Ctrl/Alt se desejar)...\033[0m\n");
    printf("Pressione qualquer botão do mouse para registrar, ou 'ESC' / 'q' no teclado para cancelar.\n\n");
    fflush(stdout);

#ifdef _WIN32
    Sleep(300);
    // Limpa estado de clique
    GetAsyncKeyState(VK_LBUTTON);
    GetAsyncKeyState(VK_MBUTTON);
    GetAsyncKeyState(VK_RBUTTON);
#else
    usleep(300000);
#endif

    while (1) {
        int key = 0;
        int has_kbd = wait_for_input(&key);
        if (has_kbd > 0) {
            if (key == 27 || key == 'q' || key == 'Q') {
                printf("\033[1;31mMapeamento cancelado pelo usuário.\033[0m\n");
                fflush(stdout);
#ifdef _WIN32
                Sleep(500);
#else
                usleep(500000);
#endif
                return;
            }
        }

        MouseShortcut state = get_current_mouse_state();
        if (state.button != 0) {
            cfg->shortcut = state;
            
            // Espera soltar
            while (1) {
                MouseShortcut release_check = get_current_mouse_state();
                if (release_check.button == 0) {
                    break;
                }
#ifdef _WIN32
                Sleep(10);
#else
                usleep(10000);
#endif
            }
            printf("\033[1;32mAtalho configurado com sucesso!\033[0m\n");
            fflush(stdout);
#ifdef _WIN32
            Sleep(500);
#else
            usleep(500000);
#endif
            break;
        }

#ifdef _WIN32
        Sleep(10);
#else
        usleep(10000);
#endif
    }
}

// Restaura os estados do terminal/console
void cleanup_system() {
#ifdef _WIN32
    // Restaura o cursor do console no Windows
    HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_CURSOR_INFO cursorInfo;
    GetConsoleCursorInfo(hConsole, &cursorInfo);
    cursorInfo.bVisible = TRUE;
    SetConsoleCursorInfo(hConsole, &cursorInfo);

    if (hwnd_overlay) {
        DestroyWindow(hwnd_overlay);
        hwnd_overlay = NULL;
    }
#else
    restore_terminal();
    if (global_screens) {
        XFree(global_screens);
        global_screens = NULL;
    }
    if (global_display && global_window) {
        XDestroyWindow(global_display, global_window);
        XFreeGC(global_display, global_gc);
        XCloseDisplay(global_display);
        global_display = NULL;
        global_window = 0;
    }
#endif
}

#ifndef _WIN32
// Auxiliar para ler a entrada e reconhecer setas no Linux
int get_linux_key(int fd) {
    char c;
    if (read(fd, &c, 1) <= 0) return -1;
    
    if (c == 27) { // Sequência de Escape
        char seq[2];
        struct timeval tv = {0, 15000};
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        
        if (select(fd + 1, &fds, NULL, NULL, &tv) > 0) {
            if (read(fd, &seq[0], 1) <= 0) return 27;
            if (select(fd + 1, &fds, NULL, NULL, &tv) > 0) {
                if (read(fd, &seq[1], 1) <= 0) return 27;
                
                if (seq[0] == '[') {
                    switch (seq[1]) {
                        case 'A': return KEY_UP;
                        case 'B': return KEY_DOWN;
                        case 'C': return KEY_RIGHT;
                        case 'D': return KEY_LEFT;
                    }
                }
            }
        }
        return 27;
    }
    return c;
}
#endif

// Espera por input (fila gráfica ou teclado) de forma não-bloqueante
int wait_for_input(int *out_key) {
#ifdef _WIN32
    MSG msg;
    // Lida com todas as mensagens de janela pendentes
    while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
        if (msg.message == WM_QUIT) {
            *out_key = 'q';
            return 1;
        }
    }

    // Verifica se alguma tecla foi pressionada no console
    if (_kbhit()) {
        int c = _getch();
        if (c == 0 || c == 224) {
            int ext = _getch();
            switch (ext) {
                case 72: *out_key = KEY_UP; return 1;
                case 80: *out_key = KEY_DOWN; return 1;
                case 77: *out_key = KEY_RIGHT; return 1;
                case 75: *out_key = KEY_LEFT; return 1;
            }
        }
        *out_key = c;
        return 1;
    }

    Sleep(10); // Evita loop em 100% de uso de CPU
    return 0;
#else
    int x11_fd = ConnectionNumber(global_display);
    int max_fd = (x11_fd > STDIN_FILENO) ? x11_fd : STDIN_FILENO;

    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    FD_SET(x11_fd, &fds);

    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 10000; // 10ms

    int activity = select(max_fd + 1, &fds, NULL, NULL, &tv);
    if (activity < 0) {
        if (errno == EINTR) return 0;
        return -1;
    }

    if (FD_ISSET(STDIN_FILENO, &fds)) {
        int key = get_linux_key(STDIN_FILENO);
        if (key != -1) {
            *out_key = key;
            return 1;
        }
    }

    if (FD_ISSET(x11_fd, &fds)) {
        while (XPending(global_display)) {
            XEvent event;
            XNextEvent(global_display, &event);
            if (event.type == Expose) {
                *out_key = KEY_REDRAW;
                return 1;
            }
        }
    }

    return 0;
#endif
}

// Imprime a interface de linha de comando no console
void print_status(CrosshairConfig *cfg, int win_x, int win_y, int use_32bit, SystemMonitor *monitors, int num_monitors) {
    // Sequência de escape para limpar a tela e mover o cursor para o topo
    printf("\033[H\033[J");
    printf("\033[1;36m╔══════════════════════════════════════════════════════════════╗\033[0m\n");
    printf("\033[1;36m║                  CROSSINGER - CROSSHAIR CLI                  ║\033[0m\n");
    printf("\033[1;36m╚══════════════════════════════════════════════════════════════╝\033[0m\n\n");
    
    printf("  \033[1m[Status]:\033[0m       Overlay Ativo (Sempre no topo)\n");
#ifdef _WIN32
    printf("  \033[1m[Plataforma]:\033[0m   Windows Native (Win32 + GDI)\n");
#else
    printf("  \033[1m[Plataforma]:\033[0m   Linux Native (X11 + Xinerama)\n");
#endif
    printf("  \033[1m[Transparência]:\033[0m %s\n", use_32bit ? "\033[1;32mRGBA Habilitado\033[0m" : "\033[1;31mFallback 24-bit (Sem Transparência de Fundo)\033[0m");
    printf("  \033[1m[Posição Janela]:\033[0m X: %d, Y: %d\n", win_x, win_y);
    printf("  \033[1m[Ajuste Fino]:\033[0m   Offset X: %+d, Offset Y: %+d\n\n", cfg->x_offset, cfg->y_offset);
    
    printf("  \033[1;34m────────────────────────────────────────────────────────────\033[0m\n");
    
    // Informações de monitores
    if (num_monitors > 1) {
        printf("  \033[1m[Monitores Detectados]:\033[0m %d\n", num_monitors);
        for (int i = 0; i < num_monitors; i++) {
            printf("    %s Monitor %d: %dx%d em (%d, %d)%s\n",
                   (i == cfg->monitor_idx) ? "\033[1;32m●\033[0m" : "○",
                   i + 1,
                   monitors[i].w, monitors[i].h,
                   monitors[i].x, monitors[i].y,
                   (i == cfg->monitor_idx) ? " \033[1;32m(Ativo)\033[0m" : "");
        }
        printf("    \033[1;36m(Pressione 'm' / 'M' para alternar o monitor ativo)\033[0m\n");
    } else {
        printf("  \033[1m[Monitor]:\033[0m       Único / Padrão (%dx%d)\n", monitors[0].w, monitors[0].h);
    }
    
    printf("  \033[1;34m────────────────────────────────────────────────────────────\033[0m\n");
    printf("  \033[1m[1-4] Tipo de Cursor:\033[0m \033[33m");
    switch (cfg->type) {
        case CROSS_CLASSIC: printf("Cruz Clássica\n"); break;
        case CROSS_DOT:     printf("Ponto de Precisão (Dot)\n"); break;
        case CROSS_CIRCLE:  printf("Círculo Reticular\n"); break;
        case CROSS_T_SHAPE: printf("Retículo em T (T-Shape)\n"); break;
    }
    printf("\033[0m");
    printf("  \033[1m[C]   Cor do Cursor:\033[0m  \033[35m%s\033[0m\n", color_names[cfg->color_idx]);
    printf("  \033[1m[+/─] Tamanho:\033[0m        %d px\n", cfg->size);
    printf("  \033[1m[G/g] Gap (Espaço):\033[0m   %d px\n", cfg->gap);
    printf("  \033[1m[T/t] Espessura:\033[0m      %d px\n", cfg->thickness);
    printf("  \033[1m[D/d] Ponto Central:\033[0m  %s\n", cfg->draw_dot ? "\033[32mAtivado\033[0m" : "\033[31mDesativado\033[0m");
    
    char shortcut_str[128];
    format_shortcut(&cfg->shortcut, shortcut_str, sizeof(shortcut_str));
    printf("  \033[1m[B/b] Atalho Ocultar:\033[0m  \033[32m%s\033[0m\n", shortcut_str);
    printf("  \033[1m[O/o] Modo do Atalho:\033[0m  \033[33m%s\033[0m\n", (cfg->toggle_mode == MODE_HOLD) ? "Hold (Segurar)" : "Toggle (Alternar)");
    printf("  \033[1m[Estado da Mira]:\033[0m    %s\n", cfg->crosshair_hidden ? "\033[1;31mOCULTA\033[0m" : "\033[1;32mVISÍVEL\033[0m");
    printf("  \033[1;34m────────────────────────────────────────────────────────────\033[0m\n\n");
    
    printf("  \033[1m[Controles Interativos]:\033[0m\n");
    printf("    \033[1;32m1, 2, 3, 4\033[0m  : Seleciona o tipo do cursor diretamente\n");
    printf("    \033[1;32mc / C\033[0m       : Muda a cor do cursor (rotaciona a lista)\n");
    printf("    \033[1;32m+ / -\033[0m       : Aumenta ou diminui o tamanho do cursor\n");
    printf("    \033[1;32mg / G\033[0m       : Aumenta / diminui o gap central (início das linhas)\n");
    printf("    \033[1;32mt / T\033[0m       : Aumenta / diminui a espessura da linha\n");
    printf("    \033[1;32md / D\033[0m       : Alterna ponto central (Tipos 1, 3 e 4)\n");
    printf("    \033[1;32mb / B\033[0m       : Remapeia o atalho clicando o botão do mouse na tela\n");
    printf("    \033[1;32mo / O\033[0m       : Alterna entre os modos Hold (segurar) e Toggle (clicar)\n");
    printf("    \033[1;32mSetas\033[0m       : Ajuste fino da posição na tela pixel por pixel\n");
    printf("    \033[1;32mr / R\033[0m       : Reseta a posição para o centro do monitor ativo\n");
    if (num_monitors > 1) {
        printf("    \033[1;32mm / M\033[0m       : Move a mira para o centro do próximo monitor\n");
    }
    printf("    \033[1;31mq / Q\033[0m       : Fecha a janela do overlay e sai da aplicação\n\n");
    printf("  Pressione a tecla desejada... ");
    fflush(stdout);
}

int main() {
    int win_width = 200;
    int win_height = 200;
    int win_x = 0;
    int win_y = 0;

    // Configuração inicial do crosshair
    CrosshairConfig config;
    config.type = CROSS_CLASSIC;
    config.color_idx = 0; // Verde
#ifdef _WIN32
    config.color = win32_colors[config.color_idx];
#else
    config.color = x11_colors[config.color_idx];
#endif
    config.size = 12;
    config.gap = 4;
    config.thickness = 2;
    config.draw_dot = 1;
    config.x_offset = 0;
    config.y_offset = 0;
    config.monitor_idx = 0;
    config.toggle_mode = MODE_HOLD;
    config.shortcut.button = 3; // Botão Direito do Mouse por padrão
    config.shortcut.shift = 0;
    config.shortcut.ctrl = 0;
    config.shortcut.alt = 0;
    config.crosshair_hidden = 0;

    // Inicializa o sistema nativo do SO
    if (!init_system(win_width, win_height, &win_x, &win_y, config.monitor_idx)) {
        return 1;
    }

    // Primeira renderização
    trigger_redraw(&config, win_width, win_height);
    print_status(&config, win_x, win_y, 
#ifdef _WIN32
                 1, // Windows sempre habilitado via LayeredWindow
#else
                 x11_use_32bit,
#endif
                 sys_monitors, sys_monitor_count);

    // Loop principal multiplataforma unificado
    while (1) {
        int key = 0;
        int has_input = wait_for_input(&key);
        
        if (has_input < 0) {
            break; // Erro no select/I/O
        }

        // Monitoramento contínuo dos botões do mouse
        MouseShortcut current_mouse = get_current_mouse_state();
        int shortcut_active = is_shortcut_active(current_mouse, config.shortcut);
        int state_changed = 0;

        if (config.toggle_mode == MODE_HOLD) {
            if (shortcut_active && !config.crosshair_hidden) {
                config.crosshair_hidden = 1;
                hide_overlay();
                state_changed = 1;
            } else if (!shortcut_active && config.crosshair_hidden) {
                config.crosshair_hidden = 0;
                show_overlay();
                trigger_redraw(&config, win_width, win_height);
                state_changed = 1;
            }
        } else { // MODE_TOGGLE
            static int last_shortcut_active = 0;
            if (shortcut_active && !last_shortcut_active) {
                config.crosshair_hidden = !config.crosshair_hidden;
                if (config.crosshair_hidden) {
                    hide_overlay();
                } else {
                    show_overlay();
                    trigger_redraw(&config, win_width, win_height);
                }
                state_changed = 1;
            }
            last_shortcut_active = shortcut_active;
        }

        if (state_changed) {
            print_status(&config, win_x, win_y,
#ifdef _WIN32
                         1,
#else
                         x11_use_32bit,
#endif
                         sys_monitors, sys_monitor_count);
        }

        if (has_input > 0) {
            if (key == 'q' || key == 'Q') {
                break;
            }
            
            int updated = 0;

            if (key == KEY_REDRAW) {
                updated = 1;
            } else if (key >= '1' && key <= '4') {
                config.type = (CrosshairType)(key - '0');
                updated = 1;
            } else if (key == 'c' || key == 'C') {
                config.color_idx = (config.color_idx + 1) % NUM_COLORS;
#ifdef _WIN32
                config.color = win32_colors[config.color_idx];
#else
                config.color = x11_colors[config.color_idx];
#endif
                updated = 1;
            } else if (key == '+' || key == '=') {
                config.size += 2;
                if (config.size > 80) config.size = 80;
                updated = 1;
            } else if (key == '-' || key == '_') {
                config.size -= 2;
                if (config.size < 2) config.size = 2;
                updated = 1;
            } else if (key == 'g') {
                config.gap -= 1;
                if (config.gap < 0) config.gap = 0;
                updated = 1;
            } else if (key == 'G') {
                config.gap += 1;
                if (config.gap > 50) config.gap = 50;
                updated = 1;
            } else if (key == 't') {
                config.thickness -= 1;
                if (config.thickness < 1) config.thickness = 1;
                updated = 1;
            } else if (key == 'T') {
                config.thickness += 1;
                if (config.thickness > 20) config.thickness = 20;
                updated = 1;
            } else if (key == 'd' || key == 'D') {
                config.draw_dot = !config.draw_dot;
                updated = 1;
            } else if (key == 'b' || key == 'B') {
                capture_shortcut(&config);
                updated = 1;
            } else if (key == 'o' || key == 'O') {
                config.toggle_mode = (config.toggle_mode == MODE_HOLD) ? MODE_TOGGLE : MODE_HOLD;
                updated = 1;
            } else if (key == 'm' || key == 'M') {
                if (sys_monitor_count > 1) {
                    config.monitor_idx = (config.monitor_idx + 1) % sys_monitor_count;
                    config.x_offset = 0;
                    config.y_offset = 0;

                    int mx = sys_monitors[config.monitor_idx].x;
                    int my = sys_monitors[config.monitor_idx].y;
                    int mw = sys_monitors[config.monitor_idx].w;
                    int mh = sys_monitors[config.monitor_idx].h;

                    win_x = mx + (mw - win_width) / 2;
                    win_y = my + (mh - win_height) / 2;

                    move_overlay_window(win_x, win_y, win_width, win_height);
                    updated = 1;
                }
            } else if (key == KEY_UP) {
                win_y -= 1;
                config.y_offset -= 1;
                move_overlay_window(win_x, win_y, win_width, win_height);
                updated = 1;
            } else if (key == KEY_DOWN) {
                win_y += 1;
                config.y_offset += 1;
                move_overlay_window(win_x, win_y, win_width, win_height);
                updated = 1;
            } else if (key == KEY_RIGHT) {
                win_x += 1;
                config.x_offset += 1;
                move_overlay_window(win_x, win_y, win_width, win_height);
                updated = 1;
            } else if (key == KEY_LEFT) {
                win_x -= 1;
                config.x_offset -= 1;
                move_overlay_window(win_x, win_y, win_width, win_height);
                updated = 1;
            } else if (key == 'r' || key == 'R') {
                config.x_offset = 0;
                config.y_offset = 0;
                int mx = sys_monitors[config.monitor_idx].x;
                int my = sys_monitors[config.monitor_idx].y;
                int mw = sys_monitors[config.monitor_idx].w;
                int mh = sys_monitors[config.monitor_idx].h;
                win_x = mx + (mw - win_width) / 2;
                win_y = my + (mh - win_height) / 2;
                move_overlay_window(win_x, win_y, win_width, win_height);
                updated = 1;
            }

            if (updated) {
                print_status(&config, win_x, win_y, 
#ifdef _WIN32
                             1,
#else
                             x11_use_32bit,
#endif
                             sys_monitors, sys_monitor_count);
                trigger_redraw(&config, win_width, win_height);
            }
        }
    }

#ifdef _WIN32
    cleanup_system();
#else
    // O atexit lidará com isso no Linux, mas chamamos explicitamente para garantir
    cleanup_system();
#endif
    return 0;
}

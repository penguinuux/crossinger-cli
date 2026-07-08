#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <sys/select.h>
#include <errno.h>
#include <signal.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/shape.h>
#include <X11/extensions/Xfixes.h>

// Definição dos tipos de crosshairs
typedef enum {
    CROSS_CLASSIC = 1,
    CROSS_DOT = 2,
    CROSS_CIRCLE = 3,
    CROSS_T_SHAPE = 4
} CrosshairType;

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
} CrosshairConfig;

// Estruturas globais para limpeza no atexit
struct termios orig_termios;
int terminal_mode_changed = 0;
Display *global_display = NULL;
Window global_window = 0;

// Lista de cores em ARGB (para visuais de 32 bits)
unsigned long colors[] = {
    0xFF00FF00, // Verde (Opaco)
    0xFFFF0000, // Vermelho
    0xFF0000FF, // Azul
    0xFFFFFF00, // Amarelo
    0xFF00FFFF, // Ciano
    0xFFFF00FF, // Magenta
    0xFFFFFFFF, // Branco
    0xFF000000  // Preto (Útil se precisar contrastar em fundos muito claros)
};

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

#define NUM_COLORS (sizeof(colors) / sizeof(colors[0]))

// Restaura as configurações originais do terminal
void restore_terminal() {
    if (terminal_mode_changed) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
        terminal_mode_changed = 0;
    }
    
    // Mostra o cursor do terminal novamente
    printf("\033[?25h");
    fflush(stdout);

    if (global_display && global_window) {
        XDestroyWindow(global_display, global_window);
        XCloseDisplay(global_display);
        global_display = NULL;
        global_window = 0;
    }
}

// Handler de sinais
void handle_signal(int sig) {
    (void)sig;
    exit(0);
}

// Configura o terminal para modo raw para ler teclas instantaneamente
void enable_raw_mode() {
    if (tcgetattr(STDIN_FILENO, &orig_termios) == -1) return;
    
    struct termios raw = orig_termios;
    // Desativa modo canônico (linha a linha) e eco das teclas digitadas
    raw.c_lflag &= ~(ECHO | ICANON);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) return;
    terminal_mode_changed = 1;
    
    // Esconde o cursor do terminal para uma interface CLI mais limpa
    printf("\033[?25l");
    fflush(stdout);
}

// Desenha o cursor selecionado na janela X11
void draw_crosshair(Display *display, Window window, GC gc, int win_w, int win_h, CrosshairConfig *cfg) {
    XClearWindow(display, window);

    // Configura espessura e estilo da linha no GC
    XGCValues values;
    values.line_width = cfg->thickness;
    values.line_style = LineSolid;
    XChangeGC(display, gc, GCLineWidth | GCLineStyle, &values);

    XSetForeground(display, gc, cfg->color);

    int cx = win_w / 2;
    int cy = win_h / 2;

    switch (cfg->type) {
        case CROSS_CLASSIC:
            // Esquerda
            XDrawLine(display, window, gc, cx - cfg->gap - cfg->size, cy, cx - cfg->gap, cy);
            // Direita
            XDrawLine(display, window, gc, cx + cfg->gap, cy, cx + cfg->gap + cfg->size, cy);
            // Cima
            XDrawLine(display, window, gc, cx, cy - cfg->gap - cfg->size, cx, cy - cfg->gap);
            // Baixo
            XDrawLine(display, window, gc, cx, cy + cfg->gap, cx, cy + cfg->gap + cfg->size);
            // Ponto central
            if (cfg->draw_dot) {
                // Desenhamos um pequeno círculo preenchido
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
            // Círculo externo
            XDrawArc(display, window, gc, cx - cfg->size, cy - cfg->size, cfg->size * 2, cfg->size * 2, 0, 360 * 64);
            // Ponto central
            if (cfg->draw_dot) {
                int r = cfg->thickness / 2 + 1;
                XFillArc(display, window, gc, cx - r, cy - r, r * 2, r * 2, 0, 360 * 64);
            }
            break;

        case CROSS_T_SHAPE:
            // Esquerda
            XDrawLine(display, window, gc, cx - cfg->gap - cfg->size, cy, cx - cfg->gap, cy);
            // Direita
            XDrawLine(display, window, gc, cx + cfg->gap, cy, cx + cfg->gap + cfg->size, cy);
            // Baixo
            XDrawLine(display, window, gc, cx, cy + cfg->gap, cx, cy + cfg->gap + cfg->size);
            // Ponto central
            if (cfg->draw_dot) {
                int r = cfg->thickness / 2 + 1;
                XFillArc(display, window, gc, cx - r, cy - r, r * 2, r * 2, 0, 360 * 64);
            }
            break;
    }

    XFlush(display);
}

// Imprime a interface CLI estilizada
void print_status(CrosshairConfig *cfg, int win_x, int win_y, int use_32bit) {
    // Sequência de escape para limpar a tela e mover o cursor para o topo (H=Home, J=Erase Down)
    printf("\033[H\033[J");
    printf("\033[1;36m╔══════════════════════════════════════════════════════════════╗\033[0m\n");
    printf("\033[1;36m║                  CROSSINGER - CROSSHAIR CLI                  ║\033[0m\n");
    printf("\033[1;36m╚══════════════════════════════════════════════════════════════╝\033[0m\n\n");
    
    printf("  \033[1m[Status]:\033[0m       Overlay Ativo (Sempre no topo)\n");
    printf("  \033[1m[Transparência]:\033[0m %s\n", use_32bit ? "\033[1;32m32-bit RGBA Habilitado\033[0m" : "\033[1;31mFallback 24-bit (Sem Transparência de Fundo)\033[0m");
    printf("  \033[1m[Posição]:\033[0m       Janela em X: %d, Y: %d\n", win_x, win_y);
    printf("  \033[1m[Ajuste Fino]:\033[0m   Offset X: %+d, Offset Y: %+d\n\n", cfg->x_offset, cfg->y_offset);
    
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
    printf("  \033[1;34m────────────────────────────────────────────────────────────\033[0m\n\n");
    
    printf("  \033[1m[Controles Interativos]:\033[0m\n");
    printf("    \033[1;32m1, 2, 3, 4\033[0m  : Seleciona o tipo do cursor diretamente\n");
    printf("    \033[1;32mc / C\033[0m       : Muda a cor do cursor (rotaciona a lista)\n");
    printf("    \033[1;32m+ / -\033[0m       : Aumenta ou diminui o tamanho do cursor\n");
    printf("    \033[1;32mg / G\033[0m       : Aumenta / diminui o gap central (início das linhas)\n");
    printf("    \033[1;32mt / T\033[0m       : Aumenta / diminui a espessura da linha\n");
    printf("    \033[1;32md / D\033[0m       : Alterna ponto central (Tipos 1, 3 e 4)\n");
    printf("    \033[1;32mSetas\033[0m       : Ajuste fino da posição na tela pixel por pixel\n");
    printf("    \033[1;32mr / R\033[0m       : Reseta a posição para o centro absoluto da tela\n");
    printf("    \033[1;31mq / Q\033[0m       : Fecha a janela do overlay e sai da aplicação\n\n");
    printf("  Pressione a tecla desejada... ");
    fflush(stdout);
}

// Processa a sequência de escape das setas do teclado
void process_escape_sequence(int fd, Display *display, Window window, CrosshairConfig *cfg, int *win_x, int *win_y) {
    char seq[3];
    struct timeval tv = {0, 15000}; // 15ms timeout para ler caracteres subsequentes
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(fd, &fds);
    
    if (select(fd + 1, &fds, NULL, NULL, &tv) > 0) {
        if (read(fd, &seq[0], 1) <= 0) return;
        if (select(fd + 1, &fds, NULL, NULL, &tv) > 0) {
            if (read(fd, &seq[1], 1) <= 0) return;
            
            if (seq[0] == '[') {
                int dx = 0, dy = 0;
                switch (seq[1]) {
                    case 'A': // Seta Cima
                        dy = -1;
                        break;
                    case 'B': // Seta Baixo
                        dy = 1;
                        break;
                    case 'C': // Seta Direita
                        dx = 1;
                        break;
                    case 'D': // Seta Esquerda
                        dx = -1;
                        break;
                }
                if (dx != 0 || dy != 0) {
                    *win_x += dx;
                    *win_y += dy;
                    XMoveWindow(display, window, *win_x, *win_y);
                    cfg->x_offset += dx;
                    cfg->y_offset += dy;
                }
            }
        }
    }
}

int main() {
    Display *display = XOpenDisplay(NULL);
    if (!display) {
        fprintf(stderr, "\n\033[1;31mErro: Não foi possível conectar ao servidor X11.\033[0m\n");
        fprintf(stderr, "Certifique-se de que está rodando em um ambiente de janela gráfica (X11/XWayland)\n");
        fprintf(stderr, "e que a variável de ambiente DISPLAY está configurada corretamente.\n\n");
        return 1;
    }

    global_display = display;

    int screen = DefaultScreen(display);
    XVisualInfo vinfo;
    int use_32bit = 0;
    Visual *visual;
    int depth;
    Colormap colormap;

    // Tenta encontrar visual de 32 bits para suporte a transparência (canal alfa)
    if (XMatchVisualInfo(display, screen, 32, TrueColor, &vinfo)) {
        visual = vinfo.visual;
        depth = vinfo.depth;
        colormap = XCreateColormap(display, RootWindow(display, screen), visual, AllocNone);
        use_32bit = 1;
    } else {
        // Fallback para visual padrão
        visual = DefaultVisual(display, screen);
        depth = DefaultDepth(display, screen);
        colormap = DefaultColormap(display, screen);
    }

    // Configuração inicial da janela
    int win_width = 200;
    int win_height = 200;
    int screen_w = DisplayWidth(display, screen);
    int screen_h = DisplayHeight(display, screen);
    int win_x = (screen_w - win_width) / 2;
    int win_y = (screen_h - win_height) / 2;

    XSetWindowAttributes attrs;
    attrs.colormap = colormap;
    attrs.background_pixel = 0; // Transparente se 32-bit (0x00000000)
    attrs.border_pixel = 0;
    attrs.override_redirect = True; // O Window Manager não irá criar bordas ou gerenciar a janela

    unsigned long value_mask = CWColormap | CWBackPixel | CWBorderPixel | CWOverrideRedirect;

    Window window = XCreateWindow(
        display,
        RootWindow(display, screen),
        win_x, win_y,
        win_width, win_height,
        0, // espessura da borda
        depth,
        InputOutput,
        visual,
        value_mask,
        &attrs
    );

    global_window = window;

    // Configura a janela para ignorar cliques do mouse (Click-through)
    XserverRegion region = XFixesCreateRegion(display, NULL, 0);
    XFixesSetWindowShapeRegion(display, window, ShapeInput, 0, 0, region);
    XFixesDestroyRegion(display, region);

    // Configura propriedades EWMH para indicar que é um overlay e deve ficar acima de tudo
    Atom wm_state = XInternAtom(display, "_NET_WM_STATE", False);
    Atom state_above = XInternAtom(display, "_NET_WM_STATE_ABOVE", False);
    XChangeProperty(display, window, wm_state, XA_ATOM, 32, PropModeReplace, (unsigned char *)&state_above, 1);

    Atom wm_type = XInternAtom(display, "_NET_WM_WINDOW_TYPE", False);
    Atom type_utility = XInternAtom(display, "_NET_WM_WINDOW_TYPE_UTILITY", False);
    XChangeProperty(display, window, wm_type, XA_ATOM, 32, PropModeReplace, (unsigned char *)&type_utility, 1);

    // Mapeia (exibe) a janela e limpa
    XMapWindow(display, window);
    XClearWindow(display, window);

    // Cria o contexto gráfico
    GC gc = XCreateGC(display, window, 0, NULL);

    // Registra tratadores de sinais e função de atexit
    atexit(restore_terminal);
    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);

    // Configuração inicial do crosshair
    CrosshairConfig config;
    config.type = CROSS_CLASSIC;
    config.color_idx = 0; // Verde
    config.color = colors[config.color_idx];
    config.size = 12;
    config.gap = 4;
    config.thickness = 2;
    config.draw_dot = 1;
    config.x_offset = 0;
    config.y_offset = 0;

    // Ativa o modo raw no terminal para leitura imediata de teclas
    enable_raw_mode();
    print_status(&config, win_x, win_y, use_32bit);

    // Primeira renderização
    draw_crosshair(display, window, gc, win_width, win_height, &config);

    // Loop de eventos
    int x11_fd = ConnectionNumber(display);
    int max_fd = (x11_fd > STDIN_FILENO) ? x11_fd : STDIN_FILENO;

    while (1) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(STDIN_FILENO, &fds);
        FD_SET(x11_fd, &fds);

        int activity = select(max_fd + 1, &fds, NULL, NULL, NULL);

        if (activity < 0) {
            if (errno == EINTR) continue;
            break;
        }

        // Eventos do Terminal (Input do Usuário)
        if (FD_ISSET(STDIN_FILENO, &fds)) {
            char c;
            if (read(STDIN_FILENO, &c, 1) > 0) {
                if (c == 'q' || c == 'Q') {
                    break;
                }
                
                int updated = 0;

                if (c == 27) { // Sequência de escape (Ex: setas direcionais)
                    process_escape_sequence(STDIN_FILENO, display, window, &config, &win_x, &win_y);
                    updated = 1;
                } else if (c >= '1' && c <= '4') {
                    config.type = (CrosshairType)(c - '0');
                    updated = 1;
                } else if (c == 'c' || c == 'C') {
                    config.color_idx = (config.color_idx + 1) % NUM_COLORS;
                    config.color = colors[config.color_idx];
                    updated = 1;
                } else if (c == '+' || c == '=') {
                    config.size += 2;
                    if (config.size > 80) config.size = 80;
                    updated = 1;
                } else if (c == '-' || c == '_') {
                    config.size -= 2;
                    if (config.size < 2) config.size = 2;
                    updated = 1;
                } else if (c == 'g') {
                    config.gap -= 1;
                    if (config.gap < 0) config.gap = 0;
                    updated = 1;
                } else if (c == 'G') {
                    config.gap += 1;
                    if (config.gap > 50) config.gap = 50;
                    updated = 1;
                } else if (c == 't') {
                    config.thickness -= 1;
                    if (config.thickness < 1) config.thickness = 1;
                    updated = 1;
                } else if (c == 'T') {
                    config.thickness += 1;
                    if (config.thickness > 20) config.thickness = 20;
                    updated = 1;
                } else if (c == 'd' || c == 'D') {
                    config.draw_dot = !config.draw_dot;
                    updated = 1;
                } else if (c == 'r' || c == 'R') {
                    win_x = (screen_w - win_width) / 2;
                    win_y = (screen_h - win_height) / 2;
                    XMoveWindow(display, window, win_x, win_y);
                    config.x_offset = 0;
                    config.y_offset = 0;
                    updated = 1;
                }

                if (updated) {
                    print_status(&config, win_x, win_y, use_32bit);
                    draw_crosshair(display, window, gc, win_width, win_height, &config);
                }
            }
        }

        // Eventos do Servidor X11
        if (FD_ISSET(x11_fd, &fds)) {
            while (XPending(display)) {
                XEvent event;
                XNextEvent(display, &event);
                if (event.type == Expose) {
                    draw_crosshair(display, window, gc, win_width, win_height, &config);
                }
            }
        }
    }

    XFreeGC(display, gc);
    return 0;
}

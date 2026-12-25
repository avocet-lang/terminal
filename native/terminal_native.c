#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "terminal_native.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _MSC_VER
#define AT_THREAD_LOCAL __declspec(thread)
#else
#define AT_THREAD_LOCAL _Thread_local
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#endif

// Error kind constants matching src/error.avo TerminalErrorKind
enum {
    AT_ERR_NONE = 0,
    AT_ERR_IO = 1,
    AT_ERR_NOT_A_TTY = 2,
    AT_ERR_UNSUPPORTED = 3,
    AT_ERR_INVALID_ARGUMENT = 4,
    AT_ERR_INVALID_ENCODING = 5,
    AT_ERR_CLIPBOARD_UNAVAILABLE = 6,
    AT_ERR_PLATFORM = 7,
    AT_ERR_INTERRUPTED = 8,
    AT_ERR_TIMED_OUT = 9
};

// Event kind constants
enum {
    AT_EV_NONE = 0,
    AT_EV_KEY = 1,
    AT_EV_MOUSE = 2,
    AT_EV_RESIZE = 3,
    AT_EV_FOCUS_GAINED = 4,
    AT_EV_FOCUS_LOST = 5,
    AT_EV_PASTE = 6
};

// KeyCode tag constants
enum {
    AT_KEY_CHAR = 1,
    AT_KEY_MODIFIER = 2,
    AT_KEY_ENTER = 3,
    AT_KEY_TAB = 4,
    AT_KEY_BACKTAB = 5,
    AT_KEY_ESC = 6,
    AT_KEY_BACKSPACE = 7,
    AT_KEY_DELETE = 8,
    AT_KEY_INSERT = 9,
    AT_KEY_HOME = 10,
    AT_KEY_END = 11,
    AT_KEY_PAGE_UP = 12,
    AT_KEY_PAGE_DOWN = 13,
    AT_KEY_UP = 14,
    AT_KEY_DOWN = 15,
    AT_KEY_LEFT = 16,
    AT_KEY_RIGHT = 17,
    AT_KEY_CAPS_LOCK = 18,
    AT_KEY_NUM_LOCK = 19,
    AT_KEY_SCROLL_LOCK = 20,
    AT_KEY_PRINT_SCREEN = 21,
    AT_KEY_PAUSE = 22,
    AT_KEY_MENU = 23,
    AT_KEY_FUNCTION = 24,
    AT_KEY_NULL = 25,
    AT_KEY_UNKNOWN = 26
};

// ModifierKey constants
enum {
    AT_MODKEY_LEFT_SHIFT = 1,
    AT_MODKEY_RIGHT_SHIFT = 2,
    AT_MODKEY_LEFT_CTRL = 3,
    AT_MODKEY_RIGHT_CTRL = 4,
    AT_MODKEY_LEFT_ALT = 5,
    AT_MODKEY_RIGHT_ALT = 6,
    AT_MODKEY_LEFT_META = 7,
    AT_MODKEY_RIGHT_META = 8
};

// ModifierSide constants
enum {
    AT_SIDE_UNPRESSED = 0,
    AT_SIDE_LEFT = 1,
    AT_SIDE_RIGHT = 2,
    AT_SIDE_BOTH = 3,
    AT_SIDE_UNKNOWN = 4
};

// KeyEventKind constants
enum {
    AT_KEY_PRESS = 1,
    AT_KEY_REPEAT = 2,
    AT_KEY_RELEASE = 3
};

// MouseEventKind constants
enum {
    AT_MOUSE_DOWN = 1,
    AT_MOUSE_UP = 2,
    AT_MOUSE_DRAG = 3,
    AT_MOUSE_MOVE = 4,
    AT_MOUSE_SCROLL_UP = 5,
    AT_MOUSE_SCROLL_DOWN = 6,
    AT_MOUSE_SCROLL_LEFT = 7,
    AT_MOUSE_SCROLL_RIGHT = 8
};

// MouseButton constants
enum {
    AT_BTN_LEFT = 1,
    AT_BTN_MIDDLE = 2,
    AT_BTN_RIGHT = 3,
    AT_BTN_BACK = 4,
    AT_BTN_FORWARD = 5
};

// ClipboardBackend constants
enum {
    AT_CLIP_UNAVAILABLE = 0,
    AT_CLIP_WIN32 = 1,
    AT_CLIP_WAYLAND = 2,
    AT_CLIP_X11 = 3,
    AT_CLIP_OSC52 = 4
};

#define AT_MAX_HANDLES 64
#define AT_INIT_BUF_CAP 4096

typedef struct {
    int32_t kind;
    int32_t key_code_tag;
    int32_t key_code_arg;
    int32_t key_kind;
    int32_t mod_flags;
    int32_t shift_side;
    int32_t ctrl_side;
    int32_t alt_side;
    int32_t meta_side;
    int32_t mouse_kind;
    int32_t mouse_button;
    int32_t col;
    int32_t row;
    int32_t click_count;
} AtEventData;

typedef struct {
    int32_t in_use;
    int32_t raw_enabled;
    int32_t alternate_screen;
    int32_t cursor_hidden;
    int32_t cursor_shape;
    int32_t mouse_enabled;
    int32_t bracketed_paste;
    int32_t focus_events;
    int32_t enhanced_keyboard;

    uint8_t *out_buf;
    size_t out_len;
    size_t out_cap;

    // Input byte queue (used on Linux and for deterministic parser tests on all OSes)
    uint8_t *in_buf;
    size_t in_len;
    size_t in_cap;

    // Tracked left/right modifier state (Kitty protocol on Linux, Shift scan codes on Windows)
    int32_t left_shift_down;
    int32_t right_shift_down;
    int32_t left_ctrl_down;
    int32_t right_ctrl_down;
    int32_t left_alt_down;
    int32_t right_alt_down;
    int32_t left_meta_down;
    int32_t right_meta_down;

    // Click tracking for double/triple clicks
    int64_t last_click_ms;
    int32_t last_click_btn;
    int32_t last_click_col;
    int32_t last_click_row;
    int32_t last_click_count;

#ifdef _WIN32
    HANDLE h_in;
    HANDLE h_out;
    DWORD orig_in_mode;
    DWORD orig_out_mode;
    int32_t has_orig_in;
    int32_t has_orig_out;
    UINT orig_out_cp;
    int32_t has_orig_cp;
    uint16_t pending_high_surrogate;
    DWORD last_mouse_buttons;
#else
    int stdin_fd;
    int stdout_fd;
    struct termios orig_termios;
    int32_t has_orig_termios;
#endif
} AtSession;

static AtSession g_sessions[AT_MAX_HANDLES];

static AT_THREAD_LOCAL int32_t g_last_err_kind = AT_ERR_NONE;
static AT_THREAD_LOCAL char g_last_err_msg[512];
static AT_THREAD_LOCAL char *g_read_buf = NULL;
static AT_THREAD_LOCAL size_t g_read_cap = 0;

static AT_THREAD_LOCAL AtEventData g_ev;
static AT_THREAD_LOCAL char *g_ev_text = NULL;
static AT_THREAD_LOCAL size_t g_ev_text_cap = 0;

static AT_THREAD_LOCAL char *g_clip_buf = NULL;
static AT_THREAD_LOCAL size_t g_clip_cap = 0;

#ifndef _WIN32
static int g_sigwinch_pipe[2] = { -1, -1 };
static int32_t g_sigwinch_installed = 0;

static void at_sigwinch_handler(int signo) {
    (void)signo;
    if (g_sigwinch_pipe[1] >= 0) {
        int saved = errno;
        uint8_t b = 1;
        ssize_t ignored = write(g_sigwinch_pipe[1], &b, 1);
        (void)ignored;
        errno = saved;
    }
}

static void at_ensure_sigwinch_pipe(void) {
    if (g_sigwinch_installed) {
        return;
    }
    if (pipe(g_sigwinch_pipe) == 0) {
        for (int i = 0; i < 2; i++) {
            int flags = fcntl(g_sigwinch_pipe[i], F_GETFL, 0);
            if (flags >= 0) {
                (void)fcntl(g_sigwinch_pipe[i], F_SETFL, flags | O_NONBLOCK);
            }
            int fdflags = fcntl(g_sigwinch_pipe[i], F_GETFD, 0);
            if (fdflags >= 0) {
                (void)fcntl(g_sigwinch_pipe[i], F_SETFD, fdflags | FD_CLOEXEC);
            }
        }
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = at_sigwinch_handler;
        sa.sa_flags = SA_RESTART;
        (void)sigaction(SIGWINCH, &sa, NULL);
        g_sigwinch_installed = 1;
    }
}
#endif

static int64_t at_monotonic_ms(void) {
#ifdef _WIN32
    return (int64_t)GetTickCount64();
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (int64_t)ts.tv_sec * 1000 + (int64_t)(ts.tv_nsec / 1000000);
    }
    return 0;
#endif
}

static void at_set_error(int32_t kind, const char *msg) {
    g_last_err_kind = kind;
    if (msg != NULL) {
        snprintf(g_last_err_msg, sizeof(g_last_err_msg), "%s", msg);
    } else {
        g_last_err_msg[0] = '\0';
    }
}

static void at_clear_error(void) {
    g_last_err_kind = AT_ERR_NONE;
    g_last_err_msg[0] = '\0';
}

static int32_t at_ensure_buf(char **buf, size_t *cap, size_t needed) {
    if (needed <= *cap && *buf != NULL) {
        return 0;
    }
    size_t next_cap = *cap == 0 ? 256 : *cap;
    while (next_cap < needed) {
        next_cap *= 2;
    }
    char *grown = (char *)realloc(*buf, next_cap);
    if (grown == NULL) {
        at_set_error(AT_ERR_IO, "out of memory growing buffer");
        return -AT_ERR_IO;
    }
    *buf = grown;
    *cap = next_cap;
    return 0;
}

static int32_t at_ensure_read_buf(size_t needed) {
    return at_ensure_buf(&g_read_buf, &g_read_cap, needed);
}

static int32_t at_set_ev_text(const char *data, size_t len) {
    if (at_ensure_buf(&g_ev_text, &g_ev_text_cap, len + 1) != 0) {
        return -AT_ERR_IO;
    }
    if (len > 0) {
        memcpy(g_ev_text, data, len);
    }
    g_ev_text[len] = '\0';
    return 0;
}

#ifdef _WIN32
static int32_t at_set_clip_text(const char *data, size_t len) {
    if (at_ensure_buf(&g_clip_buf, &g_clip_cap, len + 1) != 0) {
        return -AT_ERR_IO;
    }
    if (len > 0) {
        memcpy(g_clip_buf, data, len);
    }
    g_clip_buf[len] = '\0';
    return 0;
}
#endif

static AtSession *at_get_session(int64_t handle) {
    if (handle < 1 || handle > AT_MAX_HANDLES) {
        at_set_error(AT_ERR_INVALID_ARGUMENT, "invalid terminal handle");
        return NULL;
    }
    AtSession *s = &g_sessions[handle - 1];
    if (!s->in_use) {
        at_set_error(AT_ERR_INVALID_ARGUMENT, "terminal handle is closed");
        return NULL;
    }
    return s;
}

static int32_t at_write_raw_now(AtSession *s, const uint8_t *data, size_t len) {
    if (len == 0) {
        return 0;
    }
#ifdef _WIN32
    size_t written_total = 0;
    while (written_total < len) {
        DWORD chunk = (DWORD)((len - written_total) > 65536 ? 65536 : (len - written_total));
        DWORD written = 0;
        if (!WriteFile(s->h_out, data + written_total, chunk, &written, NULL)) {
            at_set_error(AT_ERR_IO, "WriteFile failed on console stdout");
            return -AT_ERR_IO;
        }
        if (written == 0) {
            at_set_error(AT_ERR_IO, "WriteFile wrote 0 bytes");
            return -AT_ERR_IO;
        }
        written_total += (size_t)written;
    }
    return 0;
#else
    size_t written_total = 0;
    while (written_total < len) {
        ssize_t n = write(s->stdout_fd, data + written_total, len - written_total);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            at_set_error(AT_ERR_IO, strerror(errno));
            return -AT_ERR_IO;
        }
        written_total += (size_t)n;
    }
    return 0;
#endif
}

static int32_t at_buf_reserve(AtSession *s, size_t extra) {
    size_t needed = s->out_len + extra;
    if (needed <= s->out_cap && s->out_buf != NULL) {
        return 0;
    }
    size_t next_cap = s->out_cap == 0 ? AT_INIT_BUF_CAP : s->out_cap;
    while (next_cap < needed) {
        next_cap *= 2;
    }
    uint8_t *grown = (uint8_t *)realloc(s->out_buf, next_cap);
    if (grown == NULL) {
        at_set_error(AT_ERR_IO, "out of memory growing terminal output buffer");
        return -AT_ERR_IO;
    }
    s->out_buf = grown;
    s->out_cap = next_cap;
    return 0;
}

static int32_t at_in_append(AtSession *s, const uint8_t *data, size_t len) {
    if (len == 0) {
        return 0;
    }
    size_t needed = s->in_len + len;
    if (needed > s->in_cap || s->in_buf == NULL) {
        size_t next_cap = s->in_cap == 0 ? 1024 : s->in_cap;
        while (next_cap < needed) {
            next_cap *= 2;
        }
        uint8_t *grown = (uint8_t *)realloc(s->in_buf, next_cap);
        if (grown == NULL) {
            at_set_error(AT_ERR_IO, "out of memory growing input buffer");
            return -AT_ERR_IO;
        }
        s->in_buf = grown;
        s->in_cap = next_cap;
    }
    memcpy(s->in_buf + s->in_len, data, len);
    s->in_len += len;
    return 0;
}

static void at_in_consume(AtSession *s, size_t n) {
    if (n >= s->in_len) {
        s->in_len = 0;
        return;
    }
    memmove(s->in_buf, s->in_buf + n, s->in_len - n);
    s->in_len -= n;
}

static int32_t at_str_contains_ci(const char *haystack, const char *needle) {
    if (haystack == NULL || needle == NULL) {
        return 0;
    }
    size_t nlen = strlen(needle);
    if (nlen == 0) {
        return 1;
    }
    for (const char *p = haystack; *p != '\0'; p++) {
        size_t i = 0;
        while (i < nlen && p[i] != '\0') {
            char a = p[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            i++;
        }
        if (i == nlen) {
            return 1;
        }
    }
    return 0;
}

static size_t at_encode_utf8(uint32_t cp, char out[4]) {
    if (cp <= 0x7F) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp <= 0x7FF) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp <= 0xFFFF) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    if (cp <= 0x10FFFF) {
        out[0] = (char)(0xF0 | (cp >> 18));
        out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[3] = (char)(0x80 | (cp & 0x3F));
        return 4;
    }
    return 0;
}

static size_t at_utf8_expected_len(uint8_t first) {
    if ((first & 0x80) == 0) return 1;
    if ((first & 0xE0) == 0xC0) return 2;
    if ((first & 0xF0) == 0xE0) return 3;
    if ((first & 0xF8) == 0xF0) return 4;
    return 1;
}

// ---------- Phase 1 exports ----------

AT_EXPORT int32_t at_platform(void) {
#ifdef _WIN32
    return 2;
#elif defined(__linux__)
    return 1;
#else
    return 0;
#endif
}

AT_EXPORT int32_t at_is_stdin_tty(void) {
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    if (h == INVALID_HANDLE_VALUE || h == NULL) return 0;
    DWORD mode = 0;
    return GetConsoleMode(h, &mode) ? 1 : 0;
#else
    return isatty(STDIN_FILENO) ? 1 : 0;
#endif
}

AT_EXPORT int32_t at_is_stdout_tty(void) {
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h == INVALID_HANDLE_VALUE || h == NULL) return 0;
    DWORD mode = 0;
    return GetConsoleMode(h, &mode) ? 1 : 0;
#else
    return isatty(STDOUT_FILENO) ? 1 : 0;
#endif
}

AT_EXPORT int32_t at_is_stderr_tty(void) {
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    if (h == INVALID_HANDLE_VALUE || h == NULL) return 0;
    DWORD mode = 0;
    return GetConsoleMode(h, &mode) ? 1 : 0;
#else
    return isatty(STDERR_FILENO) ? 1 : 0;
#endif
}

AT_EXPORT int32_t at_detect_color_support(void) {
    const char *no_color = getenv("NO_COLOR");
    if (no_color != NULL && no_color[0] != '\0') {
        return 0;
    }
    if (!at_is_stdout_tty()) {
        const char *force_color = getenv("FORCE_COLOR");
        if (force_color == NULL || force_color[0] == '\0' || strcmp(force_color, "0") == 0) {
            return 0;
        }
    }
    const char *colorterm = getenv("COLORTERM");
    if (at_str_contains_ci(colorterm, "truecolor") || at_str_contains_ci(colorterm, "24bit")) {
        return 3;
    }
    if (getenv("WT_SESSION") != NULL) {
        return 3;
    }
    const char *term_prog = getenv("TERM_PROGRAM");
    if (at_str_contains_ci(term_prog, "wezterm") ||
        at_str_contains_ci(term_prog, "ghostty") ||
        at_str_contains_ci(term_prog, "vscode") ||
        at_str_contains_ci(term_prog, "iterm")) {
        return 3;
    }
    const char *term = getenv("TERM");
    if (term != NULL) {
        if (strcmp(term, "dumb") == 0) {
            return 0;
        }
        if (at_str_contains_ci(term, "direct") ||
            at_str_contains_ci(term, "kitty") ||
            at_str_contains_ci(term, "alacritty") ||
            at_str_contains_ci(term, "foot")) {
            return 3;
        }
        if (at_str_contains_ci(term, "256color")) {
            return 2;
        }
        return 1;
    }
#ifdef _WIN32
    return 3;
#else
    return 1;
#endif
}

AT_EXPORT int32_t at_detect_enhanced_keyboard_support(void) {
#ifdef _WIN32
    return at_is_stdin_tty();
#else
    if (!at_is_stdin_tty()) return 0;
    const char *term = getenv("TERM");
    const char *term_prog = getenv("TERM_PROGRAM");
    if (at_str_contains_ci(term, "kitty") ||
        at_str_contains_ci(term, "ghostty") ||
        at_str_contains_ci(term, "foot") ||
        at_str_contains_ci(term, "alacritty") ||
        at_str_contains_ci(term_prog, "wezterm") ||
        at_str_contains_ci(term_prog, "ghostty") ||
        getenv("KITTY_WINDOW_ID") != NULL) {
        return 1;
    }
    return 0;
#endif
}

AT_EXPORT int32_t at_detect_sync_output_support(void) {
    if (!at_is_stdout_tty()) return 0;
    const char *term = getenv("TERM");
    const char *term_prog = getenv("TERM_PROGRAM");
    if (getenv("WT_SESSION") != NULL ||
        getenv("KITTY_WINDOW_ID") != NULL ||
        at_str_contains_ci(term, "kitty") ||
        at_str_contains_ci(term, "ghostty") ||
        at_str_contains_ci(term, "foot") ||
        at_str_contains_ci(term, "alacritty") ||
        at_str_contains_ci(term_prog, "wezterm") ||
        at_str_contains_ci(term_prog, "ghostty") ||
        at_str_contains_ci(term_prog, "vscode")) {
        return 1;
    }
    return 0;
}

AT_EXPORT int32_t at_detect_osc52_support(void) {
    if (!at_is_stdout_tty()) return 0;
    const char *term = getenv("TERM");
    if (term != NULL && strcmp(term, "dumb") == 0) {
        return 0;
    }
    return 1;
}

static int32_t at_apply_mode(AtSession *s, int32_t raw_mode) {
#ifdef _WIN32
    if (!s->has_orig_in) {
        if (!GetConsoleMode(s->h_in, &s->orig_in_mode)) {
            at_set_error(AT_ERR_NOT_A_TTY, "stdin is not a Windows console");
            return -AT_ERR_NOT_A_TTY;
        }
        s->has_orig_in = 1;
    }
    if (!s->has_orig_out) {
        if (!GetConsoleMode(s->h_out, &s->orig_out_mode)) {
            at_set_error(AT_ERR_NOT_A_TTY, "stdout is not a Windows console");
            return -AT_ERR_NOT_A_TTY;
        }
        s->has_orig_out = 1;
    }
    if (!s->has_orig_cp) {
        s->orig_out_cp = GetConsoleOutputCP();
        s->has_orig_cp = 1;
        SetConsoleOutputCP(CP_UTF8);
    }

    DWORD out_mode = s->orig_out_mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    SetConsoleMode(s->h_out, out_mode);

    DWORD in_mode = s->orig_in_mode;
    if (raw_mode) {
        in_mode &= ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT);
        in_mode |= ENABLE_WINDOW_INPUT | ENABLE_MOUSE_INPUT | ENABLE_EXTENDED_FLAGS;
        in_mode &= ~ENABLE_QUICK_EDIT_MODE;
    }
    if (!SetConsoleMode(s->h_in, in_mode)) {
        at_set_error(AT_ERR_PLATFORM, "SetConsoleMode failed on console stdin");
        return -AT_ERR_PLATFORM;
    }
    s->raw_enabled = raw_mode ? 1 : 0;
    return 0;
#else
    if (!isatty(s->stdin_fd)) {
        at_set_error(AT_ERR_NOT_A_TTY, "stdin is not a TTY");
        return -AT_ERR_NOT_A_TTY;
    }
    if (!s->has_orig_termios) {
        if (tcgetattr(s->stdin_fd, &s->orig_termios) != 0) {
            at_set_error(AT_ERR_IO, strerror(errno));
            return -AT_ERR_IO;
        }
        s->has_orig_termios = 1;
    }
    if (raw_mode) {
        at_ensure_sigwinch_pipe();
        struct termios raw = s->orig_termios;
        raw.c_iflag &= (tcflag_t)~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
        raw.c_oflag &= (tcflag_t)~(OPOST);
        raw.c_lflag &= (tcflag_t)~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
        raw.c_cflag &= (tcflag_t)~(CSIZE | PARENB);
        raw.c_cflag |= CS8;
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        if (tcsetattr(s->stdin_fd, TCSAFLUSH, &raw) != 0) {
            at_set_error(AT_ERR_IO, strerror(errno));
            return -AT_ERR_IO;
        }
        s->raw_enabled = 1;
    } else {
        if (tcsetattr(s->stdin_fd, TCSAFLUSH, &s->orig_termios) != 0) {
            at_set_error(AT_ERR_IO, strerror(errno));
            return -AT_ERR_IO;
        }
        s->raw_enabled = 0;
    }
    return 0;
#endif
}

AT_EXPORT int64_t at_session_begin(int32_t raw_mode) {
    at_clear_error();
    int slot = -1;
    for (int i = 0; i < AT_MAX_HANDLES; i++) {
        if (!g_sessions[i].in_use) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        at_set_error(AT_ERR_IO, "maximum number of open terminal handles exceeded");
        return -AT_ERR_IO;
    }

    AtSession *s = &g_sessions[slot];
    memset(s, 0, sizeof(*s));

#ifdef _WIN32
    s->h_in = GetStdHandle(STD_INPUT_HANDLE);
    s->h_out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (s->h_out == INVALID_HANDLE_VALUE || s->h_out == NULL) {
        at_set_error(AT_ERR_IO, "failed to acquire Windows stdout handle");
        return -AT_ERR_IO;
    }
    DWORD out_mode = 0;
    if (GetConsoleMode(s->h_out, &out_mode)) {
        s->orig_out_mode = out_mode;
        s->has_orig_out = 1;
        SetConsoleMode(s->h_out, out_mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
#else
    s->stdin_fd = STDIN_FILENO;
    s->stdout_fd = STDOUT_FILENO;
#endif

    s->in_use = 1;
    if (raw_mode) {
        int32_t rc = at_apply_mode(s, 1);
        if (rc != 0) {
            s->in_use = 0;
            return (int64_t)rc;
        }
    }
    return (int64_t)(slot + 1);
}

AT_EXPORT int32_t at_set_mode(int64_t handle, int32_t raw_mode) {
    at_clear_error();
    AtSession *s = at_get_session(handle);
    if (s == NULL) {
        return -AT_ERR_INVALID_ARGUMENT;
    }
    return at_apply_mode(s, raw_mode);
}

AT_EXPORT void at_restore(int64_t handle) {
    if (handle < 1 || handle > AT_MAX_HANDLES) {
        return;
    }
    AtSession *s = &g_sessions[handle - 1];
    if (!s->in_use) {
        return;
    }

    if (s->out_len > 0) {
        (void)at_write_raw_now(s, s->out_buf, s->out_len);
        s->out_len = 0;
    }

    if (s->enhanced_keyboard) {
        const char *seq = "\x1b[<u";
        (void)at_write_raw_now(s, (const uint8_t *)seq, strlen(seq));
        s->enhanced_keyboard = 0;
    }
    if (s->focus_events) {
        const char *seq = "\x1b[?1004l";
        (void)at_write_raw_now(s, (const uint8_t *)seq, strlen(seq));
        s->focus_events = 0;
    }
    if (s->bracketed_paste) {
        const char *seq = "\x1b[?2004l";
        (void)at_write_raw_now(s, (const uint8_t *)seq, strlen(seq));
        s->bracketed_paste = 0;
    }
    if (s->mouse_enabled) {
        const char *seq = "\x1b[?1015l\x1b[?1006l\x1b[?1003l\x1b[?1002l\x1b[?1000l";
        (void)at_write_raw_now(s, (const uint8_t *)seq, strlen(seq));
        s->mouse_enabled = 0;
    }
    if (s->cursor_hidden) {
        const char *seq = "\x1b[?25h";
        (void)at_write_raw_now(s, (const uint8_t *)seq, strlen(seq));
        s->cursor_hidden = 0;
    }
    if (s->alternate_screen) {
        const char *seq = "\x1b[?1049l";
        (void)at_write_raw_now(s, (const uint8_t *)seq, strlen(seq));
        s->alternate_screen = 0;
    }

    if (s->raw_enabled) {
        const char *reset = "\x1b[0m";
        (void)at_write_raw_now(s, (const uint8_t *)reset, strlen(reset));
    }

#ifdef _WIN32
    if (s->has_orig_in) {
        SetConsoleMode(s->h_in, s->orig_in_mode);
        s->has_orig_in = 0;
    }
    if (s->has_orig_out) {
        SetConsoleMode(s->h_out, s->orig_out_mode);
        s->has_orig_out = 0;
    }
    if (s->has_orig_cp) {
        SetConsoleOutputCP(s->orig_out_cp);
        s->has_orig_cp = 0;
    }
#else
    if (s->has_orig_termios) {
        (void)tcsetattr(s->stdin_fd, TCSAFLUSH, &s->orig_termios);
        s->has_orig_termios = 0;
    }
#endif

    free(s->out_buf);
    s->out_buf = NULL;
    s->out_len = 0;
    s->out_cap = 0;

    free(s->in_buf);
    s->in_buf = NULL;
    s->in_len = 0;
    s->in_cap = 0;

    s->raw_enabled = 0;
    s->in_use = 0;
}

AT_EXPORT void at_mark_alternate_screen(int64_t handle, int32_t enabled) {
    AtSession *s = at_get_session(handle);
    if (s != NULL) s->alternate_screen = enabled ? 1 : 0;
}

AT_EXPORT void at_mark_cursor_hidden(int64_t handle, int32_t hidden) {
    AtSession *s = at_get_session(handle);
    if (s != NULL) s->cursor_hidden = hidden ? 1 : 0;
}

AT_EXPORT int32_t at_is_cursor_hidden(int64_t handle) {
    AtSession *s = at_get_session(handle);
    return s != NULL ? s->cursor_hidden : 0;
}

AT_EXPORT void at_mark_cursor_shape(int64_t handle, int32_t shape) {
    AtSession *s = at_get_session(handle);
    if (s != NULL) s->cursor_shape = shape;
}

AT_EXPORT int32_t at_get_cursor_shape(int64_t handle) {
    AtSession *s = at_get_session(handle);
    return s != NULL ? s->cursor_shape : 0;
}

AT_EXPORT void at_mark_mouse_enabled(int64_t handle, int32_t enabled) {
    AtSession *s = at_get_session(handle);
    if (s != NULL) s->mouse_enabled = enabled ? 1 : 0;
}

AT_EXPORT void at_mark_bracketed_paste(int64_t handle, int32_t enabled) {
    AtSession *s = at_get_session(handle);
    if (s != NULL) s->bracketed_paste = enabled ? 1 : 0;
}

AT_EXPORT void at_mark_focus_events(int64_t handle, int32_t enabled) {
    AtSession *s = at_get_session(handle);
    if (s != NULL) s->focus_events = enabled ? 1 : 0;
}

AT_EXPORT void at_mark_enhanced_keyboard(int64_t handle, int32_t enabled) {
    AtSession *s = at_get_session(handle);
    if (s != NULL) s->enhanced_keyboard = enabled ? 1 : 0;
}

AT_EXPORT int32_t at_query_size(int64_t handle, int32_t *out_cols, int32_t *out_rows) {
    at_clear_error();
    if (out_cols == NULL || out_rows == NULL) {
        at_set_error(AT_ERR_INVALID_ARGUMENT, "null size output pointer");
        return -AT_ERR_INVALID_ARGUMENT;
    }
    AtSession *s = at_get_session(handle);
    if (s == NULL) {
        return -AT_ERR_INVALID_ARGUMENT;
    }

#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (!GetConsoleScreenBufferInfo(s->h_out, &csbi)) {
        at_set_error(AT_ERR_NOT_A_TTY, "GetConsoleScreenBufferInfo failed");
        return -AT_ERR_NOT_A_TTY;
    }
    int32_t cols = (int32_t)(csbi.srWindow.Right - csbi.srWindow.Left + 1);
    int32_t rows = (int32_t)(csbi.srWindow.Bottom - csbi.srWindow.Top + 1);
    *out_cols = cols > 0 ? cols : 0;
    *out_rows = rows > 0 ? rows : 0;
    return 0;
#else
    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    if (ioctl(s->stdout_fd, TIOCGWINSZ, &ws) != 0) {
        if (errno == ENOTTY || errno == EINVAL) {
            at_set_error(AT_ERR_NOT_A_TTY, "stdout is not a TTY");
            return -AT_ERR_NOT_A_TTY;
        }
        at_set_error(AT_ERR_IO, strerror(errno));
        return -AT_ERR_IO;
    }
    *out_cols = (int32_t)ws.ws_col;
    *out_rows = (int32_t)ws.ws_row;
    return 0;
#endif
}

AT_EXPORT int32_t at_query_cursor_position(int64_t handle, int32_t *out_col, int32_t *out_row) {
    at_clear_error();
    if (out_col == NULL || out_row == NULL) {
        at_set_error(AT_ERR_INVALID_ARGUMENT, "null cursor output pointer");
        return -AT_ERR_INVALID_ARGUMENT;
    }
    AtSession *s = at_get_session(handle);
    if (s == NULL) {
        return -AT_ERR_INVALID_ARGUMENT;
    }

#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (!GetConsoleScreenBufferInfo(s->h_out, &csbi)) {
        at_set_error(AT_ERR_NOT_A_TTY, "GetConsoleScreenBufferInfo failed");
        return -AT_ERR_NOT_A_TTY;
    }
    int32_t col = (int32_t)(csbi.dwCursorPosition.X - csbi.srWindow.Left);
    int32_t row = (int32_t)(csbi.dwCursorPosition.Y - csbi.srWindow.Top);
    *out_col = col > 0 ? col : 0;
    *out_row = row > 0 ? row : 0;
    return 0;
#else
    if (!isatty(s->stdin_fd) || !isatty(s->stdout_fd)) {
        at_set_error(AT_ERR_NOT_A_TTY, "cursor position query requires a TTY");
        return -AT_ERR_NOT_A_TTY;
    }

    int32_t temp_raw = 0;
    if (!s->raw_enabled) {
        int32_t rc = at_apply_mode(s, 1);
        if (rc != 0) {
            return rc;
        }
        temp_raw = 1;
    }

    if (s->out_len > 0) {
        int32_t frc = at_write_raw_now(s, s->out_buf, s->out_len);
        s->out_len = 0;
        if (frc != 0) {
            if (temp_raw) (void)at_apply_mode(s, 0);
            return frc;
        }
    }

    const char *dsr = "\x1b[6n";
    int32_t wrc = at_write_raw_now(s, (const uint8_t *)dsr, 4);
    if (wrc != 0) {
        if (temp_raw) (void)at_apply_mode(s, 0);
        return wrc;
    }

    char resp[64];
    size_t rlen = 0;
    int32_t found = 0;
    while (rlen + 1 < sizeof(resp)) {
        struct pollfd pfd;
        pfd.fd = s->stdin_fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int prc = poll(&pfd, 1, 200);
        if (prc == 0) {
            if (temp_raw) (void)at_apply_mode(s, 0);
            at_set_error(AT_ERR_TIMED_OUT, "timed out waiting for cursor position report");
            return -AT_ERR_TIMED_OUT;
        }
        if (prc < 0) {
            if (errno == EINTR) continue;
            if (temp_raw) (void)at_apply_mode(s, 0);
            at_set_error(AT_ERR_IO, strerror(errno));
            return -AT_ERR_IO;
        }
        char ch = 0;
        ssize_t n = read(s->stdin_fd, &ch, 1);
        if (n <= 0) {
            break;
        }
        resp[rlen++] = ch;
        if (ch == 'R') {
            found = 1;
            break;
        }
    }
    resp[rlen] = '\0';
    if (temp_raw) {
        (void)at_apply_mode(s, 0);
    }

    if (!found) {
        at_set_error(AT_ERR_IO, "incomplete cursor position response");
        return -AT_ERR_IO;
    }
    const char *csi = strstr(resp, "\x1b[");
    int row1 = 0;
    int col1 = 0;
    if (csi == NULL || sscanf(csi, "\x1b[%d;%dR", &row1, &col1) != 2) {
        at_set_error(AT_ERR_INVALID_ENCODING, "malformed cursor position response");
        return -AT_ERR_INVALID_ENCODING;
    }
    *out_col = col1 > 0 ? (int32_t)(col1 - 1) : 0;
    *out_row = row1 > 0 ? (int32_t)(row1 - 1) : 0;
    return 0;
#endif
}

AT_EXPORT int32_t at_buf_append_str(int64_t handle, const char *data, int64_t len) {
    at_clear_error();
    if (len < 0) {
        at_set_error(AT_ERR_INVALID_ARGUMENT, "negative string length");
        return -AT_ERR_INVALID_ARGUMENT;
    }
    if (len == 0) {
        return 0;
    }
    if (data == NULL) {
        at_set_error(AT_ERR_INVALID_ARGUMENT, "null string pointer");
        return -AT_ERR_INVALID_ARGUMENT;
    }
    AtSession *s = at_get_session(handle);
    if (s == NULL) {
        return -AT_ERR_INVALID_ARGUMENT;
    }
    int32_t rc = at_buf_reserve(s, (size_t)len);
    if (rc != 0) {
        return rc;
    }
    memcpy(s->out_buf + s->out_len, data, (size_t)len);
    s->out_len += (size_t)len;
    return 0;
}

AT_EXPORT int32_t at_buf_append_byte(int64_t handle, uint8_t byte) {
    at_clear_error();
    AtSession *s = at_get_session(handle);
    if (s == NULL) {
        return -AT_ERR_INVALID_ARGUMENT;
    }
    int32_t rc = at_buf_reserve(s, 1);
    if (rc != 0) {
        return rc;
    }
    s->out_buf[s->out_len++] = byte;
    return 0;
}

AT_EXPORT int32_t at_flush(int64_t handle) {
    at_clear_error();
    AtSession *s = at_get_session(handle);
    if (s == NULL) {
        return -AT_ERR_INVALID_ARGUMENT;
    }
    int32_t rc = at_write_raw_now(s, s->out_buf, s->out_len);
    if (rc == 0) {
        s->out_len = 0;
    }
    return rc;
}

AT_EXPORT int32_t at_read_char(int64_t handle) {
    at_clear_error();
    AtSession *s = at_get_session(handle);
    if (s == NULL) {
        return -AT_ERR_INVALID_ARGUMENT;
    }
    if (at_ensure_read_buf(16) != 0) {
        return -AT_ERR_IO;
    }

#ifdef _WIN32
    uint8_t b0 = 0;
    DWORD got = 0;
    if (!ReadFile(s->h_in, &b0, 1, &got, NULL)) {
        at_set_error(AT_ERR_IO, "ReadFile failed on console stdin");
        return -AT_ERR_IO;
    }
    if (got == 0) {
        g_read_buf[0] = '\0';
        return 0;
    }
    size_t expected = at_utf8_expected_len(b0);
    g_read_buf[0] = (char)b0;
    for (size_t i = 1; i < expected; i++) {
        uint8_t bi = 0;
        DWORD gi = 0;
        if (!ReadFile(s->h_in, &bi, 1, &gi, NULL) || gi == 0) {
            break;
        }
        g_read_buf[i] = (char)bi;
    }
    g_read_buf[expected] = '\0';
    return (int32_t)expected;
#else
    uint8_t b0 = 0;
    ssize_t n = 0;
    do {
        n = read(s->stdin_fd, &b0, 1);
    } while (n < 0 && errno == EINTR);
    if (n < 0) {
        at_set_error(AT_ERR_IO, strerror(errno));
        return -AT_ERR_IO;
    }
    if (n == 0) {
        g_read_buf[0] = '\0';
        return 0;
    }
    size_t expected = at_utf8_expected_len(b0);
    g_read_buf[0] = (char)b0;
    size_t got = 1;
    while (got < expected) {
        uint8_t bi = 0;
        ssize_t ni = 0;
        do {
            ni = read(s->stdin_fd, &bi, 1);
        } while (ni < 0 && errno == EINTR);
        if (ni <= 0) {
            break;
        }
        g_read_buf[got++] = (char)bi;
    }
    g_read_buf[got] = '\0';
    return (int32_t)got;
#endif
}

AT_EXPORT int32_t at_read_line(int64_t handle, int32_t echo_input) {
    at_clear_error();
    AtSession *s = at_get_session(handle);
    if (s == NULL) {
        return -AT_ERR_INVALID_ARGUMENT;
    }
    if (at_ensure_read_buf(256) != 0) {
        return -AT_ERR_IO;
    }

#ifdef _WIN32
    DWORD saved_mode = 0;
    int32_t restore_echo = 0;
    if (!echo_input && GetConsoleMode(s->h_in, &saved_mode)) {
        SetConsoleMode(s->h_in, saved_mode & ~ENABLE_ECHO_INPUT);
        restore_echo = 1;
    }
    size_t len = 0;
    int32_t got_any = 0;
    for (;;) {
        uint8_t ch = 0;
        DWORD got = 0;
        if (!ReadFile(s->h_in, &ch, 1, &got, NULL)) {
            if (restore_echo) SetConsoleMode(s->h_in, saved_mode);
            at_set_error(AT_ERR_IO, "ReadFile failed reading line");
            return -AT_ERR_IO;
        }
        if (got == 0) {
            break;
        }
        got_any = 1;
        if (ch == '\n') {
            break;
        }
        if (ch == '\r') {
            if (s->raw_enabled) {
                break;
            }
            continue;
        }
        if (at_ensure_read_buf(len + 2) != 0) {
            if (restore_echo) SetConsoleMode(s->h_in, saved_mode);
            return -AT_ERR_IO;
        }
        g_read_buf[len++] = (char)ch;
    }
    if (restore_echo) {
        SetConsoleMode(s->h_in, saved_mode);
        const char *nl = "\r\n";
        (void)at_write_raw_now(s, (const uint8_t *)nl, 2);
    }
    g_read_buf[len] = '\0';
    if (!got_any && len == 0) {
        return 0;
    }
    return (int32_t)(len + 1);
#else
    struct termios saved_t;
    int32_t restore_echo = 0;
    if (!echo_input && !s->raw_enabled && isatty(s->stdin_fd)) {
        if (tcgetattr(s->stdin_fd, &saved_t) == 0) {
            struct termios noecho = saved_t;
            noecho.c_lflag &= (tcflag_t)~(ECHO);
            if (tcsetattr(s->stdin_fd, TCSAFLUSH, &noecho) == 0) {
                restore_echo = 1;
            }
        }
    }

    size_t len = 0;
    int32_t got_any = 0;
    for (;;) {
        uint8_t ch = 0;
        ssize_t n = 0;
        do {
            n = read(s->stdin_fd, &ch, 1);
        } while (n < 0 && errno == EINTR);
        if (n < 0) {
            if (restore_echo) (void)tcsetattr(s->stdin_fd, TCSAFLUSH, &saved_t);
            at_set_error(AT_ERR_IO, strerror(errno));
            return -AT_ERR_IO;
        }
        if (n == 0) {
            break;
        }
        got_any = 1;
        if (ch == '\n') {
            break;
        }
        if (ch == '\r') {
            if (s->raw_enabled) {
                break;
            }
            continue;
        }
        if (s->raw_enabled && (ch == 0x7f || ch == 0x08)) {
            if (len > 0) {
                len--;
                if (echo_input) {
                    const char *bs = "\b \b";
                    (void)at_write_raw_now(s, (const uint8_t *)bs, 3);
                }
            }
            continue;
        }
        if (s->raw_enabled && ch == 0x03) {
            if (restore_echo) (void)tcsetattr(s->stdin_fd, TCSAFLUSH, &saved_t);
            at_set_error(AT_ERR_INTERRUPTED, "interrupted by Ctrl+C");
            return -AT_ERR_INTERRUPTED;
        }
        if (at_ensure_read_buf(len + 2) != 0) {
            if (restore_echo) (void)tcsetattr(s->stdin_fd, TCSAFLUSH, &saved_t);
            return -AT_ERR_IO;
        }
        g_read_buf[len++] = (char)ch;
        if (s->raw_enabled && echo_input) {
            (void)at_write_raw_now(s, &ch, 1);
        }
    }

    if (restore_echo) {
        (void)tcsetattr(s->stdin_fd, TCSAFLUSH, &saved_t);
        const char *nl = "\n";
        (void)at_write_raw_now(s, (const uint8_t *)nl, 1);
    } else if (s->raw_enabled) {
        const char *nl = "\r\n";
        (void)at_write_raw_now(s, (const uint8_t *)nl, 2);
    }

    g_read_buf[len] = '\0';
    if (!got_any && len == 0) {
        return 0;
    }
    return (int32_t)(len + 1);
#endif
}

AT_EXPORT const char *at_read_result_str(void) {
    return g_read_buf != NULL ? g_read_buf : "";
}

// ---------- Phase 2: Event Parser & Poller ----------

static int32_t at_side_from_pair(int32_t left_down, int32_t right_down, int32_t active) {
    if (!active) {
        return AT_SIDE_UNPRESSED;
    }
    if (left_down && right_down) return AT_SIDE_BOTH;
    if (left_down) return AT_SIDE_LEFT;
    if (right_down) return AT_SIDE_RIGHT;
    return AT_SIDE_UNKNOWN;
}

static void at_fill_sides_from_session(AtSession *s, AtEventData *ev) {
    ev->shift_side = at_side_from_pair(s->left_shift_down, s->right_shift_down, (ev->mod_flags & 1) != 0);
    ev->ctrl_side = at_side_from_pair(s->left_ctrl_down, s->right_ctrl_down, (ev->mod_flags & 2) != 0);
    ev->alt_side = at_side_from_pair(s->left_alt_down, s->right_alt_down, (ev->mod_flags & 4) != 0);
    ev->meta_side = at_side_from_pair(s->left_meta_down, s->right_meta_down, (ev->mod_flags & 8) != 0);
}

static void at_update_tracked_mod(AtSession *s, int32_t mod_key, int32_t is_down) {
    switch (mod_key) {
        case AT_MODKEY_LEFT_SHIFT: s->left_shift_down = is_down; break;
        case AT_MODKEY_RIGHT_SHIFT: s->right_shift_down = is_down; break;
        case AT_MODKEY_LEFT_CTRL: s->left_ctrl_down = is_down; break;
        case AT_MODKEY_RIGHT_CTRL: s->right_ctrl_down = is_down; break;
        case AT_MODKEY_LEFT_ALT: s->left_alt_down = is_down; break;
        case AT_MODKEY_RIGHT_ALT: s->right_alt_down = is_down; break;
        case AT_MODKEY_LEFT_META: s->left_meta_down = is_down; break;
        case AT_MODKEY_RIGHT_META: s->right_meta_down = is_down; break;
        default: break;
    }
}

static int32_t at_xterm_mod_flags(int32_t param) {
    if (param <= 1) return 0;
    int32_t bits = param - 1;
    int32_t flags = 0;
    if (bits & 1) flags |= 1; // Shift
    if (bits & 2) flags |= 4; // Alt
    if (bits & 4) flags |= 2; // Ctrl
    if (bits & 8) flags |= 8; // Meta/Super
    return flags;
}

static int32_t at_record_click(AtSession *s, int32_t btn, int32_t col, int32_t row) {
    int64_t now = at_monotonic_ms();
    if (s->last_click_btn == btn &&
        s->last_click_col == col &&
        s->last_click_row == row &&
        (now - s->last_click_ms) <= 400) {
        s->last_click_count += 1;
    } else {
        s->last_click_count = 1;
    }
    s->last_click_ms = now;
    s->last_click_btn = btn;
    s->last_click_col = col;
    s->last_click_row = row;
    return s->last_click_count;
}

static void at_reset_ev(void) {
    memset(&g_ev, 0, sizeof(g_ev));
    (void)at_set_ev_text("", 0);
}

// Parse one ANSI/VT/Kitty/SGR/Paste/UTF-8 event from s->in_buf.
// Returns: 1 = event parsed into g_ev, 0 = need more bytes (incomplete sequence).
static int32_t at_parse_next_from_buf(AtSession *s, int32_t finalize_incomplete) {
    if (s->in_len == 0) {
        return 0;
    }
    const uint8_t *buf = s->in_buf;
    size_t len = s->in_len;
    uint8_t b0 = buf[0];

    at_reset_ev();

    // 1. Escape sequences
    if (b0 == 0x1B) {
        if (len == 1) {
            if (!finalize_incomplete) {
                return 0;
            }
            g_ev.kind = AT_EV_KEY;
            g_ev.key_code_tag = AT_KEY_ESC;
            g_ev.key_kind = AT_KEY_PRESS;
            at_in_consume(s, 1);
            return 1;
        }

        uint8_t b1 = buf[1];

        // 1a. CSI sequence: ESC [
        if (b1 == '[') {
            // Check Bracketed Paste start: ESC [ 2 0 0 ~
            if (len >= 6 && memcmp(buf, "\x1b[200~", 6) == 0) {
                const char *end_marker = "\x1b[201~";
                for (size_t i = 6; i + 6 <= len; i++) {
                    if (memcmp(buf + i, end_marker, 6) == 0) {
                        g_ev.kind = AT_EV_PASTE;
                        (void)at_set_ev_text((const char *)(buf + 6), i - 6);
                        at_in_consume(s, i + 6);
                        return 1;
                    }
                }
                if (!finalize_incomplete) {
                    return 0;
                }
                g_ev.kind = AT_EV_PASTE;
                (void)at_set_ev_text((const char *)(buf + 6), len - 6);
                at_in_consume(s, len);
                return 1;
            }

            // Legacy X10 mouse: ESC [ M cb cx cy
            if (len >= 3 && buf[2] == 'M') {
                if (len < 6) {
                    return 0;
                }
                int32_t cb = (int32_t)buf[3] - 32;
                int32_t col = (int32_t)buf[4] - 33;
                int32_t row = (int32_t)buf[5] - 33;
                if (col < 0) col = 0;
                if (row < 0) row = 0;
                g_ev.kind = AT_EV_MOUSE;
                g_ev.col = col;
                g_ev.row = row;
                g_ev.click_count = 1;
                if (cb & 4) g_ev.mod_flags |= 1;
                if (cb & 8) g_ev.mod_flags |= 4;
                if (cb & 16) g_ev.mod_flags |= 2;
                at_fill_sides_from_session(s, &g_ev);

                int32_t low = cb & 3;
                if (cb & 64) {
                    if (low == 0) g_ev.mouse_kind = AT_MOUSE_SCROLL_UP;
                    else if (low == 1) g_ev.mouse_kind = AT_MOUSE_SCROLL_DOWN;
                    else if (low == 2) g_ev.mouse_kind = AT_MOUSE_SCROLL_LEFT;
                    else g_ev.mouse_kind = AT_MOUSE_SCROLL_RIGHT;
                } else if (cb & 32) {
                    if (low == 3) {
                        g_ev.mouse_kind = AT_MOUSE_MOVE;
                    } else {
                        g_ev.mouse_kind = AT_MOUSE_DRAG;
                        g_ev.mouse_button = low == 0 ? AT_BTN_LEFT : (low == 1 ? AT_BTN_MIDDLE : AT_BTN_RIGHT);
                    }
                } else if (low == 3) {
                    g_ev.mouse_kind = AT_MOUSE_UP;
                    g_ev.mouse_button = AT_BTN_LEFT;
                } else {
                    g_ev.mouse_kind = AT_MOUSE_DOWN;
                    g_ev.mouse_button = low == 0 ? AT_BTN_LEFT : (low == 1 ? AT_BTN_MIDDLE : AT_BTN_RIGHT);
                    g_ev.click_count = at_record_click(s, g_ev.mouse_button, col, row);
                }
                at_in_consume(s, 6);
                return 1;
            }

            // Locate CSI final byte (0x40..0x7E)
            size_t final_idx = 0;
            for (size_t i = 2; i < len; i++) {
                if (buf[i] >= 0x40 && buf[i] <= 0x7E) {
                    final_idx = i;
                    break;
                }
            }
            if (final_idx == 0) {
                if (!finalize_incomplete && len < 64) {
                    return 0;
                }
                g_ev.kind = AT_EV_KEY;
                g_ev.key_code_tag = AT_KEY_UNKNOWN;
                g_ev.key_kind = AT_KEY_PRESS;
                at_in_consume(s, len);
                return 1;
            }

            uint8_t final_ch = buf[final_idx];
            size_t body_len = final_idx - 2;
            char body[128];
            size_t copy_len = body_len < sizeof(body) - 1 ? body_len : sizeof(body) - 1;
            if (copy_len > 0) {
                memcpy(body, buf + 2, copy_len);
            }
            body[copy_len] = '\0';

            // SGR 1006 Mouse: ESC [ < btn ; col ; row (M|m)
            if (body[0] == '<' && (final_ch == 'M' || final_ch == 'm')) {
                int cb = 0, col1 = 1, row1 = 1;
                if (sscanf(body + 1, "%d;%d;%d", &cb, &col1, &row1) == 3) {
                    int32_t col = col1 > 0 ? col1 - 1 : 0;
                    int32_t row = row1 > 0 ? row1 - 1 : 0;
                    g_ev.kind = AT_EV_MOUSE;
                    g_ev.col = col;
                    g_ev.row = row;
                    g_ev.click_count = 1;
                    if (cb & 4) g_ev.mod_flags |= 1;
                    if (cb & 8) g_ev.mod_flags |= 4;
                    if (cb & 16) g_ev.mod_flags |= 2;
                    at_fill_sides_from_session(s, &g_ev);

                    int32_t btn_bits = cb & 3;
                    int32_t btn = AT_BTN_LEFT;
                    if (cb & 128) {
                        btn = btn_bits == 0 ? AT_BTN_BACK : AT_BTN_FORWARD;
                    } else if (btn_bits == 0) {
                        btn = AT_BTN_LEFT;
                    } else if (btn_bits == 1) {
                        btn = AT_BTN_MIDDLE;
                    } else if (btn_bits == 2) {
                        btn = AT_BTN_RIGHT;
                    }

                    if (cb & 64) {
                        if (btn_bits == 0) g_ev.mouse_kind = AT_MOUSE_SCROLL_UP;
                        else if (btn_bits == 1) g_ev.mouse_kind = AT_MOUSE_SCROLL_DOWN;
                        else if (btn_bits == 2) g_ev.mouse_kind = AT_MOUSE_SCROLL_LEFT;
                        else g_ev.mouse_kind = AT_MOUSE_SCROLL_RIGHT;
                    } else if (cb & 32) {
                        if (btn_bits == 3 && !(cb & 128)) {
                            g_ev.mouse_kind = AT_MOUSE_MOVE;
                        } else {
                            g_ev.mouse_kind = AT_MOUSE_DRAG;
                            g_ev.mouse_button = btn;
                        }
                    } else if (final_ch == 'm') {
                        g_ev.mouse_kind = AT_MOUSE_UP;
                        g_ev.mouse_button = btn;
                    } else {
                        g_ev.mouse_kind = AT_MOUSE_DOWN;
                        g_ev.mouse_button = btn;
                        g_ev.click_count = at_record_click(s, btn, col, row);
                    }
                    at_in_consume(s, final_idx + 1);
                    return 1;
                }
            }

            // Focus events: ESC [ I / ESC [ O
            if (body_len == 0 && final_ch == 'I') {
                g_ev.kind = AT_EV_FOCUS_GAINED;
                at_in_consume(s, final_idx + 1);
                return 1;
            }
            if (body_len == 0 && final_ch == 'O') {
                g_ev.kind = AT_EV_FOCUS_LOST;
                at_in_consume(s, final_idx + 1);
                return 1;
            }

            // Kitty keyboard protocol: ESC [ code[:shifted[:base]] [; mod[:event_type]] u
            if (final_ch == 'u') {
                int code = 0;
                int mod_param = 1;
                int ev_type = 1;

                char *semi = strchr(body, ';');
                code = atoi(body);
                if (semi != NULL) {
                    char *colon = strchr(semi + 1, ':');
                    mod_param = atoi(semi + 1);
                    if (colon != NULL) {
                        ev_type = atoi(colon + 1);
                    }
                }

                g_ev.kind = AT_EV_KEY;
                g_ev.key_kind = ev_type == 2 ? AT_KEY_REPEAT : (ev_type == 3 ? AT_KEY_RELEASE : AT_KEY_PRESS);
                g_ev.mod_flags = at_xterm_mod_flags(mod_param);

                int32_t mod_key = 0;
                switch (code) {
                    case 57441: mod_key = AT_MODKEY_LEFT_SHIFT; break;
                    case 57442: mod_key = AT_MODKEY_LEFT_CTRL; break;
                    case 57443: mod_key = AT_MODKEY_LEFT_ALT; break;
                    case 57444: mod_key = AT_MODKEY_LEFT_META; break;
                    case 57447: mod_key = AT_MODKEY_RIGHT_SHIFT; break;
                    case 57448: mod_key = AT_MODKEY_RIGHT_CTRL; break;
                    case 57449: mod_key = AT_MODKEY_RIGHT_ALT; break;
                    case 57450: mod_key = AT_MODKEY_RIGHT_META; break;
                    default: break;
                }

                if (mod_key != 0) {
                    int32_t is_down = (g_ev.key_kind != AT_KEY_RELEASE) ? 1 : 0;
                    at_update_tracked_mod(s, mod_key, is_down);
                    // Reflect the pressed modifier in mod_flags as well if pressed
                    if (is_down) {
                        if (mod_key == AT_MODKEY_LEFT_SHIFT || mod_key == AT_MODKEY_RIGHT_SHIFT) g_ev.mod_flags |= 1;
                        if (mod_key == AT_MODKEY_LEFT_CTRL || mod_key == AT_MODKEY_RIGHT_CTRL) g_ev.mod_flags |= 2;
                        if (mod_key == AT_MODKEY_LEFT_ALT || mod_key == AT_MODKEY_RIGHT_ALT) g_ev.mod_flags |= 4;
                        if (mod_key == AT_MODKEY_LEFT_META || mod_key == AT_MODKEY_RIGHT_META) g_ev.mod_flags |= 8;
                    }
                    g_ev.key_code_tag = AT_KEY_MODIFIER;
                    g_ev.key_code_arg = mod_key;
                    at_fill_sides_from_session(s, &g_ev);
                } else {
                    at_fill_sides_from_session(s, &g_ev);
                    switch (code) {
                        case 13: g_ev.key_code_tag = AT_KEY_ENTER; break;
                        case 9:
                            g_ev.key_code_tag = (g_ev.mod_flags & 1) ? AT_KEY_BACKTAB : AT_KEY_TAB;
                            break;
                        case 27: g_ev.key_code_tag = AT_KEY_ESC; break;
                        case 127: g_ev.key_code_tag = AT_KEY_BACKSPACE; break;
                        case 57358: g_ev.key_code_tag = AT_KEY_CAPS_LOCK; break;
                        case 57359: g_ev.key_code_tag = AT_KEY_SCROLL_LOCK; break;
                        case 57360: g_ev.key_code_tag = AT_KEY_NUM_LOCK; break;
                        case 57361: g_ev.key_code_tag = AT_KEY_PRINT_SCREEN; break;
                        case 57362: g_ev.key_code_tag = AT_KEY_PAUSE; break;
                        case 57363: g_ev.key_code_tag = AT_KEY_MENU; break;
                        default: {
                            if (code > 0 && code <= 0x10FFFF) {
                                char utf8[4];
                                size_t ulen = at_encode_utf8((uint32_t)code, utf8);
                                g_ev.key_code_tag = AT_KEY_CHAR;
                                (void)at_set_ev_text(utf8, ulen);
                            } else {
                                g_ev.key_code_tag = AT_KEY_UNKNOWN;
                            }
                            break;
                        }
                    }
                }
                at_in_consume(s, final_idx + 1);
                return 1;
            }

            // Standard CSI keys (arrows, Home/End, BackTab, F1-F12, Ins/Del/PgUp/PgDn)
            int p1 = 0;
            int p2 = 1;
            int ev_type = 1;
            if (body_len > 0) {
                char *semi = strchr(body, ';');
                p1 = atoi(body);
                if (semi != NULL) {
                    char *colon = strchr(semi + 1, ':');
                    p2 = atoi(semi + 1);
                    if (colon != NULL) {
                        ev_type = atoi(colon + 1);
                    }
                }
            }

            g_ev.kind = AT_EV_KEY;
            g_ev.key_kind = ev_type == 2 ? AT_KEY_REPEAT : (ev_type == 3 ? AT_KEY_RELEASE : AT_KEY_PRESS);
            g_ev.mod_flags = at_xterm_mod_flags(p2);
            at_fill_sides_from_session(s, &g_ev);

            switch (final_ch) {
                case 'A': g_ev.key_code_tag = AT_KEY_UP; break;
                case 'B': g_ev.key_code_tag = AT_KEY_DOWN; break;
                case 'C': g_ev.key_code_tag = AT_KEY_RIGHT; break;
                case 'D': g_ev.key_code_tag = AT_KEY_LEFT; break;
                case 'H': g_ev.key_code_tag = AT_KEY_HOME; break;
                case 'F': g_ev.key_code_tag = AT_KEY_END; break;
                case 'Z':
                    g_ev.key_code_tag = AT_KEY_BACKTAB;
                    g_ev.mod_flags |= 1;
                    at_fill_sides_from_session(s, &g_ev);
                    break;
                case 'P': g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 1; break;
                case 'Q': g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 2; break;
                case 'R': g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 3; break;
                case 'S': g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 4; break;
                case '~': {
                    switch (p1) {
                        case 1:
                        case 7: g_ev.key_code_tag = AT_KEY_HOME; break;
                        case 2: g_ev.key_code_tag = AT_KEY_INSERT; break;
                        case 3: g_ev.key_code_tag = AT_KEY_DELETE; break;
                        case 4:
                        case 8: g_ev.key_code_tag = AT_KEY_END; break;
                        case 5: g_ev.key_code_tag = AT_KEY_PAGE_UP; break;
                        case 6: g_ev.key_code_tag = AT_KEY_PAGE_DOWN; break;
                        case 11: g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 1; break;
                        case 12: g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 2; break;
                        case 13: g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 3; break;
                        case 14: g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 4; break;
                        case 15: g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 5; break;
                        case 17: g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 6; break;
                        case 18: g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 7; break;
                        case 19: g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 8; break;
                        case 20: g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 9; break;
                        case 21: g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 10; break;
                        case 23: g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 11; break;
                        case 24: g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 12; break;
                        default: g_ev.key_code_tag = AT_KEY_UNKNOWN; break;
                    }
                    break;
                }
                default:
                    g_ev.key_code_tag = AT_KEY_UNKNOWN;
                    break;
            }
            at_in_consume(s, final_idx + 1);
            return 1;
        }

        // 1b. SS3 sequence: ESC O <ch> (F1-F4, application arrows/Home/End)
        if (b1 == 'O') {
            if (len < 3) {
                if (!finalize_incomplete) {
                    return 0;
                }
                g_ev.kind = AT_EV_KEY;
                g_ev.key_code_tag = AT_KEY_CHAR;
                g_ev.key_kind = AT_KEY_PRESS;
                g_ev.mod_flags = 4; // Alt+O
                at_fill_sides_from_session(s, &g_ev);
                (void)at_set_ev_text("O", 1);
                at_in_consume(s, 2);
                return 1;
            }
            g_ev.kind = AT_EV_KEY;
            g_ev.key_kind = AT_KEY_PRESS;
            switch (buf[2]) {
                case 'P': g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 1; break;
                case 'Q': g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 2; break;
                case 'R': g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 3; break;
                case 'S': g_ev.key_code_tag = AT_KEY_FUNCTION; g_ev.key_code_arg = 4; break;
                case 'A': g_ev.key_code_tag = AT_KEY_UP; break;
                case 'B': g_ev.key_code_tag = AT_KEY_DOWN; break;
                case 'C': g_ev.key_code_tag = AT_KEY_RIGHT; break;
                case 'D': g_ev.key_code_tag = AT_KEY_LEFT; break;
                case 'H': g_ev.key_code_tag = AT_KEY_HOME; break;
                case 'F': g_ev.key_code_tag = AT_KEY_END; break;
                default: g_ev.key_code_tag = AT_KEY_UNKNOWN; break;
            }
            at_in_consume(s, 3);
            return 1;
        }

        // 1c. Alt + key (ESC followed by UTF-8 char or control byte)
        size_t ulen = at_utf8_expected_len(b1);
        if (1 + ulen > len) {
            if (!finalize_incomplete) {
                return 0;
            }
            ulen = len - 1;
        }
        g_ev.kind = AT_EV_KEY;
        g_ev.key_kind = AT_KEY_PRESS;
        g_ev.mod_flags = 4; // Alt
        if (b1 == '\r' || b1 == '\n') {
            g_ev.key_code_tag = AT_KEY_ENTER;
        } else if (b1 == '\t') {
            g_ev.key_code_tag = AT_KEY_TAB;
        } else if (b1 == 0x7F || b1 == 0x08) {
            g_ev.key_code_tag = AT_KEY_BACKSPACE;
        } else if (b1 >= 1 && b1 <= 26) {
            char ch = (char)('a' + (b1 - 1));
            g_ev.mod_flags |= 2; // Ctrl+Alt
            g_ev.key_code_tag = AT_KEY_CHAR;
            (void)at_set_ev_text(&ch, 1);
        } else {
            g_ev.key_code_tag = AT_KEY_CHAR;
            (void)at_set_ev_text((const char *)(buf + 1), ulen);
        }
        at_fill_sides_from_session(s, &g_ev);
        at_in_consume(s, 1 + ulen);
        return 1;
    }

    // 2. Single-byte control characters
    g_ev.kind = AT_EV_KEY;
    g_ev.key_kind = AT_KEY_PRESS;

    if (b0 == 0x00) {
        g_ev.key_code_tag = AT_KEY_NULL;
        g_ev.mod_flags = 2; // Ctrl+Space / Ctrl+@
        at_fill_sides_from_session(s, &g_ev);
        at_in_consume(s, 1);
        return 1;
    }
    if (b0 == '\r' || b0 == '\n') {
        g_ev.key_code_tag = AT_KEY_ENTER;
        at_in_consume(s, 1);
        return 1;
    }
    if (b0 == '\t') {
        g_ev.key_code_tag = AT_KEY_TAB;
        at_in_consume(s, 1);
        return 1;
    }
    if (b0 == 0x7F || b0 == 0x08) {
        g_ev.key_code_tag = AT_KEY_BACKSPACE;
        at_in_consume(s, 1);
        return 1;
    }
    if (b0 >= 1 && b0 <= 26) {
        char ch = (char)('a' + (b0 - 1));
        g_ev.key_code_tag = AT_KEY_CHAR;
        g_ev.mod_flags = 2; // Ctrl
        at_fill_sides_from_session(s, &g_ev);
        (void)at_set_ev_text(&ch, 1);
        at_in_consume(s, 1);
        return 1;
    }

    // 3. Ordinary UTF-8 character
    size_t ulen = at_utf8_expected_len(b0);
    if (ulen > len) {
        if (!finalize_incomplete) {
            return 0;
        }
        ulen = len;
    }
    g_ev.key_code_tag = AT_KEY_CHAR;
    (void)at_set_ev_text((const char *)buf, ulen);
    at_in_consume(s, ulen);
    return 1;
}

#ifdef _WIN32
static void at_win32_fill_modifiers(AtSession *s, DWORD state, AtEventData *ev) {
    int32_t shift_down = (state & SHIFT_PRESSED) != 0;
    int32_t lctrl = (state & LEFT_CTRL_PRESSED) != 0;
    int32_t rctrl = (state & RIGHT_CTRL_PRESSED) != 0;
    int32_t lalt = (state & LEFT_ALT_PRESSED) != 0;
    int32_t ralt = (state & RIGHT_ALT_PRESSED) != 0;

    ev->mod_flags = 0;
    if (shift_down) ev->mod_flags |= 1;
    if (lctrl || rctrl) ev->mod_flags |= 2;
    if (lalt || ralt) ev->mod_flags |= 4;

    ev->shift_side = at_side_from_pair(s->left_shift_down, s->right_shift_down, shift_down);
    ev->ctrl_side = at_side_from_pair(lctrl, rctrl, lctrl || rctrl);
    ev->alt_side = at_side_from_pair(lalt, ralt, lalt || ralt);
    ev->meta_side = AT_SIDE_UNPRESSED;
}

static int32_t at_win32_poll_event(AtSession *s, int64_t timeout_ms) {
    int64_t start_ms = at_monotonic_ms();
    for (;;) {
        DWORD wait_ms = INFINITE;
        if (timeout_ms >= 0) {
            int64_t elapsed = at_monotonic_ms() - start_ms;
            int64_t rem = timeout_ms - elapsed;
            if (rem <= 0) {
                wait_ms = 0;
            } else {
                wait_ms = (DWORD)rem;
            }
        }
        DWORD wrc = WaitForSingleObject(s->h_in, wait_ms);
        if (wrc == WAIT_TIMEOUT) {
            return 0;
        }
        if (wrc != WAIT_OBJECT_0) {
            at_set_error(AT_ERR_IO, "WaitForSingleObject failed on console stdin");
            return -AT_ERR_IO;
        }
        INPUT_RECORD rec;
        DWORD count = 0;
        if (!ReadConsoleInputW(s->h_in, &rec, 1, &count) || count == 0) {
            at_set_error(AT_ERR_IO, "ReadConsoleInputW failed");
            return -AT_ERR_IO;
        }

        at_reset_ev();
        if (rec.EventType == WINDOW_BUFFER_SIZE_EVENT) {
            int32_t cols = 0, rows = 0;
            if (at_query_size((int64_t)(s - g_sessions) + 1, &cols, &rows) != 0) {
                cols = rec.Event.WindowBufferSizeEvent.dwSize.X;
                rows = rec.Event.WindowBufferSizeEvent.dwSize.Y;
            }
            g_ev.kind = AT_EV_RESIZE;
            g_ev.col = cols;
            g_ev.row = rows;
            return 1;
        }
        if (rec.EventType == FOCUS_EVENT) {
            g_ev.kind = rec.Event.FocusEvent.bSetFocus ? AT_EV_FOCUS_GAINED : AT_EV_FOCUS_LOST;
            return 1;
        }
        if (rec.EventType == MOUSE_EVENT) {
            MOUSE_EVENT_RECORD me = rec.Event.MouseEvent;
            g_ev.kind = AT_EV_MOUSE;
            g_ev.col = me.dwMousePosition.X >= 0 ? (int32_t)me.dwMousePosition.X : 0;
            g_ev.row = me.dwMousePosition.Y >= 0 ? (int32_t)me.dwMousePosition.Y : 0;
            g_ev.click_count = 1;
            at_win32_fill_modifiers(s, me.dwControlKeyState, &g_ev);

            if (me.dwEventFlags == MOUSE_WHEELED) {
                int16_t delta = (int16_t)HIWORD(me.dwButtonState);
                g_ev.mouse_kind = delta >= 0 ? AT_MOUSE_SCROLL_UP : AT_MOUSE_SCROLL_DOWN;
                return 1;
            }
            if (me.dwEventFlags == MOUSE_HWHEELED) {
                int16_t delta = (int16_t)HIWORD(me.dwButtonState);
                g_ev.mouse_kind = delta >= 0 ? AT_MOUSE_SCROLL_RIGHT : AT_MOUSE_SCROLL_LEFT;
                return 1;
            }
            if (me.dwEventFlags == MOUSE_MOVED) {
                if (me.dwButtonState != 0) {
                    g_ev.mouse_kind = AT_MOUSE_DRAG;
                    if (me.dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED) g_ev.mouse_button = AT_BTN_LEFT;
                    else if (me.dwButtonState & RIGHTMOST_BUTTON_PRESSED) g_ev.mouse_button = AT_BTN_RIGHT;
                    else g_ev.mouse_button = AT_BTN_MIDDLE;
                } else {
                    g_ev.mouse_kind = AT_MOUSE_MOVE;
                }
                return 1;
            }

            DWORD prev = s->last_mouse_buttons;
            DWORD cur = me.dwButtonState;
            s->last_mouse_buttons = cur;
            DWORD changed = prev ^ cur;
            int32_t btn = AT_BTN_LEFT;
            if (changed & FROM_LEFT_1ST_BUTTON_PRESSED) btn = AT_BTN_LEFT;
            else if (changed & RIGHTMOST_BUTTON_PRESSED) btn = AT_BTN_RIGHT;
            else if (changed & FROM_LEFT_2ND_BUTTON_PRESSED) btn = AT_BTN_MIDDLE;
            else if (changed & FROM_LEFT_3RD_BUTTON_PRESSED) btn = AT_BTN_BACK;
            else if (changed & FROM_LEFT_4TH_BUTTON_PRESSED) btn = AT_BTN_FORWARD;
            else if (me.dwEventFlags == DOUBLE_CLICK) btn = AT_BTN_LEFT;

            if (me.dwEventFlags == DOUBLE_CLICK || (cur & changed)) {
                g_ev.mouse_kind = AT_MOUSE_DOWN;
                g_ev.mouse_button = btn;
                g_ev.click_count = (me.dwEventFlags == DOUBLE_CLICK) ? 2 : at_record_click(s, btn, g_ev.col, g_ev.row);
            } else {
                g_ev.mouse_kind = AT_MOUSE_UP;
                g_ev.mouse_button = btn;
            }
            return 1;
        }
        if (rec.EventType == KEY_EVENT) {
            KEY_EVENT_RECORD ke = rec.Event.KeyEvent;
            int32_t is_down = ke.bKeyDown ? 1 : 0;
            WORD vk = ke.wVirtualKeyCode;
            WORD sc = ke.wVirtualScanCode;
            DWORD state = ke.dwControlKeyState;

            if (vk == VK_SHIFT) {
                int32_t is_right = (sc == 0x36);
                if (is_right) s->right_shift_down = is_down;
                else s->left_shift_down = is_down;
                if (!s->enhanced_keyboard) {
                    if (timeout_ms == 0) return 0;
                    continue;
                }
                g_ev.kind = AT_EV_KEY;
                g_ev.key_kind = is_down ? AT_KEY_PRESS : AT_KEY_RELEASE;
                g_ev.key_code_tag = AT_KEY_MODIFIER;
                g_ev.key_code_arg = is_right ? AT_MODKEY_RIGHT_SHIFT : AT_MODKEY_LEFT_SHIFT;
                at_win32_fill_modifiers(s, state, &g_ev);
                return 1;
            }
            if (vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN) {
                if (!s->enhanced_keyboard) {
                    if (timeout_ms == 0) return 0;
                    continue;
                }
                int32_t enhanced = (state & ENHANCED_KEY) != 0;
                g_ev.kind = AT_EV_KEY;
                g_ev.key_kind = is_down ? AT_KEY_PRESS : AT_KEY_RELEASE;
                g_ev.key_code_tag = AT_KEY_MODIFIER;
                if (vk == VK_CONTROL) g_ev.key_code_arg = enhanced ? AT_MODKEY_RIGHT_CTRL : AT_MODKEY_LEFT_CTRL;
                else if (vk == VK_MENU) g_ev.key_code_arg = enhanced ? AT_MODKEY_RIGHT_ALT : AT_MODKEY_LEFT_ALT;
                else if (vk == VK_LWIN) g_ev.key_code_arg = AT_MODKEY_LEFT_META;
                else g_ev.key_code_arg = AT_MODKEY_RIGHT_META;
                at_win32_fill_modifiers(s, state, &g_ev);
                return 1;
            }

            if (!is_down && !s->enhanced_keyboard) {
                if (timeout_ms == 0) return 0;
                continue;
            }

            g_ev.kind = AT_EV_KEY;
            g_ev.key_kind = is_down ? (ke.wRepeatCount > 1 ? AT_KEY_REPEAT : AT_KEY_PRESS) : AT_KEY_RELEASE;
            at_win32_fill_modifiers(s, state, &g_ev);

            uint16_t u16 = (uint16_t)ke.uChar.UnicodeChar;
            if (u16 >= 0xD800 && u16 <= 0xDBFF) {
                s->pending_high_surrogate = u16;
                if (timeout_ms == 0) return 0;
                continue;
            }

            switch (vk) {
                case VK_RETURN: g_ev.key_code_tag = AT_KEY_ENTER; break;
                case VK_TAB: g_ev.key_code_tag = (g_ev.mod_flags & 1) ? AT_KEY_BACKTAB : AT_KEY_TAB; break;
                case VK_ESCAPE: g_ev.key_code_tag = AT_KEY_ESC; break;
                case VK_BACK: g_ev.key_code_tag = AT_KEY_BACKSPACE; break;
                case VK_DELETE: g_ev.key_code_tag = AT_KEY_DELETE; break;
                case VK_INSERT: g_ev.key_code_tag = AT_KEY_INSERT; break;
                case VK_HOME: g_ev.key_code_tag = AT_KEY_HOME; break;
                case VK_END: g_ev.key_code_tag = AT_KEY_END; break;
                case VK_PRIOR: g_ev.key_code_tag = AT_KEY_PAGE_UP; break;
                case VK_NEXT: g_ev.key_code_tag = AT_KEY_PAGE_DOWN; break;
                case VK_UP: g_ev.key_code_tag = AT_KEY_UP; break;
                case VK_DOWN: g_ev.key_code_tag = AT_KEY_DOWN; break;
                case VK_LEFT: g_ev.key_code_tag = AT_KEY_LEFT; break;
                case VK_RIGHT: g_ev.key_code_tag = AT_KEY_RIGHT; break;
                case VK_CAPITAL: g_ev.key_code_tag = AT_KEY_CAPS_LOCK; break;
                case VK_NUMLOCK: g_ev.key_code_tag = AT_KEY_NUM_LOCK; break;
                case VK_SCROLL: g_ev.key_code_tag = AT_KEY_SCROLL_LOCK; break;
                case VK_SNAPSHOT: g_ev.key_code_tag = AT_KEY_PRINT_SCREEN; break;
                case VK_PAUSE: g_ev.key_code_tag = AT_KEY_PAUSE; break;
                case VK_APPS: g_ev.key_code_tag = AT_KEY_MENU; break;
                default: {
                    if (vk >= VK_F1 && vk <= VK_F12) {
                        g_ev.key_code_tag = AT_KEY_FUNCTION;
                        g_ev.key_code_arg = (int32_t)(vk - VK_F1 + 1);
                    } else if (u16 != 0) {
                        uint32_t cp = u16;
                        if (u16 >= 0xDC00 && u16 <= 0xDFFF && s->pending_high_surrogate != 0) {
                            cp = 0x10000 + (((uint32_t)(s->pending_high_surrogate - 0xD800) << 10) |
                                            (uint32_t)(u16 - 0xDC00));
                            s->pending_high_surrogate = 0;
                        } else {
                            s->pending_high_surrogate = 0;
                        }
                        if (cp >= 1 && cp <= 26 && (g_ev.mod_flags & 2)) {
                            cp = (uint32_t)('a' + (cp - 1));
                        }
                        char utf8[4];
                        size_t ulen = at_encode_utf8(cp, utf8);
                        g_ev.key_code_tag = AT_KEY_CHAR;
                        (void)at_set_ev_text(utf8, ulen);
                    } else {
                        g_ev.key_code_tag = AT_KEY_UNKNOWN;
                    }
                    break;
                }
            }
            return 1;
        }
        if (timeout_ms == 0) {
            return 0;
        }
    }
}
#endif

AT_EXPORT int32_t at_feed_input_str(int64_t handle, const char *data, int64_t len) {
    at_clear_error();
    if (len < 0) {
        at_set_error(AT_ERR_INVALID_ARGUMENT, "negative input length");
        return -AT_ERR_INVALID_ARGUMENT;
    }
    if (len == 0) {
        return 0;
    }
    if (data == NULL) {
        at_set_error(AT_ERR_INVALID_ARGUMENT, "null input pointer");
        return -AT_ERR_INVALID_ARGUMENT;
    }
    AtSession *s = at_get_session(handle);
    if (s == NULL) {
        return -AT_ERR_INVALID_ARGUMENT;
    }
    return at_in_append(s, (const uint8_t *)data, (size_t)len);
}

AT_EXPORT int32_t at_poll_event(int64_t handle, int64_t timeout_ms) {
    at_clear_error();
    AtSession *s = at_get_session(handle);
    if (s == NULL) {
        return -AT_ERR_INVALID_ARGUMENT;
    }

    // 1. First drain any already-buffered ANSI/VT input bytes (also handles at_feed_input_str).
    if (s->in_len > 0) {
        if (at_parse_next_from_buf(s, 0) == 1) {
            return 1;
        }
    }

#ifdef _WIN32
    if (s->in_len > 0) {
        return at_parse_next_from_buf(s, 1);
    }
    return at_win32_poll_event(s, timeout_ms);
#else
    at_ensure_sigwinch_pipe();
    int64_t start_ms = at_monotonic_ms();

    for (;;) {
        // Check SIGWINCH first
        if (g_sigwinch_pipe[0] >= 0) {
            uint8_t drain[32];
            ssize_t sn = read(g_sigwinch_pipe[0], drain, sizeof(drain));
            if (sn > 0) {
                int32_t cols = 0, rows = 0;
                if (at_query_size(handle, &cols, &rows) == 0) {
                    at_reset_ev();
                    g_ev.kind = AT_EV_RESIZE;
                    g_ev.col = cols;
                    g_ev.row = rows;
                    return 1;
                }
            }
        }

        int wait_ms = -1;
        if (s->in_len > 0) {
            // Short escape disambiguation window (25ms) when a partial sequence is buffered
            wait_ms = 25;
            if (timeout_ms >= 0) {
                int64_t rem = timeout_ms - (at_monotonic_ms() - start_ms);
                if (rem <= 0) {
                    return at_parse_next_from_buf(s, 1);
                }
                if (rem < wait_ms) wait_ms = (int)rem;
            }
        } else if (timeout_ms >= 0) {
            int64_t rem = timeout_ms - (at_monotonic_ms() - start_ms);
            if (rem <= 0) {
                wait_ms = 0;
            } else {
                wait_ms = rem > 60000 ? 60000 : (int)rem;
            }
        }

        struct pollfd pfds[2];
        nfds_t nfds = 1;
        pfds[0].fd = s->stdin_fd;
        pfds[0].events = POLLIN;
        pfds[0].revents = 0;
        if (g_sigwinch_pipe[0] >= 0) {
            pfds[1].fd = g_sigwinch_pipe[0];
            pfds[1].events = POLLIN;
            pfds[1].revents = 0;
            nfds = 2;
        }

        int prc = poll(pfds, nfds, wait_ms);
        if (prc < 0) {
            if (errno == EINTR) {
                continue;
            }
            at_set_error(AT_ERR_IO, strerror(errno));
            return -AT_ERR_IO;
        }
        if (prc == 0) {
            if (s->in_len > 0) {
                return at_parse_next_from_buf(s, 1);
            }
            if (timeout_ms >= 0 && (at_monotonic_ms() - start_ms) >= timeout_ms) {
                return 0;
            }
            if (timeout_ms == 0) {
                return 0;
            }
            continue;
        }

        if (nfds == 2 && (pfds[1].revents & POLLIN)) {
            uint8_t drain[32];
            while (read(g_sigwinch_pipe[0], drain, sizeof(drain)) > 0) {
            }
            int32_t cols = 0, rows = 0;
            if (at_query_size(handle, &cols, &rows) == 0) {
                at_reset_ev();
                g_ev.kind = AT_EV_RESIZE;
                g_ev.col = cols;
                g_ev.row = rows;
                return 1;
            }
        }

        if (pfds[0].revents & (POLLIN | POLLHUP | POLLERR)) {
            uint8_t chunk[256];
            ssize_t n = read(s->stdin_fd, chunk, sizeof(chunk));
            if (n < 0) {
                if (errno == EINTR) {
                    continue;
                }
                at_set_error(AT_ERR_IO, strerror(errno));
                return -AT_ERR_IO;
            }
            if (n == 0) {
                if (s->in_len > 0) {
                    return at_parse_next_from_buf(s, 1);
                }
                at_set_error(AT_ERR_IO, "unexpected EOF on terminal stdin");
                return -AT_ERR_IO;
            }
            if (at_in_append(s, chunk, (size_t)n) != 0) {
                return -AT_ERR_IO;
            }
            if (at_parse_next_from_buf(s, 0) == 1) {
                return 1;
            }
        }
    }
#endif
}

AT_EXPORT int32_t at_ev_kind(void) { return g_ev.kind; }
AT_EXPORT int32_t at_ev_key_code_tag(void) { return g_ev.key_code_tag; }
AT_EXPORT int32_t at_ev_key_code_arg(void) { return g_ev.key_code_arg; }
AT_EXPORT int32_t at_ev_key_kind(void) { return g_ev.key_kind; }
AT_EXPORT int32_t at_ev_mod_flags(void) { return g_ev.mod_flags; }
AT_EXPORT int32_t at_ev_shift_side(void) { return g_ev.shift_side; }
AT_EXPORT int32_t at_ev_ctrl_side(void) { return g_ev.ctrl_side; }
AT_EXPORT int32_t at_ev_alt_side(void) { return g_ev.alt_side; }
AT_EXPORT int32_t at_ev_meta_side(void) { return g_ev.meta_side; }
AT_EXPORT int32_t at_ev_mouse_kind(void) { return g_ev.mouse_kind; }
AT_EXPORT int32_t at_ev_mouse_button(void) { return g_ev.mouse_button; }
AT_EXPORT int32_t at_ev_col(void) { return g_ev.col; }
AT_EXPORT int32_t at_ev_row(void) { return g_ev.row; }
AT_EXPORT int32_t at_ev_click_count(void) { return g_ev.click_count; }
AT_EXPORT const char *at_ev_text(void) { return g_ev_text != NULL ? g_ev_text : ""; }

// ---------- Phase 2: Base64 & Clipboard ----------

static const char AT_B64_TABLE[65] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

AT_EXPORT int32_t at_base64_encode(const char *data, int64_t len) {
    at_clear_error();
    if (len < 0) {
        at_set_error(AT_ERR_INVALID_ARGUMENT, "negative base64 input length");
        return -AT_ERR_INVALID_ARGUMENT;
    }
    size_t ulen = (size_t)len;
    size_t out_len = ((ulen + 2) / 3) * 4;
    if (at_ensure_buf(&g_clip_buf, &g_clip_cap, out_len + 1) != 0) {
        return -AT_ERR_IO;
    }
    const uint8_t *in = (const uint8_t *)data;
    size_t j = 0;
    for (size_t i = 0; i < ulen; i += 3) {
        uint32_t v0 = in[i];
        uint32_t v1 = (i + 1 < ulen) ? in[i + 1] : 0;
        uint32_t v2 = (i + 2 < ulen) ? in[i + 2] : 0;
        uint32_t triple = (v0 << 16) | (v1 << 8) | v2;
        g_clip_buf[j++] = AT_B64_TABLE[(triple >> 18) & 0x3F];
        g_clip_buf[j++] = AT_B64_TABLE[(triple >> 12) & 0x3F];
        g_clip_buf[j++] = (i + 1 < ulen) ? AT_B64_TABLE[(triple >> 6) & 0x3F] : '=';
        g_clip_buf[j++] = (i + 2 < ulen) ? AT_B64_TABLE[triple & 0x3F] : '=';
    }
    g_clip_buf[j] = '\0';
    return 0;
}

static int32_t at_b64_val(uint8_t c) {
    if (c >= 'A' && c <= 'Z') return (int32_t)(c - 'A');
    if (c >= 'a' && c <= 'z') return (int32_t)(c - 'a' + 26);
    if (c >= '0' && c <= '9') return (int32_t)(c - '0' + 52);
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

AT_EXPORT int32_t at_base64_decode(const char *b64, int64_t len) {
    at_clear_error();
    if (len < 0) {
        at_set_error(AT_ERR_INVALID_ARGUMENT, "negative base64 length");
        return -AT_ERR_INVALID_ARGUMENT;
    }
    size_t ulen = (size_t)len;
    if (at_ensure_buf(&g_clip_buf, &g_clip_cap, (ulen / 4) * 3 + 4) != 0) {
        return -AT_ERR_IO;
    }
    uint32_t buf = 0;
    int bits = 0;
    size_t out_len = 0;
    for (size_t i = 0; i < ulen; i++) {
        uint8_t c = (uint8_t)b64[i];
        if (c == ' ' || c == '\r' || c == '\n' || c == '\t') {
            continue;
        }
        if (c == '=') {
            break;
        }
        int32_t v = at_b64_val(c);
        if (v < 0) {
            at_set_error(AT_ERR_INVALID_ENCODING, "invalid base64 character");
            return -AT_ERR_INVALID_ENCODING;
        }
        buf = (buf << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            g_clip_buf[out_len++] = (char)((buf >> bits) & 0xFF);
        }
    }
    g_clip_buf[out_len] = '\0';
    return 0;
}

#ifndef _WIN32
static int32_t at_has_cmd_in_path(const char *cmd) {
    const char *path_env = getenv("PATH");
    if (path_env == NULL) return 0;
    size_t cmd_len = strlen(cmd);
    const char *p = path_env;
    while (*p != '\0') {
        const char *colon = strchr(p, ':');
        size_t dir_len = colon != NULL ? (size_t)(colon - p) : strlen(p);
        if (dir_len > 0 && dir_len + 1 + cmd_len + 1 < 1024) {
            char full[1024];
            memcpy(full, p, dir_len);
            full[dir_len] = '/';
            memcpy(full + dir_len + 1, cmd, cmd_len + 1);
            if (access(full, X_OK) == 0) {
                return 1;
            }
        }
        if (colon == NULL) break;
        p = colon + 1;
    }
    return 0;
}

static int32_t at_run_clip_write_cmd(char *const argv[], const char *data, size_t len) {
    int pipefd[2];
    if (pipe(pipefd) != 0) {
        at_set_error(AT_ERR_IO, strerror(errno));
        return -AT_ERR_IO;
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        at_set_error(AT_ERR_IO, strerror(errno));
        return -AT_ERR_IO;
    }
    if (pid == 0) {
        (void)dup2(pipefd[0], STDIN_FILENO);
        close(pipefd[0]);
        close(pipefd[1]);
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            (void)dup2(devnull, STDOUT_FILENO);
            (void)dup2(devnull, STDERR_FILENO);
            if (devnull > 2) close(devnull);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pipefd[0]);
    size_t written = 0;
    while (written < len) {
        ssize_t n = write(pipefd[1], data + written, len - written);
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        written += (size_t)n;
    }
    close(pipefd[1]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) break;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        at_set_error(AT_ERR_CLIPBOARD_UNAVAILABLE, "clipboard write command failed");
        return -AT_ERR_CLIPBOARD_UNAVAILABLE;
    }
    return 0;
}

static int32_t at_run_clip_read_cmd(char *const argv[]) {
    int pipefd[2];
    if (pipe(pipefd) != 0) {
        at_set_error(AT_ERR_IO, strerror(errno));
        return -AT_ERR_IO;
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        at_set_error(AT_ERR_IO, strerror(errno));
        return -AT_ERR_IO;
    }
    if (pid == 0) {
        (void)dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[0]);
        close(pipefd[1]);
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            (void)dup2(devnull, STDIN_FILENO);
            (void)dup2(devnull, STDERR_FILENO);
            if (devnull > 2) close(devnull);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pipefd[1]);

    size_t total = 0;
    if (at_ensure_buf(&g_clip_buf, &g_clip_cap, 256) != 0) {
        close(pipefd[0]);
        (void)waitpid(pid, NULL, 0);
        return -AT_ERR_IO;
    }
    for (;;) {
        if (at_ensure_buf(&g_clip_buf, &g_clip_cap, total + 1024) != 0) {
            close(pipefd[0]);
            (void)waitpid(pid, NULL, 0);
            return -AT_ERR_IO;
        }
        ssize_t n = read(pipefd[0], g_clip_buf + total, 1023);
        if (n < 0) {
            if (errno == EINTR) continue;
            close(pipefd[0]);
            (void)waitpid(pid, NULL, 0);
            at_set_error(AT_ERR_IO, strerror(errno));
            return -AT_ERR_IO;
        }
        if (n == 0) break;
        total += (size_t)n;
    }
    close(pipefd[0]);
    g_clip_buf[total] = '\0';

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) break;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        at_set_error(AT_ERR_CLIPBOARD_UNAVAILABLE, "clipboard read command failed");
        return -AT_ERR_CLIPBOARD_UNAVAILABLE;
    }
    return 0;
}
#endif

AT_EXPORT int32_t at_clipboard_backend(void) {
#ifdef _WIN32
    return AT_CLIP_WIN32;
#else
    const char *wl = getenv("WAYLAND_DISPLAY");
    if (wl != NULL && wl[0] != '\0' && at_has_cmd_in_path("wl-copy") && at_has_cmd_in_path("wl-paste")) {
        return AT_CLIP_WAYLAND;
    }
    const char *disp = getenv("DISPLAY");
    if (disp != NULL && disp[0] != '\0' && (at_has_cmd_in_path("xclip") || at_has_cmd_in_path("xsel"))) {
        return AT_CLIP_X11;
    }
    if (at_detect_osc52_support()) {
        return AT_CLIP_OSC52;
    }
    return AT_CLIP_UNAVAILABLE;
#endif
}

AT_EXPORT int32_t at_clipboard_can_read(void) {
    int32_t b = at_clipboard_backend();
    return (b == AT_CLIP_WIN32 || b == AT_CLIP_WAYLAND || b == AT_CLIP_X11) ? 1 : 0;
}

AT_EXPORT int32_t at_clipboard_can_write(void) {
    int32_t b = at_clipboard_backend();
    return b != AT_CLIP_UNAVAILABLE ? 1 : 0;
}

AT_EXPORT int32_t at_clipboard_supports_primary(void) {
    int32_t b = at_clipboard_backend();
    return (b == AT_CLIP_WAYLAND || b == AT_CLIP_X11 || b == AT_CLIP_OSC52) ? 1 : 0;
}

AT_EXPORT int32_t at_clipboard_get(int32_t target) {
    at_clear_error();
#ifdef _WIN32
    (void)target;
    if (!OpenClipboard(NULL)) {
        at_set_error(AT_ERR_CLIPBOARD_UNAVAILABLE, "OpenClipboard failed");
        return -AT_ERR_CLIPBOARD_UNAVAILABLE;
    }
    HANDLE hdata = GetClipboardData(CF_UNICODETEXT);
    if (hdata == NULL) {
        CloseClipboard();
        (void)at_set_clip_text("", 0);
        return 0;
    }
    const wchar_t *wstr = (const wchar_t *)GlobalLock(hdata);
    if (wstr == NULL) {
        CloseClipboard();
        at_set_error(AT_ERR_CLIPBOARD_UNAVAILABLE, "GlobalLock failed on clipboard data");
        return -AT_ERR_CLIPBOARD_UNAVAILABLE;
    }
    int needed = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, NULL, 0, NULL, NULL);
    if (needed <= 0) {
        GlobalUnlock(hdata);
        CloseClipboard();
        at_set_error(AT_ERR_INVALID_ENCODING, "UTF-16 to UTF-8 conversion failed");
        return -AT_ERR_INVALID_ENCODING;
    }
    if (at_ensure_buf(&g_clip_buf, &g_clip_cap, (size_t)needed) != 0) {
        GlobalUnlock(hdata);
        CloseClipboard();
        return -AT_ERR_IO;
    }
    WideCharToMultiByte(CP_UTF8, 0, wstr, -1, g_clip_buf, needed, NULL, NULL);
    GlobalUnlock(hdata);
    CloseClipboard();
    return 0;
#else
    int32_t backend = at_clipboard_backend();
    if (backend == AT_CLIP_WAYLAND) {
        if (target == 1) {
            char *argv[] = { (char *)"wl-paste", (char *)"--no-newline", (char *)"--primary", NULL };
            return at_run_clip_read_cmd(argv);
        } else {
            char *argv[] = { (char *)"wl-paste", (char *)"--no-newline", NULL };
            return at_run_clip_read_cmd(argv);
        }
    }
    if (backend == AT_CLIP_X11) {
        if (at_has_cmd_in_path("xclip")) {
            char *sel = target == 1 ? (char *)"primary" : (char *)"clipboard";
            char *argv[] = { (char *)"xclip", (char *)"-out", (char *)"-selection", sel, NULL };
            return at_run_clip_read_cmd(argv);
        }
        char *sel = target == 1 ? (char *)"--primary" : (char *)"--clipboard";
        char *argv[] = { (char *)"xsel", (char *)"--output", sel, NULL };
        return at_run_clip_read_cmd(argv);
    }
    at_set_error(AT_ERR_CLIPBOARD_UNAVAILABLE, "no readable system clipboard backend available");
    return -AT_ERR_CLIPBOARD_UNAVAILABLE;
#endif
}

AT_EXPORT int32_t at_clipboard_set(const char *text, int64_t len, int32_t target) {
    at_clear_error();
    if (len < 0) {
        at_set_error(AT_ERR_INVALID_ARGUMENT, "negative clipboard text length");
        return -AT_ERR_INVALID_ARGUMENT;
    }
    const char *safe_text = (text != NULL) ? text : "";
#ifdef _WIN32
    (void)target;
    int wchars = MultiByteToWideChar(CP_UTF8, 0, safe_text, (int)len, NULL, 0);
    if (wchars < 0) {
        at_set_error(AT_ERR_INVALID_ENCODING, "UTF-8 to UTF-16 conversion failed");
        return -AT_ERR_INVALID_ENCODING;
    }
    HGLOBAL hmem = GlobalAlloc(GMEM_MOVEABLE, (size_t)(wchars + 1) * sizeof(wchar_t));
    if (hmem == NULL) {
        at_set_error(AT_ERR_IO, "GlobalAlloc failed for clipboard");
        return -AT_ERR_IO;
    }
    wchar_t *dst = (wchar_t *)GlobalLock(hmem);
    if (dst == NULL) {
        GlobalFree(hmem);
        at_set_error(AT_ERR_IO, "GlobalLock failed for clipboard");
        return -AT_ERR_IO;
    }
    if (wchars > 0) {
        MultiByteToWideChar(CP_UTF8, 0, safe_text, (int)len, dst, wchars);
    }
    dst[wchars] = L'\0';
    GlobalUnlock(hmem);

    if (!OpenClipboard(NULL)) {
        GlobalFree(hmem);
        at_set_error(AT_ERR_CLIPBOARD_UNAVAILABLE, "OpenClipboard failed");
        return -AT_ERR_CLIPBOARD_UNAVAILABLE;
    }
    EmptyClipboard();
    if (SetClipboardData(CF_UNICODETEXT, hmem) == NULL) {
        CloseClipboard();
        GlobalFree(hmem);
        at_set_error(AT_ERR_CLIPBOARD_UNAVAILABLE, "SetClipboardData failed");
        return -AT_ERR_CLIPBOARD_UNAVAILABLE;
    }
    CloseClipboard();
    return 0;
#else
    int32_t backend = at_clipboard_backend();
    if (backend == AT_CLIP_WAYLAND) {
        if (target == 1) {
            char *argv[] = { (char *)"wl-copy", (char *)"--primary", NULL };
            return at_run_clip_write_cmd(argv, safe_text, (size_t)len);
        } else {
            char *argv[] = { (char *)"wl-copy", NULL };
            return at_run_clip_write_cmd(argv, safe_text, (size_t)len);
        }
    }
    if (backend == AT_CLIP_X11) {
        if (at_has_cmd_in_path("xclip")) {
            char *sel = target == 1 ? (char *)"primary" : (char *)"clipboard";
            char *argv[] = { (char *)"xclip", (char *)"-in", (char *)"-selection", sel, NULL };
            return at_run_clip_write_cmd(argv, safe_text, (size_t)len);
        }
        char *sel = target == 1 ? (char *)"--primary" : (char *)"--clipboard";
        char *argv[] = { (char *)"xsel", (char *)"--input", sel, NULL };
        return at_run_clip_write_cmd(argv, safe_text, (size_t)len);
    }
    if (backend == AT_CLIP_OSC52) {
        if (at_base64_encode(safe_text, len) != 0) {
            return -AT_ERR_IO;
        }
        char sel = target == 1 ? 'p' : 'c';
        const char *b64 = g_clip_buf != NULL ? g_clip_buf : "";
        size_t seq_len = strlen(b64) + 12;
        char *seq = (char *)malloc(seq_len);
        if (seq == NULL) {
            at_set_error(AT_ERR_IO, "out of memory building OSC 52 sequence");
            return -AT_ERR_IO;
        }
        int n = snprintf(seq, seq_len, "\x1b]52;%c;%s\x07", sel, b64);
        ssize_t w = write(STDOUT_FILENO, seq, (size_t)n);
        free(seq);
        if (w < 0) {
            at_set_error(AT_ERR_IO, strerror(errno));
            return -AT_ERR_IO;
        }
        return 0;
    }
    at_set_error(AT_ERR_CLIPBOARD_UNAVAILABLE, "no writable clipboard backend available");
    return -AT_ERR_CLIPBOARD_UNAVAILABLE;
#endif
}

AT_EXPORT int32_t at_clipboard_clear(int32_t target) {
    at_clear_error();
#ifdef _WIN32
    (void)target;
    if (!OpenClipboard(NULL)) {
        at_set_error(AT_ERR_CLIPBOARD_UNAVAILABLE, "OpenClipboard failed");
        return -AT_ERR_CLIPBOARD_UNAVAILABLE;
    }
    EmptyClipboard();
    CloseClipboard();
    return 0;
#else
    return at_clipboard_set("", 0, target);
#endif
}

AT_EXPORT int32_t at_clipboard_get_osc52(int64_t handle, int64_t timeout_ms, int32_t target) {
    at_clear_error();
    AtSession *s = at_get_session(handle);
    if (s == NULL) {
        return -AT_ERR_INVALID_ARGUMENT;
    }
#ifdef _WIN32
    (void)timeout_ms;
    (void)target;
    at_set_error(AT_ERR_UNSUPPORTED, "OSC 52 query is not supported on Windows console host; use clipboard.get_text()");
    return -AT_ERR_UNSUPPORTED;
#else
    if (!isatty(s->stdin_fd) || !isatty(s->stdout_fd)) {
        at_set_error(AT_ERR_NOT_A_TTY, "OSC 52 query requires a TTY");
        return -AT_ERR_NOT_A_TTY;
    }

    int32_t temp_raw = 0;
    if (!s->raw_enabled) {
        int32_t rc = at_apply_mode(s, 1);
        if (rc != 0) {
            return rc;
        }
        temp_raw = 1;
    }

    char query[16];
    char sel = target == 1 ? 'p' : 'c';
    int qlen = snprintf(query, sizeof(query), "\x1b]52;%c;?\x07", sel);
    if (at_write_raw_now(s, (const uint8_t *)query, (size_t)qlen) != 0) {
        if (temp_raw) (void)at_apply_mode(s, 0);
        return -AT_ERR_IO;
    }

    char *resp = NULL;
    size_t rcap = 0;
    size_t rlen = 0;
    if (at_ensure_buf(&resp, &rcap, 512) != 0) {
        if (temp_raw) (void)at_apply_mode(s, 0);
        return -AT_ERR_IO;
    }

    int64_t start_ms = at_monotonic_ms();
    int32_t found = 0;
    for (;;) {
        int64_t rem = timeout_ms - (at_monotonic_ms() - start_ms);
        if (rem <= 0) {
            break;
        }
        struct pollfd pfd;
        pfd.fd = s->stdin_fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int prc = poll(&pfd, 1, (int)rem);
        if (prc == 0) {
            break;
        }
        if (prc < 0) {
            if (errno == EINTR) continue;
            free(resp);
            if (temp_raw) (void)at_apply_mode(s, 0);
            at_set_error(AT_ERR_IO, strerror(errno));
            return -AT_ERR_IO;
        }
        char ch = 0;
        ssize_t n = read(s->stdin_fd, &ch, 1);
        if (n <= 0) break;
        if (at_ensure_buf(&resp, &rcap, rlen + 2) != 0) {
            free(resp);
            if (temp_raw) (void)at_apply_mode(s, 0);
            return -AT_ERR_IO;
        }
        resp[rlen++] = ch;
        resp[rlen] = '\0';
        if (ch == '\x07') {
            found = 1;
            break;
        }
        if (rlen >= 2 && resp[rlen - 2] == '\x1b' && resp[rlen - 1] == '\\') {
            found = 1;
            break;
        }
    }

    if (temp_raw) {
        (void)at_apply_mode(s, 0);
    }

    if (!found) {
        free(resp);
        at_set_error(AT_ERR_TIMED_OUT, "timed out waiting for OSC 52 clipboard response");
        return -AT_ERR_TIMED_OUT;
    }

    const char *osc = strstr(resp, "\x1b]52;");
    if (osc == NULL) {
        free(resp);
        at_set_error(AT_ERR_INVALID_ENCODING, "malformed OSC 52 response");
        return -AT_ERR_INVALID_ENCODING;
    }
    const char *semi = strchr(osc + 5, ';');
    if (semi == NULL) {
        free(resp);
        at_set_error(AT_ERR_INVALID_ENCODING, "malformed OSC 52 payload");
        return -AT_ERR_INVALID_ENCODING;
    }
    const char *b64_start = semi + 1;
    size_t b64_len = strlen(b64_start);
    if (b64_len >= 1 && b64_start[b64_len - 1] == '\x07') {
        b64_len -= 1;
    } else if (b64_len >= 2 && b64_start[b64_len - 2] == '\x1b' && b64_start[b64_len - 1] == '\\') {
        b64_len -= 2;
    }

    int32_t drc = at_base64_decode(b64_start, (int64_t)b64_len);
    free(resp);
    return drc;
#endif
}

AT_EXPORT const char *at_clipboard_result_str(void) {
    return g_clip_buf != NULL ? g_clip_buf : "";
}

AT_EXPORT int32_t at_last_error_kind(void) {
    return g_last_err_kind;
}

AT_EXPORT const char *at_last_error_message(void) {
    return g_last_err_msg;
}

/*
 * DevOS Web Browser
 *
 * Features:
 *  - URL bar (keyboard input, Enter to navigate)
 *  - Back / Forward / Reload / Home buttons
 *  - Real HTTP GET via net_http_get() for http:// URLs
 *  - Built-in devos:// pages (home, about, wifi, help)
 *  - 404 error page
 *  - Scroll (Up/Down arrow keys)
 *  - History stack (16 entries)
 */

#include "browser.h"
#include "../font.h"
#include "../../drivers/fb.h"
#include "../../libc/string.h"
#include "../../net/net.h"

/* ── Layout constants ── */
#define BR_TOOLBAR_H  32
#define BR_STATUSBAR_H 18
#define BR_PAD        8
#define BR_CONTENT_BG RGB(0xF5, 0xF5, 0xF5)
#define BR_TOOLBAR_BG RGB(0x2C, 0x2C, 0x2E)
#define BR_URL_BG     RGB(0x3A, 0x3A, 0x3C)
#define BR_URL_FG     RGB(0xFF, 0xFF, 0xFF)
#define BR_LINK_COL   RGB(0x00, 0x99, 0xFF)
#define BR_HEAD_COL   RGB(0x1C, 0x1C, 0x1E)
#define BR_BODY_COL   RGB(0x33, 0x33, 0x33)
#define BR_STATUS_BG  RGB(0x22, 0x22, 0x24)
#define BR_BTN_HOV    RGB(0x48, 0x48, 0x50)

/* ── Built-in pages ── */
typedef struct { const char *url; const char *content; } builtin_page_t;

static const builtin_page_t builtin_pages[] = {
    { "devos://home",
      "=DevOS Browser\n"
      "-Welcome to DevOS!\n"
      " \n"
      "DevOS is a custom OS built from scratch in C & x86 Assembly.\n"
      "It features a fully functional GUI, terminal, code editor,\n"
      "file manager, and now — a real web browser with TCP/IP!\n"
      " \n"
      "-Quick Links\n"
      ">devos://about     About DevOS\n"
      ">devos://wifi      Network Status\n"
      ">devos://help      Browser Help\n"
      ">http://example.com  External Web\n"
    },
    { "devos://about",
      "=About DevOS\n"
      " \n"
      "Version   : 0.2.0\n"
      "Arch      : x86 (32-bit protected mode)\n"
      "Boot      : GRUB Multiboot\n"
      "Graphics  : VESA framebuffer 1024x768\n"
      "Network   : RTL8139 · Ethernet · ARP · DHCP · DNS · TCP\n"
      "Kernel    : Custom C kernel\n"
      " \n"
      "-Features\n"
      "  * Window Manager with drag & z-order\n"
      "  * Terminal with built-in filesystem\n"
      "  * Code Editor\n"
      "  * File Manager\n"
      "  * Web Browser (this!)\n"
    },
    { "devos://wifi",
      NULL   /* drawn as a special custom panel - see browser_navigate() */
    },
    { "devos://help",
      "=DevOS Browser Help\n"
      " \n"
      "-Keyboard Shortcuts\n"
      "  Enter       Navigate to URL in address bar\n"
      "  Up/Down     Scroll page\n"
      "  Backspace   Delete URL character\n"
      " \n"
      "-URL Formats\n"
      "  devos://home      Built-in start page\n"
      "  devos://wifi      Network status\n"
      "  http://host/path  Real HTTP (needs DHCP)\n"
      " \n"
      "-Buttons\n"
      "  ←  Back       →  Forward\n"
      "  ↺  Reload     ⌂  Home\n"
    },
};
#define BUILTIN_COUNT 4

/* ── Browser state ── */
#define HISTORY_MAX  16
#define PAGE_BUF_SZ  4096
#define LINE_MAX     128
#define VISIBLE_LINES 22

typedef struct {
    char  url[256];
    char  page_buf[PAGE_BUF_SZ];
    char  lines[VISIBLE_LINES + 64][LINE_MAX];
    int   line_count;

    /* URL bar */
    char    url_input[256];
    int     url_len;
    bool    url_focused;

    /* History */
    char    history[HISTORY_MAX][256];
    int     hist_pos;
    int     hist_top;

    /* Scroll */
    int     scroll;

    /* Status */
    char    status[128];

    /* Button hit areas */
    int32_t btn_back_x, btn_fwd_x, btn_reload_x, btn_home_x;
    int32_t btn_y, btn_w, btn_h;
    
    /* Window dimensions */
    int32_t win_h;
} browser_state_t;

/* Helper: split page_buf into lines[] */
static void browser_split_lines(browser_state_t *b)
{
    b->line_count = 0;
    const char *p = b->page_buf;
    while (*p && b->line_count < (int)(VISIBLE_LINES + 64 - 1)) {
        char *dst = b->lines[b->line_count];
        int i = 0;
        while (*p && *p != '\n' && i < LINE_MAX - 1)
            dst[i++] = *p++;
        dst[i] = '\0';
        b->line_count++;
        if (*p == '\n') p++;
    }
}

/* Navigate to a URL */
static void browser_navigate(browser_state_t *b, const char *url)
{
    strncpy(b->url, url, 255);
    strncpy(b->url_input, url, 255);
    b->url_len = (int)strlen(url);
    b->scroll  = 0;

    /* Add to history */
    if (b->hist_pos < HISTORY_MAX - 1) b->hist_pos++;
    strncpy(b->history[b->hist_pos], url, 255);
    b->hist_top = b->hist_pos;

    /* Try built-in pages first */
    for (int i = 0; i < BUILTIN_COUNT; i++) {
        if (strcmp(url, builtin_pages[i].url) == 0) {
            if (builtin_pages[i].content) {
                strncpy(b->page_buf, builtin_pages[i].content, PAGE_BUF_SZ - 1);
            } else {
                /* devos://wifi — rich macOS-style network panel */
                char tmp[64];
                strcpy(b->page_buf, "=Wi-Fi Networks\n \n");

                /* Connection status header */
                if (net_is_up()) {
                    strcat(b->page_buf, "-Connected Network\n");
                    strcat(b->page_buf, "  [****] DevOS-LAN  (via RTL8139 DHCP)\n");
                    strcat(b->page_buf, " \n");

                    uint8_t ip[4], gw[4], dns[4], mac[6];
                    net_get_ip(ip); net_get_gw(gw); net_get_mac(mac);
                    memcpy(dns, gw, 4); dns[3] = 3; /* QEMU DNS */

                    strcat(b->page_buf, "-Connection Details\n");

                    strcat(b->page_buf, "  IP Address  : ");
                    itoa(ip[0],tmp,10); strcat(b->page_buf,tmp); strcat(b->page_buf,".");
                    itoa(ip[1],tmp,10); strcat(b->page_buf,tmp); strcat(b->page_buf,".");
                    itoa(ip[2],tmp,10); strcat(b->page_buf,tmp); strcat(b->page_buf,".");
                    itoa(ip[3],tmp,10); strcat(b->page_buf,tmp); strcat(b->page_buf,"\n");

                    strcat(b->page_buf, "  Gateway     : ");
                    itoa(gw[0],tmp,10); strcat(b->page_buf,tmp); strcat(b->page_buf,".");
                    itoa(gw[1],tmp,10); strcat(b->page_buf,tmp); strcat(b->page_buf,".");
                    itoa(gw[2],tmp,10); strcat(b->page_buf,tmp); strcat(b->page_buf,".");
                    itoa(gw[3],tmp,10); strcat(b->page_buf,tmp); strcat(b->page_buf,"\n");

                    strcat(b->page_buf, "  DNS Server  : ");
                    itoa(dns[0],tmp,10); strcat(b->page_buf,tmp); strcat(b->page_buf,".");
                    itoa(dns[1],tmp,10); strcat(b->page_buf,tmp); strcat(b->page_buf,".");
                    itoa(dns[2],tmp,10); strcat(b->page_buf,tmp); strcat(b->page_buf,".");
                    itoa(dns[3],tmp,10); strcat(b->page_buf,tmp); strcat(b->page_buf,"\n");

                    strcat(b->page_buf, "  MAC Address : ");
                    static const char *hx = "0123456789ABCDEF";
                    for (int j = 0; j < 6; j++) {
                        tmp[0]=hx[mac[j]>>4]; tmp[1]=hx[mac[j]&0xF]; tmp[2]='\0';
                        strcat(b->page_buf, tmp);
                        if (j < 5) strcat(b->page_buf, ":" );
                    }
                    strcat(b->page_buf, "\n");
                    strcat(b->page_buf, "  Protocol    : Ethernet (RTL8139)\n");
                    strcat(b->page_buf, "  DHCP        : Bound\n");

                    strcat(b->page_buf, " \n");
                    net_ping(gw);
                    strcat(b->page_buf, "-Ping\n");
                    strcat(b->page_buf, "  Ping sent to gateway. [OK]\n");
                } else {
                    strcat(b->page_buf, "-Status: Not Connected\n \n");
                    strcat(b->page_buf, "  Searching for networks...\n");
                    strcat(b->page_buf, " \n");
                    strcat(b->page_buf, "  Start QEMU with RTL8139:\n");
                    strcat(b->page_buf, "   -netdev user,id=n0\n");
                    strcat(b->page_buf, "   -device rtl8139,netdev=n0\n");
                }

                /* Always show the simulated nearby networks list */
                strcat(b->page_buf, " \n");
                strcat(b->page_buf, "-Nearby Networks\n");
                strcat(b->page_buf, "  [****]  DevOS-LAN         Secured (WPA2)\n");
                strcat(b->page_buf, "  [*** ]  HomeNetwork_5G    Secured (WPA3)\n");
                strcat(b->page_buf, "  [*** ]  DIRECT-DevOS      Secured (WPA2)\n");
                strcat(b->page_buf, "  [**  ]  CoffeeShop_Free   Open\n");
                strcat(b->page_buf, "  [**  ]  Neighbor_2.4G     Secured (WPA2)\n");
                strcat(b->page_buf, "  [*   ]  AndroidAP_7F2A    Secured (WPA2)\n");
                strcat(b->page_buf, "  [*   ]  xfinity           Open\n");
                strcat(b->page_buf, " \n");
                strcat(b->page_buf, ">devos://home  Back to Home\n");
            }
            browser_split_lines(b);
            strcpy(b->status, url);
            return;
        }
    }

    /* HTTP fetch */
    if (strncmp(url, "http://", 7) == 0) {
        if (!net_is_up()) {
            strcpy(b->page_buf,
                "=Network Unavailable\n \n"
                "No DHCP lease. Connect QEMU with:\n"
                " -netdev user,id=n0 -device rtl8139,netdev=n0\n");
            browser_split_lines(b);
            return;
        }
        strcpy(b->status, "Resolving...");

        /* Parse host and path */
        const char *host_start = url + 7;
        const char *slash = strchr(host_start, '/');
        char host[128] = {0};
        const char *path = "/";
        if (slash) {
            int hlen = (int)(slash - host_start);
            if (hlen >= 128) hlen = 127;
            strncpy(host, host_start, (uint32_t)hlen);
            path = slash;
        } else {
            strncpy(host, host_start, 127);
        }

        uint8_t host_ip[4];
        if (!net_dns_resolve(host, host_ip)) {
            strcpy(b->page_buf,
                "=DNS Error\n \n"
                "Could not resolve hostname:\n");
            strcat(b->page_buf, host);
            strcat(b->page_buf, "\n");
            browser_split_lines(b);
            strcpy(b->status, "DNS failed");
            return;
        }

        strcpy(b->status, "Connecting...");
        int n = net_http_get(host_ip, path, b->page_buf, PAGE_BUF_SZ - 1);
        if (n <= 0) {
            strcpy(b->page_buf,
                "=Connection Error\n \n"
                "Could not connect to:\n");
            strcat(b->page_buf, url);
            browser_split_lines(b);
            strcpy(b->status, "Connection failed");
            return;
        }
        browser_split_lines(b);
        strcpy(b->status, url);
        return;
    }

    /* ── Search Proxy Mode ── 
       If it isn't devos:// and isn't http://, treat it as a search query via the host proxy.
    */
    if (strlen(url) > 0) {
        if (!net_is_up()) {
            strcpy(b->page_buf,
                "=Network Unavailable\n \n"
                "Cannot search. Connect QEMU with:\n"
                " -netdev user,id=n0 -device rtl8139,netdev=n0\n");
            browser_split_lines(b);
            return;
        }

        /* Replace spaces with + */
        char query[256];
        int i=0, j=0;
        while(url[i] && j < 250) {
            if (url[i] == ' ') query[j++] = '+';
            else query[j++] = url[i];
            i++;
        }
        query[j] = '\0';

        char req_path[256] = "/search?q=";
        strcat(req_path, query);

        /* 10.0.2.2 is QEMU's alias for the host OS where proxy.py is running */
        uint8_t proxy_ip[4] = {10, 0, 2, 2}; 
        strcpy(b->status, "Searching Web via Proxy...");
        
        int n = net_http_get_port(proxy_ip, 8080, req_path, b->page_buf, PAGE_BUF_SZ - 1);
        
        if (n <= 0) {
            strcpy(b->page_buf,
                "=Search Error\n \n"
                "Could not reach the DevOS Proxy.\n"
                "Are you sure proxy.py is running on your host Linux machine?\n"
                "Run `python3 proxy.py` then try again.\n");
            browser_split_lines(b);
            strcpy(b->status, "Proxy Error");
            return;
        }
        
        browser_split_lines(b);
        strcpy(b->status, url);
        return;
    }

    /* Fallback 404 */
    strcpy(b->page_buf,
        "=404 – Page Not Found\n \n"
        "The URL you entered is not recognized:\n");
    strcat(b->page_buf, url);
    strcat(b->page_buf, "\n \nTry  devos://home\n");
    browser_split_lines(b);
    strcpy(b->status, "404 Not Found");
}

/* ── Draw callback ── */
static void browser_draw(int32_t x, int32_t y, int32_t w, int32_t h, void *ud)
{
    browser_state_t *b = (browser_state_t *)ud;
    b->win_h = h;
    net_poll();  /* drain network frames each redraw */

    /* ── Toolbar ── */
    fb_rect(x, y, w, BR_TOOLBAR_H, BR_TOOLBAR_BG);

    /* Navigation buttons */
    int32_t bx = x + 8;
    int32_t bh = 22, bw = 26, by = y + (BR_TOOLBAR_H - bh) / 2;

    b->btn_back_x   = bx;
    b->btn_fwd_x    = bx + bw + 4;
    b->btn_reload_x = bx + (bw+4)*2;
    b->btn_home_x   = bx + (bw+4)*3;
    b->btn_y = by; b->btn_w = bw; b->btn_h = bh;

    /* Draw buttons */
    const char *btn_labels[] = { "<", ">", "R", "H" };
    int32_t btn_xs[] = { b->btn_back_x, b->btn_fwd_x, b->btn_reload_x, b->btn_home_x };
    for (int i = 0; i < 4; i++) {
        fb_rect(btn_xs[i], by, bw, bh, BR_BTN_HOV);
        int32_t lw = font_str_width(btn_labels[i]);
        font_putstr_transparent(btn_xs[i] + (bw - lw)/2, by + (bh - FONT_H)/2,
                                btn_labels[i], COL_TEXT);
    }

    /* URL bar */
    int32_t url_x = bx + (bw+4)*4 + 4;
    int32_t url_w = w - (url_x - x) - 8;
    int32_t url_h = bh;

    fb_rect(url_x, by, url_w, url_h, b->url_focused ? BR_URL_BG : RGB(0x44,0x44,0x46));
    if (b->url_focused)
        fb_rect_outline(url_x, by, url_w, url_h, COL_ACCENT, 1);

    font_putstr_transparent(url_x + 6, by + (url_h - FONT_H)/2,
                            b->url_focused ? b->url_input : b->url,
                            BR_URL_FG);
    if (b->url_focused) {
        /* Caret */
        int32_t cx = url_x + 6 + font_str_width(b->url_input);
        fb_rect(cx, by + 4, 2, url_h - 8, COL_ACCENT);
    }

    /* ── Content area ── */
    int32_t cy = y + BR_TOOLBAR_H;
    int32_t ch = h - BR_TOOLBAR_H - BR_STATUSBAR_H;
    fb_rect(x, cy, w, ch, BR_CONTENT_BG);

    /* Render lines */
    int32_t text_x = x + BR_PAD * 2;
    int32_t text_y = cy + BR_PAD;
    int max_lines  = (ch - BR_PAD * 2) / FONT_H;

    for (int li = b->scroll; li < b->line_count && (li - b->scroll) < max_lines; li++) {
        const char *line = b->lines[li];
        int32_t ly = text_y + (int32_t)((li - b->scroll) * FONT_H);

        if (line[0] == '=') {
            /* Heading */
            fb_rect(x, ly - 2, w, FONT_H + 4, RGB(0xE8, 0xE8, 0xEA));
            font_putstr_transparent(text_x, ly, line + 1, BR_HEAD_COL);
            fb_line(x, ly + FONT_H + 2, x + w, ly + FONT_H + 2, RGB(0xC8,0xC8,0xCC));
        } else if (line[0] == '-') {
            /* Sub-heading */
            font_putstr_transparent(text_x, ly, line + 1, COL_ACCENT);
        } else if (line[0] == '>') {
            /* Link */
            font_putstr_transparent(text_x + 8, ly, line + 1, BR_LINK_COL);
        } else {
            font_putstr_transparent(text_x, ly, line, BR_BODY_COL);
        }
    }

    /* Scroll bar */
    if (b->line_count > max_lines) {
        int32_t sb_x = x + w - 6;
        int32_t sb_h = ch;
        fb_rect(sb_x, cy, 6, sb_h, RGB(0xD0,0xD0,0xD4));
        int32_t thumb_h = sb_h * max_lines / b->line_count;
        int32_t thumb_y = cy + (sb_h - thumb_h) * b->scroll / (b->line_count - max_lines);
        fb_rect(sb_x, thumb_y, 6, thumb_h, COL_ACCENT);
    }

    /* ── Status bar ── */
    fb_rect(x, y + h - BR_STATUSBAR_H, w, BR_STATUSBAR_H, BR_STATUS_BG);
    font_putstr_transparent(x + 6, y + h - BR_STATUSBAR_H + 3,
                            b->status, COL_TEXT_DIM);
    /* Network indicator (ASCII only — no unicode in 8-bit font) */
    const char *net_ind = net_is_up() ? "[ON]  Online" : "[--]  Offline";
    uint32_t net_col    = net_is_up() ? COL_GREEN  : COL_HIGHLIGHT;
    int32_t niw = font_str_width(net_ind);
    font_putstr_transparent(x + w - niw - 8, y + h - BR_STATUSBAR_H + 3,
                            net_ind, net_col);
}

/* ── Key callback ── */
static void browser_key(char c, uint8_t sc, void *ud)
{
    browser_state_t *b = (browser_state_t *)ud;
    b->url_focused = true;

    if (c == '\n' || c == '\r') {
        /* Navigate */
        b->url_input[b->url_len] = '\0';
        browser_navigate(b, b->url_input);
        b->url_focused = false;
    } else if (c == 8) {
        /* Backspace */
        if (b->url_len > 0) b->url_input[--b->url_len] = '\0';
    } else if (sc == 0x48) {
        /* Up arrow – scan code */
        if (b->scroll > 0) b->scroll--;
    } else if (sc == 0x50) {
        /* Down arrow */
        if (b->scroll < b->line_count - 1) b->scroll++;
    } else if (c >= 0x20 && b->url_len < 254) {
        b->url_input[b->url_len++] = c;
        b->url_input[b->url_len]   = '\0';
    }
}

/* ── Mouse callback ── */
static void browser_mouse(int32_t mx, int32_t my, bool left, bool right, void *ud)
{
    browser_state_t *b = (browser_state_t *)ud;
    (void)right;
    if (!left) return;

    /* Did user click a nav button? (coords are client-relative) */
    int32_t boff_y = (BR_TOOLBAR_H - b->btn_h) / 2;
    if (my >= boff_y && my < boff_y + b->btn_h) {
        if (mx >= b->btn_back_x - (int32_t)b->btn_back_x % 1
            && mx < b->btn_back_x + b->btn_w) {
            /* Back */
            if (b->hist_pos > 0) {
                b->hist_pos--;
                browser_navigate(b, b->history[b->hist_pos]);
                b->hist_pos--;  /* navigate adds 1 */
                if (b->hist_pos < 0) b->hist_pos = 0;
            }
            return;
        }
        if (mx >= b->btn_fwd_x && mx < b->btn_fwd_x + b->btn_w) {
            /* Forward */
            if (b->hist_pos < b->hist_top) {
                b->hist_pos++;
                browser_navigate(b, b->history[b->hist_pos]);
                b->hist_pos--;
                if (b->hist_pos < 0) b->hist_pos = 0;
            }
            return;
        }
        if (mx >= b->btn_reload_x && mx < b->btn_reload_x + b->btn_w) {
            browser_navigate(b, b->url);
            return;
        }
        if (mx >= b->btn_home_x && mx < b->btn_home_x + b->btn_w) {
            browser_navigate(b, "devos://home");
            return;
        }
    }

    /* Click in URL bar */
    int32_t url_x_off = b->btn_home_x + b->btn_w + 8;
    if (mx >= url_x_off && my >= boff_y && my < boff_y + b->btn_h) {
        b->url_focused = true;
        return;
    }

    /* ── Click in Content Area (Links) ── */
    int32_t content_y = BR_TOOLBAR_H + BR_PAD;
    if (my >= content_y && my < b->win_h - BR_STATUSBAR_H) {
        b->url_focused = false; /* unfocus URL bar */
        int li = b->scroll + (my - content_y) / FONT_H;
        if (li >= 0 && li < b->line_count) {
            const char *line = b->lines[li];
            if (line[0] == '>') {
                /* Clicked a link! Parse the URL (stops at first space) */
                char target[256];
                int j = 0;
                for (int i = 1; line[i] != '\0' && line[i] != ' '; i++) {
                    if (j < 255) target[j++] = line[i];
                }
                target[j] = '\0';
                if (j > 0) browser_navigate(b, target);
            }
        }
        return;
    }

    b->url_focused = false;
}

/* ── Open ── */
window_t *browser_open(int32_t x, int32_t y)
{
    static browser_state_t state;
    memset(&state, 0, sizeof(state));
    state.hist_pos = -1;
    state.hist_top = -1;
    browser_navigate(&state, "devos://home");

    return wm_create_window("DevOS Browser",
        x, y, 700, 500,
        browser_draw, browser_key, browser_mouse, &state);
}

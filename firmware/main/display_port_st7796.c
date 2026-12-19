/* display_port_st7796.c — the P4 3.5 inch board (Waveshare ESP32-P4-WIFI6-Touch-LCD-3.5).
 *
 * The tank keeps the standard 448 x 368 world (every board shares the same
 * game logic and page layout); this port SCALES that frame to 480 x 320 and
 * then ROTATES it 90 degrees into the panel's native 320 x 480 portrait frame.
 * This is exactly what Waveshare's BSP does: bsp_display_new() never calls
 * esp_lcd_panel_swap_xy - the panel stays 320 x 480, and LVGL's rotation
 * (esp_lv_adapter rotation) turns the picture landscape. Doing the rotation in
 * swap_xy/MADCTL instead made the picture lie on its side with stale-GRAM
 * stripes down the edges (the frame was written to the wrong window). Now the
 * panel keeps the BSP's own MADCTL (invert + MX mirror) and software writes
 * an already-rotated frame into the full 320 x 480 window.
 *
 * Frames go out in small INTERNAL-DMA chunks (a whole 307 KB frame forced SPI
 * to bounce through an equally big internal buffer that does not fit, see
 * s_chunk below). SPI 80 MHz, as in the BSP.
 *
 * All numbers below come from Waveshare's BSP component
 * waveshare/esp32_p4_wifi6_touch_lcd_3_5 2.0.2: MOSI 20, SCLK 21, CS 23,
 * DC 26, RST 27, backlight 28, SPI mode 3, 80 MHz, BGR, invert, MX mirror,
 * panel 320 (H_RES) x 480 (V_RES) with NO swap_xy. docs/board-p4-lcd35.md.
 */
#include "display_port.h"
#include "tank.h"                 /* TANK_W x TANK_H: the standard 448 x 368 world */
#include "board_pins.h"
#include "backlight_map.h"
#include "esp_log.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_st7796.h"
#include "driver/spi_master.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "i2c_guard.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "nvs.h"
#include <string.h>

static const char *TAG = "display";
static esp_lcd_panel_handle_t s_panel;
static esp_lcd_panel_io_handle_t s_io;
static i2c_master_bus_handle_t s_i2c;
static uint8_t s_brightness = 0xFF;
static bool s_up;
/* The whole 480x320 frame (307 KB) used to live in PSRAM. The SPI driver then had to
 * allocate an equally big DMA bounce buffer in INTERNAL RAM (it has no PSRAM-direct
 * flag here) - but the largest internal block is ~114 KB, so every draw_bitmap failed
 * ("setup_dma_priv_buffer: Failed to allocate priv TX buffer") and the glass showed
 * stale GRAM snow. Send the frame in chunks from an internal, DMA-capable buffer
 * instead: no big allocation, and esp_ptr_dma_capable() is true so SPI uses it
 * directly.
 *
 * The first fix used 16 rows (10 KB, 30 transactions a frame). That still tore:
 * this panel has no TE pin wired, so the panel scans GRAM while we stream into it,
 * and 30 windows a frame leave visible bands. 96 rows (60 KB, 5 transactions)
 * fits the same ~114 KB internal block with room to spare and shortens the window
 * a lot. The value is NVS-kept and `turn rows 8..96` tunes it live on the glass. */
#define LCD35_CHUNK_MAX_ROWS 96
#define LCD35_CHUNK_ROWS     96                 /* default; override with `turn rows N` */
#define LCD35_PORTRAIT_W  320                 /* the panel's native, portrait frame */
#define LCD35_PORTRAIT_H  480
static uint16_t *s_chunk;                     /* 96 rows x 320 x 2 = 60 KB, internal DMA */
/* Rotate the WHOLE frame in one pass before any SPI starts, then send window after
 * window with NO cpu work between them. The previous version interleaved rotation
 * and SPI: 5 windows x (rotate 96 rows on CPU, then send). The panel has no TE pin,
 * so while the CPU rotated the next window the panel re-scanned GRAM and showed a
 * half-old / half-new frame -> the flicker and drag the keeper saw. PSRAM has 32 MB
 * here; a full 320x480x2 = 307 KB frame is cheap. */
static uint16_t *s_rotated;                    /* full rotated frame in PSRAM */
/* Dirty-band refresh: keep the previous rotated frame, re-send ONLY the row
 * bands whose pixels changed. Static areas (background, UI) stay untouched in
 * GRAM, so a fish swimming rewrites a few 12-row bands (~7.5 KB each) instead
 * of the whole 307 KB. With no TE pin, a short write finishes before the panel
 * re-scans that line -> the tearing / doubled-button split disappears. */
static uint16_t *s_prev;                       /* previous rotated frame in PSRAM */
static bool s_first_flush;                     /* force a full first frame after boot/wake */
#define LCD35_DIRTY_BAND 12                    /* rows per dirty-detection band (30-40 bands) */
#define LCD35_MAX_TX_ROWS 4                    /* hard cap: 6/8/96 rows write bad columns on this panel */
#define LCD35_TX_ROWS_DEFAULT 1                 /* 1 row/window is the ONLY setting clean in BOTH the static bar test and the live animation; 4 is borderline (occasional single-column flash) */
static int s_dirty_last, s_dirty_peak, s_full_frames;   /* diag: bands rewritten this/last frame, peak, near-full frames */
static size_t s_wrote_last;                    /* bytes actually pushed last frame (after column crop) */
int display_port_lcd35_diag(int *peak, int *full)
{
    if (peak) *peak = s_dirty_peak;
    if (full) *full = s_full_frames;
    return s_dirty_last;
}
size_t display_port_lcd35_wrote(void) { return s_wrote_last; }
static int s_chunk_rows = LCD35_CHUNK_ROWS;
static int s_tx_rows = LCD35_TX_ROWS_DEFAULT; /* rows per actual SPI window; `turn txrows 1..4` live, NVS-kept */
static int s_rot;                             /* 0..7: quarter turn (bits 0-1) + mirror (bit 2); `turn madctl 0..7` live, NVS-kept */
/* The old flush did TWO INTEGER DIVISIONS per pixel in the rotate pass:
 * 320x480 = 153600 px x 2 = 307200 divides EVERY frame. The P4 is RISC-V with
 * no hardware divider, so libgcc software division cost ~20 ms of the ~50 ms
 * fill measured on the device. wx depends only on py, wy only on px (for a
 * given rotation), so compute the whole mapping ONCE at boot for all 8 rot
 * settings. Per frame the rotate becomes two table reads + one multiply. */
static uint16_t s_wx_of_py[8][LCD35_PORTRAIT_H];
static uint16_t s_wy_of_px[8][LCD35_PORTRAIT_W];
static void build_rot_maps(void)
{
    for (int rot = 0; rot < 8; rot++) {
        int turn = rot & 3, mirror = rot & 4;
        for (int px = 0; px < LCD35_PORTRAIT_W; px++) {
            int p = mirror ? (LCD35_PORTRAIT_W - 1 - px) : px;
            int ly = (turn == 0 || turn == 2) ? (LCD35_PORTRAIT_W - 1 - p) : p;
            s_wy_of_px[rot][px] = (uint16_t)(ly * TANK_H / LCD35_PANEL_H);
        }
        for (int py = 0; py < LCD35_PORTRAIT_H; py++) {
            int lx = (turn == 1 || turn == 2) ? (LCD35_PORTRAIT_H - 1 - py) : py;
            s_wx_of_py[rot][py] = (uint16_t)(lx * TANK_W / LCD35_PANEL_W);
        }
    }
}
static bool s_testpat;                        /* `turn test 1`: freeze a known 8-bar pattern so one photo pins the colour mapping */
void display_port_lcd35_testpat(int on);
/* No TE pin is wired on this board, so the panel scans GRAM while SPI streams a
 * full 307 KB frame (~30 ms). At the panel's default 60 Hz it re-scans ~2 times
 * per write -> a torn / ghosted image. Slowing the panel to ~30 Hz makes one
 * scan ~33 ms, so it refreshes just after we finish a frame: far less tearing.
 * FRMCTR1 (B1h) p1 = 0xA0 | diva: 00=Fosc(60Hz) 01=/2(30) 10=/4(15) 11=/8(7.5).
 * `turn hz 60|30|15` tunes live, NVS-kept. */
static int s_hz = 60;                          /* default 60 Hz (0.5.0: fastest scan hides the leftover no-TE tear best); `turn hz N` overrides */
void display_port_lcd35_hz(int hz);            /* forward: applied inside display_port_init */

/* LEDC 1/1, as in Waveshare's BSP (CONFIG_BSP_DISPLAY_BRIGHTNESS_LEDC_CH defaults to 1) */
#define BL_CH     LEDC_CHANNEL_1
#define BL_TIMER  LEDC_TIMER_1

static void backlight_init(void)
{
    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = BL_TIMER,
        .freq_hz = BL_FREQ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ledc_channel_config_t ch = {
        .gpio_num = P4_PIN_LCD_BL,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = BL_CH,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = BL_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    ESP_ERROR_CHECK(ledc_channel_config(&ch));
}

static void backlight_duty(uint32_t duty)
{
    ledc_set_duty(LEDC_LOW_SPEED_MODE, BL_CH, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, BL_CH);
}

bool display_port_init(void)
{
    if (s_panel) return true;

    /* The touch chip, the AXP2101 and the ES8311 share this bus. The display port owns it
     * (as on the DSI boards), so board_i2c_bus() has a real handle before battery/audio init. */
    i2c_guard_boot_clear(P4_PIN_I2C_SDA, P4_PIN_I2C_SCL);
    i2c_master_bus_config_t i2c_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = P4_PIN_I2C_SDA,
        .scl_io_num = P4_PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_cfg, &s_i2c));

    const spi_bus_config_t bus = {
        .sclk_io_num = P4_PIN_LCD_SPI_CLK,
        .mosi_io_num = P4_PIN_LCD_SPI_MOSI,
        .miso_io_num = GPIO_NUM_NC,
        .quadwp_io_num = GPIO_NUM_NC,
        .quadhd_io_num = GPIO_NUM_NC,
        /* one chunk per transaction (16 rows of the native portrait panel), not the whole frame */
        .max_transfer_sz = LCD35_PORTRAIT_W * LCD35_CHUNK_ROWS * (int)sizeof(uint16_t),
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));

    const esp_lcd_panel_io_spi_config_t io_cfg = {
        .dc_gpio_num = P4_PIN_LCD_DC,
        .cs_gpio_num = P4_PIN_LCD_SPI_CS,
        .pclk_hz = LCD35_SPI_PCLK_HZ,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 3,
        .trans_queue_depth = 10,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_cfg, &s_io));

    /* Exactly Waveshare's BSP: BGR + invert + mirror(true,false), and NO swap_xy.
     * The panel stays native 320 x 480 portrait; the landscape game frame is
     * rotated into it inside flush(). swappin xy here is what laid the picture
     * on its side and left stale-GRAM stripes at the edges. */
    const esp_lcd_panel_dev_config_t pcfg = {
        .reset_gpio_num = P4_PIN_LCD_RST,
        /* Match Waveshare's BSP EXACTLY: BSP_LCD_COLOR_SPACE = LCD_RGB_ELEMENT_ORDER_BGR.
         * This ST7796 panel's MADCTL RGB/BGR bit and its invert bit are a matched pair:
         * the BSP drives it with BGR + invert(true) and that is the combination that
         * shows correct colours on this physical glass. Our renderer emits plain RGB565
         * (PT_FB_SWAP=1 puts each pixel in panel wire order), so these two panel bits
         * must be the BSP's, not the small-boards'. `turn order 0|1` / `turn inv 0|1`
         * can flip them live if this physical panel differs. */
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
        .bits_per_pixel = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7796(s_io, &pcfg, &s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(s_panel, true, false));
    /* The BSP's matched pair: invert(true) together with rgb_ele_order=BGR above.
     * On this glass that pair is what produces correct colours. `turn inv 0|1`
     * flips it live for a panel whose inversion differs; NVS-kept. */
    {
        nvs_handle_t nvs_i;
        uint8_t inv = 1;                       /* BSP default: inverted */
        if (nvs_open("tank", NVS_READONLY, &nvs_i) == ESP_OK) {
            uint8_t v = 1; if (nvs_get_u8(nvs_i, "lcd35inv", &v) == ESP_OK) inv = v;
            nvs_close(nvs_i);
        }
        ESP_ERROR_CHECK(esp_lcd_panel_invert_color(s_panel, inv != 0));
    }

    /* Read the NVS-kept panel refresh rate, then apply it. Done before disp_on
     * so the first scan already runs at the chosen rate. */
    nvs_handle_t nvs_hz;
    if (nvs_open("tank", NVS_READONLY, &nvs_hz) == ESP_OK) {
        uint8_t hz = 0;
        /* lcd35hz2: the old lcd35hz key held earlier `turn hz` experiments and
         * survived every flash; ignore it so the 30 Hz default actually applies. */
        if (nvs_get_u8(nvs_hz, "lcd35hz2", &hz) == ESP_OK) {
            if (hz == 60 || hz == 30 || hz == 15 || hz == 7) s_hz = hz;
        }
        nvs_close(nvs_hz);
    }
    display_port_lcd35_hz(s_hz);

    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(s_panel, true));

    /* Internal DMA memory is required: a PSRAM buffer would force SPI to bounce it
     * through a same-sized internal buffer (which does not fit). 60 KB does; the
     * older 10 KB did too but gave 30 windows a frame and visible tearing. */
    s_chunk = heap_caps_malloc(LCD35_PORTRAIT_W * LCD35_CHUNK_MAX_ROWS * sizeof(uint16_t),
                               MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!s_chunk) { ESP_LOGE(TAG, "no 60 KB internal DMA for the frame chunk"); return false; }
    s_rotated = heap_caps_malloc(LCD35_PORTRAIT_W * LCD35_PORTRAIT_H * sizeof(uint16_t),
                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_rotated) {
        ESP_LOGW(TAG, "no PSRAM for the full rotated frame; falling back to per-window rotation (may tear)");
    }
    s_prev = heap_caps_malloc(LCD35_PORTRAIT_W * LCD35_PORTRAIT_H * sizeof(uint16_t),
                              MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_first_flush = true;
    if (!s_prev) {
        ESP_LOGW(TAG, "no PSRAM for the dirty-refresh previous frame; falling back to full frames");
    }

    /* Rotation sense and chunk height live in NVS: both are tunable live and survive reboot.
     * lcd35rows2 is a NEW key: the earlier `turn rows 8..16` experiments were saved under
     * lcd35rows and kept silently reloading on every reboot, so the 96-row default never
     * took effect even after a flash (NVS is preserved on purpose). Old key = ignored. */
    nvs_handle_t nvs;
    if (nvs_open("tank", NVS_READONLY, &nvs) == ESP_OK) {
        uint8_t r = 0, rows = 0, txrows = 0;
        nvs_get_u8(nvs, "lcd35rot", &r); s_rot = r & 7;
        if (nvs_get_u8(nvs, "lcd35rows2", &rows) == ESP_OK && rows >= 1 && rows <= LCD35_CHUNK_MAX_ROWS)
            s_chunk_rows = rows;
        /* lcd35txrows is NEW: no stale value from the earlier rows/hz experiments can
         * silently restore the borderline 4-row动画写。 Default 1 = the only setting
         * confirmed clean in both the static bar pattern and the live tank. */
        if (nvs_get_u8(nvs, "lcd35txrows", &txrows) == ESP_OK && txrows >= 1 && txrows <= LCD35_MAX_TX_ROWS)
            s_tx_rows = txrows;
        nvs_close(nvs);
    }
    build_rot_maps();   /* all 8 rotations; s_rot changes later just pick a different row */
    backlight_init();
    s_up = true;
    display_port_set_brightness(s_brightness);
    ESP_LOGI(TAG, "ST7796 ready: %d x %d portrait panel, %d x %d tank rotated, rot %d, rows %d (%d tx/frame), txrows %d, panel ~%d Hz, SPI %d MHz",
             LCD35_PORTRAIT_W, LCD35_PORTRAIT_H, LCD35_PANEL_W, LCD35_PANEL_H,
             s_rot, s_chunk_rows, (LCD35_PORTRAIT_H + s_chunk_rows - 1) / s_chunk_rows,
             s_tx_rows, s_hz, LCD35_SPI_PCLK_HZ / 1000000);
    return true;
}

void display_port_flush(const uint16_t *fb)
{
    if (!s_panel || !fb || !s_chunk) return;
    if (s_testpat) return;   /* test pattern owns the glass; game frames are ignored until `turn test 0` */
    /* The panel is native 320x480 portrait. Software-rotate the landscape game
     * frame into it: for every portrait pixel (px, py) pick the landscape pixel
     * that belongs there, nearest-neighbour from the 448x368 world. Two senses
     * (s_rot 0/1) are selectable live with `turn madctl 0|1` and stored in NVS,
     * so a wrong guess is a console command, not another flash. Sent in N-row
     * internal-DMA chunks (default 96: 5 transactions instead of 30): one 307 KB
     * draw_bitmap used to force an equally big internal bounce buffer that does
     * not fit -> "Failed to allocate priv TX buffer" and stale-GRAM snow. */
    /* PASS 1 - rotate the ENTIRE frame into PSRAM, no SPI at all.
     * Table-driven: identical to the old per-pixel formula, but the two integer
     * divisions are gone (precomputed in build_rot_maps at boot). */
    if (s_rotated) {
        const uint16_t *wx_row = s_wx_of_py[s_rot & 7];
        const uint16_t *wy_col = s_wy_of_px[s_rot & 7];
        for (int py = 0; py < LCD35_PORTRAIT_H; py++) {
            uint16_t *dst = s_rotated + py * LCD35_PORTRAIT_W;
            int base = wx_row[py];
            for (int px = 0; px < LCD35_PORTRAIT_W; px++)
                dst[px] = fb[wy_col[px] * TANK_W + base];
        }
    }

    /* PASS 2 - dirty bands only. Compare each LCD35_DIRTY_BAND-row band of the
     * new rotated frame against the previous one; skip bands that are identical.
     * Only changed bands are memcpy'd to the internal DMA chunk and pushed. A
     * still background / static UI is left in GRAM untouched, so the SPI writes
     * only the few bands a moving fish actually touches. Short writes finish
     * before the panel's beam reaches them -> no more tearing / split picture. */
    if (!s_rotated) {
        /* no PSRAM at all: fall back to the old full-frame inline rotation */
        ESP_LOGW(TAG, "no rotated frame buffer; full inline rotation (may tear)");
        for (int y0 = 0; y0 < LCD35_PORTRAIT_H; y0 += s_chunk_rows) {
            int rows = LCD35_PORTRAIT_H - y0;
            if (rows > s_chunk_rows) rows = s_chunk_rows;
            for (int r = 0; r < rows; r++) {
                int py = y0 + r;
                uint16_t *dst = s_chunk + r * LCD35_PORTRAIT_W;
                for (int px = 0; px < LCD35_PORTRAIT_W; px++) {
                    int p = (s_rot & 4) ? (LCD35_PORTRAIT_W - 1 - px) : px;
                    int lx, ly;
                    switch (s_rot & 3) {
                        case 0: lx = py;                        ly = LCD35_PORTRAIT_W - 1 - p; break;
                        case 1: lx = LCD35_PORTRAIT_H - 1 - py; ly = p;                        break;
                        case 2: lx = LCD35_PORTRAIT_H - 1 - py; ly = LCD35_PORTRAIT_W - 1 - p; break;
                        default:lx = py;                        ly = p;                        break;
                    }
                    int wx = lx * TANK_W / LCD35_PANEL_W;
                    int wy = ly * TANK_H / LCD35_PANEL_H;
                    dst[px] = fb[wy * TANK_W + wx];
                }
            }
            esp_lcd_panel_draw_bitmap(s_panel, 0, y0, LCD35_PORTRAIT_W, y0 + rows, s_chunk);
        }
        return;
    }
    /* PASS 2 - per-band COLUMN CROP. A band is 12 rows x 320 cols; on a live
     * tank only ~3-5% of its pixels actually change (a fish, a bubble). Writing
     * the whole 320-col band wastes ~95% of the SPI traffic, and a ~15 ms full
     * write collides with the panel's 16.7 ms self-scan -> tearing. Find the
     * leftmost/rightmost column that differs in this band and write ONLY that
     * span. Each draw stays <= one band's worth of bytes (never bigger), so
     * no transfer-size overflow / ghosting. */
    int dirty = 0;
    size_t wrote = 0;
    const int total_bands = (LCD35_PORTRAIT_H + LCD35_DIRTY_BAND - 1) / LCD35_DIRTY_BAND;
    for (int y0 = 0; y0 < LCD35_PORTRAIT_H; y0 += LCD35_DIRTY_BAND) {
        int rows = LCD35_PORTRAIT_H - y0;
        if (rows > LCD35_DIRTY_BAND) rows = LCD35_DIRTY_BAND;
        const size_t band_bytes = (size_t)rows * LCD35_PORTRAIT_W * sizeof(uint16_t);
        const uint16_t *src = s_rotated + y0 * LCD35_PORTRAIT_W;
        const uint16_t *prev = s_prev ? s_prev + y0 * LCD35_PORTRAIT_W : NULL;
        if (!s_first_flush && prev && memcmp(src, prev, band_bytes) == 0)
            continue;                              /* this band did not change: leave GRAM as-is */
        int x0 = LCD35_PORTRAIT_W, x1 = -1;
        if (!s_first_flush && prev) {
            for (int r = 0; r < rows; r++) {
                const uint16_t *sr = src + r * LCD35_PORTRAIT_W;
                const uint16_t *pr = prev + r * LCD35_PORTRAIT_W;
                for (int x = 0; x < LCD35_PORTRAIT_W; x++)
                    if (sr[x] != pr[x]) { if (x < x0) x0 = x; if (x > x1) x1 = x; }
            }
        } else { x0 = 0; x1 = LCD35_PORTRAIT_W - 1; }
        if (x1 < x0) continue;                     /* no real difference (first flush handled above) */
        /* Guard band around the changed span. A 1-3 px window is a tiny SPI DMA
         * transaction; on this panel that can leave the window's first/last
         * column stale, which shows as a thin FIXED vertical line that flickers
         * whenever that column happens to be a crop edge. An odd width also
         * makes each subsequent row start at a 2-byte-only alignment. Widen by
         * 2 px each side, enforce a minimum of 8 px and an EVEN width so every
         * row in s_chunk starts 4-byte aligned. Still <= one full band's bytes,
         * so no transfer-size overflow / ghosting. */
        int gx0 = x0 - 2; if (gx0 < 0) gx0 = 0;
        int gx1 = x1 + 2; if (gx1 >= LCD35_PORTRAIT_W) gx1 = LCD35_PORTRAIT_W - 1;
        if (gx1 - gx0 + 1 < 8) {
            int need = 8 - (gx1 - gx0 + 1);
            gx0 -= need / 2;
            gx1 += need - need / 2;
            if (gx0 < 0) { gx1 -= gx0; gx0 = 0; }
            if (gx1 >= LCD35_PORTRAIT_W) gx1 = LCD35_PORTRAIT_W - 1;
        }
        if ((gx1 - gx0 + 1) & 1) {
            if (gx1 + 1 < LCD35_PORTRAIT_W) gx1++;
            else if (gx0 > 0) gx0--;
        }
        const int w = gx1 - gx0 + 1;
        /* SMALL WINDOWS: this panel writes some columns wrong when a single
         * SPI/DMA transfer is tall. Static bars looked clean at 4 rows, but the
         * live animation (narrow cropped windows) still flashes one column at
         * 4 rows; 1 row/window was clean in BOTH. Default to 1; `turn txrows`
         * can probe 2..4 live without a reflash. Hard cap stays 4 (6/8/96 are
         * known to write vertical stripes). */
        for (int r = 0; r < rows; r += s_tx_rows) {
            int nr = rows - r;
            if (nr > s_tx_rows) nr = s_tx_rows;
            for (int rr = 0; rr < nr; rr++)
                memcpy(s_chunk + (size_t)rr * w,
                       src + (size_t)(r + rr) * LCD35_PORTRAIT_W + gx0,
                       (size_t)w * sizeof(uint16_t));
            esp_lcd_panel_draw_bitmap(s_panel, gx0, y0 + r, gx0 + w, y0 + r + nr, s_chunk);
        }
        wrote += (size_t)rows * w * sizeof(uint16_t);
        dirty++;
    }
    s_wrote_last = wrote;
    s_dirty_last = dirty;
    if (dirty > s_dirty_peak) s_dirty_peak = dirty;
    if (dirty > total_bands * 7 / 10) s_full_frames++;   /* a near-full frame: the likely cause of an occasional tear */
    /* Remember this frame for the next comparison (PSRAM -> PSRAM copy). */
    if (s_prev) { memcpy(s_prev, s_rotated, LCD35_PORTRAIT_W * LCD35_PORTRAIT_H * sizeof(uint16_t)); }
    s_first_flush = false;
}

void display_port_flush_prof(int64_t *wait_us, int64_t *send_us) { *wait_us = *send_us = 0; }
bool display_port_flush_async(const uint16_t *fb, void (*done)(const uint16_t *, void *), void *arg)
{ (void)fb; (void)done; (void)arg; return false; }   /* no async port: the renderer calls flush */
void display_port_flush_wait(const uint16_t *fb) { (void)fb; }
void display_port_flush_async_prof(int64_t *task_us, int *frames, int64_t *copy_us)
{ *task_us = 0; *frames = 0; *copy_us = 0; }

void display_port_sleep(void)
{
    if (!s_panel) return;
    display_port_flush_wait(NULL);
    backlight_duty(0);
    esp_lcd_panel_disp_on_off(s_panel, false);
    s_up = false;
}

void display_port_wake(void)
{
    if (!s_panel) return;
    esp_lcd_panel_disp_on_off(s_panel, true);
    s_up = true;
    s_first_flush = true;   /* panel GRAM may be stale after sleep: force a full frame */
    display_port_set_brightness(s_brightness);
}

void display_port_set_brightness(uint8_t level)
{
    s_brightness = level;
    if (s_up) backlight_duty(bl_duty(level, BL_FLOOR, BL_DUTY_MAX));
}
uint8_t display_port_brightness(void) { return s_brightness; }
void display_port_backlight_raw(int duty) { if (s_up) backlight_duty((uint32_t)duty); }
void display_port_panel_rail_test_off(void) {}

bool display_port_panel_power_check(void) { return false; }
uint32_t display_port_panel_heals(void) { return 0; }
int  display_port_boot_reg90(void) { return -1; }
bool display_port_panel_up(void) { return s_up; }
bool display_port_board_back(void) { return false; }
void display_port_set_inverted(bool inverted)
{
    if (s_panel) esp_lcd_panel_invert_color(s_panel, inverted);
    nvs_handle_t nvs;
    if (nvs_open("tank", NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_set_u8(nvs, "lcd35inv", inverted ? 1 : 0); nvs_commit(nvs); nvs_close(nvs);
    }
    ESP_LOGI(TAG, "invert = %d (survives reboot)", inverted ? 1 : 0);
}

/* Eight known bars to determine the panel's exact colour mapping from a single
 * photo: WHITE, RED, GREEN, BLUE, YELLOW, CYAN, MAGENTA, BLACK. Each is written
 * to s_chunk in the SAME byte order the game frame uses (plain uint16, i.e. the
 * value render.c produces), so the photo shows exactly what the game would.
 * `turn test 1` freezes it; `turn test 0` returns to the live game. */
void display_port_lcd35_testpat(int on)
{
    s_testpat = on != 0;
    if (!s_testpat || !s_panel || !s_chunk) {
        s_first_flush = true;   /* leaving the test pattern: redraw the whole game frame */
        ESP_LOGI(TAG, "test pattern OFF");
        return;
    }
    static const uint16_t bars[8] = {
        0xFFFF,  /* white */
        0xF800,  /* red   */
        0x07E0,  /* green */
        0x001F,  /* blue  */
        0xFFE0,  /* yellow*/
        0x07FF,  /* cyan  */
        0xF81F,  /* magenta*/
        0x0000,  /* black */
    };
    /* Same small-window rule as flush: use the live txrows setting (default 1). */
    int trows = s_tx_rows;
    for (int y0 = 0; y0 < LCD35_PORTRAIT_H; y0 += trows) {
        int rows = LCD35_PORTRAIT_H - y0;
        if (rows > trows) rows = trows;
        for (int r = 0; r < rows; r++) {
            int py = y0 + r;
            int band = py * 8 / LCD35_PORTRAIT_H;    /* 0..7 */
            uint16_t *dst = s_chunk + r * LCD35_PORTRAIT_W;
            for (int px = 0; px < LCD35_PORTRAIT_W; px++) dst[px] = bars[band];
        }
        esp_lcd_panel_draw_bitmap(s_panel, 0, y0, LCD35_PORTRAIT_W, y0 + rows, s_chunk);
    }
    ESP_LOGI(TAG, "test pattern ON (rows=%d): white/red/green/blue/yellow/cyan/magenta/black top->bottom", trows);
}
void display_port_set_quarter(int q) { (void)q; }    /* this panel has one physical orientation */
bool display_port_quarters(void) { return false; }
/* `turn rows N` (N=8..96): fewer, bigger SPI windows = less tearing on a panel
 * with no TE pin. 96 is the default; 16 was the old, visibly banded value. */
void display_port_lcd35_rows(int rows)
{
    if (rows < 1) rows = 1;
    if (rows > LCD35_CHUNK_MAX_ROWS) rows = LCD35_CHUNK_MAX_ROWS;
    s_chunk_rows = rows;
    nvs_handle_t nvs;
    if (nvs_open("tank", NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_set_u8(nvs, "lcd35rows2", (uint8_t)rows); nvs_commit(nvs); nvs_close(nvs);
    }
    ESP_LOGI(TAG, "chunk rows = %d (%d SPI windows a frame, survives reboot)",
             s_chunk_rows, (LCD35_PORTRAIT_H + s_chunk_rows - 1) / s_chunk_rows);
}

/* `turn txrows 1..4`: rows PER SPI WINDOW in the dirty-band writer. The panel
 * writes wrong columns on large DMA transfers; 1 row is clean in both the
 * static bar test and the live animation, 4 is borderline (occasional single
 * vertical flash), 6+ is known to draw stripes. New NVS key: earlier tuning
 * experiments cannot silently restore a bad value. */
void display_port_lcd35_txrows(int rows)
{
    if (rows < 1) rows = 1;
    if (rows > LCD35_MAX_TX_ROWS) rows = LCD35_MAX_TX_ROWS;
    s_tx_rows = rows;
    s_first_flush = true;   /* rewrite every column NOW so a stale line heals */
    nvs_handle_t nvs;
    if (nvs_open("tank", NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_set_u8(nvs, "lcd35txrows", (uint8_t)rows); nvs_commit(nvs); nvs_close(nvs);
    }
    ESP_LOGI(TAG, "SPI tx rows = %d (1=clean, 4=borderline; survives reboot)", rows);
}

/* `turn hz 60|30|15`: FRMCTR1 (B1h) clock divider. Lower panel refresh so its
 * GRAM scan keeps pace with our ~30 ms SPI write and the image stops tearing. */
void display_port_lcd35_hz(int hz)
{
    uint8_t diva;
    switch (hz) {
        case 60: diva = 0; break;              /* Fosc (ST7796S default) */
        case 30: diva = 1; break;              /* Fosc/2 */
        case 15: diva = 2; break;              /* Fosc/4 */
        case 7:  diva = 3; break;              /* Fosc/8 */
        default: hz = s_hz; diva = (uint8_t)(s_hz == 60 ? 0 : s_hz == 30 ? 1 : s_hz == 15 ? 2 : 3); break;
    }
    s_hz = hz;
    if (s_io) {
        uint8_t b1[2] = {(uint8_t)(0xA0 | diva), 0x10};   /* FRS=0xA, RTNA=0x10 defaults, only DIVA changes */
        esp_lcd_panel_io_tx_param(s_io, 0xB1, b1, 2);
    }
    nvs_handle_t nvs;
    if (nvs_open("tank", NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_set_u8(nvs, "lcd35hz2", (uint8_t)hz); nvs_commit(nvs); nvs_close(nvs);
    }
    ESP_LOGI(TAG, "panel refresh = ~%d Hz (B1=0x%02x, survives reboot)", hz, 0xA0 | diva);
}

void display_port_side_tune(int madctl, int gx, int gy)
{
    (void)gx; (void)gy;
    if (madctl >= 0 && madctl <= 7) {
        s_rot = madctl;
        s_first_flush = true;   /* every pixel moved: force a full redraw */
        nvs_handle_t nvs;
        if (nvs_open("tank", NVS_READWRITE, &nvs) == ESP_OK) {
            nvs_set_u8(nvs, "lcd35rot", (uint8_t)s_rot); nvs_commit(nvs); nvs_close(nvs);
        }
        ESP_LOGI(TAG, "rotation = %d (turn madctl 0..7, survives reboot)", s_rot);
    }
}
void display_port_side_info(int *madctl, int *gx, int *gy, bool *on)
{ *madctl = s_rot; *gx = *gy = 0; *on = s_up; }
void display_port_probe(bool on) { (void)on; }

i2c_master_bus_handle_t board_i2c_bus(void) { return s_i2c; }
bool board_is_v2(void) { return false; }
bool board_is_round(void) { return false; }
bool board_is_175(void) { return false; }
bool board_is_watch(void) { return false; }
bool board_is_square(void) { return false; }
bool board_has_expander(void) { return false; }
uint8_t board_es7210_addr(void) { return 0; }
/* The board ID must equal PT_BOARD (version.h), not the panel driver name.
 * Returning "st7796" here made main.c's cold-start crossgrade check fire
 * (strcmp("st7796","p4lcd35") != 0) -> a bogus NOTICE_WRONG_BOARD card with an
 * empty "THIS IS THE ..." line, and pointed CHECK FOR UPDATES at the wrong
 * manifest. PT_BOARD for this build is "p4lcd35". */
const char *board_port_hw(void) {
#ifdef TANK_P4_LCD35
    return "p4lcd35";
#else
    return "st7796";
#endif
}
bool board_port_probed(void) { return true; }
void display_port_deep_sleep_pins(bool tp_awake_high) { (void)tp_awake_high; }
void display_port_deep_sleep_bus(void) {}
void display_port_deep_standby(void) {}
void display_port_set_madctl(uint8_t v) { if (s_io) esp_lcd_panel_io_tx_param(s_io, 0x36, &v, 1); }
uint8_t display_port_madctl(void) { return 0x68; }
int  board_pwr_sense_pin(void) { return -1; }
void display_port_frame_origin(int *px, int *py) { *px = *py = 0; }
void display_port_set_view(int view) { (void)view; }
int  display_port_view(void) { return DISPLAY_VIEW_FULL; }
void display_port_panel_to_tank(int px, int py, float *tx, float *ty) { *tx = (float)px; *ty = (float)py; }
void board_sd_select(bool on) { (void)on; }

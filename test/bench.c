// Host fill benchmark: microseconds per frame for a few workloads.
// Only the ratio between two builds means anything: the host is not a
// Cortex-M. Usage: make -C test bench [FCTX=path/to/other/fctx.c]
#include <pebble.h>
#include <fctx.h>
#include <ffont.h>
#include <time.h>

const char* stub_resources[] = { NULL, "../fctx-test/resources/nunito.ffont" };
static FFont* s_font;

static void big_circle(FContext* f, GSize s) {
    FPoint c = FPointI(s.w / 2, s.h / 2);
    fctx_plot_circle(f, &c, INT_TO_FIXED(s.w / 2 - 4));
}

static void ring(FContext* f, GSize s) {
    FPoint c = FPointI(s.w / 2, s.h / 2);
    fctx_plot_circle(f, &c, INT_TO_FIXED(s.w / 2 - 4));
    fctx_plot_circle(f, &c, INT_TO_FIXED(s.w / 2 - 14));
}

static void clock_text(FContext* f, GSize s) {
    fctx_set_text_cap_height(f, s_font, 48);
    fctx_set_offset(f, FPointI(s.w / 2, s.h / 2));
    fctx_draw_string(f, "12:34", s_font, GTextAlignmentCenter, FTextAnchorCapMiddle);
}

static void dots(FContext* f, GSize s) {
    for (int i = 0; i < 24; i++) {
        FPoint c = FPointI(10 + (i % 6) * (s.w - 20) / 5, 10 + (i / 6) * (s.h - 20) / 3);
        fctx_plot_circle(f, &c, INT_TO_FIXED(4));
    }
}

static void nothing(FContext* f, GSize s) {}

static const struct { const char* name; void (*draw)(FContext*, GSize); } k_loads[] = {
    { "empty", nothing }, { "big circle", big_circle }, { "ring", ring }, { "text 48px", clock_text }, { "24 dots", dots },
};

int main(void) {
    GSize s = GSize(200, 228);
    s_font = ffont_create_from_resource(1);
    GContext* ctx = stub_screen_create(s, false, PBL_IF_COLOR_ELSE(0xC0, 0));
    FContext f;
    fctx_keep_buffer(true);
    for (size_t k = 0; k < ARRAY_LENGTH(k_loads); k++) {
        int frames = 0;
        clock_t start = clock(), end;
        do {
            for (int i = 0; i < 50; i++, frames++) {
                fctx_init_context(&f, ctx);
                fctx_set_fill_color(&f, GColorWhite);
                fctx_begin_fill(&f);
                k_loads[k].draw(&f, s);
                fctx_end_fill(&f);
                fctx_deinit_context(&f);
            }
            end = clock();
        } while (end - start < CLOCKS_PER_SEC / 2);
        printf("  %-11s %7.1f us\n", k_loads[k].name, (end - start) * 1e6 / CLOCKS_PER_SEC / frames);
    }
    fctx_keep_buffer(false);
    stub_screen_destroy(ctx);
    ffont_destroy(s_font);
    return 0;
}

// Cairo. Its headers are used when they are installed; otherwise the few calls needed are declared here (cairo's ABI is stable).
#pragma once
#if __has_include(<cairo/cairo.h>)
#include <cairo/cairo.h>
#else
extern "C" {
typedef struct _cairo cairo_t;
typedef struct _cairo_surface cairo_surface_t;
typedef enum { CAIRO_FORMAT_ARGB32 = 0 } cairo_format_t;
typedef enum { CAIRO_LINE_CAP_ROUND = 1 } cairo_line_cap_t;
typedef enum { CAIRO_LINE_JOIN_ROUND = 1 } cairo_line_join_t;
typedef enum { CAIRO_FONT_SLANT_NORMAL = 0 } cairo_font_slant_t;
typedef enum { CAIRO_FONT_WEIGHT_BOLD = 1 } cairo_font_weight_t;
typedef enum { CAIRO_STATUS_SUCCESS = 0 } cairo_status_t;
cairo_t *cairo_create(cairo_surface_t *);
void cairo_destroy(cairo_t *);
void cairo_save(cairo_t *);
void cairo_restore(cairo_t *);
void cairo_translate(cairo_t *, double, double);
void cairo_scale(cairo_t *, double, double);
void cairo_rotate(cairo_t *, double);
void cairo_set_source_rgba(cairo_t *, double, double, double, double);
void cairo_set_source_surface(cairo_t *, cairo_surface_t *, double, double);
void cairo_mask_surface(cairo_t *, cairo_surface_t *, double, double);
void cairo_paint(cairo_t *);
void cairo_set_line_width(cairo_t *, double);
void cairo_set_line_cap(cairo_t *, cairo_line_cap_t);
void cairo_set_line_join(cairo_t *, cairo_line_join_t);
void cairo_new_path(cairo_t *);
void cairo_new_sub_path(cairo_t *);
void cairo_move_to(cairo_t *, double, double);
void cairo_line_to(cairo_t *, double, double);
void cairo_curve_to(cairo_t *, double, double, double, double, double, double);
void cairo_arc(cairo_t *, double, double, double, double, double);
void cairo_close_path(cairo_t *);
void cairo_fill(cairo_t *);
void cairo_fill_preserve(cairo_t *);
void cairo_stroke(cairo_t *);
void cairo_stroke_preserve(cairo_t *);
void cairo_clip(cairo_t *);
void cairo_path_extents(cairo_t *, double *, double *, double *, double *);
void cairo_select_font_face(cairo_t *, const char *, cairo_font_slant_t, cairo_font_weight_t);
void cairo_set_font_size(cairo_t *, double);
void cairo_text_path(cairo_t *, const char *);
cairo_surface_t *cairo_image_surface_create(cairo_format_t, int, int);
cairo_surface_t *cairo_image_surface_create_for_data(unsigned char *, cairo_format_t, int, int, int);
cairo_surface_t *cairo_image_surface_create_from_png(const char *);
int cairo_image_surface_get_width(cairo_surface_t *);
int cairo_image_surface_get_height(cairo_surface_t *);
cairo_status_t cairo_surface_status(cairo_surface_t *);
void cairo_surface_flush(cairo_surface_t *);
void cairo_surface_destroy(cairo_surface_t *);
cairo_status_t cairo_surface_write_to_png(cairo_surface_t *, const char *);
}
#endif

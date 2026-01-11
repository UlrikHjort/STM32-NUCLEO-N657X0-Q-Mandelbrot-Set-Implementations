/***************************************************************************
;     Different Mandelbrot set implementations (FP, Fixedpoint, MVE etc)
;
;           Copyright (C) 2026 By Ulrik Hørlyk Hjort
;
; Permission is hereby granted, free of charge, to any person obtaining
; a copy of this software and associated documentation files (the
; "Software"), to deal in the Software without restriction, including
; without limitation the rights to use, copy, modify, merge, publish,
; distribute, sublicense, and/or sell copies of the Software, and to
; permit persons to whom the Software is furnished to do so, subject to
; the following conditions:
;
; The above copyright notice and this permission notice shall be
; included in all copies or substantial portions of the Software.
;
; THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
; EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
; MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
; NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
; LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
; OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
; WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
; ***************************************************************************/
#include "mandelbrot.h"
#include <arm_mve.h>
#include "display.h"
#define LCD_HEIGHT 320
#define LCD_WIDTH 480



uint16_t color_map11(int iter, int max_iter) {
    if (iter == max_iter) return 0x000000;  // inside the set: black

    // scale iteration to a number between 0 and 255
    int c = (255 * iter) / max_iter;

    // create a colorful gradient
    uint8_t r, g, b;
    if (c < 85) {
        r = c * 3;
        g = 255 - c * 3;
        b = 0;
    } else if (c < 170) {
        c -= 85;
        r = 255 - c * 3;
        g = 0;
        b = c * 3;
    } else {
        c -= 170;
        r = 0;
        g = c * 3;
        b = 255 - c * 3;
    }

    //return RGB565(r, g, b);
    return RGB565(r, b, g);
    //return (r << 16) | (g << 8) | b;
}

// Mandelbrot 8.24 fixed point
#define DECIMAL_PRECISION 24
#define MUL(a,b) (((int64_t) a * (int64_t) b) >> DECIMAL_PRECISION)
#define DIV(a,b) (((int64_t) a << DECIMAL_PRECISION) / (int64_t) b)
#define INT2FIX(i) ((int64_t)(i) << DECIMAL_PRECISION)


/*
 * Mandelbrot set generation. Fixed point
 */

void mandelbrot_int() {
	const int max_iter = 300;
	// xmin = -2.0, xmax = 1.0;
	int32_t xmin = 0xFE000000, xmax = 0x1000000;

	// ymin = -1.5, ymax = 1.5;
	int32_t ymin = 0xFE800000, ymax = 0x1800000;

	for (unsigned int py = 0; py < LCD_HEIGHT; py++) {
		for (unsigned int px = 0; px < LCD_WIDTH; px++) {

			int32_t x0 = xmin
					+ DIV(MUL((xmax - xmin), INT2FIX(px)), /*Width = 480 */
							(int64_t) 0x1e0000000);
			int32_t y0 = ymin
					+ DIV(MUL((ymax - ymin), INT2FIX(py)), /*Height = 320 */
							(int64_t) 0x140000000);

			int32_t x = 0, y = 0;
			int32_t iter = 0;

			while (MUL(x,x) + MUL(y, y) <= /* 4.0 */0x4000000 && iter < max_iter) {
				int32_t xtemp = MUL(x,x) - MUL(y, y) + x0;
				y = MUL(MUL(/* 2.0 */0x2000000,x),y) + y0;
				x = xtemp;
				iter++;
			}

			uint32_t color = color_map11(iter, max_iter);
			lcd_draw_pixel(px, py, color);

		}
	}
}



/*
#define DECIMAL_PRECISION 24
#define MUL(a,b) (((int64_t) a * (int64_t) b) >> DECIMAL_PRECISION)
#define DIV(a,b) (((int64_t) a << DECIMAL_PRECISION) / (int64_t) b)
#define INT2FIX(i) ((int64_t)(i) << DECIMAL_PRECISION)
*/
// Vector fixed-point multiply: (a * b) >> 24
static inline int32x4_t vmul_fixed(int32x4_t a, int32x4_t b) {
    int32_t a_arr[4], b_arr[4], result[4];
    vst1q_s32(a_arr, a);
    vst1q_s32(b_arr, b);

    for (int i = 0; i < 4; i++) {
        result[i] = (int32_t)(((int64_t)a_arr[i] * (int64_t)b_arr[i]) >> DECIMAL_PRECISION);
    }

    return vld1q_s32(result);
}


/*
 * MVE optimized Mandelbrot set generation. Fixed point
 */
void mandelbrot_int_mve() {
    const int max_iter = 300;

    // Fixed-point constants
    int32_t xmin = 0xFE000000, xmax = 0x1000000;  // -2.0 to 1.0
    int32_t ymin = 0xFE800000, ymax = 0x1800000;  // -1.5 to 1.5

    int32_t xrange = xmax - xmin;
    int32_t yrange = ymax - ymin;

    // Precompute scale factors
    int32_t xscale = DIV(xrange, INT2FIX(LCD_WIDTH));
    int32_t yscale = DIV(yrange, INT2FIX(LCD_HEIGHT));

    // Constants for vector operations
    int32x4_t v_four = vdupq_n_s32(0x4000000);  // 4.0 in fixed-point
    int32x4_t v_two = vdupq_n_s32(0x2000000);   // 2.0 in fixed-point
    int32x4_t v_zero = vdupq_n_s32(0);

    for (unsigned int py = 0; py < LCD_HEIGHT; py++) {
        // Calculate y0 for this row
        int32_t y0_scalar = ymin + MUL(yscale, INT2FIX(py));
        int32x4_t v_y0 = vdupq_n_s32(y0_scalar);

        for (unsigned int px = 0; px < LCD_WIDTH; px += 4) {
            // Calculate x0 for 4 pixels
            int32_t x0_vals[4];
            for (int i = 0; i < 4 && (px + i) < LCD_WIDTH; i++) {
                x0_vals[i] = xmin + MUL(xscale, INT2FIX(px + i));
            }
            int32x4_t v_x0 = vld1q_s32(x0_vals);

            // Initialize iteration variables for 4 pixels
            int32x4_t v_x = v_zero;
            int32x4_t v_y = v_zero;
            int32_t iters[4] = {0, 0, 0, 0};
            uint32_t active = 0xF;  // 4 lanes active (bits 0-3)

            // Mandelbrot iteration
            for (int iter = 0; iter < max_iter && active != 0; iter++) {
                // x² and y²
                int32x4_t v_x2 = vmul_fixed(v_x, v_x);
                int32x4_t v_y2 = vmul_fixed(v_y, v_y);

                // Check escape condition: x*x + y*y <= 4.0
                int32x4_t v_mag = vaddq_s32(v_x2, v_y2);
                mve_pred16_t pred = vcmpleq_s32(v_mag, v_four);
                active = pred & 0xF;

                if (active == 0) break;

                // Update iteration count for active lanes
                for (int i = 0; i < 4; i++) {
                    if (active & (1 << i)) iters[i]++;
                }

                // xtemp = x*x - y*y + x0
                int32x4_t v_xtemp = vaddq_s32(vsubq_s32(v_x2, v_y2), v_x0);

                // y = 2 * x * y + y0 (with predication)
                int32x4_t v_2xy = vmul_fixed(vmul_fixed(v_two, v_x), v_y);
                int32x4_t v_y_new = vaddq_s32(v_2xy, v_y0);
                v_y = vpselq_s32(v_y_new, v_y, pred);  // Select based on predicate

                // x = xtemp (with predication)
                v_x = vpselq_s32(v_xtemp, v_x, pred);
            }

            // Draw pixels
            for (int i = 0; i < 4 && (px + i) < LCD_WIDTH; i++) {
                uint32_t color = color_map11(iters[i], max_iter);
                lcd_draw_pixel(px + i, py, color);
            }
        }
    }
}

/*
 * MVE optimized Mandelbrot set generation. Fixed point.
 * Optimized version with better MVE utilization
 */

void mandelbrot_int_mve_opt() {
    const int max_iter = 300;

    int32_t xmin = 0xFE000000, xmax = 0x1000000;
    int32_t ymin = 0xFE800000, ymax = 0x1800000;

    int32_t xscale = DIV((xmax - xmin), INT2FIX(LCD_WIDTH));
    int32_t yscale = DIV((ymax - ymin), INT2FIX(LCD_HEIGHT));

    int32x4_t v_four = vdupq_n_s32(0x4000000);
    int32x4_t v_two = vdupq_n_s32(0x2000000);
    int32x4_t v_zero = vdupq_n_s32(0);

    // Pixel offset increments in fixed-point
    int32_t px_offsets_fp[4];
    for (int i = 0; i < 4; i++) {
        px_offsets_fp[i] = MUL(xscale, INT2FIX(i));
    }
    int32x4_t v_px_offset = vld1q_s32(px_offsets_fp);
    int32_t xscale_4 = MUL(xscale, INT2FIX(4));  // Step for 4 pixels

    for (unsigned int py = 0; py < LCD_HEIGHT; py++) {
        int32_t y0_scalar = ymin + MUL(yscale, INT2FIX(py));
        int32x4_t v_y0 = vdupq_n_s32(y0_scalar);

        // Initial x0 for px=0
        int32_t x0_base = xmin + MUL(xscale, INT2FIX(0));

        for (unsigned int px = 0; px < LCD_WIDTH; px += 4) {
            // Calculate x0 = xmin + xscale * px + offsets
            int32x4_t v_x0 = vaddq_s32(vdupq_n_s32(x0_base), v_px_offset);
            x0_base += xscale_4;  // Increment for next iteration

            int32x4_t v_x = v_zero;
            int32x4_t v_y = v_zero;
            int32_t iters[4] = {0, 0, 0, 0};
            uint32_t active = (px + 4 <= LCD_WIDTH) ? 0xF : ((1 << (LCD_WIDTH - px)) - 1);

            for (int iter = 0; iter < max_iter && active != 0; iter++) {
                int32x4_t v_x2 = vmul_fixed(v_x, v_x);
                int32x4_t v_y2 = vmul_fixed(v_y, v_y);
                int32x4_t v_mag = vaddq_s32(v_x2, v_y2);

                mve_pred16_t pred = vcmpleq_s32(v_mag, v_four);
                active &= (pred & 0xF);

                if (active == 0) break;

                for (int i = 0; i < 4; i++) {
                    if (active & (1 << i)) iters[i]++;
                }

                int32x4_t v_xtemp = vaddq_s32(vsubq_s32(v_x2, v_y2), v_x0);
                int32x4_t v_2xy = vmul_fixed(vmul_fixed(v_two, v_x), v_y);
                int32x4_t v_y_new = vaddq_s32(v_2xy, v_y0);

                v_y = vpselq_s32(v_y_new, v_y, pred);
                v_x = vpselq_s32(v_xtemp, v_x, pred);
            }

            for (int i = 0; i < 4 && (px + i) < LCD_WIDTH; i++) {
                uint32_t color = color_map11(iters[i], max_iter);
                lcd_draw_pixel(px + i, py, color);
            }
        }
    }
}


/*
 * "Normal" Mandebbrot set generation. Floatingpoint non optimized.
 *
 */
void mandelbrot() {
    const int max_iter = 300;

    double xmin = -2.0, xmax = 1.0;
    double ymin = -1.5, ymax = 1.5;

    double delta_x = xmax - xmin;
    double delta_y = ymax - ymin;

    lcd_clear(0x000000, LCD_WIDTH, LCD_HEIGHT);

    for (unsigned int py = 0; py < LCD_HEIGHT; py++) {
        for (unsigned int px = 0; px < LCD_WIDTH; px++) {

            double x0 = xmin + delta_x * px / LCD_WIDTH;
            double y0 = ymin + delta_y * py / LCD_HEIGHT;

            double x = 0.0, y = 0.0;
            int iter = 0;

            while (x*x + y*y <= 4.0 && iter < max_iter) {
                double xtemp = x*x - y*y + x0;
                y = 2*x*y + y0;
                x = xtemp;
                iter++;
            }
            uint32_t color = color_map11(iter, max_iter);
            lcd_draw_pixel(px, py, color);
        }
    }
}



/*
 * MVE optimized Mandelbrot set generation floating point
 *
 */

void mandelbrot_mve() {
    const int max_iter = 300;
    const float xmin = -2.0f, xmax = 1.0f;
    const float ymin = -1.5f, ymax = 1.5f;

    const float delta_x = xmax - xmin;
    const float delta_y = ymax - ymin;

    lcd_clear(0x000000, LCD_WIDTH, LCD_HEIGHT);

    // Process 4 pixels at a time (MVE float vector width)
    const int vec_width = 4;

    for (unsigned int py = 0; py < LCD_HEIGHT; py++) {
        float y0 = ymin + delta_y * py / LCD_HEIGHT;

        for (unsigned int px = 0; px < LCD_WIDTH; px += vec_width) {
            // Initialize x0 vector for 4 adjacent pixels
            float x0_array[4];
            for (int i = 0; i < vec_width && (px + i) < LCD_WIDTH; i++) {
                x0_array[i] = xmin + delta_x * (px + i) / LCD_WIDTH;
            }

            float32x4_t x0_vec = vld1q_f32(x0_array);
            float32x4_t y0_vec = vdupq_n_f32(y0);

            // Initialize iteration variables
            float32x4_t x_vec = vdupq_n_f32(0.0f);
            float32x4_t y_vec = vdupq_n_f32(0.0f);
            uint32x4_t iter_vec = vdupq_n_u32(0);

            // Active lanes mask (all pixels still computing)
            mve_pred16_t active = vctp32q(vec_width);
            if (px + vec_width > LCD_WIDTH) {
                active = vctp32q(LCD_WIDTH - px);
            }

            for (int iter = 0; iter < max_iter; iter++) {
                // Calculate x² and y²
                float32x4_t x_sq = vmulq_f32(x_vec, x_vec);
                float32x4_t y_sq = vmulq_f32(y_vec, y_vec);

                // Check escape condition: x² + y² > 4.0
                float32x4_t mag_sq = vaddq_f32(x_sq, y_sq);
                mve_pred16_t escaped = vcmpgtq_m_f32(mag_sq, vdupq_n_f32(4.0f), active);

                // Update active mask (remove escaped pixels)
                active = vpnot(escaped) & active;

                // If no pixels are active, break early
                if (!active) break;

                // Increment iteration count for active pixels
                iter_vec = vaddq_m_u32(iter_vec, iter_vec, vdupq_n_u32(1), active);

                // Mandelbrot iteration: z = z² + c
                // xtemp = x² - y² + x0
                float32x4_t xtemp = vaddq_f32(vsubq_f32(x_sq, y_sq), x0_vec);

                // y = 2*x*y + y0
                float32x4_t y_new = vaddq_f32(vmulq_f32(vmulq_f32(x_vec, y_vec),
                                                         vdupq_n_f32(2.0f)),
                                               y0_vec);

                // Update x and y only for active lanes using predicated selection
                x_vec = vpselq_f32(xtemp, x_vec, active);
                y_vec = vpselq_f32(y_new, y_vec, active);
            }

            // Extract iteration counts and draw pixels
            uint32_t iter_array[4];
            vst1q_u32(iter_array, iter_vec);

            for (int i = 0; i < vec_width && (px + i) < LCD_WIDTH; i++) {
                uint32_t color = color_map11(iter_array[i], max_iter);
                lcd_draw_pixel(px + i, py, color);
            }
        }
    }
}

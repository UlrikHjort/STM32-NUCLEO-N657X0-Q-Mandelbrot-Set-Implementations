# STM32 NUCLEO-N657X0-Q Mandelbrot Set Implementations

This project contains multiple implementations of the Mandelbrot set fractal renderer, optimized for ARM Cortex-M microcontrollers with MVE (M-profile Vector Extension) support. Created on a STM32 NUCLEO-N657X0-Q with  MAR3501 Display.

This is not a full STM32 project. Create a project for STM32 NUCLEO-N657X0-Q and add the files here to Core/Src and Core/Inc.

## Display Configuration

- **Resolution**: 480×320 pixels (LCD_WIDTH × LCD_HEIGHT)
- **Color Format**: RGB565
- **Rendering Region**: 
  - Real axis: -2.0 to 1.0
  - Imaginary axis: -1.5 to 1.5
- **Maximum Iterations**: 300

## Implementation Variants

### 1. `mandelbrot_asm()` - Assembly Implementation

**Description**: Hand-optimized ARM Thumb-2 assembly implementation using VFP (Vector Floating Point) instructions.

---

### 2. `mandelbrot()` - Baseline Floating-Point

**Description**: Standard scalar implementation using double-precision floating-point arithmetic.

**Characteristics**:
- Most straightforward and readable implementation
- Uses native floating-point operations
- Slowest performance (baseline reference)
- Requires hardware FPU for reasonable performance

---

### 3. `mandelbrot_int()` - Fixed-Point Scalar

**Description**: Scalar implementation using 8.24 fixed-point arithmetic.

**Characteristics**:
- Uses 32-bit integers with 24 fractional bits
- Custom macros for multiplication (`MUL`) and division (`DIV`)
- No floating-point hardware required
- Better performance than floating-point on processors without FPU
- Slightly reduced precision compared to floating-point

**Fixed-Point Format**:
```
8.24 format: [8 integer bits][24 fractional bits]
Example: 1.0 = 0x1000000 (1 << 24)
         2.0 = 0x2000000
        -2.0 = 0xFE000000
```

**Use Case**: Embedded systems without FPU or where deterministic timing is required.

---

### 4. `mandelbrot_mve()` - Floating-Point SIMD

**Description**: MVE-accelerated implementation using single-precision floating-point vectors.

**Characteristics**:
- Processes 4 pixels simultaneously using 128-bit SIMD vectors
- Uses ARM MVE intrinsics (`float32x4_t`, `vmulq_f32`, etc.)
- Predicated execution to handle divergent iteration counts
- Requires ARM Cortex-M55/M85 or similar with MVE-FP extension
- ~4× theoretical speedup over scalar floating-point

**Key Optimizations**:
- Vectorized escape condition checking
- Early termination when all lanes escape
- Predicated updates to avoid processing escaped pixels

**Use Case**: Maximum performance on MVE-enabled processors with FPU.

---

### 5. `mandelbrot_int_mve()` - Fixed-Point SIMD

**Description**: MVE-accelerated implementation using fixed-point arithmetic.

**Characteristics**:
- Combines benefits of fixed-point and SIMD parallelism
- Custom `vmul_fixed()` function for vectorized fixed-point multiplication
- Processes 4 pixels per iteration
- Works on MVE without floating-point extension (MVE-I)
- Moderate complexity with good performance

**Implementation Notes**:
- Fixed-point multiplication requires scalar emulation in `vmul_fixed()`
- Uses predication masks to track active/escaped lanes
- Per-lane iteration counting

**Use Case**: SIMD acceleration without floating-point hardware requirements.

---

### 6. `mandelbrot_int_mve_opt()` - Optimized Fixed-Point SIMD

**Description**: Enhanced version of `mandelbrot_int_mve()` with improved efficiency.

**Characteristics**:
- Pre-calculates scaling factors outside loops
- Optimized x-coordinate calculation using incremental updates
- Better register utilization
- Reduced redundant computations
- Best fixed-point performance

**Key Optimizations**:
- Pre-computed pixel offset vector (`v_px_offset`)
- Incremental x-coordinate base calculation (`x0_base += xscale_4`)
- Single y-coordinate calculation per row
- Improved boundary handling for incomplete vectors

**Use Case**: SIMD acceleration without floating-point hardware requirements.

---

## Color Mapping

The `color_map11()` function generates a smooth color gradient based on iteration count:

- **Inside the set** (max iterations): Black (0x000000)
- **Outside the set**: RGB gradient transitioning through:
  - Yellow-Green → Magenta → Cyan-Green

The gradient is divided into three regions using linear interpolation in RGB565 format.

---

## Performance Comparison

Expected relative performance (approximate):

| Implementation | Relative Speed | Precision | Requirements |
|----------------|----------------|-----------|--------------|
| `mandelbrot()` | 1× (baseline) | High (double) | FPU |
| `mandelbrot_asm()` | 1.2-1.5× | High (double) | FPU |
| `mandelbrot_int()` | 2-3× | Medium (24-bit) | None |
| `mandelbrot_mve()` | 8-12× | High (float) | MVE-FP |
| `mandelbrot_int_mve()` | 4-6× | Medium (24-bit) | MVE-I |
| `mandelbrot_int_mve_opt()` | 6-8× | Medium (24-bit) | MVE-I |

*Actual performance depends on specific processor, memory speed, and compiler optimizations.*

---

## Hardware Requirements

## Target Platform

- **CPU:** ARM Cortex-M with MVE (Helium), e.g. Cortex-M55 / Cortex-M85  (STM32 NUCLEO-N657X0-Q used here)
- **Display:** 480×320  3.5 inch Arduino 8BIT Module MAR3501 Display


---

## Building and Usage

---

## Technical Notes


### Fixed-Point Arithmetic Details

The 8.24 fixed-point format provides:
- Range: ±128 (sufficient for Mandelbrot coordinates)
- Resolution: ~0.0000000596 (1/2**24)
- Multiplication requires 64-bit intermediate: `(int64_t)a * (int64_t)b >> 24`

### MVE Predication

MVE predication allows conditional execution per vector lane, essential for handling:
- Pixels that escape at different iteration counts
- Boundary conditions when width is not a multiple of 4
- Performance optimization by skipping escaped pixels



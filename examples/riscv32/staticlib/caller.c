/* Bare-metal C caller for `examples/riscv32/staticlib/lib.blood`.
 *
 * Includes the generated `rv32lib.h` header, owns `_start` (confirming that Blood's
 * `--emit staticlib` omits `_start`), exercises `Vec2f` (`{ float, float }`),
 * `TaggedReading` (`{ float, i32 }`), `Big4` (`sret` > 8B), and Blood's freestanding heap,
 * then exits QEMU `virt` via the SiFive Test Finisher.
 */
#include <stdint.h>
#include "rv32lib.h"

#define VIRT_UART0_THR ((volatile uint8_t *)0x10000000u)
#define VIRT_UART0_LSR ((volatile uint8_t *)0x10000005u)
#define VIRT_SIFIVE_TEST ((volatile uint32_t *)0x00100000u)

static void puts_uart(const char *s) {
    while (*s != '\0') {
        while ((*VIRT_UART0_LSR & 0x20u) == 0u) {}
        *VIRT_UART0_THR = (uint8_t)(*s++);
    }
}

void __blood_bare_metal_exit(int32_t code) {
    if (code == 0) {
        *VIRT_SIFIVE_TEST = 0x5555u;
    } else {
        *VIRT_SIFIVE_TEST = (((uint32_t)(code & 0xffff)) << 16) | 0x3333u;
    }
    for (;;) {
        __asm__ volatile("wfi");
    }
}

int c_main(void) {
    rv32lib_Vec2f a = { 1.5f, -2.25f };
    rv32lib_Vec2f b = { 2.5f, 6.25f };
    rv32lib_Vec2f c = rv32_vec2_add(a, b);
    if (c.x != 4.0f || c.y != 4.0f) {
        puts_uart("FAIL: rv32_vec2_add\n");
        return 1;
    }

    rv32lib_TaggedReading r = { 3.5f, 41u };
    rv32lib_TaggedReading r2 = rv32_reading_scale(r, 2.0f);
    if (r2.value != 7.0f || r2.tag != 42u) {
        puts_uart("FAIL: rv32_reading_scale\n");
        return 2;
    }

    rv32lib_Big4 v = { 10u, 20u, 30u, 40u };
    rv32lib_Big4 rot = rv32_big4_rotate(v);
    if (rot.a != 20u || rot.b != 30u || rot.c != 40u || rot.d != 10u) {
        puts_uart("FAIL: rv32_big4_rotate\n");
        return 3;
    }

    uint32_t sum = rv32_sum_heap(10u);
    if (sum != 55u) {
        puts_uart("FAIL: rv32_sum_heap\n");
        return 4;
    }

    puts_uart("PASS: C <-> Blood RV32 staticlib ABI interop\n");
    return 0;
}

__attribute__((naked, noreturn, section(".text.init")))
void _start(void) {
    __asm__ volatile(
        ".option push\n"
        ".option norelax\n"
        "  la gp, __global_pointer$\n"
        ".option pop\n"
        "  la sp, __stack_top\n"
        "  la tp, __tdata_start\n"
        "  la t0, __bss_start\n"
        "  la t1, __bss_end\n"
        "1:\n"
        "  bgeu t0, t1, 2f\n"
        "  sb zero, 0(t0)\n"
        "  addi t0, t0, 1\n"
        "  j 1b\n"
        "2:\n"
#ifdef __riscv_flen
        "  li t0, 0x2000\n"
        "  csrs mstatus, t0\n"
        "  fscsr zero\n"
#endif
        "  call c_main\n"
        "  call __blood_bare_metal_exit\n"
        "3:\n"
        "  wfi\n"
        "  j 3b\n"
    );
}

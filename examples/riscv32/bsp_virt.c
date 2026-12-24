/* Minimal board support package for QEMU `virt` 32-bit RISC-V (`qemu-system-riscv32 -M virt -bios none`).
 *
 * Supplies UART0 console output (NS16550A at 0x10000000) and a strong override of Blood's weak
 * `__blood_bare_metal_exit` hook wired to the SiFive Test Finisher (0x00100000) so QEMU exits
 * cleanly with the program's return status.
 */
#include <stddef.h>
#include <stdint.h>

#define VIRT_UART0_THR ((volatile uint8_t *)0x10000000u)
#define VIRT_UART0_LSR ((volatile uint8_t *)0x10000005u)
#define VIRT_SIFIVE_TEST ((volatile uint32_t *)0x00100000u)

#define SIFIVE_TEST_FAIL 0x3333u
#define SIFIVE_TEST_PASS 0x5555u

static void virt_putc(uint8_t ch) {
    while ((*VIRT_UART0_LSR & 0x20u) == 0u) {
    }
    *VIRT_UART0_THR = ch;
}

void virt_write(const uint8_t *ptr, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        virt_putc(ptr[i]);
    }
}

void __blood_bare_metal_exit(int32_t code) {
    if (code == 0) {
        *VIRT_SIFIVE_TEST = SIFIVE_TEST_PASS;
    } else {
        uint32_t exit_code = (uint32_t)(code & 0xffff);
        if (exit_code == 0u) {
            exit_code = 1u;
        }
        *VIRT_SIFIVE_TEST = (exit_code << 16) | SIFIVE_TEST_FAIL;
    }
    for (;;) {
        __asm__ volatile("wfi");
    }
}

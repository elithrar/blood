# Hello, 8051

An 8051 sends `Hello, world!\r\n` over TXD (P3.1). The program reads
UTF-8 bytes from code memory and waits for the serial controller before
writing each new character.

Use [the compiler built from this branch](../../docs/mcs51.md) in a
standalone copy of this directory, outside the compiler workspace.

```sh
blood load .
blood build --target mcs51 hello.blood -o hello.hex
```

Load the Intel HEX image in an 8051 simulator with a classic 12-clock core,
an 11.0592 MHz crystal and a mode-1 UART. Use 9,600 baud, eight data bits,
no parity and one stop bit. Timer 1 runs in 8-bit auto-reload mode. It
overflows every three machine cycles, giving one bit every 96 cycles.

After 15 characters the CPU waits in a loop. Reset to repeat. The adjacent
`hello.hex.map` relates every generated instruction to a Blood source line.

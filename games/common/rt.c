/* compiler helpers for rv32i (no multiply or divide), so a build needs no libgcc */
#include <stdint.h>
uint32_t __mulsi3(uint32_t a, uint32_t b) { uint32_t r = 0; while (b) { if (b & 1) r += a; a <<= 1; b >>= 1; } return r; }
void *memset(void *d, int c, uint32_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, uint32_t n) { uint8_t *p = d; const uint8_t *q = s; while (n--) *p++ = *q++; return d; }
uint32_t __udivsi3(uint32_t a, uint32_t b) { uint32_t q = 0, r = 0; for (int i = 31; i >= 0; i--) { r = r << 1 | (a >> i & 1); if (r >= b) { r -= b; q |= 1u << i; } } return q; }
uint32_t __umodsi3(uint32_t a, uint32_t b) { uint32_t r = 0; for (int i = 31; i >= 0; i--) { r = r << 1 | (a >> i & 1); if (r >= b) r -= b; } return r; }

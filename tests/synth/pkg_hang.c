/* Negative control: a package that never commits a frame. The watchdog must switch it off. */
#include <stdint.h>
#include "fw_hw.h"
void pkg_main(void) { for (;;) HW_IO[IO_VX] = 0; }

/* rom_system_reload, which rom_system.h declares. the port compiles this
 * in place of src/system/rom_system.src, SH-4 assembly that copies the
 * system code a boot ROM keeps at 0x1000 over the system's RAM. the port
 * has no boot ROM, and its port layer stands in for the system's code, so
 * there is nothing to copy */
#include "system/rom_system.h"

void rom_system_reload(void)
{
}

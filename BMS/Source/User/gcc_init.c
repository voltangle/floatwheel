/*
 * The firmware is C-only, but newlib's __libc_init_array expects the
 * traditional _init entry point to exist.
 */
void _init(void)
{
}

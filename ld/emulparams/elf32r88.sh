# The default linker script, for when no board script is given (-T): the
# MiSTeRocket's flat layout. The boards' own scripts are in r88-backends'
# bsp/ directory.
SCRIPT_NAME=elf
TEMPLATE_NAME=elf
OUTPUT_FORMAT="elf32-r88"
ARCH=r88
MACHINE=
MAXPAGESIZE=1
COMMONPAGESIZE=1
EMBEDDED=yes
TEXT_START_ADDR=0
ENTRY=_start
NO_SMALL_DATA=yes
# PAGE() relocations: MiSTeRocket's 8 KB pages. (Not PROVIDE: ld looks
# them up by name, so nothing refers to them. A board's script, given with
# -T, replaces this one and defines its own.)
OTHER_SYMBOLS='__bank_page_base = 0;
  __bank_page_shift = 13;'

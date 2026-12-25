Welcome to StuntOS.

You are reading a file from an in-memory filesystem, printed by a program that
was started with fork and exec, whose output travelled through a pipe to a
terminal emulator, which drew it into shared memory for the compositor.

Things worth trying:
  ps                     every process, with its parent and memory use
  crash                  write to kernel memory; watch only that process die
  spin & spin & spin &   three infinite loops, and the desktop stays responsive
  cat /readme | grep fork | wc
  free                   memory in use, and how many pages were copied after fork
  tests                  the kernel's own test suite, live
  hexdump /bin/sh        the first 512 bytes of an ELF program

This project, a VT-x hypervisor that works like a rootkit taking over the victim OS, is for a pwn challenge I wrote for XCTF Final 2025.

It only works on a single-core system, but has a functioning pre-emptive kernel, which enables the race condition vulnerability occurring in scall.c.

section .text
global _start

extern svisor_handover

_start:
    clts
    cld
    jmp svisor_handover

    ; unreachable
    hlt

global init_switch_pt
init_switch_pt:
    mov rsp, rsi
    mov cr3, rdi
    mov rdi, rcx
    jmp rdx

    
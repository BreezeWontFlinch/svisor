section .text

VCPU_RAX equ 0
VCPU_RBX equ 8
VCPU_RCX equ 16
VCPU_RDX equ 24
VCPU_RSI equ 32
VCPU_RDI equ 40
VCPU_RBP equ 48
VCPU_R8  equ 56
VCPU_R9  equ 64
VCPU_R10 equ 72
VCPU_R11 equ 80
VCPU_R12 equ 88
VCPU_R13 equ 96
VCPU_R14 equ 104
VCPU_R15 equ 112
VCPU_XS equ 128
VCPU_XCR0 equ 1152
VCPU_IA32_XSS equ 1160
MSR_IA32_XSS equ 0x00000da0


global arch_curr_vm
arch_curr_vm:
    ; TODO
    ret
    
%macro restore_gprs 1
    mov eax, [%1 + VCPU_XCR0]
    mov edx, [%1 + VCPU_XCR0 + 4]
    xor ecx, ecx
    xsetbv

    mov ecx, MSR_IA32_XSS
    mov eax, [%1 + VCPU_IA32_XSS]
    mov edx, [%1 + VCPU_IA32_XSS + 4]
    wrmsr

    mov eax, 0xFFFFFFFF
    mov edx, 0xFFFFFFFF
    xrstors64 [%1 + VCPU_XS]

    mov rax, [%1 + VCPU_RAX]
    mov rbx, [%1 + VCPU_RBX]
    mov rcx, [%1 + VCPU_RCX]
    mov rdx, [%1 + VCPU_RDX]
    mov rsi, [%1 + VCPU_RSI]
    mov rbp, [%1 + VCPU_RBP]
    mov r8,  [%1 + VCPU_R8]
    mov r9,  [%1 + VCPU_R9]
    mov r10, [%1 + VCPU_R10]
    mov r11, [%1 + VCPU_R11]
    mov r12, [%1 + VCPU_R12]
    mov r13, [%1 + VCPU_R13]
    mov r14, [%1 + VCPU_R14]
    mov r15, [%1 + VCPU_R15]

    mov %1,  [%1 + VCPU_RDI]
%endmacro

%macro save_gprs 1
    mov [%1 + VCPU_RBX], rbx
    mov [%1 + VCPU_RCX], rcx
    mov [%1 + VCPU_RDX], rdx
    mov [%1 + VCPU_RSI], rsi
    mov [%1 + VCPU_RDI], rdi
    mov [%1 + VCPU_RBP], rbp
    mov [%1 + VCPU_R8],  r8
    mov [%1 + VCPU_R9],  r9
    mov [%1 + VCPU_R10], r10
    mov [%1 + VCPU_R11], r11
    mov [%1 + VCPU_R12], r12
    mov [%1 + VCPU_R13], r13
    mov [%1 + VCPU_R14], r14
    mov [%1 + VCPU_R15], r15

    mov rdi, %1
    mov eax, 0xFFFFFFFF
    mov edx, 0xFFFFFFFF
    xsaves64 [rdi + VCPU_XS]

    mov ecx, MSR_IA32_XSS
    rdmsr
    mov [rdi + VCPU_IA32_XSS], eax
    mov [rdi + VCPU_IA32_XSS + 4], edx

    xor ecx, ecx
    xgetbv
    mov [rdi + VCPU_XCR0], eax
    mov [rdi + VCPU_XCR0 + 4], edx

    mov %1, rdi
%endmacro

%macro define_vm_entry 1
global restore_and_%1
restore_and_%1:
    restore_gprs rdi

    %1

    mov rdi, [rel panic_text]
    call panic

    ; nope, why should i return here
    ; mov rax, 1
    ; ret
%endmacro

define_vm_entry vmlaunch

define_vm_entry vmresume

extern vm_exit_handler_c
extern panic
global vm_exit_handler_asm
vm_exit_handler_asm:
    push rax
    mov  rax, [rsp + 8]

    save_gprs rax

    pop rbx
    mov [rax + VCPU_RAX], rbx

    mov rdi, rax
    call vm_exit_handler_c
    
    ; unreachable, right???
    mov rdi, [rel panic_text]
    call panic

panic_text:    db "wtf", 0
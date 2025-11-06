section .text

%define ERROR_CODE_EXCEPTIONS 0x60227D00

%macro ISR_NO_ERRCODE_STUB 1
isr_stub_%1:
    cli
    push 0
    push %1
    jmp isr_common_stub
%endmacro

%macro ISR_ERRCODE_STUB 1
isr_stub_%1:
    cli
    push %1
    jmp isr_common_stub
%endmacro

extern generic_isr_handler

isr_common_stub:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    mov rdi, rsp

    cld
    call generic_isr_handler

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

    ; the vector number, error code
    add rsp, 16

    ; restoring RIP, CS, RFLAGS, RSP, SS.
    iretq

%assign i 0
%rep 256
    global isr_stub_%[i]
    
    %if ((ERROR_CODE_EXCEPTIONS >> i) & 1)
        ISR_ERRCODE_STUB i
    %else
        ISR_NO_ERRCODE_STUB i
    %endif
%assign i i+1
%endrep

section .data
align 8
global isr_stubs
isr_stubs:
%assign i 0
%rep 256
    dq isr_stub_%[i]
%assign i i+1
%endrep
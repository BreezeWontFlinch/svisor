section .text

CTX_R12 equ 0x0
CTX_R13 equ 0x8
CTX_R14 equ 0x10
CTX_R15 equ 0x18
CTX_RBX equ 0x20
CTX_RSP equ 0x28
CTX_RBP equ 0x30
;
CTX_RAX equ 56
CTX_RCX equ 64
CTX_RDX equ 72
CTX_RDI equ 80
CTX_RSI equ 88
CTX_R8 equ 96
CTX_R9 equ 104
CTX_R10 equ 112
CTX_R11 equ 120
CTX_RIP equ 128
CTX_RFLAGS equ 136

global switch_to_asm
switch_to_asm:
    ; rdi = curr_ctx, rsi = to_ctx

    ; --- SAVE CURRENT CONTEXT (to [rdi]) ---
    ; Save all GPRs
    mov [rdi + CTX_RAX], rax
    mov [rdi + CTX_RBX], rbx
    mov [rdi + CTX_RCX], rcx
    mov [rdi + CTX_RDX], rdx
    mov [rdi + CTX_RSI], rsi
    mov [rdi + CTX_RBP], rbp
    mov [rdi + CTX_R8],  r8
    mov [rdi + CTX_R9],  r9
    mov [rdi + CTX_R10], r10
    mov [rdi + CTX_R11], r11
    mov [rdi + CTX_R12], r12
    mov [rdi + CTX_R13], r13
    mov [rdi + CTX_R14], r14
    mov [rdi + CTX_R15], r15

    ; Save RIP (return address from the 'call' instruction)
    mov rax, [rsp]
    mov [rdi + CTX_RIP], rax

    ; Save RFLAGS
    pushfq
    pop rax
    mov [rdi + CTX_RFLAGS], rax

    ; Save RSP. The C function's stack frame starts above the return address.
    lea rax, [rsp + 8]
    mov [rdi + CTX_RSP], rax

    ; Save RDI last (it holds curr_ctx pointer)
    mov [rdi + CTX_RDI], rdi

    ; --- RESTORE NEXT CONTEXT (from [rsi]) ---

    ; Build the iretq frame on the old stack.
    ; The frame is: SS, RSP, RFLAGS, CS, RIP
    ; We push in reverse order.
    push 0x10 ; Kernel Data Segment Selector for SS
    push qword [rsi + CTX_RSP]
    push qword [rsi + CTX_RFLAGS]
    push 0x08 ; Kernel Code Segment Selector for CS
    push qword [rsi + CTX_RIP]

    ; Restore all GPRs
    mov rbx, [rsi + CTX_RBX]
    mov rcx, [rsi + CTX_RCX]
    mov rdx, [rsi + CTX_RDX]
    mov rdi, [rsi + CTX_RDI]
    ; RSI is to_ctx pointer, restore it last
    mov rbp, [rsi + CTX_RBP]
    mov r8,  [rsi + CTX_R8]
    mov r9,  [rsi + CTX_R9]
    mov r10, [rsi + CTX_R10]
    mov r11, [rsi + CTX_R11]
    mov r12, [rsi + CTX_R12]
    mov r13, [rsi + CTX_R13]
    mov r14, [rsi + CTX_R14]
    mov r15, [rsi + CTX_R15]
    mov rax, [rsi + CTX_RAX]

    ; Restore RSI last
    mov rsi, [rsi + CTX_RSI]

    ; Execute iretq to jump to the new context with full state restored.
    iretq

global switch_to_asm_unsaved
switch_to_asm_unsaved:
    ; rdi = to_ctx
    ; This function does not save the current context and does not return.
    ; It restores the new context and jumps to its RIP, passing the old
    ; stack pointer as the first argument (in RDI).

    ; Use callee-saved registers to temporarily hold to_ctx and old_rsp
    ; as we cannot use the stack after switching RSP.
    mov r14, rdi ; r14 = to_ctx
    mov r15, rsp ; r15 = old_rsp

    ; Restore all GPRs from to_ctx ([r14])
    mov rsp, [r14 + CTX_RSP]
    mov rax, [r14 + CTX_RAX]
    mov rbx, [r14 + CTX_RBX]
    mov rcx, [r14 + CTX_RCX]
    mov rdx, [r14 + CTX_RDX]
    mov rsi, [r14 + CTX_RSI]
    mov rbp, [r14 + CTX_RBP]
    mov r8,  [r14 + CTX_R8]
    mov r9,  [r14 + CTX_R9]
    mov r10, [r14 + CTX_R10]
    mov r11, [r14 + CTX_R11]
    mov r12, [r14 + CTX_R12]
    mov r13, [r14 + CTX_R13]
    ; R14 and R15 are our scratch registers, restore them from context at the end.

    ; Load target RIP into a temporary register before restoring R14/R15
    mov r11, [r14 + CTX_RIP]

    ; Set up the argument for the new function (the old stack pointer)
    mov rdi, r15

    ; Restore the original R14 and R15 from the context
    mov r15, [r14 + CTX_R15]
    mov r14, [r14 + CTX_R14]

    ; Jump to the new function's entry point
    jmp r11
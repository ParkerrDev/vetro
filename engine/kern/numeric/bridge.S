// Linux SysV. Call only trusted, audited, statically linked KSM1 code.
.text
.intel_syntax noprefix
.hidden numeric_read
.hidden numeric_write
.hidden numeric_enter
.globl numeric_enter
numeric_enter:
    push rbp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp,8
    stmxcsr [rsp]
    mov r15,rdi
    mov [r15],rsp
    lea rax,[rip+.Lfault]
    mov [r15+8],rax
    lea rax,[rip+.Lread]
    mov [r15+16],rax
    lea rax,[rip+.Lwrite]
    mov [r15+24],rax
    call .Lentry
    jmp .Lrestore
.Lfault:
    mov eax,2
.Lrestore:
    mov rsp,[r15]
    ldmxcsr [rsp]
    add rsp,8
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
// Kern's expression stack may have either alignment at a call site.
.macro adapter name
    push rbp
    mov rbp,rsp
    and rsp,-16
    mov r9,r15
    call \name
    leave
    ret
.endm
.Lread:
    adapter numeric_read
.Lwrite:
    adapter numeric_write
.balign 16
    .incbin NUMERIC_MODULE,0,NUMERIC_ENTRY
.Lentry:
    .incbin NUMERIC_MODULE,NUMERIC_ENTRY
.section .note.GNU-stack,"",@progbits

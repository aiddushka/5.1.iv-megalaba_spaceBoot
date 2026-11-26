; Самотест FNV-1a: тот же алгоритм, что в stage2/SETPASS.
; salt = 0x11223344, пароль "invader". Печатает EAX как hex и стоп.
bits 16
org 0x7C00
FNV_OFFSET equ 2166136261
FNV_PRIME  equ 16777619

start:
        xor ax,ax
        mov ds,ax
        mov es,ax
        mov sp,0x7C00
        mov si, pw
        call fnv1a            ; -> EAX
        mov ecx, eax
        ; печать 8 hex-цифр
        mov bx, 8
.hx:    rol ecx, 4
        mov al, cl
        and al, 0x0F
        add al, '0'
        cmp al, '9'
        jbe .e
        add al, 7
.e:     mov ah,0x0E
        push ecx
        mov cx,0x0007
        int 0x10
        pop ecx
        dec bx
        jnz .hx
.hang:  hlt
        jmp .hang

fnv1a:
        push ebx
        push di
        mov eax, FNV_OFFSET
        mov ebx, FNV_PRIME
        mov di, salt
        mov cx, 4
.salt:  movzx edx, byte [di]
        xor al, dl
        mul ebx
        inc di
        loop .salt
.body:  movzx edx, byte [si]
        test dl, dl
        jz .done
        xor al, dl
        mul ebx
        inc si
        jmp .body
.done:  pop di
        pop ebx
        ret

salt    dd 0x11223344
pw      db "invader",0
        times 510-($-$$) db 0
        dw 0xAA55

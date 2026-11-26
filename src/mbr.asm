; ============================================================
;  SpaceBoot — первая ступень (MBR, 440 байт кода)
;  Загружает вторую ступень с секторов 1..32 по адресу 0000:8000
;  и передаёт ей управление (DL = номер загрузочного диска).
;  Сборка: nasm -f bin mbr.asm -o mbr.bin
; ============================================================
bits 16
org 0x7C00
%include "layout.inc"   `

start:
        cli                              ; запретить аппаратные прерывания
        xor     ax, ax                   ; Обнулить сегменты от мусора
        mov     ds, ax                   ; Обнулить сегмент данных от мусора
        mov     es, ax                   ; Обнулить сегмент дополнительный от мусора  
        mov     ss, ax                   ; Обнулить сегмент стека от мусора  
        mov     sp, 0x7C00               ; Обновление вершины стека. Чтобы при работе со стеком данные не испортили таблицы прерываний
        sti                              ; разрешить прерывания
        cld                              ; сбросить флаг направления для lodsb, movsb, stosb
        mov     [boot_drive], dl         ; сохранить номер диска. Чтобы узнать с какого диска мы загрузились.

        mov     di, 3                   ; три попытки чтения
.try:
        ; --- есть ли расширения INT 13h (LBA)? ---
        mov     ah, 0x41                 ; функция: проверить наличие EDD
        mov     bx, 0x55AA               ; сигнатура
        mov     dl, [boot_drive]         ; номер диска 
        int     0x13                     ; Если выход CF=0 то LBA есть.
        jc      .chs                     ; CF=1 => chs :(
        cmp     bx, 0xAA55               ; Если расширение есть то bx = AA55
        jne     .chs                     ; сигнатура не сошлась :( => chs
        test    cl, 1                    
        jz      .chs                     ; При тесте CX = 0? => chs :(

        mov     si, dap                 ; SI = Disk Address Packet линейный адрес на котором работает LBA 
        mov     ah, 0x42                ; AH=42h: чтение по LBA
        mov     dl, [boot_drive]
        int     0x13
        jnc     .loaded                 ; CF=0 -> успех, идём загружать stage2

.chs:   ; --- запасной путь: CHS, цилиндр 0, головка 0, сектор 2.. ---
        mov     ax, 0x0200 | STAGE2_SECTORS
        mov     cx, 0x0002
        xor     dh, dh
        mov     dl, [boot_drive]
        mov     bx, STAGE2_ADDR
        int     0x13
        jnc     .loaded

        xor     ah, ah                  ; сброс контроллера и повтор
        mov     dl, [boot_drive]
        int     0x13
        dec     di
        jnz     .try
        mov     si, msg_disk
        jmp     fatal

.loaded:
        cmp     word [STAGE2_ADDR + 2], STAGE2_MAGIC   ; Загрузчик проверяет специальную сигнатуру второй ступени
        je      .go                                    ; Если сигнатура правильная — продолжаем
        mov     si, msg_stage2                         ; Если неправильная — выводим сообщение: SpaceBoot: stage 2 missing
        jmp     fatal                                  ; Это защита от передачи управления неправильному или повреждённому коду
.go:                                           ; Передача управления
        mov     dl, [boot_ drive]              ; Вот здесь заканчивается работа первой ступени
        jmp     0x0000:STAGE2_ADDR             ; Команда jmp передаёт управление второй ступени 0000:8000

; печать строки DS:SI и остановка
fatal:
        lodsb
        test    al, al
        jz      .halt
        mov     ah, 0x0E
        mov     bx, 0x0007
        int     0x10
        jmp     fatal
.halt:
        hlt
        jmp     .halt

boot_drive  db 0
msg_disk    db "SpaceBoot: disk read error", 0
msg_stage2  db "SpaceBoot: stage 2 missing", 0

align 4
dap:    db 16, 0                ; размер пакета, резерв
        dw STAGE2_SECTORS       ; число секторов
        dw STAGE2_ADDR, 0       ; смещение:сегмент буфера
        dq STAGE2_LBA           ; начальный LBA

%if ($ - $$) > 440
  %error "MBR code is larger than 440 bytes"
%endif
        times 440 - ($ - $$) db 0
        dd 0                    ; подпись диска (installer сохраняет старую)
        dw 0
        times 64 db 0           ; таблица разделов (installer сохраняет старую)
        dw 0xAA55

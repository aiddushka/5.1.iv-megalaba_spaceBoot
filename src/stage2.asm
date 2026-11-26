; ============================================================
;  SpaceBoot — вторая ступень
;  Грузится MBR'ом по адресу 0000:8000.
;  Порядок работы:
;    1. прочитать сектор настроек (LBA 62)
;    2. сыграть в Space Invaders заданное число секунд (по умолч. 60)
;    3. если пароль включён — запросить и сверить FNV-1a хеш
;    4. показать меню ОС по таблице разделов, выбрать раздел
;    5. сделать его активным, записать MBR обратно, chainload VBR
;  Сборка: nasm -f bin stage2.asm -o stage2.bin
; ============================================================
bits 16
%include "layout.inc"
org STAGE2_ADDR

stage2_entry:
        jmp     main
        dw      STAGE2_MAGIC            ; подпись по смещению +2, проверяет mbr.asm

; ------------------------------------------------------------
main:
        mov     [boot_drive], dl        ; востановили номер диска для второй ступени. Было передано из mbr.asm
        xor     ax, ax                  ; обнуляем сегменты
        mov     ds, ax                  ; обнуляем сегменты
        mov     es, ax                  ; обнуляем сегменты

        call    load_config             ; узнаем будет ли запрос пароля и сколько вермени играть

        ; --- приветствие в текстовом режиме ---
        mov     ax, 0x0003           ; видеорежим №3 (80×25, 16 цветов, текстовый): 
        int     0x10                 ; переключит экран в графический режим 13h + очистка экрана
        mov     si, msg_intro        ; читает [DS:SI] через lodsb
        call    print_str            ; пока не встретит 0. Выводит строку
        xor     ah, ah                  ; дождаться нажатия клавиши
        int     0x16                    ; BIOS блокируется, пока пользователь не нажмёт что-нибудь

        call    play_game               ; раунд Space Invaders

        ; --- запрос пароля, если включён ---
        test    byte [cfg + CFG_FLAGS], FLAG_PASSWORD    ; FLAG_PASSWORD = 1 значит пароль включ.
        jz      .no_pw                                   ; если пароля нет прыгаем
        call    ask_password
.no_pw:
        call    os_menu                 ; вернёт в AL индекс раздела 0..3 из таблицы разделов
        call    boot_partition          ; не возвращается
        jmp     $                       ; бесконченый цикл прыгныть на себя. чтобы не запролнятся мусором

; ------------------------------------------------------------
;  Чтение сектора настроек в буфер cfg. Если магия не совпала —
;  заполняем значениями по умолчанию (игра 60 с, пароль выключен).
; ------------------------------------------------------------
load_config:
        mov     word [dap_cfg + 4], cfg               ; 0x0000 + cfg. Заполняем один сектор нулями. Чтобы Bios не записал за пределы буфера.
        mov     dword [dap_cfg + 8], CONFIG_LBA       ; Читаем сектор LBA 62
        mov     si, dap_cfg                         ; BIOS читает сектор 1 LBA 62
        mov     ah, 0x42                            ; чтение
        mov     dl, [boot_drive]                    ; диск
        int     0x13
        jc      .defaults                                      ; если сектор не найден    
        cmp     dword [cfg + CFG_MAGIC], CONFIG_MAGIC       ; 0x43424953
        jne     .defaults                                      ; если не совпало
        cmp     word [cfg + CFG_SECONDS], 0                 ; cfg + 6 = 0x8132 адрес поля секунды внутри буфера
        je      .defaults                                      ; если равно нулю, значит не запоненно
        ret
.defaults:
        mov     dword [cfg + CFG_MAGIC], CONFIG_MAGIC
        mov     byte  [cfg + CFG_FLAGS], 0
        mov     word  [cfg + CFG_SECONDS], 60
        ret

; ------------------------------------------------------------
;  Печать ASCIIZ-строки DS:SI телетайпом
; ------------------------------------------------------------
print_str:
        push    ax
        push    bx
.ch:    lodsb
        test    al, al
        jz      .done
        mov     ah, 0x0E
        mov     bx, 0x0007
        int     0x10
        jmp     .ch
.done:  pop     bx
        pop     ax
        ret

; ============================================================
;  FNV-1a хеш: соль (dword) затем ASCIIZ-пароль из DS:SI -> EAX
; ============================================================
;  вход: SI -> ASCIIZ-пароль; соль берётся из cfg+CFG_SALT (4 байта LE)
;  выход: EAX = хеш.  Хешируются 4 байта соли, затем байты пароля.
fnv1a:
        push    ebx
        push    ecx
        push    di
        mov     eax, FNV_OFFSET        ; начальное значение хэша
        mov     ebx, FNV_PRIME         ; каждое число умножается на это простое число
        mov     di, cfg + CFG_SALT      ; 4 байта соли
        mov     cx, 4
.salt:
        movzx   edx, byte [di]         ; берем один байт соли
        xor     al, dl
        mul     ebx                     ; eax = (eax ^ byte) * prime  (младшие 32 бита)
        inc     di                      ; следующий байт
        loop    .salt
.body:
        movzx   edx, byte [si]          ; затем байты пароля
        test    dl, dl           ; если dl=0 конец строки
        jz      .done
        xor     al, dl
        mul     ebx              ; получаем хэш по байтово
        inc     si               ; следующий байт
        jmp     .body
.done:
        pop     di
        pop     ecx
        pop     ebx
        ret

; ------------------------------------------------------------
;  Запрос пароля. Повторяет, пока хеш не совпадёт.
; ------------------------------------------------------------
ask_password:
        mov     ax, 0x0003              ; видеорежим №3 (80×25, 16 цветов, текстовый):
        int     0x10                    ; переключит экран в графический режим 13h + очистка экрана
.again:
        mov     si, msg_pw              
        call    print_str               ; Выводим сообщение для ввода пароля (msg_pw      db 13,10,"Parol: ", 0)
        call    read_line               ; введённая строка -> pwbuf (ASCIIZ)

        ; хеш = FNV-1a(соль, pwbuf)
        mov     edx, [cfg + CFG_SALT]
        mov     si, pwbuf         
        call    fnv1a                  ; Вычисляет хэш. на выходе eax.
        cmp     eax, [cfg + CFG_HASH]  ; Сравнивает вычисленный хеш с сохранённым в конфиге
        je      .ok                    ; Пароль верный
        mov     si, msg_pw_bad          
        call    print_str
        jmp     .again
.ok:
        ret

; ------------------------------------------------------------
;  Ввод строки в pwbuf (эхо '*'), Enter завершает, Backspace стирает.
;  Максимум 31 символ.
; ------------------------------------------------------------
read_line:
        xor     cx, cx                  ; длина строки пароля
.key:   
        xor     ah, ah
        int     0x16                    ; AL = ASCII-код нажатой клавиши, AH = скан-код
        cmp     al, 13                  ; Проверка на нажатие Enter. 13 = 0x0D = Enter
        je      .enter
        cmp     al, 8                   ; Проверка Backspace. Стриает последний символ. 8 = 0x08 = Backspace
        je      .back
        cmp     al, 32                  ; игнорируем управляющие символы. от 0 до 32. 
        jb      .key
        cmp     cx, 31                  ; Максимум 31 символ
        jae     .key
        mov     bx, cx                  ;
        mov     [pwbuf + bx], al        ; Запись символа в буфер
        inc     cx                      ; счетчик ++
        mov     ax, 0x0E2A              ; эхо '*'
        mov     bx, 0x0007              ; страница 0, атрибут 7 (серый на чёрном)
        int     0x10                    ; вывод символа
        jmp     .key                    ; след символ
.back:
        test    cx, cx 
        jz      .key                    ; если строка пустая то игнорируется
        dec     cx                      ; уменьшение длины
        mov     si, msg_bs              ; "\b \b" курсор влево, замена пароля, курсор влево
        call    print_str
        jmp     .key
.enter:
        mov     bx, cx
        mov     byte [pwbuf + bx], 0    ; записать ноли в конце
        mov     si, msg_crlf            ; перевод строки /r/n
        call    print_str               
        ret

%include "game.inc"
%include "menu.inc"

; ============================================================
;  Данные
; ============================================================
boot_drive  db 0

msg_intro   db "SpaceBoot", 13,10,13,10
            db "MI ZAHVATIM MIR VA-HA-HA: perezhivi 1 minutu.", 13,10
            db "Strelki - dvizhenie, Probel - ogon.", 13,10,13,10
            db "Nazhmite lyubuyu klavishu...", 0
msg_pw      db 13,10,"Parol: ", 0
msg_pw_bad  db 13,10,"Neverno!", 13,10, 0
msg_bs      db 8, 32, 8, 0
msg_crlf    db 13,10, 0

align 4
dap_cfg:    db 16, 0
            dw 1                        ; читаем 1 сектор
            dw cfg, 0                   ; смещение буфера и сегмент буфера
            dq 0                        ; LBA подставляется в load_config

align 4
cfg:        times 512 db 0              ; сектор настроек
pwbuf:      times 32  db 0              ; введённый пароль

; добить до целого числа секторов
align 512, db 0
stage2_end:
%if (stage2_end - stage2_entry) > (STAGE2_SECTORS * 512)
  %error "stage 2 does not fit in STAGE2_SECTORS sectors"
%endif

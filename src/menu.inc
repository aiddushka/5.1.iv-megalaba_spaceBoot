; ============================================================
;  menu.inc — меню выбора ОС и загрузка раздела (chainload)
;  Подключается в stage2.asm.
; ============================================================

; ------------------------------------------------------------
;  os_menu — прочитать таблицу разделов, показать список,
;  дать выбрать стрелками, вернуть AL = индекс раздела (0..3).
; ------------------------------------------------------------
os_menu:
        call    read_mbr_sector         ; сектор 0 -> MBR_BUF. получаем копию mbr 

        ; собрать список доступных разделов (type != 0)
        mov     byte [part_count], 0            ; обнуляем счетчик найденных разделов
        xor     si, si                  ; i = 0..3
.scan:
        mov     bx, si                  ; номер записей 0,1,2,3
        shl     bx, 4                   ; i*16
        add     bx, MBR_BUF + 446       ; начало таблицы разделов
        mov     al, [bx + 4]            ; тип раздела
        test    al, al
        jz      .skip
        movzx   di, byte [part_count]   ; сохраняем найденные разделы
        shl     di, 1                   ; индекс слова -> байтовое смещение
        mov     [part_index + di], si   ; запомнить номер записи раздела
        inc     byte [part_count]
.skip:
        inc     si        ;si++
        cmp     si, 4
        jb      .scan

        cmp     byte [part_count], 0
        jne     .have
        mov     si, msg_noos            ; разделов нет — сообщить и встать
        mov     ax, 0x0003
        int     0x10
        call    print_str
        jmp     $
.have:
        mov     byte [sel], 0  ; курсор на первую строку > 
.redraw:
        call    draw_menu  ; отображение меню и выбор ОС
.key:
        xor     ah, ah
        int     0x16
        cmp     ah, 0x48                ; вверх
        je      .up
        cmp     ah, 0x50                ; вниз
        je      .down
        cmp     al, 13                  ; Enter
        je      .pick
        jmp     .key
.up:
        cmp     byte [sel], 0      ; если на первой строке нечего не делаем
        je      .key
        dec     byte [sel]
        jmp     .redraw            ; перерисовка
.down:
        mov     al, [sel]
        inc     al                 ; +1 чтобы перешли на одну ниже
        cmp     al, [part_count]   ; если на последней строке нечего не делаем
        jae     .key
        mov     [sel], al
        jmp     .redraw            ; перерисовка
.pick:
        ; вернуть НОМЕР ЗАПИСИ раздела (0..3), а не позицию в списке
        movzx   bx, byte [sel]
        shl     bx, 1
        mov     ax, [part_index + bx]
        ret

; ------------------------------------------------------------
draw_menu:
        mov     ax, 0x0003              ; очистить экран
        int     0x10
        mov     si, msg_choose
        call    print_str

        xor     cx, cx                  ; позиция в списке
.row:
        cmp     cl, [part_count]
        jae     .done
        push    cx

        ; курсор в строку (3 + позиция)
        mov     ah, 0x02
        xor     bh, bh
        mov     dh, cl
        add     dh, 3
        xor     dl, dl
        int     0x10

        ; маркер выбора
        mov     si, msg_space
        cmp     cl, [sel]
        jne     .nomark
        mov     si, msg_arrow
.nomark:
        call    print_str

        ; метка: имя из настроек либо "Razdel N"
        pop     cx
        push    cx
        call    print_part_label

        pop     cx
        inc     cx
        jmp     .row
.done:
        mov     ah, 0x02                ; подсказку вниз
        xor     bh, bh
        mov     dh, 20
        xor     dl, dl
        int     0x10
        mov     si, msg_hint
        call    print_str
        ret

; print_part_label: CL = позиция в списке
print_part_label:
        movzx   bx, cl
        shl     bx, 1
        mov     ax, [part_index + bx]   ; номер записи раздела 0..3
        mov     [cur_part], ax

        ; есть ли имя в настройках? cfg+CFG_NAMES + rec*32
        mov     bx, ax
        mov     cx, CFG_NAME_LEN
        mul     cx                      ; ax = rec*32
        mov     si, cfg + CFG_NAMES
        add     si, ax
        cmp     byte [si], 0
        je      .generic
        call    print_str               ; имя из настроек
        ret
.generic:
        mov     si, msg_razdel       ; если раздела нет в настройках
        call    print_str
        mov     ax, [cur_part]
        add     al, '1'
        mov     ah, 0x0E
        mov     bx, 0x0007
        int     0x10
        ret

; ------------------------------------------------------------
;  boot_partition — AX = номер записи раздела (0..3).
;  Делает раздел активным, пишет MBR обратно, грузит VBR и
;  передаёт управление. Не возвращается.
; ------------------------------------------------------------
boot_partition:
        mov     [cur_part], ax            ; ax номер выбранного раздела

        ; --- выставить флаг активности в таблице разделов ---
        mov     si, MBR_BUF + 446
        mov     cx, 4
        xor     di, di                  ; номер записи
.mark:
        mov     byte [si], 0            ; по умолчанию неактивен
        cmp     di, [cur_part]
        jne     .nm
        mov     byte [si], 0x80         ; активный (выбранный)
.nm:
        add     si, 16
        inc     di
        loop    .mark

        call    write_mbr_sector        ; сохранить  измененную таблицу на диск
                                        ; изменили мы флаги активной ОС
        ; --- адрес начала раздела (LBA, dword) ---
        mov     bx, [cur_part]
        shl     bx, 4
        add     bx, MBR_BUF + 446 + 8   ; поле начального LBA
        mov     eax, [bx]
        mov     [vbr_lba], eax          ; теперь загрузчик знает с какого раздела начинается выбранная ОС

        ; --- прочитать VBR в 0x7C00 ---
        mov     dword [dap_vbr + 8], 0      ; обнуляем LBA
        mov     eax, [vbr_lba]                  ; берем LBA из диска
        mov     [dap_vbr + 8], eax              ; записываем LBA в операт. память DAP
        mov     si, dap_vbr                     ;
        mov     ah, 0x42                        ; Смотрим в DAP и видем lba (+8) и число секторов
        mov     dl, [boot_drive]                ; идет на диск 
        int     0x13                            ; находит сектор по LBA и кладет его в 0x7c00
        jc      .err
        cmp     word [VBR_ADDR + 510], 0xAA55   ; после чтения проверяем сигнатуру 
        jne     .err

        ; --- передать управление загрузочному сектору ОС ---
        mov     ax, 0x0003
        int     0x10                           ; вход в текстовый режим
        mov     si, msg_booting
        call    print_str

        mov     dl, [boot_drive]        ; DL = диск
        mov     si, MBR_BUF + 446       ; DS:SI -> активная запись
        mov     bx, [cur_part]
        shl     bx, 4
        add     si, bx                  ; запись выбранного раздела. MBR_BUF + 446 + cur_part*16
        xor     ax, ax
        mov     ds, ax
        mov     es, ax
        jmp     0x0000:VBR_ADDR         ; 0x0000:0x7C00
.err:
        mov     ax, 0x0003
        int     0x10
        mov     si, msg_booterr
        call    print_str
        jmp     $

; ------------------------------------------------------------
;  Чтение/запись сектора 0 (MBR) через расширения INT 13h
; ------------------------------------------------------------
read_mbr_sector:
        mov     si, dap_mbr
        mov     byte [si + 2], 1        ; 1 сектор
        mov     word [si + 4], MBR_BUF  ; 0x0600. закидывем копию mbr в оперативу
        mov     word [si + 6], 0        ; сегмент 0
        mov     dword [si + 8], 0       ; LBA 0
        mov     dword [si + 12], 0
        mov     ah, 0x42                ; чтение по LBA
        mov     dl, [boot_drive]
        int     0x13
        ret

write_mbr_sector:
        mov     si, dap_mbr
        mov     byte [si + 2], 1
        mov     word [si + 4], MBR_BUF
        mov     word [si + 6], 0
        mov     dword [si + 8], 0
        mov     dword [si + 12], 0
        mov     ah, 0x43                ; расширенная запись
        xor     al, al                  ; без проверки
        mov     dl, [boot_drive]
        int     0x13                    ; сохраняем изменения на виртуальном диске
        ret

; ------------------------------------------------------------
;  Данные меню
; ------------------------------------------------------------
part_count  db 0
part_index  times 4 dw 0                ; номера записей доступных разделов
sel         db 0
cur_part    dw 0
vbr_lba     dd 0

msg_choose  db "=== SpaceBoot: vybor OS ===", 13,10,13,10, 0
msg_arrow   db " > ", 0
msg_space   db "   ", 0
msg_razdel  db "Razdel ", 0
msg_hint    db "Strelki - vybor, Enter - zagruzka", 0
msg_noos    db "Net dostupnyh razdelov!", 0
msg_booting db "Zagruzka vybrannoy OS...", 13,10, 0
msg_booterr db "Oshibka chteniya zagruzochnogo sektora!", 0

align 4
dap_mbr:    db 16, 0
            times 14 db 0
dap_vbr:    db 16, 0
            dw 1
            dw VBR_ADDR, 0
            dq 0

; ============================================================
;  render.inc — отрисовка кадра в задний буфер и вывод на экран
;  Подключается внутри game.inc. ES должен указывать на задний
;  буфер во время рисования (ставим в render).
; ============================================================

; ------------------------------------------------------------
render:
        push    es
        mov     ax, BACKBUF_SEG
        mov     es, ax                  ; все рисующие процедуры пишут в ES

        call    clear_back
%ifdef RENDER_DEBUG
        xor     di, di                  ; залить буфер зелёным и выйти
        mov     ax, (C_GREEN<<8)|C_GREEN
        mov     cx, SCRW*SCRH/2
        rep     stosw
        pop     es
        call    blit
        ret
%endif
        call    draw_hud
        call    draw_aliens
        call    draw_player
        call    draw_bullet

        pop     es
        call    blit                    ; задний буфер -> A000
        ret

; очистить задний буфер (ES) в чёрный
clear_back:
        xor     di, di
        xor     ax, ax
        mov     cx, SCRW*SCRH/2
        rep     stosw
        ret

; ------------------------------------------------------------
;  HUD: полоска оставшегося времени сверху.
;  width = remaining * SCRW / target   (всё в младших словах тиков)
; ------------------------------------------------------------
draw_hud:
        mov     ax, [target_ticks]      ; remaining = target - elapsed
        sub     ax, [elapsed]
        jns     .ok
        xor     ax, ax
.ok:
        mov     bx, [target_ticks]
        test    bx, bx
        jz      .ret
        xor     dx, dx
        mov     cx, SCRW
        mul     cx                      ; dx:ax = remaining*320
        div     bx                      ; ax = ширина полоски (<= 320)
        cmp     ax, SCRW
        jbe     .w
        mov     ax, SCRW
.w:
        mov     cx, ax                  ; cx = ширина зелёной части (не трогаем)
        xor     bp, bp                  ; bp = строка (mul его не портит)
.rows:
        mov     ax, bp
        mov     bx, SCRW
        mul     bx                      ; ax = row*320 (dx=0)
        mov     di, ax
        mov     dx, cx                  ; зелёная часть [0..cx)
        mov     al, C_GREEN
.g:     test    dx, dx
        jz      .dark
        mov     [es:di], al
        inc     di
        dec     dx
        jmp     .g
.dark:
        mov     dx, SCRW                ; остаток тёмно-серым
        sub     dx, cx
        mov     al, 0x08
.d:     test    dx, dx
        jz      .rowend
        mov     [es:di], al
        inc     di
        dec     dx
        jmp     .d
.rowend:
        inc     bp
        cmp     bp, HUD_Y
        jb      .rows
.ret:
        ret

; ------------------------------------------------------------
;  Отрисовка строя пришельцев
; ------------------------------------------------------------
draw_aliens:
        mov     cx, A_COUNT
        xor     si, si                  ; индекс
.a:
        cmp     byte [aliens + si], 0
        je      .next
        push    cx
        push    si
        call    alien_xy                ; BX=x, DX=y
        mov     [spr_x], bx
        mov     [spr_y], dx
        ; строка строя -> тип спрайта и цвет
        mov     ax, si
        xor     dx, dx
        mov     bx, A_COLS
        div     bx                      ; AX = строка
        mov     bx, ax                  ; bx = строка
        ; выбор пары спрайтов + цвет
        cmp     bx, 0
        je      .octo
        cmp     bx, 2
        jbe     .crab
.squid:
        mov     bp, spr_squid_a
        mov     al, C_GREEN
        jmp     .frame
.crab:
        mov     bp, spr_crab_a
        mov     al, C_CYAN
        jmp     .frame
.octo:
        mov     bp, spr_octo_a
        mov     al, C_YELLOW
.frame:
        mov     [tmp_color], al
        ; анимация: кадр b при установленном бите
        mov     ax, [move_div]
        shr     ax, 3
        test    ax, 1
        jz      .draw
        add     bp, 16                  ; второй кадр
.draw:
        mov     si, bp
        mov     al, [tmp_color]
        call    draw_sprite_2x
        pop     si
        pop     cx
.next:
        inc     si
        loop    .a
        ret

draw_player:
        mov     ax, [player_x]
        mov     [spr_x], ax
        mov     word [spr_y], PLAYER_Y
        mov     si, spr_player
        mov     al, C_CYAN
        call    draw_sprite_2x
        ret

draw_bullet:
        cmp     byte [bullet_on], 0
        je      .ret
        mov     ax, [bullet_y]
        mov     bx, SCRW
        mul     bx
        add     ax, [bullet_x]
        mov     di, ax
        mov     al, C_YELLOW
        mov     cx, 5                   ; вертикальная чёрточка 2x5
.p:
        mov     [es:di], al
        mov     [es:di+1], al
        add     di, SCRW
        loop    .p
.ret:
        ret

; ------------------------------------------------------------
;  draw_sprite_2x — спрайт 12x8 с масштабом 2x -> 24x16
;  вход: SI -> 8 слов спрайта, [spr_x],[spr_y], AL = цвет
;  рисует в ES (задний буфер). Биты: bit15 = левый пиксель.
; ------------------------------------------------------------
draw_sprite_2x:
        pusha
        mov     [spr_color], al
        xor     bp, bp                  ; номер строки 0..7
.row:
        ; смещение начала строки: (spr_y + row*2)*320 + spr_x
        mov     ax, bp
        add     ax, ax                  ; row*2
        add     ax, [spr_y]
        mov     bx, SCRW
        mul     bx
        add     ax, [spr_x]
        mov     di, ax

        mov     dl, 2                   ; две экранные строки (верт. масштаб)
.vline:
        mov     cx, [si]                ; биты строки спрайта
        push    di
        mov     bl, 12                  ; столбцов
.col:
        shl     cx, 1                   ; старший бит -> CF
        jnc     .skip
        mov     al, [spr_color]
        mov     [es:di], al
        mov     [es:di+1], al
.skip:
        add     di, 2                   ; следующие 2 пикселя (масштаб)
        dec     bl
        jnz     .col
        pop     di
        add     di, SCRW
        dec     dl
        jnz     .vline

        add     si, 2                   ; следующее слово спрайта
        inc     bp
        cmp     bp, 8
        jb      .row
        popa
        ret

; ------------------------------------------------------------
;  blit — копировать задний буфер (BACKBUF_SEG) в A000:0000
; ------------------------------------------------------------
blit:
        push    ds
        push    es
        mov     ax, BACKBUF_SEG
        mov     ds, ax
        mov     ax, 0xA000
        mov     es, ax
        xor     si, si
        xor     di, di
        mov     cx, SCRW*SCRH/2
        rep     movsw
        pop     es
        pop     ds
        ret

%include "sprites.inc"

spr_x       dw 0
spr_y       dw 0
spr_color   db 0
tmp_color   db 0

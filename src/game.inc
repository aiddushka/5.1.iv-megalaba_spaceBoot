; ============================================================
;  game.inc — Space Invaders, режим 13h (320x200x256)
;  Включается в stage2.asm. Кадр собирается в заднем буфере
;  (сегмент BACKBUF_SEG) и копируется в A000:0000.
;
;  Условие прохода: продержаться у консоли заданное время
;  (cfg+CFG_SECONDS, по умолчанию 60 с). Часы идут непрерывно;
;  при гибели корабль и строй сбрасываются, но время не
;  обнуляется — то есть «играй 1 минуту».
; ============================================================

SCRW        equ 320
SCRH        equ 200
A_COLS      equ 8
A_ROWS      equ 5
A_COUNT     equ A_COLS * A_ROWS
CELL_W      equ 28                  ; шаг сетки по X
CELL_H      equ 22                  ; шаг сетки по Y
PX          equ 2                   ; масштаб спрайта (2x)
PLAYER_Y    equ 182                 ; координата корабля
BULLETS_MAX equ 1                   ; пуля игрока одновременно одна
HUD_Y       equ 4                   ; высота полоски времени сверху

; цвета палитры VGA по умолчанию
C_BLACK     equ 0
C_GREEN     equ 0x0A
C_CYAN      equ 0x0B
C_RED       equ 0x0C
C_MAGENTA   equ 0x0D
C_YELLOW    equ 0x0E
C_WHITE     equ 0x0F

        ; ------------------------------------------------------------
        play_game:
                mov     ax, 0x0013              ; включить режим 13h
                int     0x10
                call    game_init
        .loop:
                call    read_timer_ticks        ; -> DX:AX текущие тики
                mov     [cur_ticks], ax
        mov     [cur_ticks+2], dx

        ; осталось ли время? elapsed = cur - start
        mov     ax, [cur_ticks]
        mov     dx, [cur_ticks+2]
        sub     ax, [start_ticks]
        sbb     dx, [start_ticks+2]
        cmp     dx, [target_ticks+2]
        ja      .finish
        jb      .run
        cmp     ax, [target_ticks]
        jae     .finish
.run:
        mov     [elapsed], ax           ; младшее слово для HUD

        ; --- один кадр при смене тика (~18 Гц логики) ---
        mov     ax, [cur_ticks]
        cmp     ax, [last_tick]
        je      .input                  ; тик не сменился — только ввод
        mov     [last_tick], ax
        call    update_world
.input:
        call    handle_input
        call    render
        jmp     .loop
.finish:
        ret

; ------------------------------------------------------------
game_init:
        ; строй пришельцев — все живы
        mov     di, aliens
        mov     cx, A_COUNT
        mov     al, 1
        rep     stosb
        mov     word [grid_x], 12
        mov     word [grid_y], 20
        mov     byte [grid_dir], 1
        mov     word [player_x], (SCRW/2 - 6)
        mov     byte [bullet_on], 0
        mov     word [move_div], 0
        mov     word [rng], 0xACE1

        call    read_timer_ticks
        mov     [start_ticks], ax
        mov     [start_ticks+2], dx
        mov     [last_tick], ax
        ; target = seconds * 1193 / 65  (тиков BIOS = сек * 18.2065)
        movzx   eax, word [cfg + CFG_SECONDS]
        imul    eax, eax, 1193
        xor     edx, edx
        mov     ecx, 65
        div     ecx                     ; eax = тиков
        mov     [target_ticks], ax
        shr     eax, 16
        mov     [target_ticks+2], ax
        ret

; ------------------------------------------------------------
;  read_timer_ticks -> DX:AX = счётчик тиков BIOS (0040:006C)
; ------------------------------------------------------------
        read_timer_ticks:
                xor     ah, ah
                int     0x1A                    ; CX:DX = тики
                mov     ax, dx
                mov     dx, cx
                ret


; ============================================================
;  Ввод: опрос клавиатуры (неблокирующий)
; ============================================================
handle_input:
.drain:
        mov     ah, 0x01                ; есть ли клавиша в буфере?
        int     0x16
        jz      .done
        xor     ah, ah                  ; забрать её
        int     0x16
        cmp     ah, 0x4B                ; стрелка влево
        je      .left
        cmp     ah, 0x4D                ; стрелка вправо
        je      .right
        cmp     al, ' '                 ; пробел — огонь
        je      .fire
        cmp     al, 'a'
        je      .left
        cmp     al, 'd'
        je      .right
        jmp     .drain
.left:
        cmp     word [player_x], 4
        jbe     .drain
        sub     word [player_x], 6
        jmp     .drain
.right:
        cmp     word [player_x], SCRW-16
        jae     .drain
        add     word [player_x], 6
        jmp     .drain
.fire:
        cmp     byte [bullet_on], 0
        jne     .drain
        mov     byte [bullet_on], 1
        mov     ax, [player_x]
        add     ax, 11
        mov     [bullet_x], ax
        mov     word [bullet_y], PLAYER_Y - 4
        jmp     .drain
.done:
        ret

; ============================================================
;  Логика мира (раз в тик BIOS)
; ============================================================
update_world:
        call    move_bullet
        call    move_aliens
        call    check_wave_cleared
        ret

; --- пуля игрока ---
move_bullet:
        cmp     byte [bullet_on], 0
        je      .ret
        sub     word [bullet_y], 8
        cmp     word [bullet_y], HUD_Y+2
        jbe     .kill
        call    bullet_hits_alien
.ret:
        ret
.kill:
        mov     byte [bullet_on], 0
        ret

; проверка попадания пули в живого пришельца
bullet_hits_alien:
        mov     cx, A_COUNT
        xor     si, si                  ; индекс
.scan:
        cmp     byte [aliens + si], 0
        je      .next
        push    cx
        push    si
        call    alien_xy                ; -> BX=x, DX=y для индекса SI
        ; прямоугольник пришельца: BX..BX+23, DX..DX+15 (12x8 при 2x)
        mov     ax, [bullet_x]
        cmp     ax, bx
        jb      .miss
        mov     di, bx
        add     di, 12*PX
        cmp     ax, di
        jae     .miss
        mov     ax, [bullet_y]
        cmp     ax, dx
        jb      .miss
        mov     di, dx
        add     di, 8*PX
        cmp     ax, di
        jae     .miss
        ; попадание
        pop     si
        pop     cx
        mov     byte [aliens + si], 0
        mov     byte [bullet_on], 0
        inc     word [killed]
        ret
.miss:
        pop     si
        pop     cx
.next:
        inc     si
        loop    .scan
        ret

; alien_xy: SI = индекс -> BX = экранный X, DX = экранный Y
alien_xy:
        mov     ax, si
        xor     dx, dx
        mov     bx, A_COLS
        div     bx                      ; AX = строка, DX = столбец
        ; X = grid_x + столбец*CELL_W
        mov     bx, dx
        imul    bx, bx, CELL_W
        add     bx, [grid_x]
        ; Y = grid_y + строка*CELL_H
        imul    ax, ax, CELL_H
        add     ax, [grid_y]
        mov     dx, ax
        ret

; --- движение строя: вбок, у края — вниз и разворот ---
move_aliens:
        inc     word [move_div]
        mov     ax, [move_div]
        ; скорость растёт по мере убыли пришельцев
        mov     bx, A_COUNT
        sub     bx, [killed]            ; осталось живых
        cmp     bx, 8
        ja      .slow
        test    ax, 0                   ; очень мало — каждый тик
        jmp     .do
.slow:
        test    al, 1                   ; иначе через тик
        jnz     .ret
.do:
        ; найти крайние живые столбцы (minx, maxx экранные)
        call    alien_bounds            ; -> [bnd_minx],[bnd_maxx],[bnd_maxy]
        cmp     byte [grid_dir], 1
        je      .moving_right
        ; влево
        cmp     word [bnd_minx], 4
        jbe     .drop
        sub     word [grid_x], 4
        ret
.moving_right:
        cmp     word [bnd_maxx], SCRW-4
        jae     .drop
        add     word [grid_x], 4
        ret
.drop:
        add     word [grid_y], 8
        xor     byte [grid_dir], 1      ; сменить направление (1<->0)
        ; дошли ли до земли?
        mov     ax, [bnd_maxy]
        cmp     ax, PLAYER_Y - 10
        jb      .ret
        call    player_dead
.ret:
        ret

; alien_bounds: вычисляет мин/макс X и макс Y живых пришельцев
alien_bounds:
        mov     word [bnd_minx], SCRW
        mov     word [bnd_maxx], 0
        mov     word [bnd_maxy], 0
        mov     cx, A_COUNT
        xor     si, si
.b:
        cmp     byte [aliens + si], 0
        je      .bn
        push    cx
        push    si
        call    alien_xy                ; BX=x, DX=y
        mov     ax, bx
        cmp     ax, [bnd_minx]
        jae     .nomin
        mov     [bnd_minx], ax
.nomin:
        add     ax, 12*PX
        cmp     ax, [bnd_maxx]
        jbe     .nomax
        mov     [bnd_maxx], ax
.nomax:
        mov     ax, dx
        add     ax, 8*PX
        cmp     ax, [bnd_maxy]
        jbe     .noy
        mov     [bnd_maxy], ax
.noy:
        pop     si
        pop     cx
.bn:
        inc     si
        loop    .b
        ret

; --- новая волна, если всех сбили ---
check_wave_cleared:
        mov     ax, [killed]
        cmp     ax, A_COUNT
        jb      .ret
        call    game_init_wave          ; перезаполнить строй, время не трогаем
.ret:
        ret

; перезапуск только строя и пули (время идёт дальше)
game_init_wave:
        mov     di, aliens
        mov     cx, A_COUNT
        mov     al, 1
        rep     stosb
        mov     word [grid_x], 12
        mov     word [grid_y], 20
        mov     byte [grid_dir], 1
        mov     word [killed], 0
        mov     byte [bullet_on], 0
        ret

; гибель игрока: вспышка и сброс позиций (время НЕ сбрасываем)
player_dead:
        inc     word [deaths]
        mov     cx, 3                   ; мигнуть экраном
.flash:
        push    cx
        mov     al, C_RED
        call    fill_screen_direct
        mov     cx, 2
        call    delay_ticks
        mov     al, C_BLACK
        call    fill_screen_direct
        mov     cx, 2
        call    delay_ticks
        pop     cx
        loop    .flash
        call    game_init_wave
        mov     word [player_x], (SCRW/2 - 6)
        ret

; подождать CX тиков BIOS
delay_ticks:
        call    read_timer_ticks
        mov     bx, ax
        add     bx, cx
.w:     call    read_timer_ticks
        cmp     ax, bx
        jb      .w
        ret

; залить видеопамять напрямую цветом AL (для вспышки)
fill_screen_direct:
        push    es
        mov     dx, 0xA000
        mov     es, dx
        xor     di, di
        mov     ah, al
        mov     cx, SCRW*SCRH/2
        rep     stosw
        pop     es
        ret

%include "render.inc"

; ============================================================
;  Данные игры
; ============================================================
player_x    dw 0
bullet_on   db 0
bullet_x    dw 0
bullet_y    dw 0

grid_x      dw 0
grid_y      dw 0
grid_dir    db 1                        ; 1 = вправо, 0 = влево
move_div    dw 0

killed      dw 0
deaths      dw 0

start_ticks  dd 0
target_ticks dd 0
cur_ticks    dd 0
last_tick    dw 0
elapsed      dw 0

bnd_minx    dw 0
bnd_maxx    dw 0
bnd_maxy    dw 0

rng         dw 0xACE1

aliens      times A_COUNT db 0          ; 1 = жив, 0 = сбит

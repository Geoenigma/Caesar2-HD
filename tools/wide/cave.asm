; Code caves for the widescreen patch (assembled by build_cave.py at a fixed VA, see widescreen.py)
; All code here is position-dependent only through relative jumps inside this file.
.386
.model flat
.code
ifndef W
W equ 1280
endif

cave_start label near

; ---- RLE picture decoder (0x4078D0) finished: spread the 640-wide rows out to W-wide rows ----------
; entered by a jump from 0x407A57 with the decoder's frame in ebp: dest = [ebp+0Ch], decoded bytes = [ebp-50h]
; ([ebp-8] is the *compressed* BODY length: using it spread only the first rows of well-compressed
;  pictures, e.g. the Toolbox art data\parts_N.lbm, leaving the rest interleaved at 640 per row)
cave_decode_done:
    pushad
    mov  edi, [ebp+0Ch]
    mov  eax, [ebp-50h]
    add  eax, 639
    xor  edx, edx
    mov  ecx, 640
    div  ecx
    mov  ebx, eax
rowloop:
    dec  ebx
    jle  rowdone
    mov  esi, ebx
    imul esi, esi, 640
    add  esi, edi
    mov  eax, ebx
    imul eax, eax, W
    add  eax, edi
    push edi
    mov  edi, eax
    mov  ecx, 160
    cld
    rep  movsd
    pop  edi
    jmp  rowloop
rowdone:
    popad
    push 407B18h
    ret

; ---- WASD / arrow-key scrolling ----------------------------------------------------------------
; The game scrolls only when the mouse cursor touches the screen edge (function 0x463A1E reads the cursor
; with GetCursorPos).  We track W/A/S/D and the arrow keys from the message pump and, while one is held,
; make that GetCursorPos report a cursor at the matching screen edge, so the game's own edge-scroll logic
; (speed, map limits, redraw) does the rest.  Bits: 1 = up, 2 = left, 4 = down, 8 = right.
GETCURSORPOS equ 56E6D0h
GETTICKCOUNT equ 56E62Ch
SCREENW      equ 51B920h
SCREENH      equ 51B924h

org 100h
; entered by a jump from 0x4254B2 (replaces "mov eax,[51B9BCh]") in the message pump 0x42548B,
; right after PeekMessage succeeded: msg is at [ebp-30h], one pointer has been pushed.
msg_hook:
    mov  eax, [ebp-30h+4]
    cmp  eax, 100h
    je   short isdown
    cmp  eax, 101h
    jne  short pass
isdown:
    mov  ecx, [ebp-30h+8]
    mov  edx, 1
    cmp  ecx, 'W'
    je   short found
    cmp  ecx, 26h
    je   short found
    mov  edx, 2
    cmp  ecx, 'A'
    je   short found
    cmp  ecx, 25h
    je   short found
    mov  edx, 4
    cmp  ecx, 'S'
    je   short found
    cmp  ecx, 28h
    je   short found
    mov  edx, 8
    cmp  ecx, 'D'
    je   short found
    cmp  ecx, 27h
    je   short found
pass:
    call stretch_toolbox            ; keeps the Toolbox reaching the status bar after the game's own layouts
    mov  eax, dword ptr ds:[51B9BCh]
    push 4254B7h
    ret
found:
    cmp  eax, 100h
    jne  short keyup
    or   dword ptr ds:[keymask], edx
    push edx
    call dword ptr ds:[GETTICKCOUNT]
    pop  edx
    mov  dword ptr ds:[keytick], eax
    jmp  short swallow
keyup:
    not  edx
    and  dword ptr ds:[keymask], edx
swallow:
    push 4254ECh            ; function epilogue of the pump
    ret

org 200h
; replaces "call [GetCursorPos]" at 0x463ABE (stdcall, one argument: POINT*)
cursor_hook:
    push dword ptr [esp+4]
    call dword ptr ds:[GETCURSORPOS]
    mov  eax, dword ptr ds:[keymask]
    test eax, eax
    jz   short chdone
    push eax
    call dword ptr ds:[GETTICKCOUNT]
    sub  eax, dword ptr ds:[keytick]
    cmp  eax, 1200          ; a missed key-up (e.g. a dialog opened while held) expires
    pop  eax
    ja   short stale
    mov  edx, [esp+4]
    test al, 1
    jz   short n1
    mov  dword ptr [edx+4], 0
n1: test al, 4
    jz   short n2
    mov  ecx, dword ptr ds:[SCREENH]
    dec  ecx
    mov  [edx+4], ecx
n2: test al, 2
    jz   short n3
    mov  dword ptr [edx], 0
n3: test al, 8
    jz   short chdone
    mov  ecx, dword ptr ds:[SCREENW]
    dec  ecx
    mov  [edx], ecx
    jmp  short chdone
stale:
    mov  dword ptr ds:[keymask], 0
chdone:
    mov  eax, 1
    ret  4

org 280h
keymask dd 0
keytick dd 0

org 300h
; replaces "call 0040E183" at 0x41EAEB (main window WM_SIZE): first re-run the game's own window layout
; (the same one the View menu uses), then the original status bar call. Skipped while minimized and
; before the child windows exist.
relayout_hook:
    cmp  dword ptr [ebp+10h], 1
    je   rl_skip
    cmp  dword ptr ds:[51B4F0h], 0
    je   rl_skip
    cmp  dword ptr ds:[51B4F8h], 0
    je   rl_skip
    cmp  byte ptr ds:[4D3D74h], 1   ; only while the game has its city + toolbox windows up; during
    jne  rl_skip                    ; start-up / new-game transitions the game lays things out itself
    cmp  byte ptr ds:[4D3D76h], 1
    jne  rl_skip
    movzx eax, byte ptr ds:[4E1945h]
    test eax, eax
    jne  short rl_dual
    push 0
    mov  eax, 40D8ECh
    call eax
    add  esp, 4
    jmp  rl_tb
rl_dual:
    push 0
    mov  eax, 40D324h
    call eax
    add  esp, 4
rl_tb:
    mov  eax, 40E183h               ; the original call: place the status bar (its new top is needed below)
    call eax
    call stretch_toolbox
    ret
rl_skip:
    mov  eax, 40E183h
    jmp  eax


org 400h
; replaces the 5-byte epilogue of the window layout 0x40D324 (pop edi/esi/ebx, leave, ret) at 0x40D8E7
layout_tail:
    call stretch_toolbox
    pop  edi
    pop  esi
    pop  ebx
    leave
    ret

; (after layout_tail so the fixed entry points at 0x100/0x200/0x300/0x400 keep their room)
; stretch the Toolbox window down to the bottom of the city view (= the status bar) so no background strip is left under it
stretch_toolbox:
    cmp  dword ptr ds:[51B4F0h], 0
    je   st_ret
    cmp  dword ptr ds:[51B4F8h], 0
    je   st_ret
    cmp  byte ptr ds:[4D3D74h], 1   ; only while city + toolbox are up
    jne  st_ret
    cmp  byte ptr ds:[4D3D76h], 1
    jne  st_ret
    ; Win+D / Win+M / "Show desktop" minimize the (top-level, owned) Toolbox window itself; restoring
    ; the game then brings back only the main frame and the Toolbox stays a 160x28 minimized caption.
    ; Once the frame is no longer minimized, restore the Toolbox without activating it.
    push dword ptr ds:[51B4F8h]
    call dword ptr ds:[56E688h]     ; IsIconic(toolbox)
    test eax, eax
    jz   short st_live
    push dword ptr ds:[51B9B4h]
    call dword ptr ds:[56E688h]     ; IsIconic(main frame)
    test eax, eax
    jnz  st_ret                     ; the whole game is minimized: leave it
    push 4                          ; SW_SHOWNOACTIVATE
    push dword ptr ds:[51B4F8h]
    call dword ptr ds:[56E678h]     ; ShowWindow(toolbox); the next message stretches it again
    jmp  st_ret
st_live:
    sub  esp, 32
    lea  eax, [esp+16]
    push eax
    push dword ptr ds:[51B4F0h]
    call dword ptr ds:[56E650h]     ; GetWindowRect(city window)
    mov  eax, esp
    push eax
    push dword ptr ds:[51B4F8h]
    call dword ptr ds:[56E650h]     ; GetWindowRect(toolbox)
    mov  eax, [esp+16+12]
    sub  eax, 17                    ; the city window's bottom 17px strip lies under the status bar
    sub  eax, [esp+4]               ; cy = (city.bottom - 17) - toolbox.top
    mov  ecx, [esp+8]
    sub  ecx, [esp]                 ; cx = toolbox width
    cmp  eax, 100
    jl   st_done
    mov  edx, [esp+12]
    sub  edx, [esp+4]               ; current toolbox height
    cmp  edx, eax
    je   st_done                    ; already right: nothing to do (this runs from the message pump too)
    push 116h                       ; SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS
    push eax
    push ecx
    push 0
    push 0
    push 0
    push dword ptr ds:[51B4F8h]
    call dword ptr ds:[56E658h]     ; SetWindowPos
st_done:
    add  esp, 32
st_ret:
    ret

org 500h
; replaces "call 004241D8" (read_file(name, dst, size, header_skip), cdecl, nonzero on success) at the three
; places that read a raw 640-wide full-screen picture (empire/forum/backgrnd/rat_fron/logo .pl8) contiguously
; into a back buffer: after a successful read, spread its 640-byte rows out to W per row.
read_spread:
    push dword ptr [esp+16]
    push dword ptr [esp+16]
    push dword ptr [esp+16]
    push dword ptr [esp+16]
    mov  eax, 4241D8h
    call eax
    add  esp, 16
    test eax, eax
    jz   short rs_ret
    pushad
    mov  edi, [esp+32+8]            ; dst
    mov  eax, [esp+32+12]           ; size
    xor  edx, edx
    mov  ecx, 640
    div  ecx
    mov  ebx, eax                   ; rows
rs_row:
    dec  ebx
    jle  short rs_done
    mov  esi, ebx
    imul esi, esi, 640
    add  esi, edi
    mov  eax, ebx
    imul eax, eax, W
    push edi
    lea  edi, [edi+eax]
    mov  ecx, 160
    cld
    rep  movsd
    pop  edi
    jmp  short rs_row
rs_done:
    popad
rs_ret:
    ret

; ---- Ratings screen: show it in its own colours from the first frame ------------------------
; The screen manager (0x49FB1F, mode 0x0A) draws the ratings picture with 0x4A06FD while the Forum's
; palette is still on screen, and loads/applies rat_back.256 (0x49EA71, 0x4066C3) only afterwards,
; so the screen flashed in wrong colours for a second or two.  0x4A06FD also remembers the Forum's
; state (palette buffer 523CB0) for the way back, so that must stay untouched: read rat_back.256
; into a private buffer, put it on screen, then run the original sequence.  Called from 0x49FB29
; (the caller's ebp frame is still live, [ebp+8] = dialog).
RB_PAL equ 592C00h                  ; CAVE_VA + 0C00h, 768 bytes of the (zero-filled) .wide section
org 600h
ratings_enter:
    push 0
    push 300h
    push RB_PAL
    push offset rb_name
    mov  eax, 4241D8h
    call eax                        ; read_file("rat_back.256", RB_PAL, 768, 0)
    add  esp, 16
    test eax, eax
    jz   short re_draw
    push RB_PAL
    mov  eax, 4066C3h
    call eax                        ; apply it to the display only
    add  esp, 4
re_draw:
    push 523FB0h                    ; original sequence
    push dword ptr [ebp+8]
    push 0Ah
    mov  eax, 4A06FDh
    call eax
    add  esp, 0Ch
    mov  dword ptr ds:[4DE37Ch], 0Ah
    mov  eax, 49EA71h
    call eax
    ret
rb_name db 'rat_back.256', 0

; ---- Back to the Forum from Ratings: same flash the other way round -------------------------
; 0x4A02E5 sets mode 0 and loads the Forum picture/palette (0x49EA71), the picture is drawn, and the
; palette reached the screen only after a ~2 s pause.  Apply it as soon as it is loaded (the
; original later 0x4066C3 call just applies it again).  Replaces "mov [4DE37C],0 ; call 49EA71".
org 680h
forum_return:
    mov  dword ptr ds:[4DE37Ch], 0
    mov  eax, 49EA71h
    call eax
    push 523CB0h
    mov  eax, 4066C3h
    call eax
    add  esp, 4
    ret

; ---- load c2hd.dll (modern display layer) before the game reads the screen size -------------
; Replaces "push 0 ; call 41ECEB" at 0x41EF1A (the first call of the metrics reader 0x41ECEB), so
; the DLL's hooks (logical screen size, window placement) are in place for everything after it.
; No DLL -> LoadLibraryA returns 0 and nothing else changes.
org 6C0h
c2hd_early:
    push offset c2hd_name
    call dword ptr ds:[56E604h]     ; LoadLibraryA
    push 0
    mov  eax, 41ECEBh
    call eax
    add  esp, 4
    ret
c2hd_name db 'c2hd.dll', 0

; ---- campaign start: return 0 once the province has been set up ----------------------------
; 0x46342E (pick province, name the city) ends its success path with "call 40C527" and no
; return value, so eax is whatever SendMessageA(WM_SETTEXT) left there (TRUE on Windows NT).
; Its caller (0x495846) takes 1 as "cancelled" and goes back to Game Options.  The city-only
; branch of the same function already does "call 40C527 ; xor eax,eax".  Replaces the call at
; 0x4638C8.
org 700h
campaign_ok:
    mov  eax, 40C527h
    call eax
    xor  eax, eax
    ret
end

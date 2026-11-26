#!/usr/bin/env python3
"""
spaceboot.py — установка загрузчика SpaceBoot на образ диска и
настройка пароля / имён ОС / длительности игры.

Раскладка сектора настроек (LBA 62) совпадает с src/layout.inc:
  +0  dd 'SIBC'
  +4  db версия (1)
  +5  db флаги (бит0 = пароль включён)
  +6  dw секунд игры
  +8  dd соль
  +12 dd FNV-1a(соль + пароль)
  +16 4 x 32 байта: имена ОС (ASCIIZ)
"""
import argparse, struct, random

SECTOR = 512
STAGE2_LBA = 1
STAGE2_SECTORS = 32
CONFIG_LBA = 62
CONFIG_MAGIC = 0x43424953  # 'SIBC'
FNV_OFFSET = 2166136261
FNV_PRIME = 16777619
NAME_LEN = 32
FLAG_PASSWORD = 1


def fnv1a(salt: int, password: str) -> int:
    """FNV-1a как в stage2.asm: 4 байта соли (LE), затем байты пароля."""
    h = FNV_OFFSET
    data = struct.pack("<I", salt & 0xFFFFFFFF) + password.encode("ascii", "ignore")
    for b in data:
        h ^= b
        h = (h * FNV_PRIME) & 0xFFFFFFFF
    return h


def build_config(seconds=60, password=None, names=None, salt=None) -> bytes:
    if salt is None:
        salt = random.getrandbits(32)
    names = names or []
    buf = bytearray(SECTOR)
    struct.pack_into("<I", buf, 0, CONFIG_MAGIC)
    buf[4] = 1
    flags = 0
    h = 0
    if password:
        flags |= FLAG_PASSWORD
        h = fnv1a(salt, password)
    buf[5] = flags
    struct.pack_into("<H", buf, 6, seconds)
    struct.pack_into("<I", buf, 8, salt & 0xFFFFFFFF)
    struct.pack_into("<I", buf, 12, h)
    for i in range(4):
        name = (names[i] if i < len(names) else "").encode("ascii", "ignore")[: NAME_LEN - 1]
        off = 16 + i * NAME_LEN
        buf[off : off + len(name)] = name
    return bytes(buf)


def read_sector(img, lba):
    with open(img, "rb") as f:
        f.seek(lba * SECTOR)
        return f.read(SECTOR)


def write_bytes(img, lba, data):
    with open(img, "r+b") as f:
        f.seek(lba * SECTOR)
        f.write(data)


def install(img, mbr_bin, stage2_bin, config=None):
    """Ставит загрузчик, СОХРАНЯЯ подпись диска и таблицу разделов."""
    old = bytearray(read_sector(img, 0))
    if len(old) < SECTOR:
        old += bytes(SECTOR - len(old))

    mbr = bytearray(open(mbr_bin, "rb").read())
    assert len(mbr) == SECTOR, "mbr.bin должен быть 512 байт"
    # сохранить байты 440..510 (подпись диска + таблица разделов) со старого MBR
    mbr[440:510] = old[440:510]
    mbr[510:512] = b"\x55\xAA"
    write_bytes(img, 0, bytes(mbr))

    stage2 = open(stage2_bin, "rb").read()
    nsec = (len(stage2) + SECTOR - 1) // SECTOR
    assert nsec <= STAGE2_SECTORS, f"stage2 слишком большой: {nsec} секторов"
    padded = stage2 + bytes(nsec * SECTOR - len(stage2))
    write_bytes(img, STAGE2_LBA, padded)

    if config is not None:
        write_bytes(img, CONFIG_LBA, config)
    print(f"Установлено: MBR + {nsec} сект. stage2" + (" + настройки" if config else ""))


def cmd_install(a):
    cfg = None
    if a.password is not None or a.seconds != 60 or a.name:
        cfg = build_config(seconds=a.seconds, password=a.password or None, names=a.name)
    install(a.image, a.mbr, a.stage2, cfg)


def cmd_setpass(a):
    """Обновить только сектор настроек."""
    cfg = build_config(seconds=a.seconds, password=a.password or None, names=a.name)
    write_bytes(a.image, CONFIG_LBA, cfg)
    state = "включён" if a.password else "выключен"
    print(f"Настройки обновлены: пароль {state}, игра {a.seconds} c, имена {a.name or '[по умолчанию]'}")


def main():
    p = argparse.ArgumentParser(description="SpaceBoot installer / password setup")
    sub = p.add_subparsers(required=True)

    pi = sub.add_parser("install", help="поставить загрузчик на образ")
    pi.add_argument("image")
    pi.add_argument("--mbr", default="build/mbr.bin")
    pi.add_argument("--stage2", default="build/stage2.bin")
    pi.add_argument("--password")
    pi.add_argument("--seconds", type=int, default=60)
    pi.add_argument("--name", action="append", default=[], help="имя ОС (повторять до 4 раз)")
    pi.set_defaults(func=cmd_install)

    ps = sub.add_parser("setpass", help="изменить пароль/настройки в образе")
    ps.add_argument("image")
    ps.add_argument("--password")
    ps.add_argument("--seconds", type=int, default=60)
    ps.add_argument("--name", action="append", default=[])
    ps.set_defaults(func=cmd_setpass)

    a = p.parse_args()
    a.func(a)


if __name__ == "__main__":
    main()

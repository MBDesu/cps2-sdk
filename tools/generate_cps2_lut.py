#!/usr/bin/env python3
import re
import sys
from pathlib import Path

REGION_MAP = {
    "maincpu": "Program",
    "gfx": "Graphics",
    "audiocpu": "AudioZ80",
    "qsound": "QSoundSample",
    "key": "Key",
}

CPSB_ID_BY_MACHINE = {
    "ssf2": 0x0013,
    "ssf2t": 0x0013,
    "ecofghtr": 0x0014,
    "ddtod": 0x0015,
    "avsp": 0x0017,
    "dstlk": 0x0018,
    "xmcota": 0x0019,
    "armwar": 0x001a,
}

DEFAULT_CPSB_CONFIG = [
    0x32, 0xff, 0x00, 0x02, 0x04, 0x06, 0x26, 0x28, 0x2a, 0x2c,
    0x2e, 0x00, 0x00, 0x30, 0x02, 0x04, 0x08, 0x30, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xfc, 0xff, 0xff, 0xff,
]

ROTATION_MAP = {
    "ROT0": 0,
    "ROT90": 90,
    "ROT180": 180,
    "ROT270": 270,
}


def collect_defines(src: str) -> dict[str, int]:
    defines: dict[str, int] = {}
    for m in re.finditer(r'^\s*#define\s+([A-Za-z0-9_]+)\s+([^\r\n/]+)', src, flags=re.MULTILINE):
        name = m.group(1)
        val_str = m.group(2).strip()
        try:
            if val_str.startswith(("0x", "0X")):
                defines[name] = int(val_str, 16)
            elif val_str.isdigit():
                defines[name] = int(val_str, 10)
        except ValueError:
            pass
    return defines


def eval_hex_or_int(expr: str, defines: dict[str, int]) -> int:
    expr = expr.strip()
    if expr in defines:
        return defines[expr]
    resolved = re.sub(
        r'\b[A-Za-z_][A-Za-z0-9_]*\b',
        lambda m: str(defines[m.group(0)]) if m.group(0) in defines else "0",
        expr,
    )
    try:
        return int(eval(resolved, {"__builtins__": None}, {}))
    except Exception:
        return 0


def parse_stride(macro: str) -> int:
    if "LOAD64" in macro:
        return 8
    if "LOAD32" in macro:
        return 4
    if "LOAD16" in macro:
        return 2
    return 1


def resolve_cpsb_id(set_name: str, parent: str, machine_cfg: str) -> int:
    for key in (set_name, parent, machine_cfg):
        for prefix, chip_id in CPSB_ID_BY_MACHINE.items():
            if key.startswith(prefix):
                return chip_id
    return 0x0032  # CPS_B_21_DEF


def parse_cps1_config_table(vsrc: str) -> dict[str, list[int]]:
    defines = collect_defines(vsrc)
    table_m = re.search(
        r'cps1_config_table\s*\[\s*\]\s*=\s*\{(.*?)\};',
        vsrc,
        flags=re.DOTALL,
    )
    if not table_m:
        return {}

    configs: dict[str, list[int]] = {}
    for entry_m in re.finditer(
        r'\{\s*"([^"]+)"\s*,([^}]+)\}',
        table_m.group(1),
        flags=re.DOTALL,
    ):
        name = entry_m.group(1)
        raw_fields = [f.strip() for f in entry_m.group(2).split(",") if f.strip()]
        vals = [eval_hex_or_int(f, defines) for f in raw_fields]
        if len(vals) < 12:
            continue

        blk = list(DEFAULT_CPSB_CONFIG)
        blk[0] = vals[0] & 0xFF
        blk[1] = 0xFF
        for idx, v in enumerate(vals[1:13]):
            off = 2 + idx * 2
            if off + 1 < 26:
                blk[off + 0] = (v >> 8) & 0xFF
                blk[off + 1] = v & 0xFF
        configs[name] = blk

    return configs


def resolve_cpsb_config(
    set_name: str, parent: str, machine_cfg: str, configs: dict[str, list[int]]
) -> list[int]:
    for key in (set_name, parent, machine_cfg):
        if key in configs:
            return configs[key]
    if "CPS_B_21_DEF" in configs:
        return configs["CPS_B_21_DEF"]
    return list(DEFAULT_CPSB_CONFIG)


def parse_mame_cps2(src: str, cpsb_configs: dict[str, list[int]]):
    defines = collect_defines(src)
    game_meta = {}
    for m in re.finditer(
        r'GAMEL?\s*\(\s*[^,]+,\s*([a-zA-Z0-9_]+)\s*,\s*([a-zA-Z0-9_]+)\s*,\s*'
        r'([a-zA-Z0-9_]+)\s*,\s*[^,]+,\s*[^,]+,\s*([a-zA-Z0-9_]+)\s*,\s*([A-Z0-9_]+)',
        src,
    ):
        set_name = m.group(1)
        parent = "" if m.group(2) == "0" else m.group(2)
        machine_cfg = m.group(3)
        init_fn = m.group(4)
        rotation = ROTATION_MAP.get(m.group(5), 0)
        game_meta[set_name] = (parent, machine_cfg, init_fn, rotation)

    games = []
    for rom_block in re.finditer(
        r'ROM_START\s*\(\s*([a-zA-Z0-9_]+)\s*\)(.*?)ROM_END',
        src,
        flags=re.DOTALL,
    ):
        set_name = rom_block.group(1)
        body = rom_block.group(2)

        current_region = None
        region_sizes = {
            "Program": 0x400000,
            "Graphics": 0x2000000,
            "AudioZ80": 0x40000,
            "QSoundSample": 0x800000,
            "Key": 0x14,
        }
        roms = []
        last_rom = None
        last_file_offset = 0

        for line in body.splitlines():
            line = line.strip()
            reg_m = re.search(r'ROM_REGION\s*\(\s*([^,]+)\s*,\s*"([^"]+)"', line)
            if reg_m:
                raw_size = eval_hex_or_int(reg_m.group(1), defines)
                raw_reg = reg_m.group(2)
                current_region = REGION_MAP.get(raw_reg)
                if current_region and raw_size > 0:
                    region_sizes[current_region] = raw_size
                last_rom = None
                continue

            if not current_region:
                continue

            load_m = re.search(
                r'(ROM_LOAD[A-Z0-9_]*)\s*\(\s*"([^"]+)"\s*,\s*([^,]+)\s*,\s*([^,]+)\s*,\s*CRC\(([0-9a-fA-F]+)\)',
                line,
            )
            if load_m:
                macro = load_m.group(1)
                rname = load_m.group(2)
                offset = eval_hex_or_int(load_m.group(3), defines)
                size = eval_hex_or_int(load_m.group(4), defines)
                crc = int(load_m.group(5), 16)
                word_swap = 1 if "WORD_SWAP" in macro else 0
                stride = parse_stride(macro)
                roms.append((rname, current_region, word_swap, stride, 0, offset, size, crc))
                last_rom = (rname, current_region, word_swap, stride, crc)
                last_file_offset = size
                continue

            cont_m = re.search(
                r'ROM_CONTINUE\s*\(\s*([^,]+)\s*,\s*([^)]+)\)',
                line,
            )
            if cont_m and last_rom is not None:
                offset = eval_hex_or_int(cont_m.group(1), defines)
                size = eval_hex_or_int(cont_m.group(2), defines)
                rname, reg, word_swap, stride, crc = last_rom
                roms.append((rname, reg, word_swap, stride, last_file_offset, offset, size, crc))
                last_file_offset += size

        if roms:
            parent, machine_cfg, init_fn, rotation = game_meta.get(set_name, ("", "", "", 0))
            cpsb_id = resolve_cpsb_id(set_name, parent, machine_cfg)
            cpsb_cfg = resolve_cpsb_config(set_name, parent, machine_cfg, cpsb_configs)
            games.append((set_name, parent, machine_cfg, init_fn, cpsb_id, rotation, region_sizes, cpsb_cfg, roms))

    return games


def main():
    src_path = Path(sys.argv.pop(1))
    vsrc_path = Path(sys.argv.pop(1))
    out_path = Path(sys.argv.pop(1))

    cpsb_configs = parse_cps1_config_table(vsrc_path.read_text(encoding="utf-8", errors="replace"))
    games = parse_mame_cps2(src_path.read_text(encoding="utf-8", errors="replace"), cpsb_configs)

    lines = [
        "#pragma once",
        "#include <cstdint>",
        "#include <string_view>",
        "",
        "namespace CPS2::Lut {",
        "",
        "enum class Region : uint8_t { Program, Graphics, AudioZ80, QSoundSample, Key };",
        "",
        "struct RomDesc {",
        "  std::string_view name;",
        "  Region region;",
        "  uint8_t wordSwap;",
        "  uint8_t stride;",
        "  uint32_t fileOffset;",
        "  uint32_t offset;",
        "  uint32_t size;",
        "  uint32_t crc32;",
        "};",
        "",
        "struct GameDesc {",
        "  std::string_view setName;",
        "  std::string_view parentName;",
        "  std::string_view machineCfg;",
        "  std::string_view initFn;",
        "  uint16_t cpsBId;",
        "  uint16_t rotation;",
        "  uint32_t progSize;",
        "  uint32_t gfxSize;",
        "  uint32_t audioSize;",
        "  uint32_t sampleSize;",
        "  uint16_t romStart;",
        "  uint16_t romCount;",
        "  uint8_t cpsBConfig[28];",
        "};",
        "",
        "inline constexpr RomDesc kRoms[] = {",
    ]

    rom_cursor = 0
    game_entries = []
    for set_name, parent, machine_cfg, init_fn, cpsb_id, rotation, r_sizes, cpsb_cfg, roms in games:
        game_entries.append(
            (set_name, parent, machine_cfg, init_fn, cpsb_id, rotation, r_sizes, rom_cursor, len(roms), cpsb_cfg)
        )
        for rname, region, word_swap, stride, file_offset, offset, size, crc in roms:
            lines.append(
                f'  {{"{rname}", Region::{region}, {word_swap}u, {stride}u, '
                f'0x{file_offset:x}u, 0x{offset:x}u, 0x{size:x}u, 0x{crc:08x}u}},'
            )
        rom_cursor += len(roms)

    lines += [
        "};",
        "",
        "inline constexpr GameDesc kGames[] = {",
    ]
    for set_name, parent, machine_cfg, init_fn, cpsb_id, rotation, r_sizes, start, count, cpsb_cfg in game_entries:
        cfg_str = ", ".join(f"0x{b:02x}u" for b in cpsb_cfg)
        lines.append(
            f'  {{"{set_name}", "{parent}", "{machine_cfg}", "{init_fn}", '
            f'0x{cpsb_id:04x}u, {rotation}u, 0x{r_sizes["Program"]:x}u, 0x{r_sizes["Graphics"]:x}u, '
            f'0x{r_sizes["AudioZ80"]:x}u, 0x{r_sizes["QSoundSample"]:x}u, {start}u, {count}u, {{{cfg_str}}}}},'
        )

    lines += [
        "};",
        "",
        "} // namespace CPS2::Lut",
        "",
    ]

    out_path.write_text("\n".join(lines), encoding="utf-8")


if __name__ == "__main__":
    main()

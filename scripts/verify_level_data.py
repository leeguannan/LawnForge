#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""LawnForge 离线关卡数据一致性校验。

扫描 PlantsVsZombies/Resources/resources/Text/GameData*.compiled：
  * 按与 C++ OpenLevelData 相同的算法解码（明文 JSON 直读；密文按半字节对解密）；
  * 解析 GameText/TextPath.xml 得到各世界键实际引用的文件（标注 referenced / orphan）；
  * 从 C++ 源码读取引擎 ZombiesType 枚举、真正可实例化的类型、ZombieTypeCompat 映射表，
    不在此脚本里重复硬编码映射，保证校验结果与引擎实际行为一致；
  * 逐关校验：(a) Level_N 存在且 JSON 可解析；(b) Frequency>0、ZombiesNumbers 长度>=Frequency 且每项>0；
    (c) ZombiesTypeProbability 行数>=Frequency 且每波“可实例化且概率>0”的总概率>0；
    (d) ZombiesType 全部能映射到引擎可真实实例化的类型；(e) GameType 与其所需字段类型一致。

用法：
  python3 scripts/verify_level_data.py                # 人类可读报告
  python3 scripts/verify_level_data.py --md docs/audits/level_tables.md  # 导出逐关明细表
  python3 scripts/verify_level_data.py --json out.json
退出码：全部“被引用世界”0 失败返回 0，否则返回 1。
"""
import argparse
import copy
import glob
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
PVZ = os.path.join(ROOT, "PlantsVsZombies")
TEXT_DIR = os.path.join(PVZ, "Resources", "resources", "Text")
TEXTPATH_XML = os.path.join(TEXT_DIR, "TextPath.xml")
CLASSES = os.path.join(PVZ, "Classes")

WORLD_KEYS = ["GameDataModernWorld", "GameDataModernWorldDif", "GameDataBigMapWorld", "GameDataBigMapWorldDif"]
WORLD_LABELS = {
    "GameDataModernWorld": "现代世界·常规",
    "GameDataModernWorldDif": "现代世界·困难",
    "GameDataBigMapWorld": "大地图世界·常规",
    "GameDataBigMapWorldDif": "大地图世界·困难",
}
# 与 C++ OpenLevelData::openLevelsData 的已知数据缺陷修复保持同一指纹与来源。
# 官方默认常规文件里的 Level_1 是退化占位：字段结构完全合法，因此 (b)(c)(d) 结构校验看不出问题，
# 必须额外核对“默认文件 + 退化指纹”。修复采用同包内除该关外 51 关逐字段一致的完整变体。
DEFECTIVE_FINGERPRINTS = {
    "GameDataModernWorld.reanim.compiled": (
        "GameDataModernWorld2.reanim.compiled",
        {"Frequency": 1, "FirstFrequencyTime": 1, "ZombiesType": [43], "ZombiesNumbers": [1]},
    ),
}

GAMETYPE_NAMES = {
    0: "CreateWall(禁种格/花坛障碍)",
    1: "AtLeastSunNumbers(阳光下限)",
    2: "FlowerPosition(保卫花坛)",
    3: "CarNumbers(小推车数量)",
    4: "UserPlantsNumbers(限制植物数)",
    5: "ZombiesInvisible(隐形僵尸)",
    6: "SmallZombies(小僵尸)",
    7: "BigZombies(大僵尸)",
    8: "NoPlants(禁种格)",
    9: "UserLose(额外失败条件)",
}


# ----------------------------------------------------------------------------- 数据解码
def decode_level_bytes(raw: bytes) -> bytes:
    """与 OpenLevelData::openLevelsData + decrypt 等价：明文直读，密文半字节对解密一次。"""
    if raw[:3] == b"\xef\xbb\xbf":
        head = raw[3:].lstrip(b" \t\r\n")
    else:
        head = raw.lstrip(b" \t\r\n")
    if head.startswith(b"{"):
        return raw
    if len(raw) % 2 != 0:
        raise ValueError("encrypted level file has odd byte length (%d)" % len(raw))
    text = raw.decode("latin-1")
    out = bytearray(len(text) // 2)
    for i in range(0, len(text), 2):
        h = ord(text[i]) - ord("x")
        l = ord(text[i + 1]) - ord("z")
        out[i // 2] = (((h << 4) + (l & 0xF)) & 0xFF)
    return bytes(out)


def load_level_file(path):
    raw = open(path, "rb").read()
    plain = decode_level_bytes(raw)
    doc = json.loads(plain.decode("utf-8-sig"))
    return doc, ("plain-json" if plain is raw else "encrypted-xz"), raw


def read_textpath():
    xml = open(TEXTPATH_XML, "rb").read().decode("utf-8-sig")
    mapping = {}
    for m in re.finditer(r"<p\s+([A-Za-z0-9_]+)=\"([^\"]+)\"", xml):
        mapping[m.group(1)] = m.group(2)
    return mapping


# ----------------------------------------------------------------------------- 从源码读取引擎事实
def source_facts():
    """Read the real engine's enum, range check, factory and identity table."""
    zombies_h = open(os.path.join(CLASSES, "Zombies", "LZZombies.h"), encoding="utf-8").read()
    body = re.sub(r"/\*.*?\*/", "", zombies_h, flags=re.S)
    body = re.sub(r"//[^\n]*", "", body)
    m = re.search(r"enum class ZombiesType\s*\{(.*?)\};", body, re.S)
    if not m:
        raise RuntimeError("enum class ZombiesType not found in LZZombies.h")
    enums = {}
    next_value = 0
    for item in m.group(1).split(","):
        item = item.strip()
        if not item:
            continue
        if "=" in item:
            name, val = [x.strip() for x in item.split("=", 1)]
            next_value = int(val, 0)
        else:
            name = item
        if not re.match(r"^\w+$", name):
            raise RuntimeError("unexpected ZombiesType item: %r" % name)
        enums[name] = next_value
        next_value += 1

    m = re.search(r"bool (?:Zombies::)?isValidZombiesType\(ZombiesType[^)]*\)\s*\{(.*?)\}", body, re.S)
    if not m:
        raise RuntimeError("inline Zombies::isValidZombiesType not found in LZZombies.h")
    v = re.search(r">=\s*(\d+)\s*&&.*?<=\s*(\d+)", m.group(1))
    if not v:
        raise RuntimeError("cannot parse Zombies::isValidZombiesType bounds")
    valid = set(range(int(v.group(1)), int(v.group(2)) + 1))

    anim_cpp = open(os.path.join(CLASSES, "Scenes", "GameScene", "GSAnimationLayer.cpp"), encoding="utf-8").read()
    m = re.search(r"Zombies\* GSAnimationLayer::createDifferentZombies\(ZombiesType[^)]*\)\s*\{(.*?)\n\}", anim_cpp, re.S)
    if not m:
        raise RuntimeError("GSAnimationLayer::createDifferentZombies not found")
    pairs = re.findall(r"case ZombiesType::(\w+):\s*return\s+new\s+(\w+)\(this\)", m.group(1))
    factory = set(enums[n] for n, cls in pairs if n in enums)
    # Every instantiated class must bear the same name as the enum value.
    if any(a != b for a, b in pairs):
        raise RuntimeError("factory class name differs from enum: %s" % [(a,b) for a,b in pairs if a != b])

    preview_cpp = open(os.path.join(CLASSES, "Scenes", "SelectPlantsScene", "SPSBackgroundLayer.cpp"), encoding="utf-8").read()
    pm = re.search(r"Zombies\* SPSBackgroundLayer::createDifferentZombies\(const int[^)]*\)\s*\{(.*?)\n\}", preview_cpp, re.S)
    preview = set(enums[n] for n, cls in re.findall(r"case ZombiesType::(\w+):\s*return\s+(\w+)::create\(this\)", pm.group(1)) if n in enums) if pm else set()
    if preview != factory:
        raise RuntimeError("preview factory disagrees with battle factory: missing=%s extra=%s" % (sorted(factory-preview), sorted(preview-factory)))

    compat_cpp = open(os.path.join(CLASSES, "Based", "ZombieTypeCompat.cpp"), encoding="utf-8").read()
    engine_names = {int(a): (b, c) for a, b, c in re.findall(r'\{\s*(\d+)\s*,\s*"(\w+)"\s*,\s*"([^"]+)"\s*\}', compat_cpp)}
    if any(engine_names.get(i, (None,))[0] != name for name, i in enums.items() if name != "None"):
        raise RuntimeError("ZombieTypeCompat names are not identical to the engine enum")
    # 新版数据 raw id == engine ZombiesType id; no approximate mapping remains.
    mapping = {i: (engine_names[i][0], i) for i in engine_names}
    return enums, valid, factory, engine_names, mapping

# ----------------------------------------------------------------------------- 单文件校验
def is_int(v):
    return isinstance(v, int) and not isinstance(v, bool)


def detect_schema(doc, legacy_count):
    max_id = 0
    for k, v in doc.items():
        if k.startswith("Level_") and isinstance(v, dict):
            for t in v.get("ZombiesType", []) or []:
                if is_int(t):
                    max_id = max(max_id, t)
    return ("Extended43", max_id)


def map_type(raw_id, schema, legacy_count, mapping):
    if schema == "Legacy14":
        return raw_id if 1 <= raw_id <= legacy_count else 0
    hit = mapping.get(raw_id)
    return hit[1] if hit else 0


def validate_level(level_num, root, schema, facts):
    enums, valid, factory, engine_names, mapping = facts
    legacy_count = max(v for k, v in enums.items() if k != "None")
    errors, warnings = [], []

    def err(msg):
        errors.append(msg)

    def require_int(key, positive=False, nonneg=False):
        if key not in root:
            err("缺字段 %s" % key)
            return None
        v = root[key]
        if not is_int(v):
            err("%s=%r 不是整数" % (key, v))
            return None
        if positive and v <= 0:
            err("%s=%d 必须 > 0" % (key, v))
        if nonneg and v < 0:
            err("%s=%d 必须 >= 0" % (key, v))
        return v

    def require_int_array(key):
        if key not in root:
            err("缺字段 %s" % key)
            return None
        v = root[key]
        if not isinstance(v, list):
            err("%s 不是数组" % key)
            return None
        bad = [i for i, x in enumerate(v) if not is_int(x)]
        if bad:
            err("%s 下标 %s 不是整数" % (key, bad))
        return [x for x in v if is_int(x)]

    if not isinstance(root, dict):
        return {"errors": ["Level_%d 不是 JSON 对象" % level_num], "warnings": []}

    for key in ("IsEncryption",):
        if key not in root:
            err("缺字段 %s" % key)
        elif not isinstance(root[key], bool):
            err("%s 不是布尔值" % key)
    if "UserLose" not in root:
        err("缺字段 UserLose")
    elif not isinstance(root["UserLose"], (int, float)) or isinstance(root["UserLose"], bool):
        err("UserLose 不是数值")
    require_int("CoinNumbers", nonneg=True)

    frequency = require_int("Frequency", positive=True)
    first_time = require_int("FirstFrequencyTime", nonneg=True)
    types = require_int_array("ZombiesType")
    numbers = require_int_array("ZombiesNumbers")
    munch = require_int_array("MunchZombiesFrequency")
    gametypes = require_int_array("GameType")
    table = root.get("ZombiesTypeProbability")
    if not isinstance(table, list):
        err("缺字段 ZombiesTypeProbability 或类型不是数组")
        table = None

    # (d) 僵尸类型映射与可实例化
    mapped = {}
    if types is not None:
        if not types:
            err("ZombiesType 为空")
        for i, raw in enumerate(types):
            eng = map_type(raw, schema, legacy_count, mapping)
            mapped[i] = (raw, eng)
            if eng <= 0:
                err("ZombiesType[%d]=%d 无法映射到引擎类型（schema=%s）" % (i, raw, schema))
            elif eng not in valid:
                err("ZombiesType[%d]=%d -> 引擎类型 %d 未通过 Zombies::isValidZombiesType" % (i, raw, eng))
            elif eng not in factory:
                err("ZombiesType[%d]=%d -> 引擎类型 %d 在 GSAnimationLayer::createDifferentZombies 中没有实例化分支" % (i, raw, eng))

    # (b) 每波数量
    if frequency is not None and frequency > 0:
        if numbers is not None:
            if len(numbers) < frequency:
                err("ZombiesNumbers 长度 %d < Frequency %d" % (len(numbers), frequency))
            for w, n in enumerate(numbers):
                if n <= 0:
                    err("ZombiesNumbers[%d]=%d 必须 > 0" % (w, n))
        # (c) 每波概率
        if table is not None:
            if len(table) < frequency:
                err("ZombiesTypeProbability 行数 %d < Frequency %d" % (len(table), frequency))
            for w, row in enumerate(table):
                if w >= frequency:
                    break
                if not isinstance(row, list):
                    err("ZombiesTypeProbability[%d] 不是数组" % w)
                    continue
                total_valid = 0
                total_all = 0
                for c, p in enumerate(row):
                    if not is_int(p):
                        err("wave %d ZombiesTypeProbability[%d]=%r 不是整数" % (w + 1, c, p))
                        continue
                    if p < 0:
                        err("wave %d 概率列 %d 为负数 %d" % (w + 1, c, p))
                        continue
                    if p == 0:
                        continue
                    total_all += p
                    raw, eng = mapped.get(c, (None, 0))
                    if raw is None:
                        err("wave %d 概率列 %d=%d 没有对应的 ZombiesType 项（types=%d）" % (w + 1, c, p, len(types or [])))
                    elif eng <= 0 or eng not in valid or eng not in factory:
                        err("wave %d 概率列 %d=%d 对应类型 raw=%d 不可实例化" % (w + 1, c, p, raw))
                    else:
                        total_valid += p
                if total_valid <= 0:
                    err("wave %d 可实例化僵尸概率之和为 0（无法刷怪）" % (w + 1))
                elif total_all != 100:
                    warnings.append("wave %d 有效概率和=%d（非 100，引擎按有效概率质量归一化选择）" % (w + 1, total_valid))

    # (e) 特殊规则字段
    if gametypes is not None:
        for gt in gametypes:
            if gt not in GAMETYPE_NAMES:
                err("GameType 含未知编号 %d" % gt)
                continue
            if gt == 1 and not is_int(root.get("AtLeastSunNumbers")):
                err("GameType=AtLeastSunNumbers 但缺整数字段 AtLeastSunNumbers")
            if gt == 2 and not is_int(root.get("FlowerPosition")):
                err("GameType=FlowerPosition 但缺整数字段 FlowerPosition")
            if gt == 3 and not is_int(root.get("CarNumbers")):
                err("GameType=CarNumbers 但缺整数字段 CarNumbers")
            if gt == 4 and not is_int(root.get("UserPlantsNumbers")):
                err("GameType=UserPlantsNumbers 但缺整数字段 UserPlantsNumbers")
            if gt == 8:
                np = root.get("NoPlants")
                if not isinstance(np, list):
                    err("GameType=NoPlants 但缺数组字段 NoPlants")
                else:
                    for k, pair in enumerate(np):
                        if not (isinstance(pair, list) and len(pair) >= 2 and is_int(pair[0]) and is_int(pair[1])):
                            err("NoPlants[%d]=%r 不是整数对 [x,y]" % (k, pair))

    # 非阻断告警：Munch 旗帜越界
    if munch is not None and frequency:
        for m in munch:
            if m <= 0 or m > frequency:
                warnings.append("MunchZombiesFrequency 含越界值 %d（Frequency=%d），仅影响进度条小旗位置" % (m, frequency))

    if numbers is not None and frequency:
        if any(n > 0 for n in numbers[frequency:]):
            warnings.append("ZombiesNumbers 在 Frequency 之后仍有非零项")

    return {"errors": errors, "warnings": warnings}


def known_data_defects(doc, filename):
    """返回命中的已知发布数据缺陷（不是结构错误，结构校验发现不了）。"""
    hits = []
    spec = DEFECTIVE_FINGERPRINTS.get(filename)
    if not spec or not isinstance(doc, dict):
        return hits
    _companion, fingerprint = spec
    level = doc.get("Level_1")
    if isinstance(level, dict) and all(level.get(k) == v and type(level.get(k)) is type(v) for k, v in fingerprint.items()):
        hits.append("Level_1 命中退化占位指纹 %s" % json.dumps(fingerprint, ensure_ascii=False, separators=(",", ":")))
    return hits


def audit_file(path, facts):
    name = os.path.basename(path)
    result = {"file": name, "path": os.path.relpath(path, ROOT), "levels": {}, "fileErrors": [], "schema": None, "maxRawType": None, "encoding": None, "knownDefects": []}
    try:
        doc, encoding, raw = load_level_file(path)
    except Exception as e:  # noqa: BLE001
        result["fileErrors"].append("decode/parse failed: %s: %s" % (type(e).__name__, e))
        return result
    result["encoding"] = encoding
    if not isinstance(doc, dict):
        result["fileErrors"].append("document root is not a JSON object")
        return result
    enums = facts[0]
    legacy_count = max(v for k, v in enums.items() if k != "None")
    schema, max_id = detect_schema(doc, legacy_count)
    result["knownDefects"] = known_data_defects(doc, name)
    result["schema"] = schema
    result["maxRawType"] = max_id
    for level in range(1, 53):
        key = "Level_%d" % level
        if key not in doc:
            result["levels"][level] = {"errors": ["缺少关卡键 %s" % key], "warnings": []}
            continue
        result["levels"][level] = validate_level(level, doc[key], schema, facts)
        result["levels"][level]["raw"] = doc[key]
    extra = [k for k in doc if k not in ["Level_%d" % i for i in range(1, 53)]]
    if extra:
        result["fileErrors"].append("unexpected top-level keys: %s" % extra)
    return result


def level_summary(result, level):
    raw = result["levels"].get(level, {}).get("raw")
    if not raw:
        return "-"
    return "F=%s T0=%s N=%s types=%s gt=%s" % (
        raw.get("Frequency"), raw.get("FirstFrequencyTime"), raw.get("ZombiesNumbers"), raw.get("ZombiesType"), raw.get("GameType"))


def to_markdown(results, facts, referenced):
    """results 为实际生效的文档（已替换已知退化数据的 referenced 世界）。"""
    enums, valid, factory, engine_names, mapping = facts
    legacy_count = max(v for k, v in enums.items() if k != "None")
    lines = []
    lines.append("| 关卡 | 总波数 Frequency | 首波延迟 FirstFrequencyTime | 每波基础僵尸数 ZombiesNumbers | 出现的僵尸种类（原始编号 → 引擎近似类） | 特殊规则 GameType | 数据校验 |")
    lines.append("|---:|---:|---:|---|---|---|---|")
    for r in results:
        schema = r["schema"]
        for level in range(1, 53):
            lv = r["levels"][level]
            raw = lv.get("raw")
            if not raw:
                lines.append("| %d | — | — | — | — | — | FAIL: %s |" % (level, "; ".join(lv["errors"])))
                continue
            raw_types = raw.get("ZombiesType", [])
            tdesc = []
            for t in raw_types:
                eng = map_type(t, schema, legacy_count, mapping)
                exact = (eng == t)
                nm = engine_names.get(eng, ("?", "未知"))[1]
                rawname = mapping.get(t, ("Legacy", 0))[0] if schema == "Extended43" else engine_names.get(t, ("?", "?"))[0]
                if schema == "Extended43" and exact and rawname == engine_names.get(eng, ("", ""))[0]:
                    tdesc.append("%d=%s（精确）" % (t, nm))
                elif schema == "Extended43" and not exact:
                    tdesc.append("%d=%s→%d=%s" % (t, rawname, eng, nm))
                else:
                    tdesc.append("%d=%s" % (t, nm))
            gt = raw.get("GameType", [])
            gdesc = "、".join(GAMETYPE_NAMES.get(g, "未知(%s)" % g).split("(")[0] + "(" + str(g) + ")" for g in gt) if gt else "无"
            # 附带字段
            extra = []
            for g in gt:
                if g == 1:
                    extra.append("AtLeastSunNumbers=%s" % raw.get("AtLeastSunNumbers"))
                if g == 2:
                    extra.append("FlowerPosition=%s" % raw.get("FlowerPosition"))
                if g == 3:
                    extra.append("CarNumbers=%s" % raw.get("CarNumbers"))
                if g == 4:
                    extra.append("UserPlantsNumbers=%s" % raw.get("UserPlantsNumbers"))
                if g == 8:
                    extra.append("NoPlants=%s" % raw.get("NoPlants"))
            if extra:
                gdesc += "；" + "，".join(extra)
            status = "PASS" if not lv["errors"] else "FAIL: " + "; ".join(lv["errors"])
            if lv["warnings"]:
                status += "（告警: " + "; ".join(lv["warnings"]) + "）"
            lines.append("| %d | %s | %s | %s | %s | %s | %s |" % (
                level, raw.get("Frequency"), raw.get("FirstFrequencyTime"), raw.get("ZombiesNumbers"),
                "、".join(tdesc), gdesc, status))
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser(description="LawnForge offline level data verifier")
    ap.add_argument("--md", help="write per-level markdown tables for referenced worlds")
    ap.add_argument("--json", help="write full JSON result")
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args()

    facts = source_facts()
    enums, valid, factory, engine_names, mapping = facts
    legacy_count = max(v for k, v in enums.items() if k != "None")
    print("[verify_level_data] engine facts from source: ZombiesType max=%d valid=%s factory=%s compat mappings=%d" % (
        legacy_count, sorted(valid), sorted(factory), len(mapping)))
    if valid != factory or valid != set(range(1, legacy_count + 1)):
        print("[verify_level_data][ERROR] engine instantiable sets disagree: valid=%s factory=%s" % (sorted(valid), sorted(factory)))
    if sorted(mapping) != list(range(1, 44)):
        print("[verify_level_data][ERROR] ZombieTypeCompat mapping keys are not exactly 1..43: %s" % sorted(mapping))
    bad_map = {k: v for k, v in mapping.items() if v[1] not in valid}
    if bad_map:
        print("[verify_level_data][ERROR] ZombieTypeCompat maps to non-instantiable engine types: %s" % bad_map)

    textpath = read_textpath()
    referenced_files = {}
    print("\n== TextPath.xml referenced world files ==")
    for key in WORLD_KEYS:
        rel = textpath.get(key)
        if not rel:
            print("  %-24s key MISSING in TextPath.xml" % key)
            continue
        abs_path = os.path.normpath(os.path.join(PVZ, "Resources", rel))
        referenced_files[key] = os.path.basename(abs_path)
        print("  %-24s -> %-58s exists=%s" % (key, rel, os.path.exists(abs_path)))
    referenced = set(referenced_files.values())

    all_paths = sorted(glob.glob(os.path.join(TEXT_DIR, "GameData*.compiled")))
    # raw_results 是磁盘原始文件的审计；effective_results 是与 C++ openLevelsData 修复语义一致的有效文档。
    raw_results = [audit_file(p, facts) for p in all_paths]
    by_name = {r["file"]: r for r in raw_results}
    effective_results = []
    for key in WORLD_KEYS:
        name = referenced_files.get(key)
        if not name or name not in by_name:
            continue
        original = by_name[name]
        if original["knownDefects"]:
            companion_name, _fingerprint = DEFECTIVE_FINGERPRINTS[name]
            candidate = by_name.get(companion_name)
            eff = copy.deepcopy(original)
            eff["repairedFrom"] = name
            eff["repairedDefects"] = list(original["knownDefects"])
            if candidate is None:
                eff["fileErrors"] = list(eff["fileErrors"]) + ["已知退化数据缺少修复来源 %s" % companion_name]
            else:
                # 将退化占位关连同整个文档替换为完整伴生文件；其余 51 关二者逐字段一致。
                eff.update({"file": candidate["file"], "path": candidate["path"], "encoding": candidate["encoding"],
                            "schema": candidate["schema"], "maxRawType": candidate["maxRawType"],
                            "levels": copy.deepcopy(candidate["levels"]), "fileErrors": list(candidate["fileErrors"]),
                            "knownDefects": list(candidate["knownDefects"])})
                if candidate["fileErrors"] or candidate["knownDefects"] or not candidate["levels"]:
                    eff["fileErrors"].append("修复来源 %s 自身未通过完整性检查" % companion_name)
            eff["worldKey"] = key
            eff["worldLabel"] = WORLD_LABELS[key]
            effective_results.append(eff)
        else:
            eff = copy.deepcopy(original)
            eff["worldKey"] = key
            eff["worldLabel"] = WORLD_LABELS[key]
            eff["repairedFrom"] = None
            effective_results.append(eff)
    results = raw_results

    ref_fail_files = 0
    ref_levels = ref_failed = ref_warn = 0
    all_levels = all_failed = all_warn = 0
    print("\n== All level data files ==")
    for r in results:
        is_ref = r["file"] in referenced
        nlevels = len(r["levels"])
        failed = [lv for lv in sorted(r["levels"]) if r["levels"][lv]["errors"]]
        warns = [lv for lv in sorted(r["levels"]) if r["levels"][lv]["warnings"]]
        all_levels += nlevels
        all_failed += len(failed) + len(r["fileErrors"])
        all_warn += len(warns)
        if is_ref:
            ref_levels += nlevels
            ref_failed += len(failed) + len(r["fileErrors"])
            ref_warn += len(warns)
            if failed or r["fileErrors"] or not r["levels"]:
                ref_fail_files += 1
        tag = "REFERENCED" if is_ref else "unused-variant"
        if not args.quiet:
            print("  [%s] %-48s enc=%-14s schema=%-10s maxRaw=%-2s levels=%d pass=%d fail=%d warn=%d%s" % (
                tag, r["file"], r["encoding"], r["schema"], r["maxRawType"], nlevels, nlevels - len(failed), len(failed) + len(r["fileErrors"]), len(warns),
                ("  fileErrors=" + "; ".join(r["fileErrors"])) if r["fileErrors"] else ""))
            if r["knownDefects"]:
                print("      KNOWN-DEFECT: " + "; ".join(r["knownDefects"]))
            for lv in failed:
                print("      FAIL Level_%d: %s" % (lv, "; ".join(r["levels"][lv]["errors"])))
            for lv in warns:
                print("      WARN Level_%d: %s" % (lv, "; ".join(r["levels"][lv]["warnings"])))

    print("\n== Effective referenced worlds (after runtime-equivalent repair) ==")
    effective_failed = effective_warn = effective_levels = effective_empty = 0
    for r in effective_results:
        failed = [lv for lv in sorted(r["levels"]) if r["levels"][lv]["errors"]]
        warns = [lv for lv in sorted(r["levels"]) if r["levels"][lv]["warnings"]]
        effective_levels += len(r["levels"])
        effective_failed += len(failed) + len(r["fileErrors"])
        effective_warn += len(warns)
        if len(r["levels"]) != 52 or r["fileErrors"] or r["knownDefects"]:
            effective_empty += 1
        print("  %-24s [%s]  source=%-46s levels=%d pass=%d fail=%d warn=%d%s" % (
            r["worldKey"], r["worldLabel"], r["file"], len(r["levels"]), len(r["levels"]) - len(failed),
            len(failed) + len(r["fileErrors"]), len(warns),
            ("  REPAIRED_FROM=" + r["repairedFrom"]) if r.get("repairedFrom") else ""))
        for lv in failed:
            print("      FAIL Level_%d: %s" % (lv, "; ".join(r["levels"][lv]["errors"])))
        for err in r["fileErrors"]:
            print("      FILE-ERROR: %s" % err)
        for defect in r["knownDefects"]:
            print("      KNOWN-DEFECT: %s" % defect)

    print("\n== Summary ==")
    known_defect_files = sum(1 for r in results if r["knownDefects"])
    print("  effective referenced worlds: %d worlds, %d levels checked, %d failed, %d warnings, %d invalid worlds" % (
        len(effective_results), effective_levels, effective_failed, effective_warn, effective_empty))
    print("  all raw GameData* files    : %d files, %d levels structurally checked, %d failed, %d warnings, %d file(s) with known shipped defect" % (
        len(results), all_levels, all_failed, all_warn, known_defect_files))
    ok = (len(effective_results) == len(WORLD_KEYS) and effective_empty == 0 and effective_failed == 0
          and ref_fail_files == 0 and ref_failed == 0 and not bad_map
          and sorted(mapping) == list(range(1, 44)) and valid == factory)
    print("  RESULT: %s" % ("ALL EFFECTIVE REFERENCED LEVELS PASS" if ok else "FAILED"))

    if args.md:
        md = to_markdown(effective_results, facts, referenced)
        os.makedirs(os.path.dirname(os.path.abspath(args.md)), exist_ok=True)
        with open(args.md, "w", encoding="utf-8", newline="\n") as f:
            f.write(md)
        print("  markdown tables written to %s" % args.md)
    if args.json:
        with open(args.json, "w", encoding="utf-8", newline="\n") as f:
            json.dump({"referenced": referenced_files, "results": effective_results, "rawFiles": [{"file": r["file"], "knownDefects": r["knownDefects"], "fileErrors": r["fileErrors"]} for r in results]}, f, ensure_ascii=False, indent=1, default=str)
        print("  json written to %s" % args.json)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())

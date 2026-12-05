"""Produce public data-free metrics, per-asset result logs and the dependency graph."""

from __future__ import annotations
from collections.abc import Iterable, Sequence

import argparse
from collections import Counter, defaultdict
import csv
import hashlib
import json
from pathlib import Path
import re
from catalog import weapon_family


def dump(file: Path, obj: object) -> None:
    file.write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n", encoding="utf8")


def csv_to(file: Path, fields: Sequence[str], rows: Iterable[Sequence[object]]) -> None:
    with file.open("w", encoding="utf8", newline="") as f:
        w = csv.writer(f)
        w.writerow(fields)
        w.writerows(rows)


def detail(rel: str, kind: str) -> str:
    g, stem = rel.split("/")[0], Path(rel).stem.lower()
    if kind == "class-body-head":
        match = re.fullmatch(r"(helm|armor|pant|glove|boot)class(\d+)", stem)
        if match:
            number = int(match[2])
            part = {
                "helm": "head-face-hair",
                "armor": "upper-body",
                "pant": "legs",
                "glove": "hands",
                "boot": "feet",
            }[match[1]]
            return f"class-{number%100:02}/progression-{number//100}/{part}"
    if kind == "wearable":
        m = re.match(r"(helm|armor|pant|glove|boot)", stem)
        if m:
            return {"helm": "helmet", "armor": "chest", "pant": "greaves", "glove": "gauntlets", "boot": "boots"}[
                m[0]
            ]
    if kind == "weapon-shield":
        return weapon_family(stem) or kind
    if kind == "modular-npc":
        m = re.fullmatch(r"(female|girl|man)(head|upper|lower|boots|gloves)(\d+)", stem)
        return m[1] + "/" + m[3] + "/" + m[2] if m else kind
    return kind


def run(run: Path, out: Path, refs: Path | None) -> dict:
    out.mkdir(parents=True, exist_ok=True)
    cat = json.loads((run / "source.json").read_text())
    mes = [json.loads(l) for p in run.glob("mesh-*.jsonl") for l in p.read_text().splitlines()]
    tex = list(map(json.loads, (run / "textures.jsonl").read_text().splitlines()))
    mes.sort(key=lambda x: x["path"].casefold())
    tex.sort(key=lambda x: x["path"].casefold())
    _write_asset_summaries(out, cat, mes, tex)
    groups, tot, base, target = _material_and_geometry_totals(mes, tex)
    graph, missing = _write_route_ledger(out, cat)
    _write_source_provenance(out, refs, cat, tex)
    sum_fields = sum(groups.values(), Counter())
    report = {
        "groups": groups,
        "total": sum_fields,
        "triangles_factor": sum_fields["rebuilt_triangles"] / sum_fields["source_triangles"],
        "geometry": tot,
        "original_texture_dimensions": base,
        "rebuilt_texture_dimensions": target,
        "dependency_routes": len(graph),
        "unresolved_route_rows": len(missing),
        "models_with_unresolved_routes": len({r["model"] for r in missing}),
        "all_model_binaries_differ": all(cat[r["path"]]["sha256"] != r["output_sha256"] for r in mes),
        "alpha_textures": sum(r["alpha"] for r in tex),
        "black_core_measurements": sum(r["black_tile_peak"] is not None for r in tex),
        "max_measured_black_core": max((r["black_tile_peak"] or 0 for r in tex), default=0),
    }
    dump(out / "metrics.json", report)
    return report


def _write_asset_summaries(out: Path, cat: dict, mes: list[dict], tex: list[dict]) -> None:
    csv_to(
        out / "models.csv",
        [
            "model",
            "kind",
            "part_or_set",
            "old_triangles",
            "rebuilt_triangles",
            "multiple",
            "bones",
            "actions",
            "keys",
            "rig_sha256",
            "rebuilt_sha256",
        ],
        (
            (
                r["path"],
                cat[r["path"]]["kind"],
                detail(r["path"], cat[r["path"]]["kind"]),
                r["source"],
                r["result"],
                round(r["result"] / max(1, r["source"]), 3),
                cat[r["path"]]["bones"],
                cat[r["path"]]["actions"],
                cat[r["path"]]["frames"],
                r["original_skeleton_sha256"],
                r["output_sha256"],
            )
            for r in mes
        ),
    )
    csv_to(
        out / "textures.csv",
        [
            "texture",
            "source_width",
            "source_height",
            "rebuilt_width",
            "rebuilt_height",
            "rgba",
            "ray_bake_slots",
            "registered_reference",
            "decoded_black_block_max",
            "rebuilt_sha256",
        ],
        (
            (
                r["path"],
                *r["source_size"],
                *r["result_size"],
                r["alpha"],
                r["geometry_bakes"],
                r["registered_art_reference"],
                r["black_tile_peak"],
                r["sha256"],
            )
            for r in tex
        ),
    )


def _material_and_geometry_totals(
    mes: list[dict],
    tex: list[dict],
) -> tuple[dict[str, Counter], Counter, Counter, Counter]:
    groups = defaultdict(Counter)
    tot = Counter()
    base = Counter()
    target = Counter()
    for r in mes:
        g = groups[r["path"].split("/")[0]]
        g.update(models=1, source_triangles=r["source"], rebuilt_triangles=r["result"])
        for slot in r["mesh_audit"]:
            counters = {k: v for k, v in slot.items() if isinstance(v, int) and k != "max_displacement_envelope"}
            tot.update(counters)
    for r in tex:
        g = groups[r["path"].split("/")[0]]
        g.update(
            textures=1, registered_guides=int(r["registered_art_reference"]), geometry_bakes=r["geometry_bakes"]
        )
        dims = lambda a: "x".join(map(str, a))
        base[dims(r["source_size"])] += 1
        target[dims(r["result_size"])] += 1
    return groups, tot, base, target


def _write_route_ledger(out: Path, cat: dict) -> tuple[list[tuple], list[dict]]:
    graph = []
    missing = []
    for rel, item in cat.items():
        if "slots" not in item:
            continue
        _add_model_routes(rel, item["slots"], graph, missing)
    csv_to(
        out / "dependencies.csv",
        [
            "model",
            "slot",
            "authored_name",
            "context",
            "requested_path",
            "resolved_in_inputs",
            "native_route",
            "unresolved_reason",
        ],
        graph,
    )
    dump(out / "unresolved-routes.json", missing)
    return graph, missing


def _add_model_routes(rel: str, slots: list[dict], graph: list[tuple], missing: list[dict]) -> None:
    for s in slots:
        for route in s["routes"]:
            graph.append(
                (
                    rel,
                    s["texture_index"],
                    s["name"],
                    route.get("context", ""),
                    route.get("requested", ""),
                    route.get("resolved", ""),
                    route.get("source", ""),
                    route.get("error", ""),
                )
            )
            if route.get("error"):
                missing.append({"model": rel, "slot": s["name"], **route})


def _write_source_provenance(out: Path, refs: Path | None, cat: dict, tex: list[dict]) -> None:
    csv_to(
        out / "art-references.csv",
        ["source_texture", "registered_png_sha256"],
        (
            (r["path"], hashlib.sha256((refs / Path(r["path"]).with_suffix(".png")).read_bytes()).hexdigest())
            for r in tex
            if r["registered_art_reference"]
        ),
    )
    boundaries = [
        {"path": p, "kind": v["kind"], "reason": v.get("reason"), "sha256": v["sha256"]}
        for p, v in cat.items()
        if v["kind"] in ("skeleton-only", "skeleton-source-exception", "item-table", "companion")
    ]
    dump(out / "unmodified.json", boundaries)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    for n in ("run", "out", "references"):
        ap.add_argument("--" + n, type=Path, required=True)
    a = ap.parse_args()
    run(a.run, a.out, a.references)

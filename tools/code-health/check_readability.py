#!/usr/bin/env python3
"""Measure repository readability without compiler, network or external packages.

Use --snapshot on a clean baseline commit and check it in separately. Normal runs
compare the worktree with that fixed inventory; snapshot mode is never implicit.
C++ and C# use bounded lexical analysis, not a compiler; Python uses its AST.
"""
from __future__ import annotations

import argparse
import ast
from collections import Counter
from dataclasses import dataclass
import json
from pathlib import Path, PurePosixPath
import re
import subprocess
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parents[2]
CORE_PREFIXES = ("MuMain/src/source/", "OpenMU/src/", "tools/")
SOURCE_SUFFIXES = {".cpp", ".c", ".h", ".hpp", ".inl", ".cs", ".py"}
EXCLUDED_PREFIXES = (
    "OpenMU/src/Network/Packets/",
    "OpenMU/src/Network/PacketTwister/",
    "OpenMU/src/Persistence/EntityFramework/Migrations/",
    "OpenMU/src/Persistence/Initialization/",
)
EXCLUDED_FILES = {
    "MuMain/src/source/Core/Platform/BundledFonts.h",
    "OpenMU/src/GameLogic/Attributes/Stats.cs",
}
TARGET_STEMS = {
    "Player", "BotNavigator", "AttackableExtensions", "MiniGameContext", "CombatHandler",
    "ItemPriceCalculator", "DefaultDropGenerator", "MoneyDistribution", "MapAiScheduler",
    "BucketAreaOfInterestManager", "PathFinder", "RebuiltAsset", "CommonDataSaver", "BMDHDRemaster",
    "TextureHDRemaster", "HDAssetCache", "GlobalBitmap", "ZzzBMD", "BMDPoseDispatch", "BMDMeshShader",
    "PlanarShadowShader", "TerrainShader", "RHI_GL", "ZzzLodTerrain", "JointRibbonGpu", "EffectStep",
    "TerrainVisibility", "TerrainLightGrid", "OutlineText", "GamePixelFont", "TextLineWrap",
    "UIFontMetrics", "FrameClock", "FocusNavigator", "GamepadService", "NewUIOptionWindow",
    "NewUIMainFrameWindow", "NewUISystem", "NewUINPCDialogue", "NewUINPCShop", "NewUIChronicleWindow",
    "NewUIHelpWindow", "LoginWin", "CharMakeWin", "ServerSelWin", "RegisterWin", "IncomingPacketQueue",
    "ChronicleReader", "MerchantPriceQuoteCache", "TravelQuoteCache", "ReconnectManager",
    "SocketSystem", "WSclient", "ZzzCharacter", "ZzzInventory", "ZzzObject",
}
CONTROL = {"if", "for", "foreach", "while", "switch", "catch", "else", "do", "try", "lock", "using"}
COUNTED_CONTROL = {"if", "for", "foreach", "while", "switch", "else", "do"}
NON_FUNCTION = CONTROL | {"sizeof", "requires", "noexcept", "decltype", "return", "new", "with", "defined"}
TYPE_DECLARATIONS = {"class", "record", "struct", "interface", "union", "enum"}
PY_CONTROL = (ast.If, ast.For, ast.AsyncFor, ast.While, ast.Match)
CODE_TOKEN = re.compile(
    r'(?P<comment>//[^\n]*|/\*[\s\S]*?\*/)'
    r'|(?P<raw>(?:u8|[LuU])?R"(?P<delimiter>[^ ()\\\n]{0,16})\([\s\S]*?\)(?P=delimiter)")'
    r'|(?P<multistring>\$*"{3,}[\s\S]*?"{3,})'
    r'|(?P<verbatim>(?:@\$|\$@|@)"(?:[^"]|"")*")'
    r'|(?P<literal>"(?:\\.|[^"\\\n])*"|(?<![\w])\x27(?:\\.|[^\x27\\\n])*\x27)'
    r'|(?P<directive>^[ \t]*#(?:\\\r?\n|\\[^\r\n]|[^\\\r\n])*)'
    r'|(?P<token>::|\?\?=?|\?\.|->|=>|[\w]+|[^\s])',
    re.MULTILINE,
)
URL_PATTERN = re.compile(r"https?://[^\s<>()]+")
MARKDOWN_LINK = re.compile(
    r"!?\[[^\]\n]+\]\(\s*(<[^>\n]+>|(?:[^()\s]|\([^()\n]*\))+)"
    r"|^\s{0,3}\[[^\]\n]+\]:\s*(<[^>\n]+>|\S+)"
    r"""|<(?:a|img)\b[^>]*?\b(?:href|src)=["']([^"']+)""",
    re.MULTILINE | re.IGNORECASE,
)
INLINE_CODE = re.compile(r"(?<!\x60)\x60([^\x60\n]+)\x60(?!\x60)")
SCHEME = re.compile(r"^[A-Za-z][A-Za-z0-9+.-]*:")
PATH_EXTENSION = {".h", ".hpp", ".inl", ".cpp", ".c", ".cs", ".py", ".md", ".json", ".sh",
                  ".ps1", ".bat", ".yml", ".yaml", ".cmake", ".csproj", ".sln", ".xml", ".mdx"}


@dataclass(frozen=True)
class Token:
    """A source token and its one-based line number."""

    value: str
    line: int


@dataclass(frozen=True)
class Function:
    """A measured source span and its maximum structured control depth."""

    first: int
    last: int
    depth: int

    @property
    def length(self) -> int:
        return self.last - self.first + 1


def tracked_and_new(root: Path) -> list[str]:
    """Use the Git inventory to avoid scanning caches and local build folders."""

    command = ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"]
    listing = subprocess.check_output(command, cwd=root).decode("utf-8", "surrogateescape")
    return sorted({name for name in listing.split("\0") if name and (root / name).is_file()})


def tracked_only(root: Path) -> list[str]:
    """Return tracked files so local untracked scratch notes do not trigger doc checks."""

    command = ["git", "ls-files", "-z", "--cached"]
    listing = subprocess.check_output(command, cwd=root).decode("utf-8", "surrogateescape")
    return sorted({name for name in listing.split("\0") if name and (root / name).is_file()})


def core_path(name: str) -> bool:
    return (
        name.startswith(CORE_PREFIXES)
        and not name.startswith(EXCLUDED_PREFIXES)
        and name not in EXCLUDED_FILES
        and not name.lower().endswith((".designer.cs", ".generated.cs", ".g.cs"))
        and PurePosixPath(name).suffix in SOURCE_SUFFIXES
    )


def focus_path(name: str) -> bool:
    stem = PurePosixPath(name).stem.split(".")[0]
    return (
        stem in TARGET_STEMS
        or stem.startswith("BalanceV1")
        or name == "OpenMU/src/Startup/Program.cs"
        or (stem == "GuildServer" and name.startswith("OpenMU/src/GuildServer/"))
        or name.startswith(("tools/hd-remaster/", "OpenMU/src/GameLogic/Narrative/"))
        or name.startswith(("OpenMU/src/GameServer/RemoteView/Story/", "OpenMU/src/GameServer/Narrative/"))
    )


def cpp_tokens(source: str) -> tuple[list[Token], list[tuple[int, int, bool]]]:
    """Separate lexical symbols from comments, strings and literal-width exemptions."""

    tokens = []
    spans = []
    line = 1
    cursor = 0
    for match in CODE_TOKEN.finditer(source):
        line += source.count("\n", cursor, match.start())
        group = match.lastgroup
        value = match[0]
        if group == "token":
            tokens.append(Token(value, line))
        elif group == "directive":
            # Keep literal and comment exemptions for width without producing
            # structural tokens for the preprocessor or its continued lines.
            _, directive_spans = cpp_tokens(value.replace("#", " ", 1))
            start = match.start()
            spans.extend((start + begin, start + end, comment) for begin, end, comment in directive_spans)
        else:
            spans.append((*match.span(), group == "comment"))
            if group != "comment":
                tokens.append(Token("<literal>", line))
        line += value.count("\n")
        cursor = match.end()
    return tokens, spans


def wide_lines(source: str, spans: list[tuple[int, int, bool]], limit: int) -> list[int]:
    """Count code columns, excluding comments and excess literal/URL width."""

    masked = list(source)
    urls = [(*match.span(), False) for match in URL_PATTERN.finditer(source)]
    for start, end, comment in sorted(spans + urls):
        if not comment and end - start <= limit:
            continue
        for index in range(start, end):
            if masked[index] not in "\r\n":
                masked[index] = ""
    return [line for line, raw in enumerate("".join(masked).splitlines(), 1) if len(raw.rstrip()) > limit]


def nested_conditional_sites(tokens: list[Token]) -> set[int]:
    """Track ?: across grouping, including parenthesized nested branches."""

    groups: list[list[int]] = [[]]
    parent_questions: list[tuple[int, list[int]]] = []
    complete: set[int] = set()
    for token in tokens:
        value = token.value
        level = groups[-1]
        if value in {"(", "[", "{"}:
            groups.append([])
        elif value in {")", "]", "}"} and len(groups) > 1:
            groups.pop()
        elif value == "?":
            ancestors = [question for group in groups for question in group]
            level.append(len(parent_questions))
            parent_questions.append((token.line, ancestors))
        elif value == ":":
            _close_conditional(level, complete)
        elif value in {";", ","}:
            level.clear()
    return {
        line for question, (line, parents) in enumerate(parent_questions)
        if question in complete and complete.intersection(parents)
    }


def _close_conditional(level: list[int], complete: set[int]) -> None:
    """Match a colon to the nearest still-open question mark in its group."""

    question = next((candidate for candidate in reversed(level) if candidate not in complete), None)
    if question is not None:
        complete.add(question)


def cpp_functions(tokens: list[Token]) -> list[Function]:
    """Estimate named, brace-bodied methods and structured brace nesting.

    C# expression-bodied methods, lambda bodies, C++ macros and unbraced
    control statements are deliberately not presented as compiler-precise data.
    """

    braces: list[tuple[str, int]] = []
    parens: list[int] = []
    paired: dict[int, int] = {}
    functions = []
    current: list[list[int]] = []
    last_boundary = 0

    for index, token in enumerate(tokens):
        value = token.value
        if value == "(":
            parens.append(index)
        elif value == ")" and parens:
            paired[index] = parens.pop()
        elif value == "{":
            kind, first = classify_open(tokens, paired, index, last_boundary)
            if kind == "function":
                current.append([first, len(braces), 0])
            braces.append((kind, first))
            if kind == "control" and current:
                entry = current[-1]
                depth = sum(item[0] == "control" for item in braces[entry[1] + 1:])
                entry[2] = max(entry[2], depth)
            last_boundary = index + 1
        elif value == "}" and braces:
            kind, _ = braces.pop()
            if kind == "function" and current:
                first, _, depth = current.pop()
                functions.append(Function(first, token.line, depth))
            last_boundary = index + 1
        elif value == ";" and not parens:
            last_boundary = index + 1

    return functions


def classify_open(
    tokens: list[Token], paired: dict[int, int], index: int, boundary: int,
) -> tuple[str, int]:
    """Classify declarations and control blocks conservatively from their prefixes."""

    previous = tokens[index - 1].value if index else ""
    first = tokens[index].line
    if previous in CONTROL:
        kind = "control" if previous in COUNTED_CONTROL else "block"
        return kind, tokens[index - 1].line
    if previous in {"=", "=>", "]", "return", ","}:
        return "block", first
    for closing in range(index - 1, boundary - 1, -1):
        if closing not in paired:
            continue
        opening = paired[closing]
        if opening <= boundary:
            continue
        name = tokens[opening - 1]
        if name.value in CONTROL:
            kind = "control" if name.value in COUNTED_CONTROL else "block"
            return kind, name.line
        if name.value in NON_FUNCTION or not name.value.isidentifier():
            continue
        if tokens[opening - 2].value in {".", "->", "=", "["} | TYPE_DECLARATIONS:
            return "block", first
        return "function", name.line
    return "block", first


def python_metrics(source: str) -> tuple[list[Function], set[int], list[tuple[int, int, bool]]]:
    """Use Python's AST for scope and conditional depth, tokenize for exemptions."""

    from io import StringIO
    import tokenize

    tree = ast.parse(source)
    starts = [0]
    for match in re.finditer("\n", source):
        starts.append(match.end())
    literals = []
    for token in tokenize.generate_tokens(StringIO(source).readline):
        if token.type in {tokenize.STRING, tokenize.COMMENT}:
            start_row, start_column = token.start
            end_row, end_column = token.end
            start = starts[start_row - 1] + start_column
            end = starts[end_row - 1] + end_column
            literals.append((start, end, token.type == tokenize.COMMENT))

    ternaries = set()
    functions = []

    def visit(node: ast.AST, conditional: bool = False) -> None:
        if isinstance(node, ast.IfExp) and conditional:
            ternaries.add(node.lineno)
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef)):
            depth = max((python_depth(item) for item in node.body), default=0)
            functions.append(Function(node.lineno, node.end_lineno, depth))
        for child in ast.iter_child_nodes(node):
            visit(child, conditional or isinstance(node, ast.IfExp))

    visit(tree)
    return functions, ternaries, literals


def python_depth(node: ast.AST) -> int:
    if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
        return 0
    if isinstance(node, ast.If):
        otherwise = max((python_depth(item) for item in node.orelse), default=0)
        body = max((python_depth(item) for item in node.body), default=0)
        if len(node.orelse) == 1 and isinstance(node.orelse[0], ast.If):
            return max(1 + body, otherwise)
    return int(isinstance(node, PY_CONTROL)) + max(
        (python_depth(child) for child in ast.iter_child_nodes(node)), default=0,
    )


def markdown_targets(source: str) -> list[tuple[int, str, bool]]:
    """Return Markdown/HTML links and identifiable inline source paths."""

    lines = []
    fence = ""
    for raw in source.splitlines():
        stripped = raw.lstrip()
        if stripped.startswith(("\x60\x60\x60", "~~~")):
            marker = stripped[:3]
            if not fence:
                fence = marker
            elif marker == fence:
                fence = ""
            lines.append("")
        else:
            lines.append("" if fence else raw)
    prose = "\n".join(lines)
    targets = []
    for match in MARKDOWN_LINK.finditer(prose):
        value = next(group for group in match.groups() if group is not None)
        targets.append((prose.count("\n", 0, match.start()) + 1, value.strip("<>"), True))
    for index, line in enumerate(lines, 1):
        for match in INLINE_CODE.finditer(line):
            value = match[1].strip()
            if looks_like_path(value):
                targets.append((index, value, False))
    return targets


def looks_like_path(value: str) -> bool:
    if not value or re.search(r"\s|[*?<>|$\\]", value) or SCHEME.match(value):
        return False
    suffix = PurePosixPath(value).suffix.lower()
    return value.startswith(("./", "../")) or (
        "/" in value and not value.startswith("/") and suffix in PATH_EXTENSION
    )


def _documentation_component_root(root: Path, page: Path) -> Path:
    """Locate a vendored component by its enclosing source boundary."""

    dirs = page.parent.relative_to(root).parts
    owner = root
    for index, segment in enumerate(dirs[:-1]):
        boundary = segment.casefold()
        if boundary in {"thirdparty", "third_party"} or (owner != root and boundary == "external"):
            owner = root.joinpath(*dirs[:index + 2])
    return owner


def _documentation_candidates(root: Path, page: Path, path: str, explicit: bool) -> list[Path]:
    """Resolve written links and inline paths with their actual ownership rules."""

    if not path.startswith("/") and (explicit or path.startswith("../")):
        return [page.parent / path]
    owner = _documentation_component_root(root, page)
    if not path.startswith("/"):
        return [page.parent / path, owner / path]

    relative = path.lstrip("/")
    candidates = [owner / relative]
    for ancestor in page.parents:
        # Docusaurus serves its static tree at the website URL root.
        if (ancestor / "docusaurus.config.js").is_file():
            candidates.append(ancestor / "static" / relative)
            break
        if ancestor == owner:
            break
    return candidates


def _is_vendor_doc(name: str) -> bool:
    parts = [segment.casefold() for segment in PurePosixPath(name).parts[:-1]]
    return "thirdparty" in parts or "third_party" in parts


def documentation(root: Path, files: list[str], *, include_vendor: bool = True) -> tuple[int, list[str]]:
    checked = 0
    broken = []
    for name in files:
        if not name.lower().endswith(".md") or (not include_vendor and _is_vendor_doc(name)):
            continue
        source = (root / name).read_text(encoding="utf-8", errors="replace")
        for line, raw, explicit in markdown_targets(source):
            if raw.startswith(("#", "//")) or SCHEME.match(raw):
                continue
            path = unquote(re.split(r"[?#]", raw, maxsplit=1)[0])
            candidates = _documentation_candidates(root, root / name, path, explicit)
            checked += 1
            if not any(candidate.exists() and candidate.resolve().is_relative_to(root)
                       for candidate in candidates):
                issue = "missing documentation link" if explicit else "unresolved inline documentation path"
                broken.append(f"{name}:{line}: {issue}: {raw}")
    return checked, broken


def scan(root: Path, files: list[str], baseline: dict, snapshot: bool) -> tuple[dict, Counter, list[str]]:
    inventory = {}
    summary: Counter = Counter()
    summary["focus_function_lines"] = 0
    diagnostics = []
    for name in files:
        if not core_path(name):
            continue
        source = (root / name).read_text(encoding="utf-8-sig", errors="replace")
        try:
            if name.endswith(".py"):
                functions, ternaries, literals = python_metrics(source)
            else:
                tokens, literals = cpp_tokens(source)
                functions, ternaries = cpp_functions(tokens), nested_conditional_sites(tokens)
        except (SyntaxError, ValueError) as error:
            diagnostics.append(f"{name}: could not measure source: {error}")
            continue

        lines = len(source.splitlines())
        wide140 = wide_lines(source, literals, 140)
        inventory[name] = {"lines": lines, "wide140": len(wide140)}
        summary.update(files=1, lines=lines, wide140=len(wide140), nested_conditional_lines=len(ternaries))
        previous = baseline.get(name)
        active = focus_path(name) or (previous is None and not snapshot)
        if previous is not None:
            if previous["lines"] > 1000 and lines > previous["lines"]:
                diagnostics.append(f'{name}: historical file grew from {previous["lines"]} to {lines} lines')
            if len(wide140) > previous["wide140"]:
                diagnostics.append(f'{name}: >140-width lines rose from {previous["wide140"]} to {len(wide140)}')
        if not active:
            continue
        wide120 = wide_lines(source, literals, 120)
        summary.update(
            focus_files=1, focus_wide120=len(wide120), focus_nested_conditional_lines=len(ternaries),
            focus_functions=len(functions), focus_function_lines=sum(method.length for method in functions),
        )
        diagnostics.extend(f"{name}:{line}: >120 characters" for line in wide120)
        diagnostics.extend(f"{name}:{line}: nested conditional expression" for line in sorted(ternaries))
        for method in functions:
            if method.length > 80:
                diagnostics.append(f"{name}:{method.first}: function is {method.length} lines (>80)")
            if method.depth > 3:
                diagnostics.append(f"{name}:{method.first}: function control depth is {method.depth} (>3)")
    return inventory, summary, diagnostics


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--strict", action="store_true", help="exit 1 on a violation")
    mode.add_argument("--snapshot", action="store_true", help="emit inventory on stdout for review")
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument(
        "--include-vendor-docs", action="store_true", help="also audit third-party vendor Markdown files",
    )
    parser.add_argument("--limit", type=int, default=50, help="maximum number of printed violations")
    parsed = parser.parse_args()
    root = parsed.root.resolve()
    baseline_file = parsed.baseline or root / "tools/code-health/ratchet_baseline.json"
    if not parsed.snapshot and not baseline_file.is_file():
        parser.error(f"missing ratchet inventory: {baseline_file}")
    baseline = {} if parsed.snapshot else json.loads(baseline_file.read_text(encoding="utf-8"))
    if not parsed.snapshot and baseline.get("schema") != 1:
        parser.error("unsupported ratchet inventory schema")
    if parsed.snapshot:
        status = subprocess.check_output(["git", "status", "--porcelain"], cwd=root, text=True)
        if status.strip():
            parser.error("snapshot requires a clean Git worktree; check out its committed baseline elsewhere")
    files = tracked_and_new(root)
    inventory, summary, diagnostics = scan(root, files, baseline.get("files", {}), parsed.snapshot)
    if parsed.snapshot:
        revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=root, text=True).strip()
        print(json.dumps({"schema": 1, "revision": revision, "files": inventory}, ensure_ascii=False, indent=2))
        return 0
    doc_files = tracked_only(root)
    checked, broken = documentation(root, doc_files, include_vendor=parsed.include_vendor_docs)
    count = summary["focus_functions"]
    baseline_wide = sum(item["wide140"] for item in baseline["files"].values())
    if baseline_wide and 4 * summary["wide140"] > baseline_wide:
        diagnostics.append("repository >140-width reduction is below 75%")
    if count and summary["focus_function_lines"] > count * 35:
        diagnostics.append("focused function mean is above 35 lines")
    print(f'Core: {summary["files"]} source files, {summary["lines"]} lines; '
          f'>140-width lines: {baseline_wide} baseline -> {summary["wide140"]} worktree; '
          f'nested conditional sites (lines): {summary["nested_conditional_lines"]}')
    print(f'Focus/new: {summary["focus_files"]} files; >120-width lines: {summary["focus_wide120"]}; '
          f'conditional sites (lines): {summary["focus_nested_conditional_lines"]}; '
          f'{count} measured functions, mean {summary["focus_function_lines"] / max(count, 1):.1f} lines')
    missing_links = sum(": missing documentation link: " in issue for issue in broken)
    missing_inline = len(broken) - missing_links
    print(f'Documentation: {checked} local references inspected; '
          f'{missing_links} missing links, {missing_inline} unresolved inline paths')
    violations = diagnostics + broken
    for diagnostic in violations[:max(parsed.limit, 0)]:
        print(diagnostic)
    print(f"{len(violations)} violations")
    return int(parsed.strict and bool(violations))


if __name__ == "__main__":
    raise SystemExit(main())

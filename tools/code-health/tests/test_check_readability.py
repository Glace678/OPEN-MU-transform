"""Test the repository gate against hand-sized source and documentation fixtures."""

from pathlib import Path
import sys
import subprocess
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import check_readability as gate


class ReadabilityTests(unittest.TestCase):
    def test_excluded_generated_paths(self) -> None:
        self.assertFalse(gate.core_path("OpenMU/src/Network/Packets/Client/Test.cs"))
        self.assertFalse(gate.core_path("OpenMU/src/GameLogic/Attributes/Stats.cs"))
        self.assertFalse(gate.core_path("OpenMU/src/GameLogic/Some.Designer.cs"))
        self.assertFalse(gate.core_path("OpenMU/src/Persistence/Initialization/BalanceV1Initializer.cs"))
        self.assertTrue(gate.core_path("OpenMU/src/Network/PacketHandler.cs"))
        self.assertTrue(gate.core_path("OpenMU/src/GameLogic/BalanceV1.cs"))

    def test_cpp_nested_ternaries_and_lexical_exemptions(self) -> None:
        source = (
            'return first ? (second ? left : right) : fallback;\n'
            'const auto quoted = R"tag( a ? (b ? c : d) : e )tag";\n'
            '// return first ? (second ? left : right) : fallback;\n'
            'return enabled ? 7 : 8;\n'
        )
        tokens, _ = gate.cpp_tokens(source)
        self.assertEqual({1}, gate.nested_conditional_sites(tokens))

    def test_python_functions_and_elif_depth(self) -> None:
        source = (
            "def sample(value: int) -> int:\n"
            "    if value > 2:\n"
            "        return 10\n"
            "    elif value > 1:\n"
            "        return (2 if value else 1) if value > 0 else 0\n"
            "    return 0\n"
        )
        functions, ternaries, _ = gate.python_metrics(source)
        self.assertEqual({5}, ternaries)
        self.assertEqual([gate.Function(1, 6, 1)], functions)

    def test_csharp_and_cpp_scope_depth(self) -> None:
        source = (
            "class Worker {\n"
            "    static int Test(int count) {\n"
            "        if (count) {\n"
            "            for (;;) {\n"
            "                switch (count) {\n"
            "                    if (count == 10) { return 0; }\n"
            "                }\n"
            "            }\n"
            "        }\n"
            "        return 1;\n"
            "    }\n"
            "};\n"
        )
        tokens, _ = gate.cpp_tokens(source)
        self.assertEqual([gate.Function(2, 11, 4)], gate.cpp_functions(tokens))

    def test_preprocessor_guards_and_continuations_are_not_functions(self) -> None:
        source = (
            '#if !defined(WIN_H)\n'
            '#define LONG_GROUP(a) \\\n'
            '    if ((a) > 2) { pass(); }\n'
            'struct Engine {\n'
            '   int tick() { return 1; }\n'
            '};\n'
            '#elif defined(__linux__)\n'
            'struct Engine { int tick() { return 2; } };\n'
            '#endif\n'
        )
        tokens, _ = gate.cpp_tokens(source)
        self.assertEqual([gate.Function(5, 5, 0), gate.Function(8, 8, 0)], gate.cpp_functions(tokens))

    def test_csharp_type_primary_constructor_and_resource_scopes(self) -> None:
        source = (
            "internal record Route(string name) {\n"
            "    internal void Run() {\n"
            "        lock (gate) { using (resource) {\n"
            "            try { if (name != null) { Start(); } }\n"
            "            catch (Exception) { Stop(); }\n"
            "        } }\n"
            "    }\n"
            "}\n"
        )
        tokens, _ = gate.cpp_tokens(source)
        self.assertEqual([gate.Function(2, 7, 1)], gate.cpp_functions(tokens))

    def test_attributes_do_not_count_as_methods(self) -> None:
        source = (
            "[PlugIn]\n"
            "[MinimumClient(6, 0, ClientLanguage.Invariant)]\n"
            "class Handler : IHandler {\n"
            "    void Run() { return; }\n"
            "}\n"
        )
        tokens, _ = gate.cpp_tokens(source)
        self.assertEqual([gate.Function(4, 4, 0)], gate.cpp_functions(tokens))

    def test_focus_disambiguates_guild_server_from_dapr_proxy(self) -> None:
        self.assertTrue(gate.focus_path("OpenMU/src/GuildServer/GuildServer.cs"))
        self.assertFalse(gate.focus_path("OpenMU/src/Dapr/ServerClients/GuildServer.cs"))

    def test_width_exempts_long_literal_but_not_wide_code(self) -> None:
        literal = 'const auto payload = "' + "a" * 150 + '";'
        source = literal + "\n" + "identifier " * 12 + "\n"
        _, spans = gate.cpp_tokens(source)
        self.assertEqual([2], gate.wide_lines(source, spans, 120))

    def test_ratchet_distinguishes_growth_from_focus(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path = "tools/example.py"
            (root / "tools").mkdir()
            (root / path).write_text("pass\n" * 1002, encoding="utf-8")
            previous = {path: {"lines": 1001, "wide140": 0}}
            _, _, failures = gate.scan(root, [path], previous, snapshot=False)
            self.assertEqual([f"{path}: historical file grew from 1001 to 1002 lines"], failures)

    def test_snapshot_refuses_uncommitted_inventory(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            subprocess.run(["git", "init", "-q", str(root)], check=True)
            (root / "uncommitted.py").touch()
            gate_script = Path(gate.__file__).resolve()
            result = subprocess.run(
                [sys.executable, str(gate_script), "--snapshot", "--root", str(root)],
                text=True,
                capture_output=True,
                check=False,
            )
            self.assertEqual(2, result.returncode)
            self.assertIn("clean Git worktree", result.stderr)

    def test_documentation_resolves_docusaurus_static_paths(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            site = root / "site"
            page = site / "docs/page.md"
            page.parent.mkdir(parents=True)
            (site / "docusaurus.config.js").touch()
            (site / "static/img").mkdir(parents=True)
            (site / "static/img/hero.png").touch()
            page.write_text("![hero](/img/hero.png)\n", encoding="utf-8")
            self.assertEqual((1, []), gate.documentation(root, ["site/docs/page.md"]))

    def test_documentation_checks_links_html_and_inline_source(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "docs").mkdir()
            (root / "app").mkdir()
            (root / "app/work.py").touch()
            (root / "docs/a.md").write_text(
                "[works](../app/work.py#main)\n"
                "[missing]: ../app/no.py\n"
                '<a href="../app/work.py">works</a>\n'
                "Source: \x60app/work.py\x60\n"
                "\x60\x60\x60\n[example](../not-real.py)\n\x60\x60\x60\n",
                encoding="utf-8",
            )
            checked, broken = gate.documentation(root, ["docs/a.md"])
            self.assertEqual(4, checked)
            self.assertEqual(["docs/a.md:2: missing documentation link: ../app/no.py"], broken)


    def test_vendor_implicit_paths_and_explicit_links_are_distinct(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            vendor = root / "client/ThirdParty/SDL"
            docs = vendor / "docs"
            docs.mkdir(parents=True)
            (docs / "README-linux.md").touch()
            (root / "unrelated.md").touch()
            page = docs / "rules.md"
            page.write_text(
                "Example: `docs/README-linux.md` or `./docs/README-linux.md`.\n"
                "[Valid relative](README-linux.md) and [Valid root](/docs/README-linux.md).\n"
                "[Bad relative](docs/README-linux.md) and [Wrong root](/unrelated.md).\n"
                "No file: `docs/missing.md`. ![Missing image](./missing.png)\n",
                encoding="utf-8",
            )
            name = page.relative_to(root).as_posix()
            checked, unresolved = gate.documentation(root, [name])
            self.assertEqual(8, checked)
            self.assertCountEqual([
                f"{name}:3: missing documentation link: docs/README-linux.md",
                f"{name}:3: missing documentation link: /unrelated.md",
                f"{name}:4: missing documentation link: ./missing.png",
                f"{name}:4: unresolved inline documentation path: docs/missing.md",
            ], unresolved)

    def test_nested_vendor_is_not_resolved_against_its_parent(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            vendor = root / "src/third_party/host"
            module = vendor / "external/copy"
            (vendor / "include").mkdir(parents=True)
            (vendor / "include/common.h").touch()
            (module / "docs").mkdir(parents=True)
            (module / "include").mkdir()
            (module / "include/own.h").touch()
            page = module / "docs/setup.md"
            page.write_text("`include/own.h` or `include/common.h`\n", encoding="utf-8")
            name = page.relative_to(root).as_posix()
            self.assertEqual((2, [f"{name}:1: unresolved inline documentation path: include/common.h"]),
                             gate.documentation(root, [name]))


if __name__ == "__main__":
    unittest.main()

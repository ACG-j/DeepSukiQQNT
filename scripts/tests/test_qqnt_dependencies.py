"""Offline fixtures for QQNT dependency scanning and diagnostics."""

from pathlib import Path
import subprocess
import sys
import tempfile
import textwrap
import unittest


CHECK = Path(__file__).resolve().parents[1] / 'check_qqnt_dependencies.py'
INCLUDE = 'qqnt/include/deepsuki/qqnt/'
SRC = 'qqnt/src/'


class DependencyCheckTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def write(self, name, source):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(textwrap.dedent(source).lstrip('\n'), encoding='utf-8')

    def scan(self, expected):
        result = subprocess.run([sys.executable, str(CHECK), '--root', str(self.root)],
                                capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, expected, result.stdout + result.stderr)
        return result.stdout

    def test_downward_dependencies_and_module_implementation(self):
        # The two root files are separate leaves, not a fabricated shared layer.
        self.write(INCLUDE + 'version.hpp', '#pragma once\n')
        self.write(SRC + 'device.cpp', '#include "deepsuki/qqnt/device.hpp"\n')
        self.write(INCLUDE + 'device.hpp', '#include <deepsuki/qqnt/version.hpp>\n')
        self.write(SRC + 'protocol/service.cppm', '''
            module;
            #include <deepsuki/qqnt/device.hpp>
            export module qqnt.service;
            export import :value;
        ''')
        self.write(SRC + 'protocol/value.ixx', 'export module qqnt.service:value;\n')
        self.write(SRC + 'protocol/service.cpp', 'module qqnt.service; import :value;\n')
        self.write(SRC + 'session/session.cpp', 'import qqnt.service;\n')
        self.write(SRC + 'runtime/runtime.cpp', 'import <vector>;\nimport std;\n')
        self.assertIn('Checked 8 QQNT C/C++ files; 0 dependency violations.', self.scan(0))

    def test_relative_include_reports_reverse_edge_without_cycle(self):
        self.write(SRC + 'runtime/pipeline.cpp', '# include "../onebot11/codec.hpp"\n')
        self.write(SRC + 'onebot11/codec.hpp', '#pragma once\n')
        output = self.scan(1)
        self.assertIn('reverse directory dependency (runtime -> onebot11)', output)
        self.assertIn('qqnt/src/runtime/pipeline.cpp:1: #include "../onebot11/codec.hpp"', output)
        self.assertNotIn('dependency cycle:', output)

    def test_implementation_import_reports_reverse_edge(self):
        self.write(SRC + 'protocol/p.cppm', 'export module qqnt.p;\n')
        self.write(SRC + 'protocol/p.cpp', 'module qqnt.p;\nimport qqnt.s;\n')
        self.write(SRC + 'session/s.cppm', 'export module qqnt.s;\nimport qqnt.p;\n')
        output = self.scan(1)
        self.assertIn('qqnt/src/protocol/p.cpp:2: import qqnt.s ->', output)
        self.assertIn('reverse directory dependency (protocol -> session)', output)
        self.assertIn('directory dependency cycle: protocol -> session -> protocol', output)
        self.assertNotIn('file dependency cycle:', output)

    def test_facade_cannot_hide_an_adapter_import(self):
        self.write(SRC + 'runtime/send.cpp', 'import qqnt.facade;\n')
        self.write(SRC + 'facade.cppm', 'export module qqnt.facade; export import qqnt.adapter;\n')
        self.write(SRC + 'milky/adapter.cppm', 'export module qqnt.adapter;\n')
        output = self.scan(1)
        self.assertIn('reverse directory dependency (runtime -> milky)', output)
        self.assertIn('import qqnt.facade', output)
        self.assertIn('export import qqnt.adapter', output)
        self.assertNotIn('dependency cycle:', output)

    def test_transitive_module_cycle_through_a_reexport_and_partition(self):
        self.write(SRC + 'protocol/a.cppm', 'export module qqnt.a;\nexport import /* local */ :part;\n')
        self.write(SRC + 'protocol/a-part.cppm', 'module qqnt.a:part;\nimport qqnt.b;\n')
        self.write(SRC + 'protocol/b.cppm', 'export module qqnt.b; export\nimport qqnt.a;\n')
        output = self.scan(1)
        self.assertIn('file dependency cycle:', output)
        self.assertIn('export import :part', output)
        self.assertIn('import qqnt.b', output)
        self.assertIn('export import qqnt.a', output)
        self.assertNotIn('directory dependency cycle:', output)

    def test_cycle_combines_header_unit_import_and_textual_includes(self):
        self.write(SRC + 'protocol/a.cppm', '''
            export module qqnt.a;
            export import <deepsuki/qqnt/protocol/a.hpp>;
        ''')
        self.write(INCLUDE + 'protocol/a.hpp', '#include "./b.hpp"\n')
        self.write(INCLUDE + 'protocol/b.hpp', 'import qqnt.a;\n')
        output = self.scan(1)
        self.assertIn('file dependency cycle:', output)
        self.assertIn('export import <deepsuki/qqnt/protocol/a.hpp>', output)
        self.assertIn('#include "./b.hpp"', output)
        self.assertIn('protocol/b.hpp:1: import qqnt.a', output)

    def test_disjoint_file_edges_can_form_a_directory_cycle(self):
        self.write(SRC + 'codec/a.cpp', '#include "../crypto/b.hpp"\n')
        self.write(SRC + 'crypto/b.hpp', '#pragma once\n')
        self.write(SRC + 'crypto/c.cpp', '#include "../codec/d.hpp"\n')
        self.write(SRC + 'codec/d.hpp', '#pragma once\n')
        output = self.scan(1)
        self.assertIn('directory dependency cycle: codec -> crypto -> codec', output)
        self.assertNotIn('file dependency cycle:', output)

    def test_comments_raw_strings_and_external_dependencies_are_ignored(self):
        self.write(SRC + 'onebot11/o.cppm', 'export module qqnt.adapter;\n')
        self.write(INCLUDE + 'onebot11/o.hpp', '#pragma once\n')
        self.write(SRC + 'runtime/r.cpp', '''
            /*
            import qqnt.adapter;
            */
            // export import qqnt.adapter;
            const char* text = R"literal(
            #include "deepsuki/qqnt/onebot11/o.hpp"
            import qqnt.adapter;
            )literal";
            const char* quoted = "; import qqnt.adapter;";
            #include <nlohmann/json.hpp>
            import std.compat;
        ''')
        self.assertIn('0 dependency violations', self.scan(0))

    def test_duplicate_module_providers_fail(self):
        self.write(SRC + 'protocol/a.cppm', 'export module qqnt.a;\n')
        self.write(SRC + 'protocol/b.ixx', 'export module qqnt.a;\n')
        self.assertIn('duplicate module qqnt.a', self.scan(1))


if __name__ == '__main__':
    unittest.main()

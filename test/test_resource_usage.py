"""Unit tests of test/resource_usage.py: its parsers, on compiler output
copied from real builds, and compare, on measurements written by hand."""

import contextlib
import io
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import resource_usage

PTXAS = """\
ptxas info    : Compiling entry function '_Z1kv' for 'sm_80'
ptxas info    : Function properties for _Z1kv
    792 bytes stack frame, 8 bytes spill stores, 8 bytes spill loads
ptxas info    : Used 31 registers, 1024 bytes smem, 353 bytes cmem[0]
ptxas info    : Function properties for helper
    16 bytes stack frame, 0 bytes spill stores, 0 bytes spill loads
"""

# cuobjdump -res-usage of an OpenMP image (CUDA 13.2): the kernel's stack
# is its call chain's, callees included.
RES_USAGE = """\
Resource usage:
 Common:
  GLOBAL:971 CONSTANT[3]:48
 Function _ZZZ4mainENK3$_0clEvENKUlDpOT_E_clIJfEEEDaS2_:
  REG:142 STACK:0 SHARED:0 LOCAL:0 TEXTURE:0 SURFACE:0 SAMPLER:0
 Function __omp_offloading_10302_2600ff3_main_l9:
  REG:142 STACK:256 SHARED:1596 LOCAL:0 CONSTANT[0]:360 TEXTURE:0 SURFACE:0 SAMPLER:0
"""


def pack(value):
    """MessagePack, the subset an AMDGPU metadata note uses."""
    if isinstance(value, dict):
        out = bytes([0xDE]) + struct.pack(">H", len(value))
        return out + b"".join(pack(k) + pack(v) for k, v in value.items())
    if isinstance(value, list):
        return bytes([0xDC]) + struct.pack(">H", len(value)) + b"".join(map(pack, value))
    if isinstance(value, str):
        return bytes([0xD9, len(value)]) + value.encode()
    return bytes([0xCD]) + struct.pack(">H", value)


def elf(machine, sections):
    """A minimal ELF64 image: sections given as {name: (type, bytes)}."""
    names = b"\0" + b"".join(n.encode() + b"\0" for n in sections) + b".shstrtab\0"
    entries, body = [(0, 0, 0, 0)], b""  # section 0 is the null one
    for name, (type_, data) in [*sections.items(), (".shstrtab", (3, names))]:
        entries.append((names.index(name.encode() + b"\0"), type_, 64 + len(body), len(data)))
        body += data
    shnum, shoff = len(entries), 64 + len(body)
    header = b"\x7fELF\x02\x01\x01" + bytes(9)
    header += struct.pack(
        "<HHIQQQIHHHHHH", 1, machine, 1, 0, 0, shoff, 0, 64, 0, 0, 64, shnum, shnum - 1
    )
    table = b"".join(
        struct.pack("<IIQQQQIIQQ", name, type_, 0, 0, offset, size, 0, 0, 1, 0)
        for name, type_, offset, size in entries
    )
    return header + body + table


def amdgpu_note(kernels):
    desc = pack({"amdhsa.version": [1, 2], "amdhsa.kernels": kernels})
    desc += bytes(-len(desc) % 4)
    return struct.pack("<III", 7, len(desc), 32) + b"AMDGPU\0\0" + desc


ZEINFO = """\
version: '1.73'
kernels:
  - name:            kA
    execution_env:
      grf_count:       128
      simd_size:       32
      slm_size:        256
    payload_arguments:
      - arg_type:        global_id_offset
        offset:          0
        size:            12
    per_thread_memory_buffers:
      - type:            scratch
        usage:           private_space
        size:            1024
      - type:            scratch
        usage:           spill_fill_space
        size:            64
  - name:            kB
    execution_env:
      grf_count:       256
functions:
  - name:            some_function
    execution_env:
      grf_count:       128
"""


class Parsers(unittest.TestCase):
    def test_ptxas_counts_entry_functions_only(self):
        self.assertEqual(
            resource_usage.parse_ptxas(PTXAS),
            {"_Z1kv": {"regs": 31, "private": 792, "spill": 8, "local": 1024}},
        )

    def test_ptxas_openmp_outlined_region_counts_for_its_kernel(self):
        text = (
            "ptxas info    : Function properties for __omp_offloading_801_900276_main_l55_omp_outlined_omp_outlined\n"
            "    856 bytes stack frame, 60 bytes spill stores, 60 bytes spill loads\n"
            "ptxas info    : Compiling entry function '__omp_offloading_801_900276_main_l55' for 'sm_80'\n"
            "ptxas info    : Function properties for __omp_offloading_801_900276_main_l55\n"
            "    48 bytes stack frame, 0 bytes spill stores, 0 bytes spill loads\n"
            "ptxas info    : Used 30 registers, used 0 barriers, 360 bytes cmem[0]\n"
        )
        self.assertEqual(
            resource_usage.parse_ptxas(text),
            {
                "__omp_offloading_801_900276_main_l55": {
                    "regs": None,
                    "private": 904,
                    "spill": 60,
                    "local": 0,
                }
            },
        )

    def test_ptxas_cumulative_stack_size_wins(self):
        # CUDA prints the stack of the kernel's call chain: callees included.
        text = (
            "ptxas info    : Compiling entry function '_Z1kv' for 'sm_80'\n"
            "ptxas info    : Function properties for _Z1kv\n"
            "    176 bytes stack frame, 0 bytes spill stores, 0 bytes spill loads\n"
            "ptxas info    : Used 24 registers, used 0 barriers, 280 bytes cumulative stack size, 356 bytes cmem[0]\n"
        )
        self.assertEqual(resource_usage.parse_ptxas(text)["_Z1kv"]["private"], 280)

    def test_ptxas_openmp_call_graph_from_the_ptx(self):
        # The kernel hands its region to the runtime (takes its address); the
        # region calls helper; unused is reached by no kernel. With the PTX,
        # the kernel's numbers are those of its deepest chain.
        log = "".join(
            f"ptxas info    : Function properties for {f}\n"
            f"    {stack} bytes stack frame, {spill} bytes spill stores, {spill} bytes spill loads\n"
            for f, stack, spill in (
                ("__omp_offloading_1_2_main_l8_omp_outlined_omp_outlined", 88, 44),
                ("helper", 104, 24),
                ("unused", 512, 0),
            )
        ) + (
            "ptxas info    : Compiling entry function '__omp_offloading_1_2_main_l8' for 'sm_80'\n"
            "ptxas info    : Function properties for __omp_offloading_1_2_main_l8\n"
            "    48 bytes stack frame, 0 bytes spill stores, 0 bytes spill loads\n"
            "ptxas info    : Used 30 registers, used 0 barriers, 360 bytes cmem[0]\n"
        )
        ptx = """\
.func __omp_offloading_1_2_main_l8_omp_outlined_omp_outlined
(
\t.param .b64 __omp_offloading_1_2_main_l8_omp_outlined_omp_outlined_param_0
)
;
.func helper
(
\t.param .b64 helper_param_0
)
;
.visible .entry __omp_offloading_1_2_main_l8(
\t.param .u64 __omp_offloading_1_2_main_l8_param_0
)
{
\tmov.b64 \t%rd20, __omp_offloading_1_2_main_l8_omp_outlined_omp_outlined;
\tcall.uni __kmpc_parallel_60, (param0);
\tret;
}
.func __omp_offloading_1_2_main_l8_omp_outlined_omp_outlined(
\t.param .b64 __omp_offloading_1_2_main_l8_omp_outlined_omp_outlined_param_0
)
{
\t{ // callseq 0, 0
\tcall.uni helper, (param0);
\t} // callseq 0
\tret;
}
.func helper(
\t.param .b64 helper_param_0
)
{
\tret;
}
.func unused(
\t.param .b64 unused_param_0
)
{
\tret;
}
"""
        k = resource_usage.parse_ptxas(log, ptx)["__omp_offloading_1_2_main_l8"]
        self.assertEqual((k["regs"], k["private"], k["spill"]), (None, 48 + 88 + 104, 44 + 24))
        # Without the PTX: the kernel and its region only, as before.
        k = resource_usage.parse_ptxas(log)["__omp_offloading_1_2_main_l8"]
        self.assertEqual((k["private"], k["spill"]), (48 + 88, 44))

    def test_res_usage_of_every_function(self):
        self.assertEqual(
            resource_usage.parse_res_usage(RES_USAGE)["__omp_offloading_10302_2600ff3_main_l9"],
            {"regs": 142, "private": 256, "local": 1596},
        )


class Images(unittest.TestCase):
    """The GPU code a test executable embeds, as bytes among the host's."""

    def test_finds_each_image_whole(self):
        cubin = elf(resource_usage.EM_CUDA, {".text.k": (1, b"\x01" * 40)})
        images = resource_usage.embedded_images(b"host code \x7fELF junk" + cubin + b"more host")
        self.assertEqual([(m, image) for m, image, _ in images], [(resource_usage.EM_CUDA, cubin)])

    def test_zeinfo_section(self):
        image = elf(181, {".ze_info": (1, ZEINFO.encode())})
        self.assertEqual(
            resource_usage.embedded_sections(
                resource_usage.embedded_images(b"x" + image), ".ze_info"
            ),
            [ZEINFO],
        )

    def test_amd_metadata_adds_vgprs_and_agprs_and_both_spills(self):
        kernel = {".name": "k1", ".symbol": "k1.kd", ".vgpr_count": 56, ".agpr_count": 32}
        kernel.update({".sgpr_count": 48, ".private_segment_fixed_size": 2608})
        kernel.update(
            {".vgpr_spill_count": 0, ".sgpr_spill_count": 2, ".group_segment_fixed_size": 64}
        )
        image = elf(resource_usage.EM_AMDGPU, {".note": (7, amdgpu_note([kernel]))})
        self.assertEqual(
            resource_usage.amd_kernels(resource_usage.embedded_images(b"x" + image)),
            {"k1": {"regs": 88, "private": 2608, "spill": 2, "local": 64}},
        )

    def test_nvidia_kernels_and_spills_from_ptxas_the_rest_from_the_image(self):
        with tempfile.TemporaryDirectory() as d:
            binary = Path(d) / "floats"
            binary.write_bytes(b"host")
            numbers = {"_Z1kv": {"regs": 40, "private": 800, "local": 1024}}
            with (
                mock.patch.object(resource_usage, "cuobjdump", return_value="cuobjdump"),
                mock.patch.object(resource_usage, "nvidia_image", return_value=numbers),
            ):
                self.assertEqual(
                    resource_usage.file_kernels(PTXAS, str(binary), {}),
                    ({"_Z1kv": {"regs": 40, "private": 800, "spill": 8, "local": 1024}}, "nvidia"),
                )

    def test_no_executable_no_numbers(self):
        # A compile-only build: ptxas spoke, but nothing ran its code.
        self.assertEqual(resource_usage.file_kernels(PTXAS, "/nonexistent/floats", {}), ({}, None))

    def test_zeinfo_skips_payload_sizes(self):
        self.assertEqual(
            resource_usage.parse_zeinfo(ZEINFO),
            {
                "kA": {"regs": 128, "private": 1024, "spill": 64, "local": 256},
                "kB": {"regs": 256, "private": 0, "spill": 0, "local": 0},
            },
        )


def write(directory, id_, files):
    path = Path(directory) / f"id-{id_}.json"
    path.write_text(json.dumps({"id": id_, "backend": "nvidia", "files": files}))


def file_of(*kernels):
    """A test file's measurement, from its kernels' (regs, private, spill, local)."""
    return resource_usage.summary(
        {f"k{i}": dict(zip(resource_usage.METRICS, k)) for i, k in enumerate(kernels)}
    )


class Summary(unittest.TestCase):
    def test_min_average_max(self):
        regs = file_of((28, 0, 0, 0), (31, 0, 0, 0), (40, 0, 0, 0))["regs"]
        self.assertEqual(regs, {"min": 28, "avg": 33.0, "max": 40})

    def test_openmp_kernels_match_across_checkouts(self):
        here = resource_usage.summary(
            {"__omp_offloading_28_7a3d403e_main_l55": {m: 1 for m in resource_usage.METRICS}}
        )
        there = resource_usage.summary(
            {"__omp_offloading_28_1f00ba11_main_l55": {m: 1 for m in resource_usage.METRICS}}
        )
        self.assertEqual(here, there)

    def test_short_names(self):
        self.assertEqual(resource_usage.short("__omp_offloading_28_7a3d403e_main_l55"), "line 55")
        self.assertEqual(
            resource_usage.short("_Z16_ffmt_run_kernelIZZ4mainENKUlvE0_clEvEUlvE_EvT_"),
            "lambda #1",
        )
        self.assertEqual(
            resource_usage.short("_Z16_ffmt_run_kernelIZZ4mainENKUlvE0_clEvEUlvE29_EvT_"),
            "lambda #31",
        )
        self.assertEqual(
            resource_usage.short(
                "_ZTSN4sycl3_V16detail18RoundedRangeKernelINS0_4itemILi1ELb1EEELi1EZZ4mainENKUlvE0_clEvEUlNS0_2idILi1EEEE_EE"
            ),
            "lambda #1 (rounded range)",
        )


class Sources(unittest.TestCase):
    def test_run_blocks_ignore_parentheses_in_literals_and_comments(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "test_example.cpp"
            source.write_text(
                '#ifndef TEST_INC\n#else\nRUN(PRINT(")", R"tag(( ))tag")); // )\n'
                "RUN({\n  // ))\n  PRINT(\"{}\", ')');\n});\n#endif\n"
            )
            cases = resource_usage.run_cases(source)
        self.assertEqual([case["line"] for case in cases], [3, 4])
        self.assertEqual(len(cases), 2)
        self.assertNotEqual(cases[0]["sha256"], cases[1]["sha256"])

    def test_split_units_have_one_source_identity_per_case(self):
        root = Path(__file__).resolve().parent
        counts = json.loads((root / "tests.json").read_text())
        for name in ("characters", "bools", "println", "strings"):
            with self.subTest(name=name):
                self.assertEqual(
                    len(resource_usage.run_cases(root / f"test_{name}.cpp")), counts[name]
                )


class IGC(unittest.TestCase):
    def test_registers_are_the_grfs_the_code_uses(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "OCL_asmab_simd32_entry_0001.asm").write_text(
                "//.kernel kA\n//.thread_config numGRF=128\n"
                "(W) mov (1|M0) r4.0<1>:d r0.0<0;1,0>:d\nadd (32|M0) r12.0<1>:d r4.0<1;1,0>:d r127.3<0;1,0>:d\n"
            )
            self.assertEqual(resource_usage.igc_registers(str(Path(d) / "OCL_asmab")), {"kA": 4})


class Measure(unittest.TestCase):
    """measure reads what test/run_id.sh <id> build left in results/id-<id>/."""

    def run_measure(self, tests_log, logs, executables=None):
        with tempfile.TemporaryDirectory() as tree:
            results = Path(tree) / "results/id-208"
            results.mkdir(parents=True)
            if tests_log is not None:
                (results / "tests.log").write_text(tests_log)
            for name, text in logs.items():
                (results / f"{name}.build.log").write_text(text)
            bin_ = Path(tree) / "build/id-208/bin"
            bin_.mkdir(parents=True)
            for name, data in (executables or {}).items():
                (bin_ / name).write_bytes(data)
            out = Path(tree) / "id-208.json"
            resource_usage.measure("208", str(out), tree)
            return json.loads(out.read_text())

    def test_reads_the_test_executables(self):
        kernel = {".name": "k1", ".vgpr_count": 40}
        executable = b"host" + elf(resource_usage.EM_AMDGPU, {".note": (7, amdgpu_note([kernel]))})
        run = self.run_measure(
            "0 build floats\n1 build fill\n",
            {"floats": "", "fill": "error"},
            {"floats": executable},
        )
        self.assertEqual(run["backend"], "amd")
        self.assertEqual(run["files"]["floats"]["regs"], {"min": 40, "avg": 40.0, "max": 40})
        self.assertIsNone(run["files"]["fill"])
        self.assertNotIn("missing", run)

    def test_reads_the_application_programs(self):
        # FFMT_APPLICATION: Makefile.id's application.log, its logs in
        # application/, its executables in build/id-<id>/application.
        with tempfile.TemporaryDirectory() as tree:
            results = Path(tree) / "results/id-208"
            (results / "application").mkdir(parents=True)
            (results / "tests.log").write_text("")
            (results / "application.log").write_text(
                "0 build boris-MF\n1 build boris-MP\n0 run boris-MF-m1\n"
            )
            (results / "application/boris-MF.build.log").write_text("")
            programs = Path(tree) / "build/id-208/application"
            programs.mkdir(parents=True)
            kernel = {".name": "k1", ".vgpr_count": 31}
            note = amdgpu_note([kernel])
            (programs / "boris-MF").write_bytes(
                b"host" + elf(resource_usage.EM_AMDGPU, {".note": (7, note)})
            )
            out = Path(tree) / "id-208.json"
            resource_usage.measure("208", str(out), tree)
            run = json.loads(out.read_text())
        self.assertEqual(run["backend"], "amd")
        self.assertEqual(run["files"]["application:boris-MF"]["regs"]["max"], 31)
        self.assertIsNone(run["files"]["application:boris-MP"])
        self.assertEqual(len(run["files"]), 2)

    def test_no_build(self):
        self.assertIn("did not run", self.run_measure(None, {})["missing"])

    def test_a_build_that_does_not_link(self):
        run = self.run_measure("0 build floats\n", {"floats": PTXAS})
        self.assertIn("does not link", run["missing"])

    def test_igc_dump_directories_are_per_test_file(self):
        with (
            mock.patch.object(resource_usage, "igc_dumps", return_value={}) as dumps,
            mock.patch.object(resource_usage, "file_kernels", return_value=({}, None)),
        ):
            self.run_measure("0 build floats\n0 build fill\n", {"floats": "", "fill": ""})
        self.assertEqual(
            [Path(call.args[0]).parts[-2:] for call in dumps.call_args_list],
            [("igc", "floats"), ("igc", "fill")],
        )


class Compare(unittest.TestCase):
    def run_compare(self, base, head, failed_to_compile=()):
        with tempfile.TemporaryDirectory() as b, tempfile.TemporaryDirectory() as h:
            if base is not None:
                write(b, "208", base)
            write(h, "208", head)
            configs = Path(h) / "configs.json"
            configs.write_text(
                json.dumps([{"id": "208", "failed_to_compile": list(failed_to_compile)}])
            )
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = resource_usage.compare(b, h, configs)
            return code, out.getvalue()

    def test_same_numbers_pass_and_list_nothing(self):
        files = {"floats": file_of((31, 792, 0, 0), (40, 792, 0, 0))}
        code, out = self.run_compare(files, files)
        self.assertEqual(code, 0)
        self.assertIn("No test grew", out)
        self.assertNotIn("Missing", out)

    def test_a_test_that_moves_files_keeps_its_reference(self):
        base = {
            "strings": {
                **file_of((31, 0, 0, 0), (40, 0, 0, 0)),
                "sources": {"k0": "a:plain", "k1": "b:plain"},
            }
        }
        head = {
            "characters": {
                **file_of((31, 0, 0, 0)),
                "sources": {"k0": "a:plain"},
            },
            "strings": {
                **file_of((40, 0, 0, 0)),
                "sources": {"k0": "b:plain"},
            },
        }
        code, out = self.run_compare(base, head)
        self.assertEqual(code, 0)
        self.assertNotIn("Missing", out)
        self.assertIn("No test grew", out)

    def test_growth_still_fails_when_a_test_moves_files(self):
        base = {
            "strings": {
                **file_of((31, 0, 0, 0)),
                "sources": {"k0": "a:plain"},
            }
        }
        head = {
            "characters": {
                **file_of((35, 0, 0, 0)),
                "sources": {"k0": "a:plain"},
            }
        }
        code, out = self.run_compare(base, head)
        self.assertEqual(code, 1)
        self.assertIn("id 208 strings → characters, k0: regs 31 → 35", out)

    def test_an_inserted_test_does_not_shift_the_next_tests_reference(self):
        base = {
            "strings": {
                **file_of((31, 0, 0, 0), (40, 0, 0, 0)),
                "sources": {"k0": "a:plain", "k1": "b:plain"},
            }
        }
        head = {
            "strings": {
                **file_of((31, 0, 0, 0), (50, 0, 0, 0), (40, 0, 0, 0)),
                "sources": {"k0": "a:plain", "k1": "c:plain", "k2": "b:plain"},
            }
        }
        code, out = self.run_compare(base, head)
        self.assertEqual(code, 0)
        self.assertIn("Missing in the reference (new test added?): 1", out)
        self.assertIn("id 208 strings, k1", out)

    def test_changed_source_at_the_same_place_still_compares(self):
        base = {
            "strings": {
                **file_of((31, 0, 0, 0)),
                "sources": {"k0": "a:plain"},
            }
        }
        head = {
            "strings": {
                **file_of((35, 0, 0, 0)),
                "sources": {"k0": "b:plain"},
            }
        }
        code, out = self.run_compare(base, head)
        self.assertEqual(code, 1)
        self.assertIn("id 208 strings, k0: regs 31 → 35", out)

    def test_one_test_that_grows_fails_even_if_the_file_max_does_not(self):
        base = {"floats": file_of((31, 792, 0, 0), (40, 792, 0, 0))}
        head = {"floats": file_of((35, 792, 0, 0), (40, 792, 0, 0))}
        code, out = self.run_compare(base, head)
        self.assertEqual(code, 1)
        self.assertIn("id 208 floats, k0: regs 31 → 35", out)
        self.assertIn("**31 / 35.5 / 40 → 35 / 37.5 / 40**", out)
        self.assertIn("| 208 (nvidia) | 2 | 35.5 → 37.5 (+6%) | 792 | 0 | 0 | **1** |", out)

    def test_one_test_up_another_down_still_fails(self):
        base = {"floats": file_of((31, 0, 0, 0), (40, 0, 0, 0))}
        head = {"floats": file_of((32, 0, 0, 0), (30, 0, 0, 0))}
        code, out = self.run_compare(base, head)
        self.assertEqual(code, 1)
        self.assertIn("k0: regs 31 → 32", out)

    def test_a_drop_passes(self):
        code, out = self.run_compare(
            {"floats": file_of((31, 792, 8, 0))}, {"floats": file_of((31, 512, 0, 0))}
        )
        self.assertEqual(code, 0)
        self.assertIn("792 / 792 / 792 → 512 / 512 / 512", out)
        self.assertIn("| 31 | 792 → 512 (-35%) | 8 → 0 (-100%) | 0 | 0 |", out)

    def test_a_file_with_the_same_numbers_is_not_printed(self):
        base = {"floats": file_of((31, 0, 0, 0))}
        head = {"floats": file_of((31, 0, 0, 0), (31, 0, 0, 0))}
        code, out = self.run_compare(base, head)
        self.assertEqual(code, 0)
        self.assertNotIn("| floats |", out)
        self.assertIn("1 file(s) unchanged", out)

    def test_a_new_test_passes_and_is_listed(self):
        base = {"floats": file_of((31, 0, 0, 0))}
        head = {"floats": file_of((31, 0, 0, 0), (64, 0, 0, 0))}
        code, out = self.run_compare(base, head)
        self.assertEqual(code, 0)
        self.assertIn("Missing in the reference (new test added?): 1", out)
        self.assertIn("- id 208 floats, k1", out)

    def test_no_reference_at_all_passes(self):
        code, out = self.run_compare(None, {"floats": file_of((31, 0, 0, 0))})
        self.assertEqual(code, 0)
        self.assertIn("id 208: no reference at all (new id?)", out)

    def test_unknown_registers_are_not_compared(self):
        base = {"floats": file_of((None, 0, 0, 0))}
        head = {"floats": file_of((51, 0, 0, 0))}
        code, out = self.run_compare(base, head)
        self.assertEqual(code, 0)
        self.assertIn("n/a → 51 / 51 / 51", out)
        self.assertIn("| 208 (nvidia) | 1 | n/a |", out)

    def test_local_growth_fails(self):
        code, out = self.run_compare(
            {"floats": file_of((31, 0, 0, 0))}, {"floats": file_of((31, 0, 0, 512))}
        )
        self.assertEqual(code, 1)
        self.assertIn("k0: local 0 → 512", out)
        self.assertIn("| 0 → 512 (new) |", out)

    def test_a_file_that_stops_building_fails(self):
        code, out = self.run_compare({"floats": file_of((31, 792, 0, 0))}, {"floats": None})
        self.assertEqual(code, 1)
        self.assertIn("floats: no longer builds", out)

    def test_a_file_expected_not_to_build_is_skipped(self):
        code, out = self.run_compare(
            {"fill": file_of((31, 0, 0, 0))},
            {"fill": None},
            failed_to_compile=["fill:1"],
        )
        self.assertEqual(code, 0)
        self.assertIn("not built, as test/configs.json expects", out)

    def test_a_file_new_to_a_build_is_listed_whole(self):
        base = {"floats": file_of((31, 0, 0, 0)), "fill": None}
        head = {"floats": file_of((31, 0, 0, 0)), "fill": file_of((20, 0, 0, 0), (21, 0, 0, 0))}
        code, out = self.run_compare(base, head)
        self.assertEqual(code, 0)
        self.assertIn("- id 208 fill: the whole file (new, or it did not build there)", out)
        self.assertNotIn("fill, k0", out)

    def test_a_file_that_did_not_build_on_either_side_is_not_failed(self):
        code, out = self.run_compare({"fill": None}, {"fill": None})
        self.assertEqual(code, 0)
        self.assertNotIn("fill", out)

    def test_a_head_without_a_build_is_a_row_not_a_failure(self):
        with tempfile.TemporaryDirectory() as b, tempfile.TemporaryDirectory() as h:
            write(b, "208", {"floats": file_of((31, 0, 0, 0))})
            missing = "no build (test/run_id.sh 208 build did not run)"
            (Path(h) / "id-208.json").write_text(
                json.dumps({"id": "208", "backend": None, "files": {}, "missing": missing})
            )
            configs = Path(h) / "configs.json"
            configs.write_text(json.dumps([{"id": "208", "failed_to_compile": []}]))
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = resource_usage.compare(b, h, configs)
        self.assertEqual(code, 0)
        self.assertIn(f"| 208 (?) | | {missing} | | | | |", out.getvalue())

    def test_ids_are_rows_in_order_and_one_growth_fails_all(self):
        with tempfile.TemporaryDirectory() as b, tempfile.TemporaryDirectory() as h:
            for id_, regs in (("310", 40), ("208", 31)):
                write(b, id_, {"floats": file_of((31, 0, 0, 0))})
                write(h, id_, {"floats": file_of((regs, 0, 0, 0))})
            configs = Path(h) / "configs.json"
            configs.write_text(json.dumps([]))
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = resource_usage.compare(b, h, configs)
        out = out.getvalue()
        self.assertEqual(code, 1)
        self.assertLess(out.index("| 208 (nvidia) |"), out.index("| 310 (nvidia) |"))
        self.assertIn("id 310 floats, k0: regs 31 → 40", out)
        self.assertIn("1 test(s) grew", out)


if __name__ == "__main__":
    unittest.main()

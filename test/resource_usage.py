#!/usr/bin/env python3
"""GPU resources of the test kernels, from a build of a build-only GPU id.

    test/run_id.sh 208 build
    python3 test/resource_usage.py measure 208 resources/head/id-208.json
    python3 test/resource_usage.py measure 208 resources/base/id-208.json --tree ../base
    python3 test/resource_usage.py compare resources/base resources/head

measure reads what the last `test/run_id.sh <id> build` of a checkout left:
which test files built (results/id-<id>/tests.log), and what the compiler
said about each kernel (asked by the FFMT_TEST_FLAGS of the id's setup), or
what the test executable embeds. Each RUN(...) is its own kernel, so a
kernel's numbers are those of the ffmt code its test inlines.

    FFMT_TEST_FLAGS                         where                       numbers
    -Xcuda-ptxas -v (CUDA, OpenMP NVPTX)    <name>.build.log            registers, stack
                                                                        frame, spill, smem
                                            (a compile-only OpenMP build has no registers:
                                            its region's code is a function of its own)
    + -save-temps=obj (OpenMP NVPTX)        build/id-<id>/obj/*.s       the call graph: a
                                            kernel's stack and spills are those of its
                                            deepest call chain, callees included
    -Rpass-analysis=kernel-resource-usage   <name>.build.log            VGPRs + AGPRs,
    (HIP)                                                               scratch, spills, LDS
    none needed (icpx AOT)                  the .ze_info of the AOT     private memory,
                                            binary in the test's        spill, SLM
                                            executable, build/id-<id>/bin
    IGC_ShaderDumpEnable (icpx AOT)         IGC's dump, build/id-<id>/  registers: GRFs
                                            igc, matched by .ze_info    the code uses

compare prints one markdown table of every id measured in both directories,
each metric's average over the kernels, base → head, then (collapsed) each
changed file's min / avg / max. It
exits 1 when a test grew (any number of a kernel measured on both sides), or
a file no longer builds while test/configs.json does not expect it to
(failed_to_compile). What has no reference, a new id, file or test, is
listed at the top, not failed.
"""

import argparse
import collections
import glob
import hashlib
import json
import os
import re
import struct
import sys

# In OpenCL's words: private memory is per work-item (NVIDIA's stack frame,
# AMD's scratch), local memory per work-group (NVIDIA's shared memory, AMD's
# LDS, Intel's SLM).
METRICS = ("regs", "private", "spill", "local")
STATS = ("min", "avg", "max")  # over the kernels of a test file
UNITS = {  # what each backend's numbers are
    "nvidia": "regs, stack frame, spill stores, shared memory",
    "amd": "VGPRs + AGPRs, scratch per lane, VGPR + SGPR spills (count), LDS",
    "intel": "GRFs used, private memory, spill, SLM",
}


def new_kernel():
    return dict.fromkeys(METRICS, 0)


def ptx_calls(ptx):
    """The functions each function defined in a PTX file refers to: those it
    calls, and those whose address it takes (an OpenMP kernel hands its
    region, K_omp_outlined..., to the runtime that calls it)."""
    decl = re.compile(
        r"^(?:\.(?:visible|weak|extern)\s+)*\.(?:entry|func)\s+(?:\([^)]*\)\s*)?([\w$]+)",
        re.MULTILINE,
    )
    names = {m.group(1) for m in decl.finditer(ptx)}
    calls = {}
    for m in decl.finditer(ptx):
        semi, brace = ptx.find(";", m.end()), ptx.find("{", m.end())
        if brace < 0 or (0 <= semi < brace):
            continue  # a declaration
        depth, i = 0, brace
        while i < len(ptx):
            depth += {"{": 1, "}": -1}.get(ptx[i], 0)
            if depth == 0:
                break
            i += 1
        refs = set(re.findall(r"[\w$]+", ptx[brace:i])) & names
        calls[m.group(1)] = refs - {m.group(1)}
    return calls


def deepest(frames, calls, function, seen=()):
    """(stack, spill) of function's deepest call chain, itself included."""
    stack, spill = frames.get(function, (0, 0))
    below = [
        deepest(frames, calls, c, seen + (function,))
        for c in calls.get(function, ())
        if c not in seen
    ]
    best = max(below, default=(0, 0))
    return stack + best[0], spill + best[1]


def parse_ptxas(text, ptx=None):
    """ptxas -v. An OpenMP target region's code is in K_omp_outlined...,
    which kernel K calls: in a compile-only build it stays a function of its
    own, whose stack and spills count for K, and whose registers ptxas does
    not report (they are known at link time), so K's are unknown (None).
    Its other callees (ffmt functions left out of line) count too, but ptxas
    -v prints no call graph: with the PTX it compiled (ptx), a kernel's stack
    and spills are those of its deepest call chain; without, K plus its
    K_omp_outlined functions. Where ptxas prints a cumulative stack size
    (CUDA kernels), that is the kernel's stack."""
    kernels, frames, name, function = {}, {}, None, None
    for line in text.splitlines():
        if m := re.search(r"Compiling entry function '([^']+)'", line):
            name = m.group(1)
            kernels[name] = new_kernel()
        elif m := re.search(r"Function properties for (\S+)", line):
            function = m.group(1)
        elif function and (
            m := re.search(r"(\d+) bytes stack frame, (\d+) bytes spill stores", line)
        ):
            frames[function] = (int(m.group(1)), int(m.group(2)))
            function = None
        elif name and (m := re.search(r"Used (\d+) registers", line)):
            kernels[name]["regs"] = int(m.group(1))
            if smem := re.search(r"(\d+) bytes smem", line):
                kernels[name]["local"] = int(smem.group(1))
            if cumulative := re.search(r"(\d+) bytes cumulative stack size", line):
                kernels[name]["cumulative"] = int(cumulative.group(1))
            name = None
    calls = ptx_calls(ptx) if ptx else None
    for kernel, k in kernels.items():
        cumulative = k.pop("cumulative", None)
        outlined = [f for f in frames if f.startswith(kernel + "_omp_outlined")]
        if outlined:
            k["regs"] = None
        if calls is not None and kernel in calls:
            k["private"], k["spill"] = deepest(frames, calls, kernel)
        else:
            k["private"], k["spill"] = frames.get(kernel, (0, 0))
            for function in outlined:
                k["private"] += frames[function][0]
                k["spill"] += frames[function][1]
        if cumulative is not None:
            k["private"] = cumulative
    return kernels


def parse_amd_remarks(text):
    """kernel-resource-usage remarks: `file:line:col: remark: Field: N` from a
    compile, `file:line:col: Field: N` from clang-linker-wrapper (the new
    offload driver makes the device code at link time)."""
    kernels, name = {}, None
    fields = {
        "VGPRs": "regs",
        "AGPRs": "regs",
        "ScratchSize [bytes/lane]": "private",
        "VGPRs Spill": "spill",
        "SGPRs Spill": "spill",
        "LDS Size [bytes/block]": "local",
    }
    for line in text.splitlines():
        if m := re.search(r":\d+:\d+:(?: remark:)? Function Name: (\S+)", line):
            name = m.group(1)
            kernels[name] = new_kernel()
        elif (
            name
            and (m := re.search(r":\d+:\d+:(?: remark:)?\s+([^:\[]+(?: \[[^\]]+\])?): (\d+)", line))
            and (key := fields.get(m.group(1).strip()))
        ):
            kernels[name][key] += int(m.group(2))
    return kernels


def embedded_sections(path, want):
    """The `want` section of each ELF image embedded in a file, such as the
    AOT GPU binary an icpx test executable carries (not the file's own)."""
    with open(path, "rb") as f:
        data = f.read()
    found, start = [], 1
    while (off := data.find(b"\x7fELF", start)) != -1:
        start = off + 1
        try:
            (shoff,) = struct.unpack_from("<Q", data, off + 0x28)
            shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, off + 0x3A)
            if data[off + 4] != 2 or shentsize != 64 or not 0 < shnum < 65536 or shstrndx >= shnum:
                continue  # not an ELF64 image, or bytes that only look like one

            def header(i, off=off, shoff=shoff):
                return struct.unpack_from("<IIQQQQIIQQ", data, off + shoff + i * 64)

            strings = off + header(shstrndx)[4]
            for i in range(shnum):
                name, _, _, _, offset, size, *_ = header(i)
                if data[strings + name : data.index(b"\0", strings + name)] == want.encode():
                    found.append(data[off + offset : off + offset + size].decode())
        except (struct.error, ValueError, UnicodeDecodeError):
            continue
    return found


def parse_zeinfo(text):
    """grf_count of execution_env; per_thread_memory_buffers by usage. Only
    the entries of kernels:, not of the other top-level lists (functions:)."""
    kernels, name, usage, section = {}, None, None, None
    for line in text.splitlines():
        if m := re.match(r"(\w+):", line):
            section, name = m.group(1), None
        elif section == "kernels" and (m := re.match(r"  - name:\s+(\S+)", line)):
            name = m.group(1)
            kernels[name] = new_kernel()
        elif name and (m := re.search(r"grf_count:\s+(\d+)", line)):
            kernels[name]["regs"] = int(m.group(1))
        elif name and (m := re.search(r"slm_size:\s+(\d+)", line)):
            kernels[name]["local"] = int(m.group(1))
        elif name and (m := re.search(r"usage:\s+(\S+)", line)):
            usage = m.group(1)
        elif name and usage and (m := re.match(r"\s+size:\s+(\d+)", line)):
            key = "spill" if usage == "spill_fill_space" else "private"
            kernels[name][key] += int(m.group(1))
            usage = None
    return kernels


def kernel_key(name):
    """A kernel's name without what depends on where its file was built: an
    OpenMP region is __omp_offloading_<device id>_<file id>_<function>_l<line>,
    and the file id changes with the checkout's path."""
    return re.sub(r"__omp_offloading_[0-9a-f]+_[0-9a-f]+_", "__omp_offloading_", name)


def run_cases(path):
    """The line and content hash of every RUN block in one test source."""
    with open(path) as source_file:
        text = source_file.read()
    cases = []
    for match in re.finditer(r"(?m)^RUN\(", text):
        position, depth = match.end() - 1, 0
        while position < len(text):
            if text.startswith("//", position):
                end = text.find("\n", position + 2)
                position = len(text) if end < 0 else end + 1
                continue
            if text.startswith("/*", position):
                end = text.find("*/", position + 2)
                if end < 0:
                    break
                position = end + 2
                continue
            if text.startswith('R"', position):
                opening = text.find("(", position + 2)
                if opening < 0:
                    break
                terminator = ")" + text[position + 2 : opening] + '"'
                end = text.find(terminator, opening + 1)
                if end < 0:
                    break
                position = end + len(terminator)
                continue
            if text[position] in "\"'":
                quote, position = text[position], position + 1
                while position < len(text) and text[position] != quote:
                    position += 2 if text[position] == "\\" else 1
                position += 1
                continue
            if text[position] == "(":
                depth += 1
            elif text[position] == ")":
                depth -= 1
                if depth == 0:
                    break
            position += 1
        if position == len(text) or depth:
            raise ValueError(f"{path}: unterminated RUN block")
        block = text[match.start() : position + 1]
        cases.append(
            {
                "line": text.count("\n", 0, match.start()) + 1,
                "sha256": hashlib.sha256(block.encode()).hexdigest(),
            }
        )
    return cases


def kernel_place(kernel):
    if match := re.search(r"_l(\d+)$", kernel):
        return "line", int(match.group(1))
    if match := re.search(r"UlvE(\d*)_EvT_$", kernel) or re.search(r"E(\d*)_E*$", kernel):
        return "lambda", int(match.group(1) or -1) + 2
    return None


def kernel_sources(kernels, cases):
    """Content identities of kernels, stable when a RUN moves to another file."""
    sources = {}
    by_line = {case["line"]: case["sha256"] for case in cases}
    for kernel in kernels:
        place = kernel_place(kernel)
        if place is None:
            continue
        kind, number = place
        if kind == "line":
            digest = by_line.get(number)
        else:
            digest = cases[number - 1]["sha256"] if number <= len(cases) else None
        if digest:
            variant = "rounded" if "RoundedRangeKernel" in kernel else "plain"
            sources[kernel] = f"{digest}:{variant}"
    return sources


def metrics_summary(kernels):
    out = {}
    for metric in METRICS:
        values = [kernel[metric] for kernel in kernels if kernel[metric] is not None]
        out[metric] = (
            {"min": min(values), "avg": round(sum(values) / len(values), 1), "max": max(values)}
            if values
            else None
        )
    return out


def summary(kernels, cases=()):
    """Every kernel's numbers, and per metric their min, average (to 0.1) and
    max, for the table."""
    kernels = {kernel_key(name): values for name, values in kernels.items()}
    out = {"kernels": kernels, **metrics_summary(kernels.values())}
    sources = kernel_sources(kernels, cases)
    if sources:
        out["sources"] = sources
    return out


def short(kernel):
    """A kernel's name as its test's place in the file: the line of an OpenMP
    region, else the RUN lambda's number in the Itanium mangling."""
    place = kernel_place(kernel)
    if place and place[0] == "line":
        return f"line {place[1]}"
    # The RUN lambda closes the name: ...UlvE<n>_EvT_ (CUDA, HIP), or
    # ...E<n>_ then only E (SYCL); no <n> is the first lambda, 0 the second.
    if place:
        number = place[1]
        # SYCL also makes a RoundedRangeKernel of each, launched instead when
        # the range is not a multiple of the preferred work-group size.
        rounded = " (rounded range)" if "RoundedRangeKernel" in kernel else ""
        return f"lambda #{number}{rounded}"
    return kernel


def igc_dumps(directory):
    """IGC's dumps (IGC_ShaderDumpEnable in the setup), by the text of each
    module's .zeinfo: the one embedded in the test executable it built."""
    dumps = {}
    for path in glob.glob(os.path.join(directory, "*.zeinfo")):
        with open(path) as f:
            dumps[f.read()] = path[: -len(".zeinfo")]
    return dumps


def igc_registers(stem):
    """Per kernel of a dumped module, the GRFs its instructions use: the
    registers it really uses (.ze_info only has the GRF mode, 128 or 256)."""
    regs = {}
    for asm in glob.glob(stem + "_simd*_entry_*.asm"):
        with open(asm, errors="replace") as f:
            text = f.read()
        if name := re.search(r"^//\.kernel (\S+)", text, re.MULTILINE):
            code = "\n".join(line for line in text.splitlines() if not line.startswith("//"))
            regs[name.group(1)] = len(set(re.findall(r"\br(\d+)", code)))
    return regs


def file_kernels(text, binary, dumps, ptx=None):
    """The kernels of one test file, from its build log or its executable,
    and how their numbers were reported. An Intel kernel's registers are
    None without IGC's dump, as .ze_info does not have them."""
    if kernels := parse_ptxas(text, ptx):
        return kernels, "nvidia"
    if kernels := parse_amd_remarks(text):
        return kernels, "amd"
    if os.path.exists(binary) and (zeinfo := embedded_sections(binary, ".ze_info")):
        kernels = {}
        for z in zeinfo:
            regs = igc_registers(dumps[z]) if z in dumps else {}
            for name, k in parse_zeinfo(z).items():
                kernels[name] = {**k, "regs": regs.get(name)}
        return kernels, "intel"
    return {}, None


def measure(id_, out, tree):
    logs = os.path.join(tree, f"results/id-{id_}")
    result = {"id": id_, "backend": None, "files": {}}
    try:
        with open(os.path.join(logs, "tests.log")) as f:
            status = [line.split() for line in f]
    except FileNotFoundError:
        status = None
        result["missing"] = f"no build (test/run_id.sh {id_} build did not run)"
    for code, step, name in (s for s in status or [] if len(s) == 3 and s[1] == "build"):
        if code != "0":
            result["files"][name] = None
            continue
        with open(os.path.join(logs, f"{name}.build.log"), errors="replace") as f:
            text = f.read()
        ptx = None
        for path in glob.glob(os.path.join(tree, f"build/id-{id_}/obj/test_{name}-*nvptx*.s")):
            with open(path, errors="replace") as f:
                ptx = (ptx or "") + f.read()
        kernels, kind = file_kernels(
            text,
            os.path.join(tree, f"build/id-{id_}/bin/{name}"),
            igc_dumps(os.path.join(tree, f"build/id-{id_}/igc/{name}")),
            ptx,
        )
        result["backend"] = result["backend"] or kind
        source = os.path.join(tree, f"test/test_{name}.cpp")
        cases = run_cases(source) if os.path.exists(source) else ()
        result["files"][name] = summary(kernels, cases)
    if status is not None and result["backend"] is None:
        result["missing"] = "no kernel numbers in its build (FFMT_TEST_FLAGS of its setup)"
    os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
    with open(out, "w") as f:
        json.dump(result, f, indent=1, sort_keys=True)


def load(directory):
    runs = {}
    for path in glob.glob(os.path.join(directory, "id-*.json")):
        with open(path) as f:
            run = json.load(f)
        runs[run["id"]] = run
    return runs


def show(stats):
    return " / ".join(f"{stats[k]:g}" for k in STATS) if stats else "n/a"


def change(old, new):
    """A number of the per-id table: base → head (percentage), or one value."""
    if old == new:
        return f"{old:g}"
    pct = "new" if old == 0 else f"{(new - old) / old:+.0%}"
    return f"{old:g} → {new:g} ({pct})"


def details(summary, lines):
    return f"<details><summary>{summary}</summary>\n\n" + "\n".join(lines) + "\n\n</details>\n"


def pair_kernels(base, head):
    """Pair unchanged kernels by unique source content, then by their old key."""

    def entries(run):
        out = {}
        for name, file in run["files"].items():
            if file is None:
                continue
            for kernel, values in file["kernels"].items():
                source = file.get("sources", {}).get(kernel)
                out[name, kernel] = (name, kernel, values, source)
        return out

    old, new = entries(base), entries(head)
    old_sources, new_sources = {}, {}
    for entries_, sources in ((old, old_sources), (new, new_sources)):
        for key, entry in entries_.items():
            if entry[3]:
                sources.setdefault(entry[3], []).append(key)
    paired, used_old, used_new = [], set(), set()
    for source in sorted(set(old_sources) & set(new_sources)):
        old_keys, new_keys = old_sources[source], new_sources[source]
        if len(old_keys) == len(new_keys) == 1:
            old_key, new_key = old_keys[0], new_keys[0]
            paired.append((old[old_key], new[new_key]))
            used_old.add(old_key)
            used_new.add(new_key)
    for key in sorted(set(old) & set(new)):
        if key not in used_old and key not in used_new:
            paired.append((old[key], new[key]))
            used_old.add(key)
            used_new.add(key)
    return paired, [entry for key, entry in new.items() if key not in used_new]


def file_name(old_name, new_name):
    """A test file, or where its tests moved."""
    return new_name if old_name == new_name else f"{old_name} → {new_name}"


def average_change(pairs, metric):
    """The metric's average over the kernel pairs that have it on both sides."""
    both = [(old[metric], new[metric]) for (*_, old, _), (*_, new, _) in pairs]
    both = [values for values in both if None not in values]
    if not both:
        return "n/a"
    return change(*(round(sum(side) / len(both), 1) for side in zip(*both)))


class Report:
    """What compare prints, filled one id at a time."""

    def __init__(self, allowances=()):
        self.ids, self.rows, self.grown, self.missing, self.skipped = [], [], [], [], []
        self.allowed = []
        self.allowances = {}
        for allowance in allowances:
            key = (
                allowance["id"],
                allowance["backend"],
                allowance["file"],
                allowance["source"],
            )
            if key in self.allowances:
                raise ValueError(f"duplicate resource allowance: {key}")
            self.allowances[key] = allowance
        self.unchanged = 0

    def add(self, id_, b, h, failed_to_compile):
        """One id: its row, its changed files, what grew and what has no reference."""
        label = f"{id_} ({h.get('backend') or '?'})"
        if "missing" in h:
            self.ids.append(f"| {label} | | {h['missing']} | | | | |")
            return
        if b is None or "missing" in b:
            self.missing.append(f"id {id_}: no reference at all (new id?)")
            return
        grew = self.not_built(id_, label, b, h, failed_to_compile)
        pairs, unmatched = pair_kernels(b, h)
        self.no_reference(id_, b, h, unmatched)
        groups = collections.defaultdict(list)  # (base file, head file) -> its kernel pairs
        grew_groups = set()
        for (old_name, _, old, _), (new_name, kernel, new, source) in pairs:
            groups[old_name, new_name].append((old, new))
            up = [
                f"{m} {old[m]} → {new[m]}"
                for m in METRICS
                if None not in (old[m], new[m]) and new[m] > old[m]
            ]
            if up:
                name = file_name(old_name, new_name)
                identity = source or f"kernel:{kernel}"
                allowance = self.allowances.get((id_, h.get("backend"), new_name, identity))
                limits = allowance["limits"] if allowance else {}
                if allowance and all(new[m] is None or new[m] <= limits[m] for m in METRICS):
                    self.allowed.append(
                        f"id {id_} {name}, {short(kernel)}: "
                        + ", ".join(
                            f"{m} {old[m]} → {new[m]} (limit {limits[m]})"
                            for m in METRICS
                            if None not in (old[m], new[m]) and new[m] > old[m]
                        )
                        + f" — {allowance['reason']}"
                    )
                else:
                    if allowance:
                        up.append("over limit: " + ", ".join(f"{m} ≤ {limits[m]}" for m in METRICS))
                    grew += 1
                    grew_groups.add((old_name, new_name))
                    self.grown.append(f"id {id_} {name}, {short(kernel)}: " + ", ".join(up))
        for group, kernel_pairs in sorted(groups.items()):
            self.file_row(label, group, kernel_pairs, group in grew_groups)
        cells = [average_change(pairs, m) for m in METRICS]
        cells.append(f"**{grew}**" if grew else "0")
        self.ids.append(f"| {label} | {len(pairs)} | " + " | ".join(cells) + " |")

    def not_built(self, id_, label, b, h, failed_to_compile):
        """The files head did not build: skipped when test/configs.json expects
        it, failed when base built them. Returns how many failed."""
        failed = 0
        for name, hf in h["files"].items():
            if hf is not None:
                continue
            if any(t.startswith(f"{name}:") for t in failed_to_compile):
                self.skipped.append(f"id {id_} {name}")
            elif b["files"].get(name) is not None:
                self.grown.append(f"id {id_} {name}: no longer builds")
                self.rows.append(f"| {label} | {name} | **no longer builds** | | | |")
                failed += 1
        return failed

    def no_reference(self, id_, b, h, unmatched):
        """Kernels of head that have none in base: listed, not compared."""
        by_file = collections.defaultdict(list)
        for name, kernel, *_ in unmatched:
            by_file[name].append(kernel)
        for name, kernels in sorted(by_file.items()):
            if b["files"].get(name) is None and len(kernels) == len(h["files"][name]["kernels"]):
                self.missing.append(
                    f"id {id_} {name}: the whole file (new, or it did not build there)"
                )
            else:
                self.missing += [f"id {id_} {name}, {short(kernel)}" for kernel in kernels]

    def file_row(self, label, group, kernel_pairs, grew):
        """A changed file's min / avg / max, base → head; bold if a test grew."""
        bf = metrics_summary([old for old, _ in kernel_pairs])
        hf = metrics_summary([new for _, new in kernel_pairs])
        if not grew and hf == bf:
            self.unchanged += 1
            return
        cells = [
            show(hf[m]) if hf[m] == bf[m] else f"{show(bf[m])} → {show(hf[m])}" for m in METRICS
        ]
        name = file_name(*group)
        if grew:
            cells = [f"**{c}**" if "→" in c else c for c in cells]
            name = f"**{name}**"
        self.rows.append(f"| {label} | {name} | " + " | ".join(cells) + " |")

    def write(self):
        """Prints the report. Returns 1 if a test grew, else 0."""
        header = "| registers | private B | spill B | local B |"
        print("## GPU resources of the test kernels, base → head\n")
        if self.missing:
            print(f"### ⚠️ Missing in the reference (new test added?): {len(self.missing)}\n")
            print(details("Not compared, not failed", [f"- {m}" for m in self.missing]))
        print(
            "Per id, each metric's average over the kernels measured on both sides "
            "(registers per work-item; private memory per work-item, local memory per "
            "work-group, in bytes). They are: "
            + "; ".join(f"{k}: {v}" for k, v in UNITS.items())
            + ".\n"
        )
        print(f"| id (backend) | kernels {header} tests grew |")
        print("|---|---|---|---|---|---|---|")
        print("\n".join(self.ids) + "\n")
        if self.rows:
            print(
                details(
                    f"Per test file: min / avg / max over its kernels ({len(self.rows)} changed, "
                    f"{self.unchanged} unchanged; bold: a test of the file grew)",
                    [f"| id (backend) | file {header}", "|---|---|---|---|---|---|", *self.rows],
                )
            )
        else:
            print(f"{self.unchanged} file(s) unchanged.\n")
        if self.skipped:
            print(
                details(
                    f"{len(self.skipped)} file(s) not built, as test/configs.json expects "
                    "(failed_to_compile)",
                    [", ".join(self.skipped)],
                )
            )
        if self.allowed:
            print(
                details(
                    f"{len(self.allowed)} bounded resource exception(s)",
                    [f"- {allowed}" for allowed in self.allowed],
                )
            )
        if self.grown:
            print(details(f"<b>{len(self.grown)} test(s) grew</b>", [f"- {g}" for g in self.grown]))
        else:
            print("No test grew.")
        return 1 if self.grown else 0


def compare(base_dir, head_dir, configs_path="test/configs.json", allowances=()):
    """One row per id: each metric's average over the kernels measured on both
    sides, base → head; then, collapsed, each changed file's min / avg / max.
    What fails is a test, i.e. a kernel, measured on both sides whose number
    grew, or a file that no longer builds while test/configs.json does not
    expect it. What has no reference (a new id, file or test) is listed, not
    failed."""
    base, head = load(base_dir), load(head_dir)
    with open(configs_path) as f:
        failed_to_compile = {r["id"]: r.get("failed_to_compile", []) for r in json.load(f)}
    report = Report(allowances)
    for id_ in sorted(head):
        report.add(id_, base.get(id_), head[id_], failed_to_compile.get(id_, []))
    return report.write()


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = parser.add_subparsers(dest="command", required=True)
    m = sub.add_parser("measure")
    m.add_argument("id")
    m.add_argument("out")
    m.add_argument("--tree", default=".")
    c = sub.add_parser("compare")
    c.add_argument("base")
    c.add_argument("head")
    c.add_argument(
        "--allowances",
        default=os.path.join(os.path.dirname(__file__), "resource_allowances.json"),
    )
    args = parser.parse_args()
    if args.command == "measure":
        measure(args.id, args.out, args.tree)
        return 0
    with open(args.allowances) as f:
        allowances = json.load(f)
    return compare(args.base, args.head, allowances=allowances)


if __name__ == "__main__":
    sys.exit(main())

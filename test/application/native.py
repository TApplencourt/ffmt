import json
import os
import re
import shlex
import subprocess
from pathlib import Path

import elf_images
from validate import validate_run

CUDA_ENTRY = "_Z10app_kernelPKdPdii"
INTEL_ENTRY = "_ZTSZ4mainE13AppSyclKernel"
FIELDS = [
    "kernel_symbol",
    "simd_or_wave_size",
    "registers",
    "secondary_registers",
    "agprs",
    "register_budget",
    "stack_bytes",
    "private_bytes",
    "spill_bytes",
    "spill_stores_bytes",
    "spill_loads_bytes",
    "spill_sgpr_count",
    "spill_vgpr_count",
    "shared_bytes",
    "dynamic_shared_bytes",
    "zeinfo_slm_bytes",
    "lds_runtime_bytes",
    "kernel_instruction_bytes",
    "kernel_text_section_bytes",
    "device_text_bytes",
    "device_image_file_bytes",
    "theoretical_occupancy_fraction",
    "resident_blocks_per_unit",
    "waves_per_simd",
    "compiler_eu_thread_count",
]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha(path):
    import hashlib

    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def dump(path, obj):
    Path(path).write_text(json.dumps(obj, indent=2) + "\n")


def run(command, cwd, log=None):
    proc = subprocess.run(command, cwd=cwd, capture_output=True, timeout=300, check=False)
    if log:
        Path(log).write_bytes(proc.stdout + b"\n--- stderr ---\n" + proc.stderr)
    require(
        proc.returncode == 0,
        f"Command failed ({proc.returncode}): {shlex.join(command)}: {proc.stderr.decode(errors='replace')[-2000:]}",
    )
    return proc


def ptxas_entry(text, entry):
    marker = f"Compiling entry function '{entry}'"
    start = text.find(marker)
    require(start >= 0, f"Missing ptxas entry {entry}")
    block = text[start:]
    regs = re.search(r"Used (\d+) registers", block)
    frame = re.search(
        r"(\d+) bytes stack frame, (\d+) bytes spill stores, (\d+) bytes spill loads", block
    )
    require(regs and frame, f"Incomplete ptxas entry {entry}")
    return {
        "registers": int(regs[1]),
        "stack_bytes": int(frame[1]),
        "spill_stores_bytes": int(frame[2]),
        "spill_loads_bytes": int(frame[3]),
    }


def amd_entry(text, entry):
    marker = "Function Name: " + entry
    start = text.find(marker)
    require(start >= 0, f"Missing AMD resource entry {entry}")
    block = text[start:]
    fields = {}
    for key, pattern in {
        "secondary_registers": r"TotalSGPRs: (\d+)",
        "registers": r"VGPRs: (\d+)",
        "agprs": r"AGPRs: (\d+)",
        "private_bytes": r"ScratchSize \[bytes/lane\]: (\d+)",
        "spill_sgpr_count": r"SGPRs Spill: (\d+)",
        "spill_vgpr_count": r"VGPRs Spill: (\d+)",
        "shared_bytes": r"LDS Size \[bytes/block\]: (\d+)",
        "waves_per_simd": r"Occupancy \[waves/SIMD\]: (\d+)",
    }.items():
        found = re.search(pattern, block)
        require(found, f"Missing AMD {key} for {entry}")
        fields[key] = int(found[1])
    fields["spill_stores_bytes"] = None
    fields["spill_loads_bytes"] = None
    return fields


def zeinfo_entry(path):
    text = Path(path).read_text()
    match = re.search(
        rf"(?ms)^  - name:\s+{re.escape(INTEL_ENTRY)}\s*$\n(?P<body>.*?)(?=^  - name:|\Z)", text
    )
    require(match, f"Missing Intel entry in {path}")
    body = match.group("body")

    def integer(name, required=True):
        found = re.search(rf"(?m)^\s+{re.escape(name)}:\s+(\d+)\s*$", body)
        if required and not found:
            raise ValueError(f"Missing ZeInfo {name} in {path}")
        return int(found[1]) if found else None

    return {
        "register_budget": integer("grf_count"),
        "simd_or_wave_size": integer("simd_size"),
        "compiler_eu_thread_count": integer("eu_thread_count"),
        "spill_bytes": integer("spill_size", False),
        "private_bytes": integer("private_size", False),
        "zeinfo_slm_bytes": integer("slm_size", False),
    }


class Collector:
    def __init__(self, ident, repo, out):
        self.repo = Path(repo)
        self.out = Path(out)
        if ident == "201":
            self.out.mkdir(parents=True, exist_ok=True)
            cuda = Path(os.environ["CUDA_PATH"])
            helper = self.out / "cuda_occupancy"
            command = [
                os.environ["GCC_HOME"] + "/bin/g++",
                "-std=c++20",
                "-O2",
                str(self.repo / "cuda_occupancy.cpp"),
                "-I" + str(cuda / "include"),
                "-L" + str(cuda / "lib64"),
                "-L" + str(cuda / "lib64/stubs"),
                "-lcuda",
                "-o",
                str(helper),
            ]
            run(command, self.out, self.out / "cuda-occupancy-build.log")
            self.occupancy = helper
        else:
            name = "hip_occupancy" if ident == "305" else "level_zero"
            self.query = self.out / name
            cmd = shlex.split(os.environ["CXX"]) + shlex.split(os.environ["FFMT_FLAGS"])
            cmd.append(str(self.repo / (name + ".cpp")))
            if ident == "103":
                cmd.append("-lze_loader")
            run(cmd + ["-o", str(self.query)], self.out, self.out / (name + ".log"))
            if ident == "103":
                controls = run([str(self.query)], self.out, self.out / "controls.log")
                self.controls = list(map(int, controls.stdout.split()))
                require(self.controls == [0, 4096], "Level Zero SLM calibration failed")

    def cuda(self, binary, folder, log):
        run(
            ["cuobjdump", "-xelf", "all", str(Path(binary).resolve())],
            folder,
            folder / "cuobjdump.log",
        )
        cubins = list(folder.glob("*.cubin"))
        require(len(cubins) == 1, f"Expected one cubin for {binary}")
        cubin = cubins[0]
        image = elf_images.read(cubin)
        symbol = image.named_symbol(CUDA_ENTRY)
        require(len(symbol) == 1, f"Missing CUDA kernel symbol in {cubin}")
        static = ptxas_entry(Path(log).read_text(errors="replace"), CUDA_ENTRY)
        occupancy = json.loads(run([str(self.occupancy), str(cubin), CUDA_ENTRY], folder).stdout)
        require(static["registers"] == occupancy["registers"], "CUDA register sources disagree")
        return (
            static
            | occupancy
            | {
                "kernel_symbol": CUDA_ENTRY,
                "simd_or_wave_size": occupancy["warp_size"],
                "kernel_instruction_bytes": symbol[0]["size"],
                "kernel_text_section_bytes": len(image.sections[".text." + CUDA_ENTRY]),
                "device_text_bytes": image.executable_text_bytes(),
                "device_image_file_bytes": cubin.stat().st_size,
                "private_bytes": occupancy["local_bytes"],
                "shared_bytes": occupancy["shared_bytes"],
                "theoretical_occupancy_fraction": occupancy["theoretical_occupancy_fraction"],
                "resident_blocks_per_unit": occupancy["max_active_blocks_per_sm"],
            }
        )

    def hip(self, binary, folder, log):
        host = elf_images.read(binary)
        data = elf_images.hip_fatbin(host)
        native_path = folder / "gfx942"
        native_path.write_bytes(data)
        image = elf_images.Elf64(data)
        symbol = image.named_symbol(CUDA_ENTRY)
        require(len(symbol) == 1, f"Missing HIP kernel symbol in {native_path}")
        static = amd_entry(Path(log).read_text(errors="replace"), CUDA_ENTRY)
        query = run([str(self.query), CUDA_ENTRY, str(native_path)], folder, folder / "hip.log")
        lds, blocks, threads = map(int, query.stdout.split())
        require(lds == static["shared_bytes"], "Compiler and runtime LDS disagree")
        require(0 < blocks * 256 <= threads, "Invalid HIP occupancy")
        return static | {
            "kernel_symbol": CUDA_ENTRY,
            "simd_or_wave_size": 64,
            "kernel_instruction_bytes": symbol[0]["size"],
            "kernel_text_section_bytes": len(image.sections[".text"]),
            "device_text_bytes": image.executable_text_bytes(),
            "device_image_file_bytes": len(data),
            "lds_runtime_bytes": lds,
            "resident_blocks_per_unit": blocks,
            "theoretical_occupancy_fraction": blocks * 256 / threads,
        }

    def intel(self, binary, folder, expected_records):
        dumps = folder / "igc"
        dumps.mkdir(parents=True)
        env = os.environ.copy() | {
            "NEO_CACHE_PERSISTENT": "0",
            "SYCL_CACHE_PERSISTENT": "0",
            "IGC_ShaderDumpEnable": "1",
            "IGC_DumpToCustomDir": str(dumps),
            "IGC_VISAOptions": (os.environ.get("IGC_VISAOptions", "") + " -printregusage").strip(),
        }
        cmd = [
            str(binary),
            "--n",
            "262144",
            "--block",
            "256",
            "--emit",
            "1",
            "--warmups",
            "0",
            "--repetitions",
            "1",
            "--expected-device",
            "Max 1550",
        ]
        with (
            (folder / "run.stdout").open("wb") as stdout,
            (folder / "run.stderr").open("wb") as stderr,
        ):
            proc = subprocess.run(
                cmd, check=False, cwd=folder, env=env, stdout=stdout, stderr=stderr, timeout=300
            )
        dump(
            folder / "capture.json",
            {
                "command": cmd,
                "environment": {
                    k: env[k]
                    for k in (
                        "NEO_CACHE_PERSISTENT",
                        "SYCL_CACHE_PERSISTENT",
                        "IGC_ShaderDumpEnable",
                        "IGC_DumpToCustomDir",
                        "IGC_VISAOptions",
                    )
                },
                "returncode": proc.returncode,
                "purpose": "resource-only JIT launch; excluded from timing summaries",
            },
        )
        require(proc.returncode == 0, f"Intel metadata launch failed for {binary}")
        validate_run(folder / "run.stdout", folder / "run.stderr", 1, expected_records)
        (progbin,) = dumps.glob("*.progbin")
        zeinfo = progbin.with_suffix(".zeinfo")
        text = elf_images.read(progbin).sections[".text." + INTEL_ENTRY]
        hits = []
        for asm in sorted(dumps.rglob("*.asm")):
            content = asm.read_text(errors="replace")
            if not re.search(r"(?m)^//\.kernel " + re.escape(INTEL_ENTRY) + r"$", content):
                continue

            def field(label, content=content):
                found = re.search(rf"(?m)^//\.{re.escape(label)}\s+(\d+)", content)
                return int(found[1]) if found else None

            dat = asm.with_suffix(".dat").read_bytes()
            hits.append(
                {
                    "dat": dat,
                    "grf": field("GRF count"),
                    "spill": field("spill size"),
                    "final": text.startswith(dat) and not any(text[len(dat) :]),
                }
            )
        selected = [hit for hit in hits if hit["final"]]
        require(
            len(selected) == 1, f"Expected one final Intel candidate for {binary}, got {len(hits)}"
        )
        chosen = selected[0]
        envinfo = zeinfo_entry(zeinfo)
        query = run([str(self.query), INTEL_ENTRY, str(progbin)], folder, folder / "slm.log")
        slm = int(query.stdout)
        require(slm >= 0 and envinfo["zeinfo_slm_bytes"] in (None, slm), "SLM sources disagree")
        require(
            chosen["grf"] and chosen["spill"] == envinfo["spill_bytes"], "Intel GRF/spill mismatch"
        )
        return {
            "registers": chosen["grf"],
            "shared_bytes": slm,
            "kernel_symbol": INTEL_ENTRY,
            "kernel_instruction_bytes": len(chosen["dat"]),
            "kernel_text_section_bytes": len(text),
            "device_text_bytes": elf_images.read(progbin).executable_text_bytes(),
            "device_image_file_bytes": progbin.stat().st_size,
            # EU thread mode is a ceiling, not an SLM-aware residency calculation.
            "theoretical_occupancy_fraction": None
            if slm
            else envinfo["compiler_eu_thread_count"] / 8,
            "spill_stores_bytes": None,
            "spill_loads_bytes": None,
        } | envinfo

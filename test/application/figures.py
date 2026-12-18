"""Two-column, three-device figures from verified numbers only."""

import subprocess

from run import IDS, KERNELS

LABELS = {
    "warpx_boris": "Boris",
    "mfem_jacobi": "Jacobi",
    "quda_gauge": "QUDA",
    "dftfe_density": "DFT-FE",
    "lammps_snap": "SNAP",
}
DEVICES = {"201": "A100", "305": "MI300X", "103": "Max 1550"}
REG = {"201": "registers/thread", "305": "VGPRs + AGPRs/lane", "103": "GRFs/SIMD thread"}
PRIVATE = {"201": "local B/thread", "305": "scratch B/lane", "103": "ZeInfo private B"}


def render(folder, name, title, panels):
    ticks = ", ".join(f'"{LABELS[k]}" {j}' for j, k in enumerate(KERNELS))
    style = f"""
set encoding utf8
set border 3 lc rgb '#435466'
set tics nomirror out scale 0.4
set grid ytics back lc rgb '#dbe3e9'
set xtics ({ticks})
set xrange [-0.55:4.55]
set boxwidth 0.20
set style fill solid 0.92 noborder
set datafile missing 'NA'
set multiplot layout 3,2 rowsfirst title "{title}" font ",15" margins 0.085,0.98,0.055,0.835 spacing 0.11,0.118
"""
    for index, (caption, series, ratio) in enumerate(panels):
        style += f'set title "{caption}" font ",11" offset 0,0.35\n'
        style += (
            'set key at screen 0.5,0.936 center top horizontal samplen 2 spacing 1.5 font ",10"\n'
            if index == 0
            else "unset key\n"
        )
        if ratio:
            style += 'set arrow 1 from graph 0, first 1 to graph 1, first 1 nohead dt 2 lc rgb "#37495c" front\n'
        plots = []
        data = []
        for j, ((label, values), color) in enumerate(
            zip(series.items(), ("#52697f", "#007c83", "#c2491a"), strict=True)
        ):
            offset = (j - 1) * 0.245
            plot = f"'-' using ($1+({offset})):2"
            plot += (
                f":3:4 with yerrorbars pt {5 + j * 2} ps pointsize lw 1.6"
                if ratio
                else " with boxes"
            )
            plots.append(plot + f" lc rgb '{color}' title '{label}'")
            data.extend(
                f"{x} " + " ".join(str(float(y)) if y != "" else "NA" for y in point)
                for x, point in enumerate(values)
            )
            data.append("e")
        # Define the y range even for a panel with no reported allocation.
        numbers = [
            float(y) for group in series.values() for point in group for y in point if y != ""
        ]
        upper = max(numbers + [1 if ratio else 0]) or 1
        lower = max(0, min([0.9, *numbers]) - 0.05) if ratio else 0
        style += "unset label 1\n"
        if not numbers or max(numbers) == 0:
            text = "Not reported" if not numbers else "All reported values are zero"
            style += f'set label 1 "{text}" at graph 0.5,0.52 center\n'
        style += f"set yrange [{lower}:{upper * 1.1}]\n"
        style += "plot " + ", ".join(plots) + "\n" + "\n".join(data) + "\n"
    style += "unset multiplot\n"
    for ext, term in (
        ("pdf", "pdfcairo size 10in,8in fontscale 0.7"),
        ("png", "pngcairo size 2400,1920 fontscale 2.5"),
    ):
        script = f'set term {term} noenhanced font "DejaVu Sans,10"\nset output "{name}.{ext}"\n'
        script += f"pointsize={0.82 if ext == 'pdf' else 2.2}\n"
        subprocess.run(["gnuplot"], input=script + style, text=True, cwd=folder, check=True)


def figures(folder, times, builds):
    performance = []
    resources = []
    residency = []
    for i in IDS:
        for scope in ("wall", "device"):
            ratios = {}
            for case in "IEM":
                label = {"I": "Index", "E": "Scientific", "M": "Multi-field"}[case]
                ratios[label] = [
                    times[i, k, case + "F", 32, scope + "_ms", case + "F/" + case + "P"]
                    for k in KERNELS
                ]
            performance.append((DEVICES[i] + "   /   " + scope, ratios, True))
        for field, unit in (
            ("registers", REG[i]),
            ("private_bytes", PRIVATE[i]),
            ("shared_bytes", "static shared B/group"),
            (
                "theoretical_occupancy_fraction",
                "EU slot ceiling" if i == "103" else "residency fraction",
            ),
        ):
            series = {
                label: [(builds[i, k, v][field],) for k in KERNELS]
                for label, v in (("None", "N"), ("printf", "MP"), ("ffmt", "MF"))
            }
            panel = resources if field in ("private_bytes", "registers") else residency
            panel.append((DEVICES[i] + "   /   " + unit, series, False))
    render(
        folder,
        "performance",
        "ffmt / printf   |   32 records, median and range of five paired rounds",
        performance,
    )
    render(folder, "resources", "Multi-field diagnostic   |   native allocation", resources)
    render(
        folder,
        "residency",
        "Multi-field diagnostic   |   static shared memory and theoretical residency",
        residency,
    )

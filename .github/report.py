"""Render CTest JUnit and benchmark CSV for Actions."""
import html
import os
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


def cell(name):
    return html.escape(name).replace("|", "&#124;").replace("\n", " ")


def render(directory, tests, benchmark):
    lines = []
    if "GITHUB_RUN_ID" in os.environ:
        repo = f"{os.environ['GITHUB_SERVER_URL']}/{os.environ['GITHUB_REPOSITORY']}"
        run = os.environ["GITHUB_RUN_ID"]
        sha = os.environ["GITHUB_SHA"]
        lines.append(f"[{sha[:8]}]({repo}/commit/{sha}) · [运行记录与原始数据]({repo}/actions/runs/{run})")

    xml = directory / "ctest.xml"
    cases = ET.parse(xml).findall(".//testcase") if xml.exists() else []
    lines.extend(["", f"**Debug · CTest**　{tests} · {len(cases)} 项", ""])
    if cases:
        lines.extend(["| 测试 | 结果 | 耗时 (s) |", "|---|---|---:|"])
    for case in cases:
        status = case.get("status", "run")
        if case.find("failure") is not None or case.find("error") is not None:
            status = "失败"
        elif case.find("skipped") is not None or status in ("notrun", "disabled"):
            status = "跳过"
        elif status == "run":
            status = "通过"
        lines.append(f"| {cell(case.attrib['name'])} | {status} | {float(case.get('time', 0)):.4f} |")

    lines.extend(["", f"**Release · Skiplist**　{benchmark} · 吞吐量 (Mops/s)", ""])
    if benchmark == "success":
        lines.extend(["每组预热 1 轮，表中为 8 轮吞吐量中位数。", "", (directory / "medians.md").read_text()])
    else:
        lines.append("未获得完整基准数据，请查看运行日志。")
    (directory / "summary.md").write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    render(Path(sys.argv[1]), *sys.argv[2:])

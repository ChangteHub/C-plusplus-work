#!/usr/bin/env python3
"""备份文本数据目录中的 5 个 .txt 文件；不覆盖已有备份。"""
import argparse
import zipfile
from pathlib import Path

FILES = ("people.txt", "accounts.txt", "sessions.txt", "courses.txt", "grades.txt")


def main():
    parser = argparse.ArgumentParser(description="备份学校人员文本数据（不会覆盖已有备份）")
    parser.add_argument("--source", default="data", help="数据目录")
    parser.add_argument("--output", required=True, help="新的备份 .zip 路径")
    args = parser.parse_args()
    source = Path(args.source).resolve()
    output = Path(args.output).resolve()
    if not source.is_dir():
        parser.error("数据目录不存在")
    missing = [name for name in FILES if not (source / name).is_file()]
    if missing:
        parser.error("缺少数据文件: " + ", ".join(missing))
    if output.exists():
        parser.error("备份目标已存在，请指定新文件名")
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, "x", zipfile.ZIP_DEFLATED) as archive:
        for name in FILES:
            archive.write(source / name, arcname=name)
        if archive.testzip() is not None:
            raise RuntimeError("备份文件校验失败")
    print(f"已备份 {len(FILES)} 个数据文件到 {output}")


if __name__ == "__main__":
    main()
